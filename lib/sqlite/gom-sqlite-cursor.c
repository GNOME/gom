/* gom-sqlite-cursor.c
 *
 * Copyright 2026 Christian Hergert <christian@sourceandstack.com>
 *
 * This library is free software; you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as
 * published by the Free Software Foundation; either version 2.1 of the
 * License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "config.h"

#include <gom-sqlite3mc.h>

#include "gom-entity.h"
#include "gom-meta.h"
#include "gom-repository.h"
#include "gom-cursor-private.h"
#include "gom-sqlite-connection-private.h"
#include "gom-sqlite-driver-private.h"
#include "gom-sqlite-lease-private.h"
#include "gom-sqlite-cursor-private.h"
#include "gom-sqlite-statement-private.h"
#include "gom-trace-private.h"

#define GOM_SQLITE_CURSOR_BATCH_ROWS 64
#define GOM_SQLITE_CURSOR_BATCH_BYTES (256 * 1024)

struct _GomSqliteCursor
{
  GomCursor           parent_instance;
  GomSqliteStatement *statement;
  GMutex              statement_mutex;
  GPtrArray          *column_names;
  GStringChunk       *column_name_storage;
  GArray             *row;
  GQueue              prefetched_rows;
  GError             *step_error;
  char               *sql;
  gint64              position;
  int                 pending_operations;
  int                 status;
  guint64             count;
  guint               has_count : 1;
  guint               owns_transaction : 1;
};

struct _GomSqliteCursorClass
{
  GomCursorClass parent_class;
};

G_DEFINE_FINAL_TYPE (GomSqliteCursor, gom_sqlite_cursor, GOM_TYPE_CURSOR)

typedef struct
{
  GomSqliteCursor *cursor;
  gint64           position;
  gboolean         relative;
} GomSqliteCursorSeek;

typedef struct
{
  int   type;
  union {
    gint64  integer;
    double  floating;
    GBytes *bytes;
  };
  char *string;
  int   blob_zero_fill;
  int   blob_encoding;
} GomSqliteCursorCell;

typedef struct
{
  GomSqliteStatement *statement;
  gboolean            owns_transaction;
} GomSqliteCursorCleanup;

static void
gom_sqlite_cursor_cell_clear (gpointer data)
{
  GomSqliteCursorCell *cell = data;

  if (cell->type == SQLITE_BLOB || cell->type == SQLITE_TEXT)
    g_clear_pointer (&cell->bytes, g_bytes_unref);
  g_free (cell->string);
}

static void
gom_sqlite_cursor_set_row (GomSqliteCursor *self,
                           GArray          *row)
{
  g_autoptr(GArray) previous = NULL;
  g_autoptr(GMutexLocker) locker = g_mutex_locker_new (&self->statement_mutex);

  previous = self->row;
  self->row = row;
}

static void
gom_sqlite_cursor_clear_result (GomSqliteCursor *self)
{
  g_autoptr(GomSqliteStatement) statement = NULL;
  g_autoptr(GArray) row = NULL;
  g_autoptr(GMutexLocker) locker = g_mutex_locker_new (&self->statement_mutex);

  statement = g_steal_pointer (&self->statement);
  row = g_steal_pointer (&self->row);
  g_queue_clear_full (&self->prefetched_rows, (GDestroyNotify)g_array_unref);
  g_clear_error (&self->step_error);
}

static void
gom_sqlite_cursor_operation_done (gpointer data)
{
  GomSqliteCursor *self = data;

  g_atomic_int_add (&self->pending_operations, -1);
  g_object_unref (self);
}

static DexFuture *
gom_sqlite_cursor_invoke (GomSqliteCursor *self,
                          const char      *name,
                          DexThreadFunc    func)
{
  g_autoptr(GMutexLocker) locker = g_mutex_locker_new (&self->statement_mutex);
  GomSqliteLeaseState *state;

  if (self->statement == NULL)
    return dex_future_new_true ();

  state = gom_sqlite_statement_get_state (self->statement);
  g_atomic_int_inc (&self->pending_operations);

  return gom_sqlite_lease_state_invoke (state,
                                        name,
                                        func,
                                        g_object_ref (self),
                                        gom_sqlite_cursor_operation_done);
}

static DexFuture *
gom_sqlite_cursor_interrupted (void)
{
  return dex_future_new_reject (G_IO_ERROR,
                                G_IO_ERROR_FAILED,
                                "SQLite cursor was interrupted; rewind or seek to an absolute position");
}

static void
gom_sqlite_cursor_cache_columns (GomSqliteCursor *self,
                                 sqlite3_stmt    *stmt)
{
  g_autoptr(GPtrArray) names = g_ptr_array_new ();
  g_autoptr(GMutexLocker) locker = NULL;
  int n_columns = sqlite3_column_count (stmt);

  /* Callers may retain borrowed names across a reprepare. */
  for (int i = 0; i < n_columns; i++)
    {
      const char *name = sqlite3_column_name (stmt, i);

      g_ptr_array_add (names,
                       name != NULL
                         ? g_string_chunk_insert_const (self->column_name_storage, name)
                         : NULL);
    }

  locker = g_mutex_locker_new (&self->statement_mutex);
  g_clear_pointer (&self->column_names, g_ptr_array_unref);
  self->column_names = g_steal_pointer (&names);
}

