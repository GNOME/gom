/* gom-sqlite-connection.c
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

#include <errno.h>

#include <sqlite3mc.h>

#include <gio/gio.h>

#include "gom-sqlite-connection-private.h"
#include "gom-sqlite-driver-private.h"
#include "gom-trace-private.h"

#define GOM_SQLITE_BUSY_TIMEOUT_MS 0

#if HAVE_SQLITE_VEC1
extern int sqlite3_extension_init (sqlite3                     *db,
                                   char                       **pzErrMsg,
                                   const sqlite3_api_routines  *pApi);
#endif

struct _GomSqliteConnection
{
  GObject  parent_instance;
  sqlite3 *native;
  char    *uri;
  GBytes  *encryption_key;
};

typedef struct
{
  char       *uri;
  GBytes     *encryption_key;
  const char *synchronous_pragma;
  gboolean    foreign_keys_set;
  gboolean    foreign_keys;
} GomSqliteConnectionNewState;

struct _GomSqliteConnectionClass
{
  GObjectClass parent_class;
};

G_DEFINE_FINAL_TYPE (GomSqliteConnection, gom_sqlite_connection, G_TYPE_OBJECT)

static void
gom_sqlite_connection_finalize (GObject *object)
{
  GomSqliteConnection *self = (GomSqliteConnection *)object;

  gom_sqlite_connection_close (self);
  g_clear_pointer (&self->encryption_key, g_bytes_unref);
  g_clear_pointer (&self->uri, g_free);

  G_OBJECT_CLASS (gom_sqlite_connection_parent_class)->finalize (object);
}

void
gom_sqlite_connection_close (GomSqliteConnection *self)
{
  g_return_if_fail (GOM_IS_SQLITE_CONNECTION (self));

  if (self->native != NULL)
    {
      sqlite3_close_v2 (self->native);
      self->native = NULL;
    }
}

static void
gom_sqlite_connection_class_init (GomSqliteConnectionClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);

  object_class->finalize = gom_sqlite_connection_finalize;
}

static void
gom_sqlite_connection_init (GomSqliteConnection *self)
{
}

static void
gom_sqlite_casefold_nfc (sqlite3_context  *context,
                         int               argc,
                         sqlite3_value   **argv)
{
  const char *text = (const char *)sqlite3_value_text (argv[0]);
  g_autofree char *folded = NULL;
  g_autofree char *normalized = NULL;

  if (text == NULL)
    {
      sqlite3_result_null (context);
      return;
    }

  folded = g_utf8_casefold (text, -1);
  normalized = g_utf8_normalize (folded, -1, G_NORMALIZE_NFC);
  sqlite3_result_text (context, normalized, -1, SQLITE_TRANSIENT);
}

static gboolean
gom_sqlite_connection_configure (sqlite3     *db,
                                 const char  *synchronous_pragma,
                                 gboolean     foreign_keys_set,
                                 gboolean     foreign_keys,
                                 GError     **error)
{
  g_assert (db != NULL);

  if (sqlite3_create_function_v2 (db,
                                  "gom_casefold_nfc",
                                  1,
                                  (SQLITE_UTF8 | SQLITE_DETERMINISTIC | SQLITE_INNOCUOUS),
                                  NULL,
                                  gom_sqlite_casefold_nfc,
                                  NULL,
                                  NULL,
                                  NULL) != SQLITE_OK)
    {
      g_set_error_literal (error,
                           G_IO_ERROR,
                           G_IO_ERROR_FAILED,
                           "Failed to register Unicode normalization function");
      return FALSE;
    }

  /* Keep lock waiting in gom-sqlite-driver.c so errors and trace marks are consistent. */
  if (sqlite3_busy_timeout (db, GOM_SQLITE_BUSY_TIMEOUT_MS) != SQLITE_OK)
    {
      g_set_error (error,
                   GOM_ERROR,
                   GOM_ERROR_FAILED,
                   "Failed to configure SQLite busy timeout: %s",
                   sqlite3_errmsg (db));
      return FALSE;
    }

  if (!sqlite3_db_readonly (db, "main") &&
      !gom_sqlite_driver_configure_wal (db, error))
    return FALSE;

  if (!gom_sqlite_driver_exec_sql (db,
                                   "PRAGMA wal_autocheckpoint = 1",
                                   "configure SQLite WAL autocheckpoint",
                                   error))
    return FALSE;

  if (!gom_sqlite_driver_exec_sql (db,
                                   synchronous_pragma,
                                   "configure SQLite synchronous mode",
                                   error))
    return FALSE;

  if (foreign_keys_set &&
      !gom_sqlite_driver_exec_sql (db,
                                   foreign_keys ? "PRAGMA foreign_keys = ON" : "PRAGMA foreign_keys = OFF",
                                   "configure SQLite foreign keys",
                                   error))
    return FALSE;

  return TRUE;
}

