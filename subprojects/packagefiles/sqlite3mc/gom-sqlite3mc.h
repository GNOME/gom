/* gom-sqlite3mc.h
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

#pragma once

#include <sqlite3.h>

typedef struct
{
  const void *data;
  int         size;
  int         zero_fill;
  int         encoding;
} GomSqlite3Blob;

GomSqlite3Blob  gom_sqlite3_column_blob_view    (sqlite3_stmt *stmt,
                                                 int           column);
void            gom_sqlite3_column_format_float (sqlite3_stmt *stmt,
                                                 int           column,
                                                 char          buffer[32]);
GomSqlite3Blob  gom_sqlite3_column_text_view    (sqlite3_stmt *stmt,
                                                 int           column);
char           *gom_sqlite3_text_to_utf8        (const void   *data,
                                                 int           size,
                                                 int           encoding);