static sqlite3_stmt *
gom_sqlite_cursor_begin_read (GomSqliteCursor *self)
{
  if (G_UNLIKELY (g_test_initialized ()))
    {
      g_autoptr(DexPromise) started =
        g_object_steal_data (G_OBJECT (self), "gom-test-sqlite-step-started");

      if (started != NULL)
        dex_promise_resolve_boolean (started, TRUE);
    }

  return gom_sqlite_statement_get_native (self->statement);
}

static gboolean
gom_sqlite_cursor_step (GomSqliteCursor *self,
                        sqlite3_stmt    *stmt,
                        const char      *operation,
                        GCancellable    *cancellable)
{
  self->status = gom_sqlite_driver_step_cancellable (stmt,
                                                     operation,
                                                     cancellable,
                                                     &self->step_error);

  if (sqlite3_stmt_status (stmt, SQLITE_STMTSTATUS_REPREPARE, 1) != 0)
    gom_sqlite_cursor_cache_columns (self, stmt);

  if (self->status == SQLITE_ROW)
    return TRUE;

  if (self->status != SQLITE_DONE && self->step_error == NULL)
    g_set_error (&self->step_error,
                 G_IO_ERROR,
                 G_IO_ERROR_FAILED,
                 "SQLite step failed: %s",
                 sqlite3_errmsg (sqlite3_db_handle (stmt)));

  return FALSE;
}

static DexFuture *
gom_sqlite_cursor_step_failed (GomSqliteCursor *self)
{
  if (g_error_matches (self->step_error, GOM_ERROR, GOM_ERROR_BUSY_TIMEOUT))
    return dex_future_new_for_error (g_steal_pointer (&self->step_error));

  return dex_future_new_for_error (g_error_copy (self->step_error));
}

static guint
gom_sqlite_cursor_get_n_columns (GomCursor *cursor)
{
  GomSqliteCursor *self = GOM_SQLITE_CURSOR (cursor);
  g_autoptr(GMutexLocker) locker = g_mutex_locker_new (&self->statement_mutex);

  return self->statement != NULL ? self->column_names->len : 0;
}

static const char *
gom_sqlite_cursor_get_column_name (GomCursor *cursor,
                                   guint      column)
{
  GomSqliteCursor *self = GOM_SQLITE_CURSOR (cursor);
  g_autoptr(GMutexLocker) locker = g_mutex_locker_new (&self->statement_mutex);

  if (self->statement == NULL || column >= self->column_names->len)
    return NULL;

  return g_ptr_array_index (self->column_names, column);
}

static gsize
gom_sqlite_cursor_cache_bytes (GomSqliteCursorCell *cell,
                               sqlite3_stmt        *stmt,
                               int                  column)
{
  GomSqlite3Blob blob = cell->type == SQLITE_TEXT
                      ? gom_sqlite3_column_text_view (stmt, column) : gom_sqlite3_column_blob_view (stmt, column);
  char *copy;

  if (!(copy = g_try_malloc ((gsize)blob.size + 1)))
    return 0;

  if (blob.size > 0)
    memcpy (copy, blob.data, blob.size);
  copy[blob.size] = 0;

  cell->bytes = g_bytes_new_take (copy, blob.size);
  cell->blob_zero_fill = blob.zero_fill;
  cell->blob_encoding = blob.encoding;

  return (gsize)blob.size + 1;
}

