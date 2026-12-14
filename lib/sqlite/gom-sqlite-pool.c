/* gom-sqlite-pool.c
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

#include "gom-sqlite-connection-private.h"
#include "gom-sqlite-lease-private.h"
#include "gom-sqlite-pool-private.h"

struct _GomSqlitePool
{
  GObject        parent_instance;
  char          *uri;
  GBytes        *encryption_key;
  const char    *synchronous_pragma;
  gboolean       foreign_keys_set;
  gboolean       foreign_keys;
  GMutex         mutex;
  GCond          lease_changed;
  GPtrArray     *idle_connections;
  DexThreadPool *thread_pool;
  DexLimiter    *lease_limiter;
  DexLimiter    *open_limiter;
  guint          active_leases;
  guint          opening_connections;
  gboolean       rekeying;
};

struct _GomSqlitePoolClass
{
  GObjectClass parent_class;
};

G_DEFINE_FINAL_TYPE (GomSqlitePool, gom_sqlite_pool, G_TYPE_OBJECT)

enum
{
  PROP_0,
  PROP_URI,
  N_PROPS
};

static GParamSpec *properties[N_PROPS];

static void
gom_sqlite_pool_clear_idle_locked (GomSqlitePool *self)
{
  g_assert (GOM_IS_SQLITE_POOL (self));

  for (guint i = 0; i < self->idle_connections->len; i++)
    gom_sqlite_connection_close (g_ptr_array_index (self->idle_connections, i));
  g_ptr_array_set_size (self->idle_connections, 0);
}

static void
gom_sqlite_pool_finalize (GObject *object)
{
  GomSqlitePool *self = (GomSqlitePool *)object;
  g_autoptr(DexFuture) close_future = NULL;

  if (self->lease_limiter != NULL)
    dex_limiter_close (self->lease_limiter);

  if (self->open_limiter != NULL)
    dex_limiter_close (self->open_limiter);

  if (self->thread_pool != NULL)
    close_future = dex_thread_pool_close (self->thread_pool, DEX_THREAD_POOL_SHUTDOWN_DRAIN);

  g_mutex_clear (&self->mutex);
  g_cond_clear (&self->lease_changed);

  g_clear_pointer (&self->idle_connections, g_ptr_array_unref);
  dex_clear (&self->open_limiter);
  dex_clear (&self->lease_limiter);
  dex_clear (&self->thread_pool);
  g_clear_pointer (&self->encryption_key, g_bytes_unref);
  g_clear_pointer (&self->uri, g_free);

  G_OBJECT_CLASS (gom_sqlite_pool_parent_class)->finalize (object);
}

static void
gom_sqlite_pool_set_property (GObject      *object,
                              guint         prop_id,
                              const GValue *value,
                              GParamSpec   *pspec)
{
  GomSqlitePool *self = GOM_SQLITE_POOL (object);

  switch (prop_id)
    {
    case PROP_URI:
      self->uri = g_value_dup_string (value);
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

static void
gom_sqlite_pool_get_property (GObject    *object,
                              guint       prop_id,
                              GValue     *value,
                              GParamSpec *pspec)
{
  GomSqlitePool *self = GOM_SQLITE_POOL (object);

  switch (prop_id)
    {
    case PROP_URI:
      g_value_set_string (value, self->uri);
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

static void
gom_sqlite_pool_class_init (GomSqlitePoolClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);

  object_class->finalize = gom_sqlite_pool_finalize;
  object_class->set_property = gom_sqlite_pool_set_property;
  object_class->get_property = gom_sqlite_pool_get_property;

  properties[PROP_URI] =
    g_param_spec_string ("uri", NULL, NULL,
                         NULL,
                         (G_PARAM_READWRITE | G_PARAM_CONSTRUCT_ONLY | G_PARAM_STATIC_STRINGS));

  g_object_class_install_properties (object_class, N_PROPS, properties);
}

static void
gom_sqlite_pool_init (GomSqlitePool *self)
{
  g_mutex_init (&self->mutex);
  g_cond_init (&self->lease_changed);

  self->idle_connections = g_ptr_array_new_with_free_func (g_object_unref);
  self->thread_pool = dex_thread_pool_new (GOM_SQLITE_POOL_OPEN_THREADS);
  self->lease_limiter = dex_limiter_new (GOM_SQLITE_POOL_MAX_LEASES);
  self->open_limiter = dex_limiter_new (GOM_SQLITE_POOL_MAX_CONNECTION_OPENS);
}

GomSqlitePool *
gom_sqlite_pool_new (const char *uri,
                     GBytes     *encryption_key,
                     const char *synchronous_pragma,
                     gboolean    foreign_keys_set,
                     gboolean    foreign_keys)
{
  GomSqlitePool *self;

  g_return_val_if_fail (uri != NULL, NULL);
  g_return_val_if_fail (synchronous_pragma != NULL, NULL);

  self = g_object_new (GOM_TYPE_SQLITE_POOL,
                       "uri", uri,
                       NULL);
  if (encryption_key != NULL)
    self->encryption_key = g_bytes_ref (encryption_key);
  self->synchronous_pragma = synchronous_pragma;
  self->foreign_keys_set = foreign_keys_set;
  self->foreign_keys = foreign_keys;
  return self;
}

void
gom_sqlite_pool_return_connection (GomSqlitePool       *self,
                                   GomSqliteConnection *connection)
{
  g_return_if_fail (GOM_IS_SQLITE_POOL (self));
  g_return_if_fail (GOM_IS_SQLITE_CONNECTION (connection));

  g_mutex_lock (&self->mutex);
  g_assert (self->active_leases > 0);
  self->active_leases--;
  if (self->rekeying)
    gom_sqlite_connection_close (connection);
  else
    g_ptr_array_add (self->idle_connections, g_object_ref (connection));
  g_cond_broadcast (&self->lease_changed);
  g_mutex_unlock (&self->mutex);

  dex_limiter_release (self->lease_limiter);
}

static GomSqliteLease *
gom_sqlite_pool_create_lease_locked (GomSqlitePool       *self,
                                     GomSqliteConnection *connection)
{
  GomSqliteLease *lease;

  g_assert (GOM_IS_SQLITE_POOL (self));
  g_assert (GOM_IS_SQLITE_CONNECTION (connection));

  lease = gom_sqlite_lease_new (connection, self);
  if (lease != NULL)
    self->active_leases++;

  return lease;
}

static DexFuture *
gom_sqlite_pool_open_complete_cb (DexFuture *completed,
                                  gpointer   user_data)
{
  GomSqlitePool *self = user_data;
  g_autoptr(GError) error = NULL;
  GomSqliteLease *lease = NULL;
  const GValue *value;
  gboolean unavailable;

  g_assert (DEX_IS_FUTURE (completed));
  g_assert (GOM_IS_SQLITE_POOL (self));

  value = dex_future_get_value (completed, &error);
  g_mutex_lock (&self->mutex);
  g_assert (self->opening_connections > 0);
  self->opening_connections--;
  unavailable = self->rekeying;

  if (value != NULL)
    {
      GomSqliteConnection *connection;

      g_assert (G_VALUE_HOLDS (value, GOM_TYPE_SQLITE_CONNECTION));
      connection = g_value_get_object (value);
      if (unavailable)
        gom_sqlite_connection_close (connection);
      else
        lease = gom_sqlite_pool_create_lease_locked (self, connection);
    }

  g_cond_broadcast (&self->lease_changed);
  g_mutex_unlock (&self->mutex);

  if (lease != NULL)
    return dex_future_new_take_object (lease);

  dex_limiter_release (self->lease_limiter);

  if (error != NULL)
    return dex_future_new_for_error (g_steal_pointer (&error));

  if (unavailable)
    return dex_future_new_reject (G_IO_ERROR,
                                  G_IO_ERROR_BUSY,
                                  "SQLite rekey is in progress");

  return dex_future_new_reject (G_IO_ERROR,
                                G_IO_ERROR_FAILED,
                                "Failed to create SQLite lease");
}

static DexFuture *
gom_sqlite_pool_acquire_permit_cb (DexFuture *completed,
                                   gpointer   user_data)
{
  GomSqlitePool *self = user_data;
  g_autoptr(GError) error = NULL;
  g_autoptr(GomSqliteConnection) connection = NULL;
  DexFuture *opened;
  GomSqliteLease *lease;
  const GValue *value;

  g_assert (DEX_IS_FUTURE (completed));
  g_assert (GOM_IS_SQLITE_POOL (self));

  if (!(value = dex_future_get_value (completed, &error)))
    return dex_future_new_for_error (g_steal_pointer (&error));

  g_mutex_lock (&self->mutex);
  if (self->rekeying)
    {
      g_mutex_unlock (&self->mutex);
      dex_limiter_release (self->lease_limiter);
      return dex_future_new_reject (G_IO_ERROR,
                                    G_IO_ERROR_BUSY,
                                    "SQLite rekey is in progress");
    }

  if (self->idle_connections->len > 0)
    connection = g_ptr_array_steal_index (self->idle_connections, self->idle_connections->len - 1);

  if (connection != NULL)
    {
      lease = gom_sqlite_pool_create_lease_locked (self, connection);
      g_mutex_unlock (&self->mutex);

      if (lease == NULL)
        {
          dex_limiter_release (self->lease_limiter);
          return dex_future_new_reject (G_IO_ERROR,
                                        G_IO_ERROR_FAILED,
                                        "Failed to create SQLite lease");
        }

      return dex_future_new_take_object (lease);
    }

  self->opening_connections++;
  g_mutex_unlock (&self->mutex);

  opened = dex_future_finally (gom_sqlite_connection_new (self->uri,
                                                          self->encryption_key,
                                                          self->synchronous_pragma,
                                                          self->foreign_keys_set,
                                                          self->foreign_keys,
                                                          self->thread_pool,
                                                          self->open_limiter),
                               gom_sqlite_pool_open_complete_cb,
                               g_object_ref (self),
                               g_object_unref);

  /* Opening owns the permit until completion, even if acquisition is discarded. */
  dex_future_disown (dex_ref (opened));
  return opened;
}

