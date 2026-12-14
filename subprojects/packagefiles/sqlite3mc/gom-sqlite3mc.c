/* gom-sqlite3mc.c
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

#include <sqlite3mc.c>

#include "gom-sqlite3mc.h"

/* Access the compact BLOB representation without expanding it on the VDBE.
 * The borrowed prefix is only valid until the statement advances or resets.
 */
GomSqlite3Blob
gom_sqlite3_column_blob_view (sqlite3_stmt *stmt,
                              int           column)
{
  const sqlite3_value *value = sqlite3_column_value (stmt, column);

  assert (value->flags & MEM_Blob);

  return (GomSqlite3Blob) {
    .data = value->z,
    .size = value->n,
    .zero_fill = (value->flags & MEM_Zero) ? value->u.nZero : 0,
    .encoding = value->enc,
  };
}

GomSqlite3Blob
gom_sqlite3_column_text_view (sqlite3_stmt *stmt,
                              int           column)
{
  const sqlite3_value *value = sqlite3_column_value (stmt, column);

  assert (value->flags & MEM_Str);

  return (GomSqlite3Blob) {
    .data = value->z,
    .size = value->n,
    .encoding = value->enc,
  };
}

char *
gom_sqlite3_text_to_utf8 (const void *data,
                          int         size,
                          int         encoding)
{
  Mem value = {
    .z = (char *)data,
    .n = size,
    .flags = MEM_Str | MEM_Static,
    .enc = encoding,
  };

  if (sqlite3VdbeMemTranslate (&value, SQLITE_UTF8) != SQLITE_OK)
    return NULL;

  return value.zMalloc;
}

void
gom_sqlite3_column_format_float (sqlite3_stmt *stmt,
                                 int           column,
                                 char          buffer[32])
{
  Mem value = *sqlite3_column_value (stmt, column);

  vdbeMemRenderNum (32, buffer, &value);
}