static GBytes *
gom_sqlite_cursor_cell_get_bytes (GomSqliteCursorCell *cell)
{
  if (cell->bytes != NULL && cell->blob_zero_fill > 0)
    {
      sqlite3_int64 limit = sqlite3_hard_heap_limit64 (-1);
      gsize size;
      const void *data = g_bytes_get_data (cell->bytes, &size);
      gsize length = size + cell->blob_zero_fill;
      char *copy;

      if (limit > 0 && length > (guint64)limit)
        return NULL;

      if (!(copy = g_try_malloc0 (length + 1)))
        return NULL;

      if (size > 0)
        memcpy (copy, data, size);

      g_bytes_unref (cell->bytes);
      cell->bytes = g_bytes_new_take (copy, length);
      cell->blob_zero_fill = 0;
    }

  return cell->bytes;
}

static GArray *
gom_sqlite_cursor_cache_row (sqlite3_stmt *stmt,
                             gsize        *batch_bytes)
{
  int n_columns = sqlite3_column_count (stmt);
  GArray *row = g_array_sized_new (FALSE, TRUE, sizeof (GomSqliteCursorCell), n_columns);
  gsize row_bytes = (gsize)n_columns * sizeof (GomSqliteCursorCell);

  g_array_set_clear_func (row, gom_sqlite_cursor_cell_clear);
  g_array_set_size (row, n_columns);

  for (int i = 0; i < n_columns; i++)
    {
      GomSqliteCursorCell *cell = &g_array_index (row, GomSqliteCursorCell, i);

      cell->type = sqlite3_column_type (stmt, i);
      switch (cell->type)
        {
        case SQLITE_INTEGER:
          cell->integer = sqlite3_column_int64 (stmt, i);
          break;

        case SQLITE_FLOAT:
          {
            char buffer[32];

            gom_sqlite3_column_format_float (stmt, i, buffer);
            cell->floating = sqlite3_column_double (stmt, i);
            cell->string = g_strdup (buffer);
            row_bytes += strlen (buffer) + 1;
          }
          break;

        case SQLITE_TEXT:
        case SQLITE_BLOB:
          row_bytes += gom_sqlite_cursor_cache_bytes (cell, stmt, i);
          break;

        case SQLITE_NULL:
          break;

        default:
          g_assert_not_reached ();
        }
    }

  if (batch_bytes != NULL)
    *batch_bytes += row_bytes;

  return row;
}

static const char *
gom_sqlite_cursor_cell_get_text (GomSqliteCursorCell *cell)
{
  GBytes *bytes;
  const void *data;
  gsize size;
  char *utf8;

  if (cell->string != NULL)
    return cell->string;

  bytes = cell->type == SQLITE_BLOB ? gom_sqlite_cursor_cell_get_bytes (cell) : cell->bytes;
  if (bytes == NULL)
    return NULL;

  data = g_bytes_get_data (bytes, &size);
  if (size == 0)
    return "";

  if (cell->blob_encoding == SQLITE_UTF8)
    return data;

  if (!(utf8 = gom_sqlite3_text_to_utf8 (data, size, cell->blob_encoding)))
    return NULL;

  cell->string = g_strdup (utf8);
  sqlite3_free (utf8);
  return cell->string;
}

static gboolean
gom_sqlite_cursor_get_column_value (GomCursor *cursor,
                                    guint      column,
                                    GValue    *value)
{
  GomSqliteCursor *self = GOM_SQLITE_CURSOR (cursor);
  g_autoptr(GMutexLocker) locker = g_mutex_locker_new (&self->statement_mutex);
  GomSqliteCursorCell *cell;

  if (self->row == NULL ||
      column >= self->row->len ||
      value == NULL)
    return FALSE;

  cell = &g_array_index (self->row, GomSqliteCursorCell, column);

  switch (cell->type)
    {
    case SQLITE_INTEGER:
      g_value_init (value, G_TYPE_INT64);
      g_value_set_int64 (value, cell->integer);
      break;

    case SQLITE_FLOAT:
      g_value_init (value, G_TYPE_DOUBLE);
      g_value_set_double (value, cell->floating);
      break;

    case SQLITE_TEXT:
      {
        const char *text;

        if (!(text = gom_sqlite_cursor_cell_get_text (cell)))
          return FALSE;
        g_value_init (value, G_TYPE_STRING);
        g_value_set_string (value, text);
      }
      break;

    case SQLITE_BLOB:
      if (gom_sqlite_cursor_cell_get_bytes (cell) == NULL)
        return FALSE;
      g_value_init (value, G_TYPE_BYTES);
      g_value_set_boxed (value, cell->bytes);
      break;

    case SQLITE_NULL:
      g_value_init (value, G_TYPE_POINTER);
      break;

    default:
      g_assert_not_reached ();
    }

  return TRUE;
}