DexFuture *
gom_sqlite_pool_acquire (GomSqlitePool *self)
{
  gboolean rekeying;

  dex_return_error_if_fail (GOM_IS_SQLITE_POOL (self));

  g_mutex_lock (&self->mutex);
  rekeying = self->rekeying;
  g_mutex_unlock (&self->mutex);

  if (rekeying)
    return dex_future_new_reject (G_IO_ERROR,
                                  G_IO_ERROR_BUSY,
                                  "SQLite rekey is in progress");

  return dex_future_then (dex_limiter_acquire (self->lease_limiter),
                          gom_sqlite_pool_acquire_permit_cb,
                          g_object_ref (self),
                          g_object_unref);
}

gboolean
gom_sqlite_pool_begin_rekey (GomSqlitePool  *self,
                             GError        **error)
{
  gint64 deadline;

  g_return_val_if_fail (GOM_IS_SQLITE_POOL (self), FALSE);

  deadline = g_get_monotonic_time () + 5 * G_TIME_SPAN_SECOND;

  g_mutex_lock (&self->mutex);
  g_assert (!self->rekeying);
  self->rekeying = TRUE;

  gom_sqlite_pool_clear_idle_locked (self);

  while (self->active_leases > 1 || self->opening_connections > 0)
    {
      if (!g_cond_wait_until (&self->lease_changed, &self->mutex, deadline))
        {
          self->rekeying = FALSE;
          g_mutex_unlock (&self->mutex);
          g_set_error_literal (error,
                               G_IO_ERROR,
                               G_IO_ERROR_BUSY,
                               "Cannot rekey while SQLite connections are in use");
          return FALSE;
        }
    }

  g_mutex_unlock (&self->mutex);
  return TRUE;
}

void
gom_sqlite_pool_end_rekey (GomSqlitePool *self)
{
  g_return_if_fail (GOM_IS_SQLITE_POOL (self));

  g_mutex_lock (&self->mutex);
  g_assert (self->rekeying);
  self->rekeying = FALSE;
  g_mutex_unlock (&self->mutex);
}

void
gom_sqlite_pool_set_encryption_key (GomSqlitePool *self,
                                    GBytes        *encryption_key)
{
  g_return_if_fail (GOM_IS_SQLITE_POOL (self));

  g_mutex_lock (&self->mutex);

  g_clear_pointer (&self->encryption_key, g_bytes_unref);
  if (encryption_key != NULL)
    self->encryption_key = g_bytes_ref (encryption_key);

  gom_sqlite_pool_clear_idle_locked (self);

  g_mutex_unlock (&self->mutex);
}