static DexFuture *
gom_sqlite_connection_new_thread (gpointer user_data)
{
  GomSqliteConnectionNewState *state = user_data;
  const char *uri;
  GomSqliteConnection *self;
  sqlite3 *db = NULL;
  const guint8 *key_data;
  gsize key_len = 0;
  guint flags;
  g_autoptr(GError) error = NULL;

  g_assert (state != NULL);
  g_assert (state->uri != NULL);

  uri = state->uri;

  flags = SQLITE_OPEN_CREATE | SQLITE_OPEN_READWRITE | SQLITE_OPEN_URI;

  if (sqlite3_initialize () != SQLITE_OK)
    return dex_future_new_reject (GOM_ERROR,
                                  GOM_ERROR_BACKEND_INITIALIZATION_FAILED,
                                  "Failed to initialize SQLite");

  if (sqlite3_open_v2 (uri, &db, flags, NULL) != SQLITE_OK)
    {
      if (db != NULL)
        {
          g_set_error (&error,
                       G_IO_ERROR,
                       g_io_error_from_errno (errno),
                       "Failed to open SQLite database: %s",
                       sqlite3_errmsg (db));
          sqlite3_close_v2 (db);
        }
      else
        {
          g_set_error (&error,
                       G_IO_ERROR,
                       g_io_error_from_errno (errno),
                       "Failed to open SQLite database");
        }

      return dex_future_new_for_error (g_steal_pointer (&error));
    }

  if (state->encryption_key != NULL)
    {
      key_data = g_bytes_get_data (state->encryption_key, &key_len);
      if (key_data == NULL || key_len == 0 || key_len > G_MAXINT)
        {
          sqlite3_close_v2 (db);
          return dex_future_new_reject (GOM_ERROR,
                                        GOM_ERROR_INVALID_ENCRYPTION_KEY,
                                        "SQLite encryption key is invalid");
        }

      if (sqlite3_key_v2 (db, "main", key_data, (int)key_len) != SQLITE_OK)
        {
          g_set_error (&error,
                       GOM_ERROR,
                       GOM_ERROR_INVALID_ENCRYPTION_KEY,
                       "Failed to apply SQLite encryption key: %s",
                       sqlite3_errmsg (db));
          sqlite3_close_v2 (db);
          return dex_future_new_for_error (g_steal_pointer (&error));
        }

      if (sqlite3_exec (db, "SELECT count(*) FROM sqlite_master", NULL, NULL, NULL) != SQLITE_OK)
        {
          g_set_error (&error,
                       GOM_ERROR,
                       GOM_ERROR_INVALID_ENCRYPTION_KEY,
                       "Failed to verify SQLite encryption key: %s",
                       sqlite3_errmsg (db));
          sqlite3_close_v2 (db);
          return dex_future_new_for_error (g_steal_pointer (&error));
        }
    }

#if HAVE_SQLITE_VEC1
  {
    char *errmsg = NULL;

    if (sqlite3_extension_init (db, &errmsg, NULL) != SQLITE_OK)
      {
        g_set_error (&error,
                     GOM_ERROR,
                     GOM_ERROR_MISSING_EXTENSION,
                     "Failed to initialize SQLite vec1 extension: %s",
                     errmsg != NULL ? errmsg : sqlite3_errmsg (db));
        g_clear_pointer (&errmsg, sqlite3_free);
        sqlite3_close_v2 (db);
        return dex_future_new_for_error (g_steal_pointer (&error));
      }

    g_clear_pointer (&errmsg, sqlite3_free);
  }
#endif

  if (!gom_sqlite_connection_configure (db, state->synchronous_pragma,
                                         state->foreign_keys_set, state->foreign_keys, &error))
    {
      sqlite3_close_v2 (db);
      return dex_future_new_for_error (g_steal_pointer (&error));
    }

  self = g_object_new (GOM_TYPE_SQLITE_CONNECTION, NULL);
  self->native = g_steal_pointer (&db);
  self->uri = g_strdup (uri);
  if (state->encryption_key != NULL)
    self->encryption_key = g_bytes_ref (state->encryption_key);

  return dex_future_new_take_object (g_steal_pointer (&self));
}

static void
gom_sqlite_connection_new_state_free (gpointer data)
{
  GomSqliteConnectionNewState *state = data;

  if (state == NULL)
    return;

  g_clear_pointer (&state->uri, g_free);
  g_clear_pointer (&state->encryption_key, g_bytes_unref);
  g_free (state);
}

DexFuture *
gom_sqlite_connection_new (const char    *uri,
                           GBytes        *encryption_key,
                           const char    *synchronous_pragma,
                           gboolean       foreign_keys_set,
                           gboolean       foreign_keys,
                           DexThreadPool *thread_pool,
                           DexLimiter    *open_limiter)
{
  GomSqliteConnectionNewState *state;

  dex_return_error_if_fail (uri != NULL);
  dex_return_error_if_fail (synchronous_pragma != NULL);
  dex_return_error_if_fail (DEX_IS_THREAD_POOL (thread_pool));
  dex_return_error_if_fail (DEX_IS_LIMITER (open_limiter));

  state = g_new0 (GomSqliteConnectionNewState, 1);
  state->uri = g_strdup (uri);
  state->synchronous_pragma = synchronous_pragma;
  state->foreign_keys_set = foreign_keys_set;
  state->foreign_keys = foreign_keys;
  if (encryption_key != NULL)
    state->encryption_key = g_bytes_ref (encryption_key);

  return dex_limiter_run_on_pool (open_limiter,
                                  thread_pool,
                                  gom_sqlite_connection_new_thread,
                                  state,
                                  gom_sqlite_connection_new_state_free);
}

sqlite3 *
gom_sqlite_connection_get_native (GomSqliteConnection *connection)
{
  g_return_val_if_fail (GOM_IS_SQLITE_CONNECTION (connection), NULL);

  return connection->native;
}