static GomSqliteCursorCell *
gom_sqlite_cursor_get_cell (GomSqliteCursor *self,
                            guint            column)
{
  if (self->row == NULL || column >= self->row->len)
    return NULL;

  return &g_array_index (self->row, GomSqliteCursorCell, column);
}

static const char *
gom_sqlite_cursor_cell_get_string (GomSqliteCursorCell *cell)
{
  if (cell->type == SQLITE_TEXT || cell->type == SQLITE_BLOB)
    return gom_sqlite_cursor_cell_get_text (cell);

  if (cell->string == NULL && cell->type == SQLITE_INTEGER)
    cell->string = g_strdup_printf ("%" G_GINT64_FORMAT, cell->integer);

  return cell->string;
}

static const char *
gom_sqlite_cursor_get_column_string (GomCursor *cursor,
                                     guint      column)
{
  GomSqliteCursor *self = GOM_SQLITE_CURSOR (cursor);
  g_autoptr(GMutexLocker) locker = g_mutex_locker_new (&self->statement_mutex);
  GomSqliteCursorCell *cell = gom_sqlite_cursor_get_cell (self, column);

  return cell != NULL ? gom_sqlite_cursor_cell_get_string (cell) : NULL;
}

static gboolean
gom_sqlite_cursor_dup_column_string (GomCursor  *cursor,
                                     guint       column,
                                     char      **value)
{
  GomSqliteCursor *self = GOM_SQLITE_CURSOR (cursor);
  g_autoptr(GMutexLocker) locker = g_mutex_locker_new (&self->statement_mutex);
  GomSqliteCursorCell *cell = gom_sqlite_cursor_get_cell (self, column);
  const char *text = NULL;

  if (cell != NULL && cell->type != SQLITE_NULL)
    {
      if (!(text = gom_sqlite_cursor_cell_get_string (cell)))
        return FALSE;
    }

  *value = g_strdup (text);

  return TRUE;
}

static gboolean
gom_sqlite_cursor_pop_row (GomSqliteCursor *self)
{
  GArray *row;

  if (!(row = g_queue_pop_head (&self->prefetched_rows)))
    return FALSE;

  g_clear_pointer (&self->row, g_array_unref);
  self->row = row;
  self->position++;

  return TRUE;
}

static DexFuture *
gom_sqlite_cursor_read_thread (GomSqliteCursor *self,
                               GCancellable    *cancellable,
                               guint            max_rows)
{
  g_autoptr(GArray) row = NULL;
  GQueue rows = G_QUEUE_INIT;
  gsize batch_bytes = 0;
  sqlite3_stmt *stmt;
  gint64 start_time = GOM_TRACE_BEGIN_MARK ();

  {
    g_autoptr(GMutexLocker) locker = g_mutex_locker_new (&self->statement_mutex);

    if (self->statement == NULL)
      return dex_future_new_false ();

    if (gom_sqlite_cursor_pop_row (self))
      return dex_future_new_true ();

    if (self->status == SQLITE_DONE)
      {
        if (self->row != NULL)
          self->position++;
        g_clear_pointer (&self->row, g_array_unref);
        return dex_future_new_false ();
      }

    if (self->status == SQLITE_INTERRUPT)
      return gom_sqlite_cursor_interrupted ();

    g_clear_pointer (&self->row, g_array_unref);

    if (self->step_error != NULL)
      return gom_sqlite_cursor_step_failed (self);
  }

  stmt = gom_sqlite_cursor_begin_read (self);

  if (gom_sqlite_cursor_step (self, stmt, "step cursor", cancellable))
    {
      g_autoptr(GMutexLocker) locker = NULL;

      row = gom_sqlite_cursor_cache_row (stmt, &batch_bytes);
      while (rows.length + 1 < max_rows &&
             batch_bytes < GOM_SQLITE_CURSOR_BATCH_BYTES &&
             gom_sqlite_cursor_step (self, stmt, "step cursor", cancellable))
        g_queue_push_tail (&rows, gom_sqlite_cursor_cache_row (stmt, &batch_bytes));

      if (self->status == SQLITE_INTERRUPT && g_cancellable_is_cancelled (cancellable))
        {
          g_queue_clear_full (&rows, (GDestroyNotify)g_array_unref);
          return gom_sqlite_cursor_step_failed (self);
        }

      locker = g_mutex_locker_new (&self->statement_mutex);
      self->prefetched_rows = rows;
      self->row = g_steal_pointer (&row);
      self->position++;
      GOM_TRACE_END_MARK (start_time, "Cursor", "next", "sqlite row");
      return dex_future_new_true ();
    }

  if (self->status == SQLITE_DONE)
    {
      self->position++;
      GOM_TRACE_END_MARK (start_time, "Cursor", "next", "sqlite done");
      return dex_future_new_false ();
    }

  GOM_TRACE_END_MARK (start_time, "Cursor", "next", "sqlite error");
  return gom_sqlite_cursor_step_failed (self);
}

static DexFuture *
gom_sqlite_cursor_next_thread (gpointer      user_data,
                               GCancellable *cancellable)
{
  return gom_sqlite_cursor_read_thread (user_data, cancellable, 1);
}

static DexFuture *
gom_sqlite_cursor_next_batch_thread (gpointer      user_data,
                                     GCancellable *cancellable)
{
  return gom_sqlite_cursor_read_thread (user_data, cancellable, GOM_SQLITE_CURSOR_BATCH_ROWS);
}

static DexFuture *
gom_sqlite_cursor_next_internal (GomCursor         *cursor,
                                 GomSqliteReadFunc  read_func)
{
  GomSqliteCursor *self = GOM_SQLITE_CURSOR (cursor);
  g_autoptr(GMutexLocker) locker = g_mutex_locker_new (&self->statement_mutex);
  GomSqliteLeaseState *state;

  if (self->statement == NULL)
    return dex_future_new_false ();

  /* Cancellation can settle a future before the worker takes its message. */
  if (g_atomic_int_get (&self->pending_operations) == 0 &&
      gom_sqlite_cursor_pop_row (self))
    return dex_future_new_true ();

  state = gom_sqlite_statement_get_state (self->statement);
  g_atomic_int_inc (&self->pending_operations);

  return gom_sqlite_lease_state_invoke_read (state,
                                             "[gom-sqlite-next]",
                                             read_func,
                                             g_object_ref (self),
                                             gom_sqlite_cursor_operation_done);
}

static DexFuture *
gom_sqlite_cursor_next (GomCursor *cursor)
{
  return gom_sqlite_cursor_next_internal (cursor, gom_sqlite_cursor_next_thread);
}

static DexFuture *
gom_sqlite_cursor_next_for_exhaust (GomCursor *cursor)
{
  return gom_sqlite_cursor_next_internal (cursor, gom_sqlite_cursor_next_batch_thread);
}

static gboolean
gom_sqlite_cursor_end_transaction (GomSqliteStatement  *statement,
                                   gboolean             rollback,
                                   GError             **error)
{
  GomSqliteLeaseState *state;
  GomSqliteConnection *connection;
  sqlite3 *db;

  state = gom_sqlite_statement_get_state (statement);
  connection = gom_sqlite_lease_state_get_connection (state);
  db = gom_sqlite_connection_get_native (connection);

  if (rollback)
    return sqlite3_get_autocommit (db) ||
           gom_sqlite_driver_exec_sql (db, "ROLLBACK", "rollback cursor transaction", error);

  return gom_sqlite_driver_exec_sql (db, "COMMIT", "commit cursor transaction", error);
}

static gboolean
gom_sqlite_cursor_commit_transaction (GomSqliteCursor  *self,
                                      GError          **error)
{
  if (!self->owns_transaction)
    return TRUE;

  if (self->statement != NULL &&
      !gom_sqlite_cursor_end_transaction (self->statement, FALSE, error))
    return FALSE;

  self->owns_transaction = FALSE;
  return TRUE;
}

static DexFuture *
gom_sqlite_cursor_close_thread (gpointer user_data)
{
  GomSqliteCursor *self = user_data;
  g_autoptr(GError) error = NULL;
  gint64 start_time = GOM_TRACE_BEGIN_MARK ();

  if (!gom_sqlite_cursor_commit_transaction (self, &error))
    {
      GOM_TRACE_END_MARK (start_time, "Cursor", "close", "sqlite error: %s", error->message);
      return dex_future_new_for_error (g_steal_pointer (&error));
    }

  gom_sqlite_cursor_clear_result (self);
  _gom_cursor_set_repository (GOM_CURSOR (self), NULL);
  GOM_TRACE_END_MARK (start_time, "Cursor", "close", "sqlite closed");
  return dex_future_new_true ();
}

static DexFuture *
gom_sqlite_cursor_close (GomCursor *cursor)
{
  return gom_sqlite_cursor_invoke (GOM_SQLITE_CURSOR (cursor),
                                   "[gom-sqlite-close]",
                                   gom_sqlite_cursor_close_thread);
}

static DexFuture *
gom_sqlite_cursor_exhaust_thread (gpointer      user_data,
                                  GCancellable *cancellable)
{
  GomSqliteCursor *self = user_data;
  g_autoptr(GError) error = NULL;
  DexFuture *result;

  if (self->statement == NULL)
    return dex_future_new_true ();

  if (self->status == SQLITE_INTERRUPT)
    {
      result = gom_sqlite_cursor_interrupted ();
      goto cleanup;
    }

  if (self->status != SQLITE_DONE && self->step_error == NULL)
    {
      sqlite3_stmt *stmt = gom_sqlite_cursor_begin_read (self);

      while (gom_sqlite_cursor_step (self, stmt, "exhaust cursor", cancellable))
        continue;
    }

  error = g_steal_pointer (&self->step_error);
  if (error == NULL)
    gom_sqlite_cursor_commit_transaction (self, &error);

  result = error == NULL
         ? dex_future_new_true () : dex_future_new_for_error (g_steal_pointer (&error));

cleanup:
  if (self->owns_transaction)
    {
      gom_sqlite_cursor_end_transaction (self->statement, TRUE, NULL);
      self->owns_transaction = FALSE;
    }

  gom_sqlite_cursor_clear_result (self);
  _gom_cursor_set_repository (GOM_CURSOR (self), NULL);

  return result;
}

static DexFuture *
gom_sqlite_cursor_exhaust (GomCursor *cursor)
{
  GomSqliteCursor *self = GOM_SQLITE_CURSOR (cursor);
  g_autoptr(GMutexLocker) locker = g_mutex_locker_new (&self->statement_mutex);
  GomSqliteLeaseState *state;

  if (self->statement == NULL)
    return dex_future_new_true ();

  state = gom_sqlite_statement_get_state (self->statement);
  g_atomic_int_inc (&self->pending_operations);

  return gom_sqlite_lease_state_invoke_read (state,
                                             "[gom-sqlite-exhaust]",
                                             gom_sqlite_cursor_exhaust_thread,
                                             g_object_ref (self),
                                             gom_sqlite_cursor_operation_done);
}

static void
gom_sqlite_cursor_reset (GomSqliteCursor *self)
{
  {
    g_autoptr(GMutexLocker) locker = g_mutex_locker_new (&self->statement_mutex);

    g_clear_pointer (&self->row, g_array_unref);
    g_queue_clear_full (&self->prefetched_rows, (GDestroyNotify)g_array_unref);
  }

  gom_sqlite_statement_reset (self->statement);
  self->position = -1;
  g_clear_error (&self->step_error);
  self->status = SQLITE_OK;
}

static DexFuture *
gom_sqlite_cursor_rewind_thread (gpointer user_data)
{
  GomSqliteCursor *self = user_data;

  if (self->statement != NULL)
    gom_sqlite_cursor_reset (self);

  return dex_future_new_true ();
}

static DexFuture *
gom_sqlite_cursor_rewind (GomCursor *cursor)
{
  return gom_sqlite_cursor_invoke (GOM_SQLITE_CURSOR (cursor),
                                   "[gom-sqlite-rewind]",
                                   gom_sqlite_cursor_rewind_thread);
}

static DexFuture *
gom_sqlite_cursor_seek_thread (gpointer      user_data,
                               GCancellable *cancellable)
{
  GomSqliteCursorSeek *seek = user_data;
  GomSqliteCursor *self = seek->cursor;
  gint64 target = seek->position;
  sqlite3_stmt *stmt;

  if (self->statement == NULL)
    return dex_future_new_false ();

  if (seek->relative)
    {
      if (self->status == SQLITE_INTERRUPT)
        return gom_sqlite_cursor_interrupted ();

      if (target == 0)
        return dex_future_new_for_boolean (self->row != NULL);

      if ((target > 0 &&
           self->position > G_MAXINT64 - target) ||
          (target < 0 &&
           self->position < G_MININT64 - target))
        return dex_future_new_reject (G_IO_ERROR,
                                      G_IO_ERROR_INVALID_ARGUMENT,
                                      "Relative movement is out of range");

      target += self->position;
    }

  gom_sqlite_cursor_reset (self);
  if (target < 0)
    return dex_future_new_false ();

  stmt = gom_sqlite_cursor_begin_read (self);
  while (self->position < target)
    {
      if (!gom_sqlite_cursor_step (self, stmt, "move cursor", cancellable))
        {
          if (self->step_error != NULL)
            return gom_sqlite_cursor_step_failed (self);

          self->position++;
          return dex_future_new_false ();
        }

      self->position++;
    }

  gom_sqlite_cursor_set_row (self, gom_sqlite_cursor_cache_row (stmt, NULL));

  return dex_future_new_true ();
}

static void
gom_sqlite_cursor_seek_free (gpointer data)
{
  GomSqliteCursorSeek *seek = data;

  gom_sqlite_cursor_operation_done (seek->cursor);
  g_free (seek);
}

static DexFuture *
gom_sqlite_cursor_seek (GomSqliteCursor *self,
                        gint64           position,
                        gboolean         relative)
{
  g_autoptr(GMutexLocker) locker = g_mutex_locker_new (&self->statement_mutex);
  GomSqliteLeaseState *state;
  GomSqliteCursorSeek *seek;

  if (self->statement == NULL)
    return dex_future_new_false ();

  seek = g_new (GomSqliteCursorSeek, 1);
  seek->cursor = g_object_ref (self);
  seek->position = position;
  seek->relative = relative;

  state = gom_sqlite_statement_get_state (self->statement);
  g_atomic_int_inc (&self->pending_operations);

  return gom_sqlite_lease_state_invoke_read (state,
                                             "[gom-sqlite-seek]",
                                             gom_sqlite_cursor_seek_thread,
                                             seek,
                                             gom_sqlite_cursor_seek_free);
}

static DexFuture *
gom_sqlite_cursor_move_absolute (GomCursor *cursor,
                                 guint64    position)
{
  if (position > G_MAXINT64)
    return dex_future_new_reject (G_IO_ERROR,
                                  G_IO_ERROR_INVALID_ARGUMENT,
                                  "Absolute position is out of range");

  return gom_sqlite_cursor_seek (GOM_SQLITE_CURSOR (cursor), (gint64)position, FALSE);
}

static DexFuture *
gom_sqlite_cursor_move_relative (GomCursor *cursor,
                                 gint64     offset)
{
  return gom_sqlite_cursor_seek (GOM_SQLITE_CURSOR (cursor), offset, TRUE);
}

static GomCursorCapabilities
gom_sqlite_cursor_get_capabilities (GomCursor *cursor)
{
  GomSqliteCursor *self = GOM_SQLITE_CURSOR (cursor);
  g_autoptr(GMutexLocker) locker = g_mutex_locker_new (&self->statement_mutex);
  GomCursorCapabilities capabilities = GOM_CURSOR_CAPABILITIES_NONE;

  if (self->statement == NULL)
    return GOM_CURSOR_CAPABILITIES_NONE;

  capabilities |= GOM_CURSOR_CAPABILITIES_REWIND;
  capabilities |= GOM_CURSOR_CAPABILITIES_ABSOLUTE;
  capabilities |= GOM_CURSOR_CAPABILITIES_RELATIVE;

  if (self->has_count)
    capabilities |= GOM_CURSOR_CAPABILITIES_COUNT;

  return capabilities;
}

static guint64
gom_sqlite_cursor_get_count (GomCursor *cursor)
{
  GomSqliteCursor *self = (GomSqliteCursor *)cursor;

  g_assert (GOM_IS_SQLITE_CURSOR (self));
  g_assert (self->has_count);

  return self->count;
}

static void
gom_sqlite_cursor_cleanup_free (gpointer data)
{
  GomSqliteCursorCleanup *cleanup = data;

  g_clear_object (&cleanup->statement);
  g_free (cleanup);
}

static DexFuture *
gom_sqlite_cursor_cleanup_thread (gpointer data)
{
  GomSqliteCursorCleanup *cleanup = data;

  if (cleanup->owns_transaction)
    gom_sqlite_cursor_end_transaction (cleanup->statement, FALSE, NULL);

  return dex_future_new_true ();
}

static void
gom_sqlite_cursor_finalize (GObject *object)
{
  GomSqliteCursor *self = (GomSqliteCursor *)object;

  if (self->statement != NULL)
    {
      GomSqliteLeaseState *state = gom_sqlite_statement_get_state (self->statement);
      GomSqliteCursorCleanup *cleanup = g_new (GomSqliteCursorCleanup, 1);
      g_autoptr(DexFuture) future = NULL;

      cleanup->statement = g_steal_pointer (&self->statement);
      cleanup->owns_transaction = self->owns_transaction;

      /* The queued statement keeps the lease alive through finalization. */
      future = gom_sqlite_lease_state_invoke (state,
                                              "[gom-sqlite-cursor-cleanup]",
                                              gom_sqlite_cursor_cleanup_thread,
                                              cleanup,
                                              gom_sqlite_cursor_cleanup_free);
    }

  g_mutex_clear (&self->statement_mutex);
  g_clear_pointer (&self->sql, g_free);
  g_clear_pointer (&self->row, g_array_unref);
  g_queue_clear_full (&self->prefetched_rows, (GDestroyNotify)g_array_unref);
  g_clear_error (&self->step_error);
  g_clear_pointer (&self->column_names, g_ptr_array_unref);
  g_clear_pointer (&self->column_name_storage, g_string_chunk_free);

  G_OBJECT_CLASS (gom_sqlite_cursor_parent_class)->finalize (object);
}

static void
gom_sqlite_cursor_class_init (GomSqliteCursorClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);
  GomCursorClass *cursor_class = GOM_CURSOR_CLASS (klass);

  object_class->finalize = gom_sqlite_cursor_finalize;

  cursor_class->get_n_columns = gom_sqlite_cursor_get_n_columns;
  cursor_class->get_column_name = gom_sqlite_cursor_get_column_name;
  cursor_class->get_column_value = gom_sqlite_cursor_get_column_value;
  cursor_class->get_column_string = gom_sqlite_cursor_get_column_string;
  cursor_class->dup_column_string = gom_sqlite_cursor_dup_column_string;
  cursor_class->next = gom_sqlite_cursor_next;
  cursor_class->next_for_exhaust = gom_sqlite_cursor_next_for_exhaust;
  cursor_class->close = gom_sqlite_cursor_close;
  cursor_class->exhaust = gom_sqlite_cursor_exhaust;
  cursor_class->rewind = gom_sqlite_cursor_rewind;
  cursor_class->move_absolute = gom_sqlite_cursor_move_absolute;
  cursor_class->move_relative = gom_sqlite_cursor_move_relative;
  cursor_class->get_capabilities = gom_sqlite_cursor_get_capabilities;
  cursor_class->get_count = gom_sqlite_cursor_get_count;
}

static void
gom_sqlite_cursor_init (GomSqliteCursor *self)
{
  g_mutex_init (&self->statement_mutex);
  self->column_name_storage = g_string_chunk_new (256);
  self->position = -1;
}

GomSqliteCursor *
gom_sqlite_cursor_new (GomSqliteStatement *statement,
                       GomRepository      *repository,
                       char               *sql,
                       guint64             count,
                       gboolean            has_count,
                       gboolean            owns_transaction,
                       GType               entity_type)
{
  GomSqliteCursor *self;

  g_return_val_if_fail (GOM_IS_SQLITE_STATEMENT (statement), NULL);
  g_return_val_if_fail (GOM_IS_REPOSITORY (repository), NULL);
  g_return_val_if_fail (entity_type == G_TYPE_INVALID ||
                        g_type_is_a (entity_type, GOM_TYPE_ENTITY),
                        NULL);

  self = g_object_new (GOM_TYPE_SQLITE_CURSOR, NULL);
  self->statement = g_object_ref (statement);
  gom_sqlite_cursor_cache_columns (self, gom_sqlite_statement_get_native (statement));
  self->sql = sql;
  self->count = count;
  self->has_count = !!has_count;
  self->owns_transaction = !!owns_transaction;

  GOM_CURSOR (self)->entity_type = entity_type;
  _gom_cursor_set_repository (GOM_CURSOR (self), repository);

  return self;
}

/**
 * gom_sqlite_cursor_get_sql:
 * @self: a [class@Gom.SqliteCursor]
 *
 * Gets the SQL used to create the cursor, if available.
 *
 * Returns: (nullable):
 */
const char *
gom_sqlite_cursor_get_sql (GomSqliteCursor *self)
{
  g_return_val_if_fail (GOM_IS_SQLITE_CURSOR (self), NULL);

  return self->sql;
}
