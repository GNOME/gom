/* test-gom-relations.c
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

#include <glib/gstdio.h>
#include <sqlite3.h>

#include <libgom.h>

#include "gom-driver-private.h"
#include "test-util.h"

typedef struct _TestRelationAuthor      TestRelationAuthor;
typedef struct _TestRelationAuthorClass TestRelationAuthorClass;
typedef struct _TestRelationBook        TestRelationBook;
typedef struct _TestRelationBookClass   TestRelationBookClass;
typedef struct _TestRelationTag         TestRelationTag;
typedef struct _TestRelationTagClass    TestRelationTagClass;
typedef struct _TestGuestAuthor         TestGuestAuthor;
typedef struct _TestGuestAuthorClass    TestGuestAuthorClass;

struct _TestRelationAuthor
{
  GomEntity  parent_instance;
  gint64     id;
  char      *name;
};

struct _TestRelationAuthorClass
{
  GomEntityClass parent_class;
};

struct _TestGuestAuthor
{
  TestRelationAuthor parent_instance;
};

struct _TestGuestAuthorClass
{
  TestRelationAuthorClass parent_class;
};

struct _TestRelationBook
{
  GomEntity  parent_instance;
  gint64     id;
  gint64     author_id;
  char      *title;
};

struct _TestRelationBookClass
{
  GomEntityClass parent_class;
};

struct _TestRelationTag
{
  GomEntity  parent_instance;
  gint64     id;
  char      *name;
};

struct _TestRelationTagClass
{
  GomEntityClass parent_class;
};

enum
{
  TEST_RELATION_AUTHOR_PROP_0,
  TEST_RELATION_AUTHOR_PROP_ID,
  TEST_RELATION_AUTHOR_PROP_NAME,
  TEST_RELATION_AUTHOR_N_PROPS
};

enum
{
  TEST_RELATION_BOOK_PROP_0,
  TEST_RELATION_BOOK_PROP_ID,
  TEST_RELATION_BOOK_PROP_AUTHOR_ID,
  TEST_RELATION_BOOK_PROP_TITLE,
  TEST_RELATION_BOOK_N_PROPS
};

enum
{
  TEST_RELATION_TAG_PROP_0,
  TEST_RELATION_TAG_PROP_ID,
  TEST_RELATION_TAG_PROP_NAME,
  TEST_RELATION_TAG_N_PROPS
};

static GParamSpec *test_relation_author_properties[TEST_RELATION_AUTHOR_N_PROPS];
static GParamSpec *test_relation_book_properties[TEST_RELATION_BOOK_N_PROPS];
static GParamSpec *test_relation_tag_properties[TEST_RELATION_TAG_N_PROPS];

static GType test_guest_author_get_type    (void);
static GType test_relation_author_get_type (void) G_GNUC_CONST;
static GType test_relation_book_get_type   (void) G_GNUC_CONST;
static GType test_relation_tag_get_type    (void) G_GNUC_CONST;

#define TEST_RELATION_AUTHOR_TYPE (test_relation_author_get_type ())
#define TEST_RELATION_BOOK_TYPE (test_relation_book_get_type ())
#define TEST_RELATION_TAG_TYPE (test_relation_tag_get_type ())
#define TEST_GUEST_AUTHOR_TYPE (test_guest_author_get_type ())

G_DEFINE_TYPE (TestRelationAuthor, test_relation_author, GOM_TYPE_ENTITY)
G_DEFINE_TYPE (TestRelationBook, test_relation_book, GOM_TYPE_ENTITY)
G_DEFINE_TYPE (TestRelationTag, test_relation_tag, GOM_TYPE_ENTITY)
G_DEFINE_TYPE (TestGuestAuthor, test_guest_author, TEST_RELATION_AUTHOR_TYPE)

static void
test_guest_author_class_init (TestGuestAuthorClass *klass)
{
  gom_entity_class_set_discriminator_value (GOM_ENTITY_CLASS (klass), "7");
}

static void
test_guest_author_init (TestGuestAuthor *self)
{
}

static void
test_relation_author_finalize (GObject *object)
{
  TestRelationAuthor *self = (TestRelationAuthor *)object;

  g_clear_pointer (&self->name, g_free);

  G_OBJECT_CLASS (test_relation_author_parent_class)->finalize (object);
}

static void
test_relation_author_get_property (GObject    *object,
                                   guint       prop_id,
                                   GValue     *value,
                                   GParamSpec *pspec)
{
  TestRelationAuthor *self = (TestRelationAuthor *)object;

  switch (prop_id)
    {
    case TEST_RELATION_AUTHOR_PROP_ID:
      g_value_set_int64 (value, self->id);
      break;

    case TEST_RELATION_AUTHOR_PROP_NAME:
      g_value_set_string (value, self->name);
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

static void
test_relation_author_set_property (GObject      *object,
                                   guint         prop_id,
                                   const GValue *value,
                                   GParamSpec   *pspec)
{
  TestRelationAuthor *self = (TestRelationAuthor *)object;

  switch (prop_id)
    {
    case TEST_RELATION_AUTHOR_PROP_ID:
      self->id = g_value_get_int64 (value);
      break;

    case TEST_RELATION_AUTHOR_PROP_NAME:
      g_set_str (&self->name, g_value_get_string (value));
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

static void
test_relation_author_class_init (TestRelationAuthorClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);
  GomEntityClass *entity_class = GOM_ENTITY_CLASS (klass);

  object_class->finalize = test_relation_author_finalize;
  object_class->get_property = test_relation_author_get_property;
  object_class->set_property = test_relation_author_set_property;

  test_relation_author_properties[TEST_RELATION_AUTHOR_PROP_ID] =
    g_param_spec_int64 ("id", NULL, NULL,
                        G_MININT64, G_MAXINT64, 0,
                        (G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));

  test_relation_author_properties[TEST_RELATION_AUTHOR_PROP_NAME] =
    g_param_spec_string ("name", NULL, NULL,
                         NULL,
                         (G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));

  g_object_class_install_properties (object_class,
                                     TEST_RELATION_AUTHOR_N_PROPS,
                                     test_relation_author_properties);

  gom_entity_class_set_relation (entity_class, "authors");
  gom_entity_class_set_identity_field (entity_class, "id");
  gom_entity_class_set_version_added (entity_class, 1);
  gom_entity_class_property_set_mapped (entity_class, "id", TRUE);
  gom_entity_class_property_set_mapped (entity_class, "name", TRUE);
}

static void
test_relation_author_init (TestRelationAuthor *self)
{
}

static void
test_relation_book_finalize (GObject *object)
{
  TestRelationBook *self = (TestRelationBook *)object;

  g_clear_pointer (&self->title, g_free);

  G_OBJECT_CLASS (test_relation_book_parent_class)->finalize (object);
}

static void
test_relation_book_get_property (GObject    *object,
                                 guint       prop_id,
                                 GValue     *value,
                                 GParamSpec *pspec)
{
  TestRelationBook *self = (TestRelationBook *)object;

  switch (prop_id)
    {
    case TEST_RELATION_BOOK_PROP_ID:
      g_value_set_int64 (value, self->id);
      break;

    case TEST_RELATION_BOOK_PROP_AUTHOR_ID:
      g_value_set_int64 (value, self->author_id);
      break;

    case TEST_RELATION_BOOK_PROP_TITLE:
      g_value_set_string (value, self->title);
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

static void
test_relation_book_set_property (GObject      *object,
                                 guint         prop_id,
                                 const GValue *value,
                                 GParamSpec   *pspec)
{
  TestRelationBook *self = (TestRelationBook *)object;

  switch (prop_id)
    {
    case TEST_RELATION_BOOK_PROP_ID:
      self->id = g_value_get_int64 (value);
      break;

    case TEST_RELATION_BOOK_PROP_AUTHOR_ID:
      self->author_id = g_value_get_int64 (value);
      break;

    case TEST_RELATION_BOOK_PROP_TITLE:
      g_set_str (&self->title, g_value_get_string (value));
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

static void
test_relation_book_class_init (TestRelationBookClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);
  GomEntityClass *entity_class = GOM_ENTITY_CLASS (klass);

  object_class->finalize = test_relation_book_finalize;
  object_class->get_property = test_relation_book_get_property;
  object_class->set_property = test_relation_book_set_property;

  test_relation_book_properties[TEST_RELATION_BOOK_PROP_ID] =
    g_param_spec_int64 ("id", NULL, NULL,
                        G_MININT64, G_MAXINT64, 0,
                        (G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));

  test_relation_book_properties[TEST_RELATION_BOOK_PROP_AUTHOR_ID] =
    g_param_spec_int64 ("author-id", NULL, NULL,
                        G_MININT64, G_MAXINT64, 0,
                        (G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));

  test_relation_book_properties[TEST_RELATION_BOOK_PROP_TITLE] =
    g_param_spec_string ("title", NULL, NULL,
                         NULL,
                         (G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));

  g_object_class_install_properties (object_class,
                                     TEST_RELATION_BOOK_N_PROPS,
                                     test_relation_book_properties);

  gom_entity_class_set_relation (entity_class, "books");
  gom_entity_class_set_identity_field (entity_class, "id");
  gom_entity_class_set_version_added (entity_class, 1);
  gom_entity_class_property_set_mapped (entity_class, "id", TRUE);
  gom_entity_class_property_set_mapped (entity_class, "author-id", TRUE);
  gom_entity_class_property_set_field_name (entity_class, "author-id", "author_id");
  gom_entity_class_property_set_reference (entity_class, "author-id", "books", "author_id");
  gom_entity_class_property_set_mapped (entity_class, "title", TRUE);
}

static void
test_relation_book_init (TestRelationBook *self)
{
}

static void
test_relation_tag_finalize (GObject *object)
{
  TestRelationTag *self = (TestRelationTag *)object;

  g_clear_pointer (&self->name, g_free);

  G_OBJECT_CLASS (test_relation_tag_parent_class)->finalize (object);
}

static void
test_relation_tag_get_property (GObject    *object,
                                guint       prop_id,
                                GValue     *value,
                                GParamSpec *pspec)
{
  TestRelationTag *self = (TestRelationTag *)object;

  switch (prop_id)
    {
    case TEST_RELATION_TAG_PROP_ID:
      g_value_set_int64 (value, self->id);
      break;

    case TEST_RELATION_TAG_PROP_NAME:
      g_value_set_string (value, self->name);
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

static void
test_relation_tag_set_property (GObject      *object,
                                guint         prop_id,
                                const GValue *value,
                                GParamSpec   *pspec)
{
  TestRelationTag *self = (TestRelationTag *)object;

  switch (prop_id)
    {
    case TEST_RELATION_TAG_PROP_ID:
      self->id = g_value_get_int64 (value);
      break;

    case TEST_RELATION_TAG_PROP_NAME:
      g_set_str (&self->name, g_value_get_string (value));
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

static void
test_relation_tag_class_init (TestRelationTagClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);
  GomEntityClass *entity_class = GOM_ENTITY_CLASS (klass);

  object_class->finalize = test_relation_tag_finalize;
  object_class->get_property = test_relation_tag_get_property;
  object_class->set_property = test_relation_tag_set_property;

  test_relation_tag_properties[TEST_RELATION_TAG_PROP_ID] =
    g_param_spec_int64 ("id", NULL, NULL,
                        G_MININT64, G_MAXINT64, 0,
                        (G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));

  test_relation_tag_properties[TEST_RELATION_TAG_PROP_NAME] =
    g_param_spec_string ("name", NULL, NULL,
                         NULL,
                         (G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));

  g_object_class_install_properties (object_class,
                                     TEST_RELATION_TAG_N_PROPS,
                                     test_relation_tag_properties);

  gom_entity_class_set_relation (entity_class, "tags");
  gom_entity_class_set_identity_field (entity_class, "id");
  gom_entity_class_set_version_added (entity_class, 1);
  gom_entity_class_property_set_mapped (entity_class, "id", TRUE);
  gom_entity_class_property_set_mapped (entity_class, "name", TRUE);
}

static void
test_relation_tag_init (TestRelationTag *self)
{
}

static GomRegistry *
test_relations_create_registry_with_book_author_delete_rule (GomRelationshipDeleteRule delete_rule)
{
  g_autoptr(GomRegistryBuilder) builder = NULL;
  GomEntityClass *author_class;
  GomEntityClass *book_class;
  GomEntityClass *tag_class;

  builder = gom_registry_builder_new ();
  gom_registry_builder_add_entity_type (builder, TEST_RELATION_AUTHOR_TYPE);
  gom_registry_builder_add_entity_type (builder, TEST_RELATION_BOOK_TYPE);
  gom_registry_builder_add_entity_type (builder, TEST_RELATION_TAG_TYPE);

  author_class = g_type_class_ref (TEST_RELATION_AUTHOR_TYPE);
  book_class = g_type_class_ref (TEST_RELATION_BOOK_TYPE);
  tag_class = g_type_class_ref (TEST_RELATION_TAG_TYPE);

  gom_entity_class_add_one_to_many (author_class,
                                    "books",
                                    TEST_RELATION_BOOK_TYPE,
                                    "author_id",
                                    "author");
  gom_entity_class_add_many_to_one (book_class,
                                    "author",
                                    TEST_RELATION_AUTHOR_TYPE,
                                    "author_id",
                                    "books");
  gom_entity_class_relationship_set_delete_rule (book_class, "author", delete_rule);
  gom_entity_class_add_many_to_many (book_class,
                                     "tags",
                                     TEST_RELATION_TAG_TYPE,
                                     "book_tags",
                                     "book_id",
                                     "tag_id",
                                     "books");
  gom_entity_class_add_many_to_many (tag_class,
                                     "books",
                                     TEST_RELATION_BOOK_TYPE,
                                     "book_tags",
                                     "tag_id",
                                     "book_id",
                                     "tags");

  g_type_class_unref (tag_class);
  g_type_class_unref (book_class);
  g_type_class_unref (author_class);

  return gom_registry_builder_build (builder);
}

static GomRegistry *
test_relations_get_cached_registry_with_delete_rule (GomRelationshipDeleteRule delete_rule)
{
  static gsize initialized_registry[GOM_RELATIONSHIP_DELETE_DENY + 1] = { 0 };

  g_assert_cmpint (delete_rule, >=, GOM_RELATIONSHIP_DELETE_NO_ACTION);
  g_assert_cmpint (delete_rule, <=, GOM_RELATIONSHIP_DELETE_DENY);

  if (g_once_init_enter (&initialized_registry[delete_rule]))
    {
      g_autoptr(GomRegistry) registry = NULL;

      registry = test_relations_create_registry_with_book_author_delete_rule (delete_rule);
      g_once_init_leave (&initialized_registry[delete_rule], (gsize) g_steal_pointer (&registry));
    }

  return g_object_ref (GSIZE_TO_POINTER (initialized_registry[delete_rule]));
}

static GomRegistry *
test_relations_create_registry (void)
{
  return test_relations_get_cached_registry_with_delete_rule (GOM_RELATIONSHIP_DELETE_NULLIFY);
}

static gint64 test_sqlite_query_int64 (sqlite3    *db,
                                       const char *sql);

typedef void (*TestRelationsDeleteRulePostAssert) (const char *db_path);

static void
test_relations_delete_rule_nullify_assert (const char *db_path)
{
  sqlite3 *db = NULL;

  test_sqlite_open (db_path, &db);
  g_assert_cmpint (test_sqlite_query_int64 (db,
                                            "SELECT author_id IS NULL FROM books WHERE id = 10"),
                   ==, 1);
  test_sqlite_close (db);
}

static void
test_relations_delete_rule_cascade_assert (const char *db_path)
{
  sqlite3 *db = NULL;

  test_sqlite_open (db_path, &db);
  g_assert_cmpint (test_sqlite_query_int64 (db, "SELECT COUNT(*) FROM books"), ==, 0);
  test_sqlite_close (db);
}

static void
test_relations_delete_rule_deny_assert (const char *db_path)
{
  sqlite3 *db = NULL;

  test_sqlite_open (db_path, &db);
  g_assert_cmpint (test_sqlite_query_int64 (db, "SELECT COUNT(*) FROM authors"), ==, 1);
  g_assert_cmpint (test_sqlite_query_int64 (db, "SELECT COUNT(*) FROM books"), ==, 1);
  test_sqlite_close (db);
}

static void
test_relations_delete_rule_case (const char                        *tmp_pattern,
                                 const char                        *create_sql,
                                 GomRelationshipDeleteRule          delete_rule,
                                 gboolean                           expect_failure,
                                 TestRelationsDeleteRulePostAssert  post_assert)
{
  g_autoptr(GError) error = NULL;
  g_autoptr(GomRegistry) registry = NULL;
  g_autoptr(GomRepository) repository = NULL;
  g_autoptr(GObject) authors = NULL;
  g_autoptr(GomEntity) author = NULL;
  g_auto(TestSqliteContext) context = { 0 };
  sqlite3 *db = NULL;

  g_assert_true (test_sqlite_context_init (&context, tmp_pattern, &error));
  test_sqlite_open (context.db_path, &db);
  test_sqlite_exec_ok (db, create_sql);
  test_sqlite_close (db);

  registry = test_relations_get_cached_registry_with_delete_rule (delete_rule);
  repository = test_sqlite_context_create_repository (&context, registry, &error);
  g_assert_no_error (error);
  g_assert_true (GOM_IS_REPOSITORY (repository));

  authors = dex_await_object (gom_repository_list_entities (repository,
                                                            TEST_RELATION_AUTHOR_TYPE,
                                                            gom_binary_expression_new_equal (gom_field_expression_new ("id"), gom_literal_expression_new_int64 (1)),
                                                            NULL),
                              &error);
  g_assert_no_error (error);
  g_assert_nonnull (authors);
  author = g_list_model_get_item (G_LIST_MODEL (authors), 0);
  g_assert_nonnull (author);

  if (expect_failure)
    {
      g_assert_false (dex_await (gom_entity_delete (author), &error));
      g_assert_error (error, G_IO_ERROR, G_IO_ERROR_FAILED);
      g_clear_error (&error);
    }
  else if (!dex_await (gom_entity_delete (author), &error))
    {
      g_error ("Delete failed: %s", error->message);
    }
  else
    {
      g_assert_no_error (error);
    }

  g_assert_nonnull (post_assert);
  post_assert (context.db_path);
}

static void
test_relation_session_changed_cb (GomSession *session,
                                  gpointer    user_data)
{
  guint *changed_count = user_data;

  g_assert_true (GOM_IS_SESSION (session));
  (*changed_count)++;
}

static void
test_query_model_items_changed_cb (GListModel *model,
                                   guint       position,
                                   guint       removed,
                                   guint       added,
                                   gpointer    user_data)
{
  guint *changed_count = user_data;

  g_assert_true (G_IS_LIST_MODEL (model));
  g_assert_cmpuint (position, >=, 0);
  g_assert_cmpuint (removed, >=, 0);
  g_assert_cmpuint (added, >=, 0);

  (*changed_count)++;
}

static gint64
test_sqlite_query_int64 (sqlite3    *db,
                         const char *sql)
{
  sqlite3_stmt *stmt = NULL;
  int rc;
  gint64 value;

  g_assert_nonnull (db);
  g_assert_nonnull (sql);

  rc = sqlite3_prepare_v2 (db, sql, -1, &stmt, NULL);
  g_assert_cmpint (rc, ==, SQLITE_OK);
  rc = sqlite3_step (stmt);
  g_assert_cmpint (rc, ==, SQLITE_ROW);
  value = sqlite3_column_int64 (stmt, 0);
  sqlite3_finalize (stmt);

  return value;
}

static void
test_relations_delete_rule_nullify (void)
{
  test_relations_delete_rule_case ("gom-relations-delete-nullify-XXXXXX",
                                   "CREATE TABLE authors ("
                                   "  id INTEGER PRIMARY KEY,"
                                   "  name TEXT NOT NULL"
                                   ");"
                                   "CREATE TABLE books ("
                                   "  id INTEGER PRIMARY KEY,"
                                   "  author_id INTEGER,"
                                   "  title TEXT NOT NULL"
                                   ");"
                                   "INSERT INTO authors (id, name) VALUES (1, 'Ada');"
                                   "INSERT INTO books (id, author_id, title) VALUES (10, 1, 'First');",
                                   GOM_RELATIONSHIP_DELETE_NULLIFY,
                                   FALSE,
                                   test_relations_delete_rule_nullify_assert);
}

static void
test_relations_delete_rule_cascade (void)
{
  test_relations_delete_rule_case ("gom-relations-delete-cascade-XXXXXX",
                                   "CREATE TABLE authors ("
                                   "  id INTEGER PRIMARY KEY,"
                                   "  name TEXT NOT NULL"
                                   ");"
                                   "CREATE TABLE books ("
                                   "  id INTEGER PRIMARY KEY,"
                                   "  author_id INTEGER NOT NULL,"
                                   "  title TEXT NOT NULL"
                                   ");"
                                   "INSERT INTO authors (id, name) VALUES (1, 'Ada');"
                                   "INSERT INTO books (id, author_id, title) VALUES (10, 1, 'First');",
                                   GOM_RELATIONSHIP_DELETE_CASCADE,
                                   FALSE,
                                   test_relations_delete_rule_cascade_assert);
}

static void
test_relations_delete_rule_deny (void)
{
  test_relations_delete_rule_case ("gom-relations-delete-deny-XXXXXX",
                                   "CREATE TABLE authors ("
                                   "  id INTEGER PRIMARY KEY,"
                                   "  name TEXT NOT NULL"
                                   ");"
                                   "CREATE TABLE books ("
                                   "  id INTEGER PRIMARY KEY,"
                                   "  author_id INTEGER NOT NULL,"
                                   "  title TEXT NOT NULL"
                                   ");"
                                   "INSERT INTO authors (id, name) VALUES (1, 'Ada');"
                                   "INSERT INTO books (id, author_id, title) VALUES (10, 1, 'First');",
                                   GOM_RELATIONSHIP_DELETE_DENY,
                                   TRUE,
                                   test_relations_delete_rule_deny_assert);
}

static void
test_relations_insert_rejects_missing_foreign_key_target (void)
{
  g_autoptr(GError) error = NULL;
  g_autoptr(GomRegistry) registry = NULL;
  g_autoptr(GomRepository) repository = NULL;
  g_autoptr(GomEntity) book = NULL;
  g_auto(TestSqliteContext) context = { 0 };
  sqlite3 *db = NULL;

  g_assert_true (test_sqlite_context_init (&context, "gom-relations-insert-missing-target-XXXXXX", &error));

  test_sqlite_open (context.db_path, &db);
  test_sqlite_exec_ok (db,
                       "CREATE TABLE authors ("
                       "  id INTEGER PRIMARY KEY,"
                       "  name TEXT NOT NULL"
                       ");"
                       "CREATE TABLE books ("
                       "  id INTEGER PRIMARY KEY,"
                       "  author_id INTEGER NOT NULL,"
                       "  title TEXT NOT NULL"
                       ");"
                       "CREATE TABLE tags ("
                       "  id INTEGER PRIMARY KEY,"
                       "  name TEXT NOT NULL"
                       ");"
                       "CREATE TABLE book_tags ("
                       "  book_id INTEGER NOT NULL,"
                       "  tag_id INTEGER NOT NULL"
                       ");");
  test_sqlite_close (db);

  registry = test_relations_create_registry ();
  repository = test_sqlite_context_create_repository (&context, registry, &error);
  g_assert_no_error (error);

  book = g_object_new (TEST_RELATION_BOOK_TYPE,
                       "id", (gint64) 20,
                       "author-id", (gint64) 99,
                       "title", "Broken",
                       NULL);
  gom_entity_set_repository (book, repository);

  g_assert_false (dex_await (gom_entity_insert (book), &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_FAILED);

  test_sqlite_open (context.db_path, &db);
  g_assert_cmpint (test_sqlite_query_int64 (db, "SELECT COUNT(*) FROM books"), ==, 0);
  test_sqlite_close (db);

}

static void
test_relations_update_rejects_missing_foreign_key_target (void)
{
  g_autoptr(GError) error = NULL;
  g_autoptr(GomRegistry) registry = NULL;
  g_autoptr(GomRepository) repository = NULL;
  g_autoptr(GObject) books = NULL;
  g_autoptr(GomEntity) book = NULL;
  g_auto(TestSqliteContext) context = { 0 };
  sqlite3 *db = NULL;

  g_assert_true (test_sqlite_context_init (&context, "gom-relations-update-missing-target-XXXXXX", &error));

  test_sqlite_open (context.db_path, &db);
  test_sqlite_exec_ok (db,
                       "CREATE TABLE authors ("
                       "  id INTEGER PRIMARY KEY,"
                       "  name TEXT NOT NULL"
                       ");"
                       "CREATE TABLE books ("
                       "  id INTEGER PRIMARY KEY,"
                       "  author_id INTEGER NOT NULL,"
                       "  title TEXT NOT NULL"
                       ");"
                       "CREATE TABLE tags ("
                       "  id INTEGER PRIMARY KEY,"
                       "  name TEXT NOT NULL"
                       ");"
                       "CREATE TABLE book_tags ("
                       "  book_id INTEGER NOT NULL,"
                       "  tag_id INTEGER NOT NULL"
                       ");"
                       "INSERT INTO authors (id, name) VALUES (1, 'Ada');"
                       "INSERT INTO books (id, author_id, title) VALUES (10, 1, 'First');");
  test_sqlite_close (db);

  registry = test_relations_create_registry ();
  repository = test_sqlite_context_create_repository (&context, registry, &error);
  g_assert_no_error (error);

  books = dex_await_object (gom_repository_list_entities (repository,
                                                          TEST_RELATION_BOOK_TYPE,
                                                          gom_binary_expression_new_equal (gom_field_expression_new ("id"), gom_literal_expression_new_int64 (10)),
                                                          NULL),
                            &error);
  g_assert_no_error (error);
  g_assert_nonnull (books);
  book = g_list_model_get_item (G_LIST_MODEL (books), 0);
  g_assert_nonnull (book);

  g_object_set (book,
                "author-id", (gint64) 99,
                NULL);
  g_assert_false (dex_await (gom_entity_update (book), &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_FAILED);

  test_sqlite_open (context.db_path, &db);
  g_assert_cmpint (test_sqlite_query_int64 (db, "SELECT author_id FROM books WHERE id = 10"), ==, 1);
  test_sqlite_close (db);

}

static void
test_relations_repository_load (void)
{
  g_autoptr(GError) error = NULL;
  g_autoptr(GomRegistry) registry = NULL;
  g_autoptr(GomRepository) repository = NULL;
  g_autoptr(GomEntity) author = NULL;
  g_autoptr(GomEntity) book = NULL;
  g_autoptr(GomRelatedModel) related_books = NULL;
  g_autoptr(GomRelatedModel) related_tags = NULL;
  g_autoptr(GObject) authors = NULL;
  g_autoptr(GObject) books = NULL;
  g_auto(TestSqliteContext) context = { 0 };
  sqlite3 *db = NULL;
  guint n_books = 0;
  guint n_tags = 0;

  g_assert_true (test_sqlite_context_init (&context, "gom-relations-test-XXXXXX", &error));

  test_sqlite_open (context.db_path, &db);
  test_sqlite_exec_ok (db,
                       "CREATE TABLE authors ("
                       "  id INTEGER PRIMARY KEY,"
                       "  name TEXT NOT NULL"
                       ");"
                       "CREATE TABLE books ("
                       "  id INTEGER PRIMARY KEY,"
                       "  author_id INTEGER NOT NULL,"
                       "  title TEXT NOT NULL"
                       ");"
                       "CREATE TABLE tags ("
                       "  id INTEGER PRIMARY KEY,"
                       "  name TEXT NOT NULL"
                       ");"
                       "CREATE TABLE book_tags ("
                       "  book_id INTEGER NOT NULL,"
                       "  tag_id INTEGER NOT NULL"
                       ");"
                       "INSERT INTO authors (id, name) VALUES (1, 'Ada');"
                       "INSERT INTO books (id, author_id, title) VALUES "
                       "  (10, 1, 'First'),"
                       "  (11, 1, 'Second');"
                       "INSERT INTO tags (id, name) VALUES "
                       "  (100, 'gtk'),"
                       "  (101, 'sqlite');"
                       "INSERT INTO book_tags (book_id, tag_id) VALUES "
                       "  (10, 100),"
                       "  (10, 101);");
  test_sqlite_close (db);

  registry = test_relations_create_registry ();
  repository = test_sqlite_context_create_repository (&context, registry, &error);
  g_assert_no_error (error);
  g_assert_nonnull (repository);

  authors = dex_await_object (gom_repository_list_entities (repository,
                                                            TEST_RELATION_AUTHOR_TYPE,
                                                            gom_binary_expression_new_equal (gom_field_expression_new ("id"), gom_literal_expression_new_int64 (1)),
                                                            NULL),
                              &error);
  g_assert_no_error (error);
  g_assert_nonnull (authors);
  g_assert_cmpuint (g_list_model_get_n_items (G_LIST_MODEL (authors)), ==, 1);
  author = g_list_model_get_item (G_LIST_MODEL (authors), 0);
  g_assert_nonnull (author);

  books = dex_await_object (gom_repository_list_entities (repository,
                                                          TEST_RELATION_BOOK_TYPE,
                                                          gom_binary_expression_new_equal (gom_field_expression_new ("id"), gom_literal_expression_new_int64 (10)),
                                                          NULL),
                            &error);
  g_assert_no_error (error);
  g_assert_nonnull (books);
  g_assert_cmpuint (g_list_model_get_n_items (G_LIST_MODEL (books)), ==, 1);
  book = g_list_model_get_item (G_LIST_MODEL (books), 0);
  g_assert_nonnull (book);

  {
    g_autoptr(GomEntity) loaded_author = NULL;

    loaded_author = dex_await_object (gom_entity_load_related_entity (book, "author"), &error);
    g_assert_no_error (error);
    g_assert_nonnull (loaded_author);
    g_assert_true (TEST_RELATION_AUTHOR_TYPE == G_OBJECT_TYPE (loaded_author));
    g_assert_cmpint (((TestRelationAuthor *) loaded_author)->id, ==, 1);
  }

  related_books = dex_await_object (gom_entity_load_related_model (author, "books"), &error);
  g_assert_nonnull (related_books);

  g_assert_no_error (error);
  g_assert_false (gom_related_model_get_loading (related_books));

  n_books = g_list_model_get_n_items (G_LIST_MODEL (related_books));
  g_assert_cmpuint (n_books, ==, 2);

  for (guint i = 0; i < n_books; i++)
    {
      g_autoptr(GomEntity) related_book = g_list_model_get_item (G_LIST_MODEL (related_books), i);
      TestRelationBook *typed_book = (TestRelationBook *) related_book;

      g_assert_nonnull (related_book);
      g_assert_cmpint (typed_book->author_id, ==, 1);
      g_assert_nonnull (typed_book->title);
    }

  related_tags = dex_await_object (gom_entity_load_related_model (book, "tags"), &error);
  g_assert_nonnull (related_tags);

  g_assert_no_error (error);
  g_assert_false (gom_related_model_get_loading (related_tags));

  n_tags = g_list_model_get_n_items (G_LIST_MODEL (related_tags));
  g_assert_cmpuint (n_tags, ==, 2);

  {
    gboolean saw_gtk = FALSE;
    gboolean saw_sqlite = FALSE;

    for (guint i = 0; i < n_tags; i++)
      {
        g_autoptr(GomEntity) related_tag = g_list_model_get_item (G_LIST_MODEL (related_tags), i);
        TestRelationTag *typed_tag = (TestRelationTag *) related_tag;

        g_assert_nonnull (related_tag);
        g_assert_true (TEST_RELATION_TAG_TYPE == G_OBJECT_TYPE (related_tag));
        g_assert_nonnull (typed_tag->name);

        if (typed_tag->id == 100)
          saw_gtk = TRUE;
        else if (typed_tag->id == 101)
          saw_sqlite = TRUE;
        else
          g_assert_not_reached ();
      }

    g_assert_true (saw_gtk);
    g_assert_true (saw_sqlite);
  }

}

static void
test_relations_session_flush_relationship_change (void)
{
  g_autoptr(GError) error = NULL;
  g_autoptr(GomRegistry) registry = NULL;
  g_autoptr(GomRepository) repository = NULL;
  g_autoptr(GomSession) session = NULL;
  g_autoptr(GObject) books = NULL;
  g_autoptr(GObject) authors = NULL;
  g_autoptr(GomEntity) book = NULL;
  g_autoptr(GomEntity) author1 = NULL;
  g_autoptr(GomEntity) author2 = NULL;
  g_autoptr(GomRelatedModel) related_books = NULL;
  g_autoptr(GomRelatedModel) related_books_for_new_author = NULL;
  g_auto(TestSqliteContext) context = { 0 };
  sqlite3 *db = NULL;
  guint session_changed_count = 0;

  g_assert_true (test_sqlite_context_init (&context, "gom-relations-session-flush-XXXXXX", &error));

  test_sqlite_open (context.db_path, &db);
  test_sqlite_exec_ok (db,
                       "CREATE TABLE authors ("
                       "  id INTEGER PRIMARY KEY,"
                       "  name TEXT NOT NULL"
                       ");"
                       "CREATE TABLE books ("
                       "  id INTEGER PRIMARY KEY,"
                       "  author_id INTEGER NOT NULL,"
                       "  title TEXT NOT NULL"
                       ");"
                       "CREATE TABLE tags ("
                       "  id INTEGER PRIMARY KEY,"
                       "  name TEXT NOT NULL"
                       ");"
                       "CREATE TABLE book_tags ("
                       "  book_id INTEGER NOT NULL,"
                       "  tag_id INTEGER NOT NULL"
                       ");"
                       "INSERT INTO authors (id, name) VALUES "
                       "  (1, 'Ada'),"
                       "  (2, 'Bea');"
                       "INSERT INTO books (id, author_id, title) VALUES (10, 1, 'First');");
  test_sqlite_close (db);

  registry = test_relations_create_registry ();
  repository = test_sqlite_context_create_repository (&context, registry, &error);
  g_assert_no_error (error);

  session = dex_await_object (gom_repository_begin_session (repository), &error);
  g_assert_no_error (error);
  g_assert_nonnull (session);
  g_signal_connect (session,
                    "changed",
                    G_CALLBACK (test_relation_session_changed_cb),
                    &session_changed_count);

  authors = dex_await_object (gom_session_list_entities (session,
                                                         TEST_RELATION_AUTHOR_TYPE,
                                                         gom_binary_expression_new_equal (gom_field_expression_new ("id"), gom_literal_expression_new_int64 (1)),
                                                         NULL),
                              &error);
  g_assert_no_error (error);
  g_assert_nonnull (authors);
  author1 = g_list_model_get_item (G_LIST_MODEL (authors), 0);
  g_assert_nonnull (author1);

  authors = dex_await_object (gom_session_list_entities (session,
                                                         TEST_RELATION_AUTHOR_TYPE,
                                                         gom_binary_expression_new_equal (gom_field_expression_new ("id"), gom_literal_expression_new_int64 (2)),
                                                         NULL),
                              &error);
  g_assert_no_error (error);
  g_assert_nonnull (authors);
  author2 = g_list_model_get_item (G_LIST_MODEL (authors), 0);
  g_assert_nonnull (author2);

  books = dex_await_object (gom_session_list_entities (session,
                                                       TEST_RELATION_BOOK_TYPE,
                                                       gom_binary_expression_new_equal (gom_field_expression_new ("id"), gom_literal_expression_new_int64 (10)),
                                                       NULL),
                            &error);
  g_assert_no_error (error);
  g_assert_nonnull (books);
  book = g_list_model_get_item (G_LIST_MODEL (books), 0);
  g_assert_nonnull (book);

  related_books = dex_await_object (gom_entity_load_related_model (author1, "books"), &error);
  g_assert_no_error (error);
  g_assert_nonnull (related_books);
  g_assert_cmpuint (g_list_model_get_n_items (G_LIST_MODEL (related_books)), ==, 1);

  related_books_for_new_author = dex_await_object (gom_entity_load_related_model (author2, "books"),
                                                   &error);
  g_assert_no_error (error);
  g_assert_nonnull (related_books_for_new_author);
  g_assert_cmpuint (g_list_model_get_n_items (G_LIST_MODEL (related_books_for_new_author)), ==, 0);

  g_object_set (book,
                "author-id", (gint64) 2,
                NULL);
  dex_await (gom_session_flush (session), &error);
  g_assert_no_error (error);
  g_assert_cmpuint (session_changed_count, >, 0);

}

static void
test_relations_query_model_refreshes_on_session_change (void)
{
  g_autoptr(GError) error = NULL;
  g_autoptr(GomRegistry) registry = NULL;
  g_autoptr(GomRepository) repository = NULL;
  g_autoptr(GomSession) session = NULL;
  g_autoptr(GomQueryModel) model = NULL;
  g_autoptr(GObject) books = NULL;
  g_autoptr(GomEntity) book = NULL;
  guint *items_changed_count = NULL;
  g_auto(TestSqliteContext) context = { 0 };
  sqlite3 *db = NULL;
  guint initial_items_changed_count = 0;

  g_assert_true (test_sqlite_context_init (&context, "gom-relations-query-model-XXXXXX", &error));

  test_sqlite_open (context.db_path, &db);
  test_sqlite_exec_ok (db,
                       "CREATE TABLE authors ("
                       "  id INTEGER PRIMARY KEY,"
                       "  name TEXT NOT NULL"
                       ");"
                       "CREATE TABLE books ("
                       "  id INTEGER PRIMARY KEY,"
                       "  author_id INTEGER NOT NULL,"
                       "  title TEXT NOT NULL"
                       ");"
                       "CREATE TABLE tags ("
                       "  id INTEGER PRIMARY KEY,"
                       "  name TEXT NOT NULL"
                       ");"
                       "CREATE TABLE book_tags ("
                       "  book_id INTEGER NOT NULL,"
                       "  tag_id INTEGER NOT NULL"
                       ");"
                       "INSERT INTO authors (id, name) VALUES "
                       "  (1, 'Ada'),"
                       "  (2, 'Bea');"
                       "INSERT INTO books (id, author_id, title) VALUES "
                       "  (10, 1, 'First'),"
                       "  (11, 1, 'Second');");
  test_sqlite_close (db);

  registry = test_relations_create_registry ();
  repository = test_sqlite_context_create_repository (&context, registry, &error);
  g_assert_no_error (error);

  session = dex_await_object (gom_repository_begin_session (repository), &error);
  g_assert_no_error (error);
  g_assert_nonnull (session);

  model = gom_query_model_new (session,
                               TEST_RELATION_BOOK_TYPE,
                               gom_binary_expression_new_equal (gom_field_expression_new ("author-id"),
                                                                gom_literal_expression_new_int64 (1)),
                               gom_ordering_new (gom_field_expression_new ("id"), GOM_SORT_ASCENDING));
  g_assert_nonnull (model);
  items_changed_count = g_new0 (guint, 1);
  g_signal_connect_data (model,
                         "items-changed",
                         G_CALLBACK (test_query_model_items_changed_cb),
                         items_changed_count,
                         (GClosureNotify) g_free,
                         0);

  dex_await (gom_query_model_reload (model), &error);
  g_assert_no_error (error);

  g_assert_cmpuint (g_list_model_get_n_items (G_LIST_MODEL (model)), ==, 2);
  initial_items_changed_count = *items_changed_count;

  books = dex_await_object (gom_session_list_entities (session,
                                                       TEST_RELATION_BOOK_TYPE,
                                                       gom_binary_expression_new_equal (gom_field_expression_new ("id"), gom_literal_expression_new_int64 (10)),
                                                       NULL),
                            &error);
  g_assert_no_error (error);
  g_assert_nonnull (books);
  book = g_list_model_get_item (G_LIST_MODEL (books), 0);
  g_assert_nonnull (book);

  g_object_set (book,
                "author-id", (gint64) 2,
                NULL);
  dex_await (gom_session_flush (session), &error);
  g_assert_no_error (error);

  dex_await (gom_query_model_refresh (model), &error);
  g_assert_no_error (error);

  g_assert_cmpuint (g_list_model_get_n_items (G_LIST_MODEL (model)), ==, 1);
  g_assert_cmpuint (*items_changed_count, >, initial_items_changed_count);

}

static void
test_relations_entity_list_model_query_validation (void)
{
  g_autoptr(GError) error = NULL;
  g_autoptr(GomRegistry) registry = NULL;
  g_autoptr(GomRepository) repository = NULL;
  g_autoptr(GomSession) session = NULL;
  g_autoptr(GomQueryBuilder) builder = NULL;
  g_autoptr(GomQuery) query = NULL;
  g_autoptr(DexFuture) future = NULL;
  g_autoptr(GomEntityListModel) model = NULL;
  g_auto(TestSqliteContext) context = { 0 };
  sqlite3 *db = NULL;

  g_assert_true (test_sqlite_context_init (&context, "gom-relations-entity-list-validation-XXXXXX", &error));

  test_sqlite_open (context.db_path, &db);
  test_sqlite_exec_ok (db,
                       "CREATE TABLE authors ("
                       "  id INTEGER PRIMARY KEY,"
                       "  name TEXT NOT NULL"
                       ");"
                       "CREATE TABLE books ("
                       "  id INTEGER PRIMARY KEY,"
                       "  author_id INTEGER NOT NULL,"
                       "  title TEXT NOT NULL"
                       ");"
                       "INSERT INTO authors (id, name) VALUES (1, 'Ada');"
                       "INSERT INTO books (id, author_id, title) VALUES (10, 1, 'First');");
  test_sqlite_close (db);

  registry = test_relations_create_registry ();
  repository = test_sqlite_context_create_repository (&context, registry, &error);
  g_assert_no_error (error);
  g_assert_nonnull (repository);

  session = dex_await_object (gom_repository_begin_session (repository), &error);
  g_assert_no_error (error);
  g_assert_nonnull (session);

  builder = gom_query_builder_new ();
  gom_query_builder_set_target_relation (builder, "books");
  query = gom_query_builder_build (builder, &error);
  g_assert_no_error (error);
  g_assert_nonnull (query);

  future = gom_session_list_query (session, query);
  g_assert_nonnull (future);
  model = dex_await_object (g_steal_pointer (&future), &error);
  g_assert_null (model);
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED);
  g_clear_error (&error);

  gom_query_builder_set_target_relation (builder, NULL);
  gom_query_builder_set_target_entity_type (builder, TEST_RELATION_BOOK_TYPE);
  gom_query_builder_add_projection (builder, gom_field_expression_new ("title"));
  g_clear_object (&query);
  query = gom_query_builder_build (builder, &error);
  g_assert_no_error (error);
  g_assert_nonnull (query);

  future = gom_session_list_query (session, query);
  g_assert_nonnull (future);
  model = dex_await_object (g_steal_pointer (&future), &error);
  g_assert_null (model);
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED);

}

static void
test_sqlite_init_with_sql (TestSqliteContext *context,
                           const char        *name,
                           const char        *sql)
{
  g_autoptr(GError) error = NULL;
  sqlite3 *db = NULL;

  g_assert_true (test_sqlite_context_init (context, name, &error));
  g_assert_no_error (error);
  test_sqlite_open (context->db_path, &db);
  test_sqlite_exec_ok (db, sql);
  test_sqlite_close (db);
}

static GomQuery *
test_sqlite_relation_query (const char *relation,
                            gboolean    with_count)
{
  g_autoptr(GomQueryBuilder) builder = gom_query_builder_new ();
  g_autoptr(GError) error = NULL;
  GomQuery *query;

  gom_query_builder_set_target_relation (builder, relation);
  query = with_count ? gom_query_builder_build_with_count (builder, &error)
                     : gom_query_builder_build (builder, &error);
  g_assert_no_error (error);
  return query;
}

static void
test_sqlite_await_error (DexFuture *future,
                         GQuark     domain,
                         int        code)
{
  g_autoptr(GError) error = NULL;

  g_assert_false (dex_await (future, &error));
  g_assert_error (error, domain, code);
}

static void
test_sqlite_await_timeout (DexFuture *future)
{
  test_sqlite_await_error (dex_future_with_timeout_msec (future, 25),
                           DEX_ERROR,
                           DEX_ERROR_TIMED_OUT);
}

static void
test_sqlite_await_step (DexFuture *started)
{
  g_autoptr(GError) error = NULL;

  g_assert_true (dex_await (dex_future_with_timeout_seconds (started, 5), &error));
  g_assert_no_error (error);
}

static void
test_sqlite_next_id (GomCursor *cursor,
                     gint64     expected)
{
  g_autoptr(GError) error = NULL;

  g_assert_true (dex_await_boolean (gom_cursor_next (cursor), &error));
  g_assert_no_error (error);
  g_assert_cmpint (gom_cursor_get_column_int64 (cursor, 0), ==, expected);
}

static void
test_sqlite_expect_eof (GomCursor *cursor)
{
  g_autoptr(GError) error = NULL;

  g_assert_false (dex_await_boolean (gom_cursor_next (cursor), &error));
  g_assert_no_error (error);
}

static gboolean
test_sqlite_heap_limit_subprocess (void)
{
  /* The heap limit applies to all connections in the SQLite module. */
  if (g_test_subprocess ())
    return TRUE;

  g_test_trap_subprocess (NULL, 5 * G_TIME_SPAN_SECOND, 0);
  g_test_trap_assert_passed ();
  return FALSE;
}

static void
test_sqlite_limit_heap (GomDriver *driver)
{
  static const char sql[] = "PRAGMA hard_heap_limit = 33554432";
  g_autoptr(GBytes) statement = g_bytes_new_static (sql, sizeof sql - 1);
  g_autoptr(GError) error = NULL;

  g_assert_true (dex_await (_gom_driver_execute_sql (driver, statement), &error));
  g_assert_no_error (error);
}

static void
test_sqlite_flush_author (GomRepository *repository,
                          GomSession    *session)
{
  g_autoptr(GomEntity) author = g_object_new (TEST_RELATION_AUTHOR_TYPE,
                                              "name", "Pending",
                                              NULL);
  g_autoptr(GError) error = NULL;

  gom_entity_set_repository (author, repository);
  g_assert_true (dex_await (gom_session_persist (session, author), &error));
  g_assert_no_error (error);
  g_assert_true (dex_await (gom_session_flush (session), &error));
  g_assert_no_error (error);
}

static DexFuture *
test_sqlite_expect_step (GomCursor *cursor)
{
  DexPromise *started = dex_promise_new ();

  g_object_set_data_full (G_OBJECT (cursor),
                          "gom-test-sqlite-step-started",
                          dex_ref (started),
                          dex_unref);

  return DEX_FUTURE (started);
}

static void
test_sqlite_repository_finalized (gpointer  data,
                                  GObject  *repository)
{
  GomCursor *cursor = data;

  g_assert_cmpuint (gom_cursor_get_n_columns (cursor), ==, 0);
  g_assert_cmpint (gom_cursor_get_column_int64 (cursor, 0), ==, 0);
  g_object_set_data (G_OBJECT (cursor), "repository-finalized", GINT_TO_POINTER (TRUE));
}

static void
test_relations_cancel_sqlite_read (void)
{
  g_auto(TestSqliteContext) context = { 0 };
  g_autoptr(GError) error = NULL;
  g_autoptr(GomRegistry) registry = test_relations_create_registry ();
  g_autoptr(GomRepository) repository = NULL;
  g_autoptr(GomSession) session = NULL;
  g_autoptr(GomQuery) query = test_sqlite_relation_query ("slow_read", FALSE);
  g_autoptr(GomQuery) counted_query = test_sqlite_relation_query ("slow_read", TRUE);
  g_autoptr(GomCursor) cursor = NULL;
  g_autoptr(GomCursor) other_cursor = NULL;
  g_autoptr(DexFuture) counted_read = NULL;
  g_autoptr(DexFuture) started = NULL;
  g_autoptr(DexFuture) read = NULL;
  g_autoptr(DexFuture) close = NULL;
  g_autoptr(DexFuture) relative_seek = NULL;
  g_autoptr(DexFuture) absolute_seek = NULL;
  const char *borrowed_name;
  gint64 getter_start;
  sqlite3 *db = NULL;

  test_sqlite_init_with_sql (&context, "gom-read-cancel-XXXXXX",
                             "CREATE VIEW slow_read AS WITH RECURSIVE seq(n) AS ("
                             " VALUES(1) UNION ALL SELECT n+1 FROM seq WHERE n<100000000"
                             ") SELECT 1 AS total UNION ALL SELECT sum(n) FROM seq");

  repository = test_sqlite_context_create_repository (&context, registry, &error);
  g_assert_no_error (error);

  {
    g_autoptr(DexTaskGroup) group = dex_task_group_new (DEX_TASK_GROUP_FLAGS_NONE);

    /* Cancel enough counts to cover every lease in the repository pool. */
    for (guint i = 0; i < 4; i++)
      g_assert_true (dex_task_group_add (group, gom_repository_count (repository, query)));
    dex_task_group_cancel (group);
  }

  cursor = dex_await_object (dex_future_with_timeout_seconds (gom_repository_query (repository, query),
                                                              2),
                             &error);
  g_assert_no_error (error);
  g_assert_nonnull (cursor);
  g_assert_true (dex_await (gom_cursor_close (cursor), &error));
  g_assert_no_error (error);
  g_clear_object (&cursor);

  session = dex_await_object (gom_repository_begin_session (repository), &error);
  g_assert_no_error (error);

  counted_read = gom_session_query (session, counted_query);
  test_sqlite_await_timeout (dex_ref (counted_read));

  for (guint i = 0; i < 2; i++)
    {
      g_autoptr(DexFuture) pending = i == 0
        ? gom_repository_query (repository, counted_query)
        : gom_repository_count (repository, counted_query);

      test_sqlite_await_timeout (dex_ref (pending));
      test_sqlite_await_error (dex_future_with_timeout_seconds (g_steal_pointer (&pending), 2), DEX_ERROR, DEX_ERROR_FIBER_CANCELLED);
    }

  cursor = dex_await_object (dex_future_with_timeout_seconds (gom_session_query (session, query),
                                                              2),
                             &error);
  g_assert_no_error (error);
  test_sqlite_await_error (g_steal_pointer (&counted_read), G_IO_ERROR, G_IO_ERROR_CANCELLED);
  test_sqlite_next_id (cursor, 1);

  started = test_sqlite_expect_step (cursor);
  read = gom_cursor_next (cursor);
  test_sqlite_await_step (g_steal_pointer (&started));
  read = dex_future_with_timeout_msec (read, 25);
  g_assert_cmpuint (gom_cursor_get_n_columns (cursor), ==, 1);
  g_assert_cmpstr (gom_cursor_get_column_name (cursor, 0), ==, "total");
  test_sqlite_await_error (g_steal_pointer (&read),
                           DEX_ERROR,
                           DEX_ERROR_TIMED_OUT);
  test_sqlite_await_error (gom_cursor_next (cursor), G_IO_ERROR, G_IO_ERROR_FAILED);
  g_assert_true (dex_await (gom_cursor_rewind (cursor), &error));
  g_assert_no_error (error);
  test_sqlite_next_id (cursor, 1);

  other_cursor = dex_await_object (gom_session_query (session, query), &error);
  g_assert_no_error (error);
  g_assert_true (dex_await_boolean (gom_cursor_next (other_cursor), &error));
  g_assert_no_error (error);

  started = test_sqlite_expect_step (cursor);
  read = gom_cursor_move_relative (cursor, 1);
  test_sqlite_await_step (g_steal_pointer (&started));
  read = dex_future_with_timeout_msec (read, 25);
  /* Give SQLite time to enter the slow step on the shared connection. */
  dex_await (dex_timeout_new_msec (5), NULL);
  getter_start = g_get_monotonic_time ();
  g_assert_cmpint (gom_cursor_get_column_int64 (other_cursor, 0), ==, 1);
  g_assert_cmpstr (gom_cursor_get_column_string (other_cursor, 0), ==, "1");
  g_assert_cmpint (g_get_monotonic_time () - getter_start, <, G_TIME_SPAN_SECOND);
  g_clear_object (&other_cursor);
  test_sqlite_await_error (g_steal_pointer (&read),
                           DEX_ERROR,
                           DEX_ERROR_TIMED_OUT);
  test_sqlite_await_error (gom_cursor_next (cursor), G_IO_ERROR, G_IO_ERROR_FAILED);

  other_cursor = dex_await_object (gom_session_query (session, query), &error);
  g_assert_no_error (error);
  g_assert_nonnull (other_cursor);

  started = test_sqlite_expect_step (cursor);
  read = gom_cursor_move_absolute (cursor, 1);
  test_sqlite_await_step (g_steal_pointer (&started));
  read = dex_future_with_timeout_msec (read, 25);
  close = gom_cursor_close (cursor);
  relative_seek = gom_cursor_move_relative (other_cursor, 1);
  absolute_seek = gom_cursor_move_absolute (other_cursor, 0);

  test_sqlite_await_error (g_steal_pointer (&read),
                           DEX_ERROR,
                           DEX_ERROR_TIMED_OUT);
  g_assert_true (dex_await (g_steal_pointer (&close), &error));
  g_assert_no_error (error);
  g_assert_true (dex_await_boolean (g_steal_pointer (&relative_seek), &error));
  g_assert_no_error (error);
  g_assert_true (dex_await_boolean (g_steal_pointer (&absolute_seek), &error));
  g_assert_no_error (error);
  g_assert_cmpint (gom_cursor_get_column_int64 (other_cursor, 0), ==, 1);
  g_assert_true (dex_await (gom_cursor_close (other_cursor), &error));
  g_assert_no_error (error);
  g_assert_true (dex_await (gom_session_commit (session), &error));
  g_assert_no_error (error);

  g_clear_object (&cursor);
  cursor = dex_await_object (gom_repository_query (repository, query), &error);
  g_assert_no_error (error);
  g_assert_true (dex_await_boolean (gom_cursor_next (cursor), &error));
  g_assert_no_error (error);

  started = test_sqlite_expect_step (cursor);
  read = gom_cursor_next (cursor);
  test_sqlite_await_step (g_steal_pointer (&started));
  test_sqlite_await_timeout (g_steal_pointer (&read));

  test_sqlite_await_error (gom_cursor_exhaust (cursor), G_IO_ERROR, G_IO_ERROR_FAILED);
  g_assert_true (dex_await (gom_cursor_exhaust (cursor), &error));
  g_assert_no_error (error);

  g_clear_object (&cursor);
  cursor = dex_await_object (gom_repository_query (repository, query), &error);
  g_assert_no_error (error);
  started = test_sqlite_expect_step (cursor);
  read = gom_cursor_exhaust (cursor);
  test_sqlite_await_step (g_steal_pointer (&started));
  test_sqlite_await_timeout (dex_ref (read));
  test_sqlite_await_error (dex_future_with_timeout_seconds (g_steal_pointer (&read), 2), G_IO_ERROR, G_IO_ERROR_CANCELLED);
  g_assert_cmpuint (gom_cursor_get_n_columns (cursor), ==, 0);

  g_clear_object (&cursor);
  g_clear_object (&repository);
  repository = test_sqlite_context_create_repository (&context, registry, &error);
  g_assert_no_error (error);
  cursor = dex_await_object (gom_repository_query (repository, query), &error);
  g_assert_no_error (error);
  borrowed_name = gom_cursor_get_column_name (cursor, 0);
  g_assert_cmpstr (borrowed_name, ==, "total");

  test_sqlite_open (context.db_path, &db);
  test_sqlite_exec_ok (db,
                       "DROP VIEW slow_read;"
                       "CREATE VIEW slow_read AS SELECT 1 AS renamed_total;");
  test_sqlite_close (db);

  g_assert_true (dex_await_boolean (gom_cursor_next (cursor), &error));
  g_assert_no_error (error);
  g_assert_cmpstr (gom_cursor_get_column_name (cursor, 0), ==, "renamed_total");
  g_assert_cmpstr (borrowed_name, ==, "total");

  g_object_weak_ref (G_OBJECT (repository), test_sqlite_repository_finalized, cursor);
  g_clear_object (&repository);
  g_assert_true (dex_await (dex_future_with_timeout_seconds (gom_cursor_close (cursor), 2),
                            &error));
  g_assert_no_error (error);
  g_assert_nonnull (g_object_get_data (G_OBJECT (cursor), "repository-finalized"));
}

static void
test_relations_exhaust_cancelled_counted_cursor (void)
{
  g_auto(TestSqliteContext) context = { 0 };
  g_autoptr(GError) error = NULL;
  g_autoptr(GomRegistry) registry = test_relations_create_registry ();
  g_autoptr(GomRepository) repository = NULL;
  g_autoptr(GomQuery) query = NULL;
  g_autoptr(GomCursor) cursor = NULL;
  g_autoptr(GomSession) session = NULL;
  g_autoptr(DexFuture) started = NULL;
  g_autoptr(DexFuture) read = NULL;

  test_sqlite_init_with_sql (&context, "gom-counted-exhaust-XXXXXX",
                             "CREATE TABLE ids (id INTEGER PRIMARY KEY);"
                             "INSERT INTO ids VALUES (1), (2), (3);"
                             "CREATE VIEW slow_projection AS SELECT CASE WHEN id<3 THEN id ELSE ("
                             "  WITH RECURSIVE seq(n) AS ("
                             "    VALUES(1) UNION ALL SELECT n+1 FROM seq WHERE n<100000000"
                             "  ) SELECT sum(n) FROM seq"
                             ") END AS total FROM ids;");

  repository = test_sqlite_context_create_repository (&context, registry, &error);
  g_assert_no_error (error);
  query = test_sqlite_relation_query ("slow_projection", TRUE);

  cursor = dex_await_object (gom_repository_query (repository, query), &error);
  g_assert_no_error (error);
  g_assert_cmpuint (gom_cursor_get_count (cursor), ==, 3);
  test_sqlite_next_id (cursor, 1);
  g_assert_true (dex_await_boolean (dex_future_with_timeout_msec (gom_cursor_next (cursor), 250),
                                    &error));
  g_assert_no_error (error);
  g_assert_cmpint (gom_cursor_get_column_int64 (cursor, 0), ==, 2);

  started = test_sqlite_expect_step (cursor);
  read = gom_cursor_next (cursor);
  test_sqlite_await_step (g_steal_pointer (&started));
  test_sqlite_await_timeout (g_steal_pointer (&read));

  test_sqlite_await_error (gom_cursor_exhaust (cursor), G_IO_ERROR, G_IO_ERROR_FAILED);

  session = dex_await_object (gom_repository_begin_session (repository), &error);
  g_assert_no_error (error);
  g_assert_nonnull (session);
  g_assert_true (dex_await (gom_session_rollback (session), &error));
  g_assert_no_error (error);
}

static void
test_relations_cursor_blob_heap_limit (void)
{
  g_auto(TestSqliteContext) context = { 0 };
  g_autoptr(GError) error = NULL;
  g_autoptr(GomRegistry) registry = NULL;
  g_autoptr(GomRepository) repository = NULL;
  g_autoptr(GomSession) session = NULL;
  g_autoptr(GomQuery) query = NULL;
  g_autoptr(GomCursor) cursor = NULL;
  g_auto(GValue) blob = G_VALUE_INIT;
  g_autoptr(GBytes) stored = NULL;
  sqlite3 *db = NULL;

  if (!test_sqlite_heap_limit_subprocess ())
    return;

  test_sqlite_init_with_sql (&context, "gom-cursor-blob-XXXXXX",
                             "CREATE TABLE ids (id INTEGER PRIMARY KEY, data BLOB);"
                             "INSERT INTO ids VALUES (1, NULL), (2, x'41'),"
                             "  (3, zeroblob(20971520)), (4, NULL), (5, NULL);"
                             "CREATE VIEW blobs AS SELECT id, CASE id"
                             "  WHEN 1 THEN zeroblob(67108864 + id)"
                             "  WHEN 4 THEN zeroblob(33554430)"
                             "  WHEN 5 THEN zeroblob(5)"
                             "  ELSE data END AS payload FROM ids;");

  registry = test_relations_create_registry ();
  repository = test_sqlite_context_create_repository (&context, registry, &error);
  g_assert_no_error (error);
  test_sqlite_limit_heap (context.driver);

  session = dex_await_object (gom_repository_begin_session (repository), &error);
  g_assert_no_error (error);
  test_sqlite_flush_author (repository, session);

  query = test_sqlite_relation_query ("blobs", FALSE);
  cursor = dex_await_object (gom_session_query (session, query), &error);
  g_assert_no_error (error);

  test_sqlite_next_id (cursor, 1);
  g_assert_false (gom_cursor_get_column (cursor, 1, &blob));
  g_assert_true (dex_await_boolean (gom_cursor_move_absolute (cursor, 0), &error));
  g_assert_no_error (error);
  g_assert_cmpint (gom_cursor_get_column_int64 (cursor, 0), ==, 1);
  test_sqlite_next_id (cursor, 2);
  g_assert_true (gom_cursor_get_column (cursor, 1, &blob));
  g_assert_true (G_VALUE_HOLDS (&blob, G_TYPE_BYTES));
  g_assert_cmpuint (g_bytes_get_size (g_value_get_boxed (&blob)), ==, 1);

  test_sqlite_next_id (cursor, 3);
  stored = gom_cursor_dup_column_bytes (cursor, 1);
  g_assert_nonnull (stored);
  g_assert_cmpstr (gom_cursor_get_column_string (cursor, 1), ==, "");

  test_sqlite_next_id (cursor, 4);

  test_sqlite_next_id (cursor, 5);
  g_value_unset (&blob);
  g_assert_true (gom_cursor_get_column (cursor, 1, &blob));
  g_assert_true (G_VALUE_HOLDS (&blob, G_TYPE_BYTES));
  {
    gsize length;
    const void *data = g_bytes_get_data (g_value_get_boxed (&blob), &length);

    g_assert_cmpmem (data, length, "\0\0\0\0\0", 5);
  }

  test_sqlite_expect_eof (cursor);
  g_assert_true (dex_await (gom_cursor_close (cursor), &error));
  g_assert_no_error (error);
  g_assert_cmpuint (g_bytes_get_size (stored), ==, 20 * 1024 * 1024);
  g_assert_true (dex_await (gom_session_commit (session), &error));
  g_assert_no_error (error);

  test_sqlite_open (context.db_path, &db);
  g_assert_cmpint (test_sqlite_query_int64 (db, "SELECT count(*) FROM authors"), ==, 1);
  test_sqlite_close (db);
}

static void
test_relations_cursor_text_heap_limit (void)
{
  g_auto(TestSqliteContext) context = { 0 };
  g_autoptr(GError) error = NULL;
  g_autoptr(GomRegistry) registry = NULL;
  g_autoptr(GomRepository) repository = NULL;
  g_autoptr(GomSession) session = NULL;
  g_autoptr(GomQuery) query = NULL;
  g_autoptr(GomCursor) cursor = NULL;
  sqlite3 *db = NULL;

  if (!test_sqlite_heap_limit_subprocess ())
    return;

  test_sqlite_init_with_sql (&context, "gom-cursor-text-XXXXXX",
                             "PRAGMA encoding = 'UTF-16LE';"
                             "CREATE TABLE texts (id INTEGER PRIMARY KEY, payload TEXT, raw BLOB);"
                             "INSERT INTO texts VALUES (1, printf('%.*c', 6291456, 'a'), x'610000D8');");

  registry = test_relations_create_registry ();
  repository = test_sqlite_context_create_repository (&context, registry, &error);
  g_assert_no_error (error);
  test_sqlite_limit_heap (context.driver);

  session = dex_await_object (gom_repository_begin_session (repository), &error);
  g_assert_no_error (error);
  test_sqlite_flush_author (repository, session);

  query = test_sqlite_relation_query ("texts", FALSE);
  cursor = dex_await_object (gom_session_query (session, query), &error);
  g_assert_no_error (error);

  test_sqlite_next_id (cursor, 1);
  g_assert_true (g_str_has_prefix (gom_cursor_get_column_string (cursor, 2), "a"));
  g_assert_null (gom_cursor_snapshot (cursor, &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_FAILED);
  g_clear_error (&error);
  test_sqlite_expect_eof (cursor);
  g_assert_true (dex_await (gom_cursor_close (cursor), &error));
  g_assert_no_error (error);
  g_assert_true (dex_await (gom_session_commit (session), &error));
  g_assert_no_error (error);

  test_sqlite_open (context.db_path, &db);
  g_assert_cmpint (test_sqlite_query_int64 (db, "SELECT count(*) FROM authors"), ==, 1);
  test_sqlite_close (db);
}

static void
test_relations_cursor_discriminator_heap_limit (void)
{
  g_auto(TestSqliteContext) context = { 0 };
  g_autoptr(GError) error = NULL;
  g_autoptr(GomRegistryBuilder) registry_builder = NULL;
  g_autoptr(GomRegistry) registry = NULL;
  g_autoptr(GomRepository) repository = NULL;
  g_autoptr(GomQueryBuilder) builder = NULL;
  g_autoptr(GomQuery) query = NULL;
  g_autoptr(GomCursor) cursor = NULL;
  g_autoptr(GListModel) authors = NULL;
  GomEntityClass *author_class;

  if (!test_sqlite_heap_limit_subprocess ())
    return;

  test_sqlite_init_with_sql (&context, "gom-cursor-discriminator-XXXXXX",
                             "PRAGMA encoding = 'UTF-16LE';"
                             "CREATE TABLE authors (id INTEGER PRIMARY KEY, name TEXT, type);"
                             "INSERT INTO authors VALUES (1, 'Base', NULL), (2, 'Guest', 7),"
                             " (3, 'Guest', x'3700'),"
                             " (4, 'Guest', '7' || char(0) || printf('%.*c', 6291456, 'a'));");

  author_class = g_type_class_ref (TEST_RELATION_AUTHOR_TYPE);
  gom_entity_class_set_discriminator_field (author_class, "type");
  gom_entity_class_set_discriminator_value (author_class, "base");

  registry_builder = gom_registry_builder_new ();
  gom_registry_builder_add_entity_type (registry_builder, TEST_RELATION_AUTHOR_TYPE);
  gom_registry_builder_add_entity_type (registry_builder, TEST_GUEST_AUTHOR_TYPE);
  registry = gom_registry_builder_build (registry_builder);
  g_type_class_unref (author_class);

  repository = test_sqlite_context_create_repository (&context, registry, &error);
  g_assert_no_error (error);
  builder = gom_query_builder_new ();
  gom_query_builder_set_target_entity_type (builder, TEST_RELATION_AUTHOR_TYPE);
  gom_query_builder_add_ordering (builder,
                                  gom_ordering_new (gom_field_expression_new ("id"),
                                                    GOM_SORT_ASCENDING));
  query = gom_query_builder_build (builder, &error);
  g_assert_no_error (error);

  cursor = dex_await_object (gom_repository_query (repository, query), &error);
  g_assert_no_error (error);
  authors = dex_await_object (gom_cursor_exhaust_to_list (cursor), &error);
  g_assert_no_error (error);
  g_assert_cmpuint (g_list_model_get_n_items (authors), ==, 4);

  for (guint i = 0; i < 4; i++)
    {
      g_autoptr(GomEntity) author = g_list_model_get_item (authors, i);
      GType type = i == 0 ? TEST_RELATION_AUTHOR_TYPE : TEST_GUEST_AUTHOR_TYPE;

      g_assert_true (G_OBJECT_TYPE (author) == type);
    }

  g_clear_object (&authors);
  g_clear_object (&cursor);
  test_sqlite_limit_heap (context.driver);

  cursor = dex_await_object (gom_repository_query (repository, query), &error);
  g_assert_no_error (error);
  authors = dex_await_object (gom_cursor_exhaust_to_list (cursor), &error);
  g_assert_null (authors);
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_FAILED);
  g_assert_true (g_str_has_prefix (error->message, "Failed to read cursor discriminator"));
  g_assert_cmpuint (gom_cursor_get_n_columns (cursor), ==, 0);
}

static void
test_relations_cursor_lock_timeout (void)
{
  g_auto(TestSqliteContext) context = { 0 };
  g_autoptr(GError) error = NULL;
  g_autoptr(GomRegistry) registry = test_relations_create_registry ();
  g_autoptr(GomRepository) repository = NULL;
  g_autoptr(GomSession) writer = NULL;
  g_autoptr(GomQuery) query = NULL;
  g_autoptr(GomCursor) cursor = NULL;
  g_autofree char *shared_uri = NULL;

  test_sqlite_init_with_sql (&context, "gom-cursor-lock-XXXXXX",
                             "CREATE TABLE authors (id INTEGER PRIMARY KEY, name TEXT NOT NULL);"
                             "INSERT INTO authors VALUES (1, 'Ada');");

  shared_uri = g_strconcat (context.db_uri, "?cache=shared", NULL);
  g_clear_object (&context.driver);
  context.driver = gom_driver_open (shared_uri, &error);
  g_assert_no_error (error);
  repository = test_sqlite_context_create_repository (&context, registry, &error);
  g_assert_no_error (error);

  query = test_sqlite_relation_query ("authors", FALSE);
  cursor = dex_await_object (gom_repository_query (repository, query), &error);
  g_assert_no_error (error);

  writer = dex_await_object (gom_repository_begin_session (repository), &error);
  g_assert_no_error (error);
  test_sqlite_flush_author (repository, writer);

  test_sqlite_await_error (gom_cursor_next (cursor), GOM_ERROR, GOM_ERROR_BUSY_TIMEOUT);
  g_assert_true (dex_await (gom_session_rollback (writer), &error));
  g_assert_no_error (error);

  test_sqlite_next_id (cursor, 1);
  test_sqlite_expect_eof (cursor);
  g_assert_true (dex_await (gom_cursor_close (cursor), &error));
  g_assert_no_error (error);
}

static void
test_relations_cursor_utf16_blob (void)
{
  static const char * const sql[] = {
    "PRAGMA encoding = 'UTF-16LE'; CREATE VIEW blobs AS SELECT x'6100000000D8' AS data;",
    "PRAGMA encoding = 'UTF-16BE'; CREATE VIEW blobs AS SELECT x'00610000D800' AS data;",
  };
  g_autoptr(GomRegistry) registry = test_relations_create_registry ();

  for (guint i = 0; i < G_N_ELEMENTS (sql); i++)
    {
      g_auto(TestSqliteContext) context = { 0 };
      g_autoptr(GError) error = NULL;
      g_autoptr(GomRepository) repository = NULL;
      g_autoptr(GomQuery) query = NULL;
      g_autoptr(GomCursor) cursor = NULL;
      g_autoptr(GBytes) bytes = NULL;

      test_sqlite_init_with_sql (&context, "gom-cursor-utf16-XXXXXX", sql[i]);

      repository = test_sqlite_context_create_repository (&context, registry, &error);
      g_assert_no_error (error);
      query = test_sqlite_relation_query ("blobs", FALSE);
      cursor = dex_await_object (gom_repository_query (repository, query), &error);
      g_assert_no_error (error);

      g_assert_true (dex_await_boolean (gom_cursor_next (cursor), &error));
      g_assert_no_error (error);
      g_assert_cmpstr (gom_cursor_get_column_string (cursor, 0), ==, "a");
      bytes = gom_cursor_dup_column_bytes (cursor, 0);
      g_assert_nonnull (bytes);
      g_assert_cmpuint (g_bytes_get_size (bytes), ==, 6);
      g_assert_true (dex_await (gom_cursor_close (cursor), &error));
      g_assert_no_error (error);
    }
}

static void
test_relations_cursor_iteration (void)
{
  g_auto(TestSqliteContext) context = { 0 };
  g_autoptr(GError) error = NULL;
  g_autoptr(GomRegistry) registry = test_relations_create_registry ();
  g_autoptr(GomRepository) repository = NULL;
  g_autoptr(GomQuery) query = NULL;
  g_autoptr(GomCursor) cursor = NULL;
  g_autoptr(DexFuture) rewind = NULL;
  g_autoptr(DexFuture) next = NULL;

  test_sqlite_init_with_sql (&context, "gom-cursor-iteration-XXXXXX",
                             "CREATE VIEW numbers AS WITH RECURSIVE seq(n) AS ("
                             " VALUES(1) UNION ALL SELECT n+1 FROM seq WHERE n<1000"
                             ") SELECT n, n*2 AS twice FROM seq;"
                             "CREATE VIEW broken AS SELECT 1 AS n UNION ALL SELECT 2"
                             " UNION ALL SELECT 3 UNION ALL SELECT abs(-9223372036854775808);");

  repository = test_sqlite_context_create_repository (&context, registry, &error);
  g_assert_no_error (error);
  query = test_sqlite_relation_query ("numbers", FALSE);
  cursor = dex_await_object (gom_repository_query (repository, query), &error);
  g_assert_no_error (error);

  for (int i = 1; i <= 1000; i++)
    {
      test_sqlite_next_id (cursor, i);
      g_assert_cmpint (gom_cursor_get_column_int64 (cursor, 1), ==, i * 2);
    }

  for (int i = 0; i < 2; i++)
    {
      test_sqlite_expect_eof (cursor);
    }

  g_assert_true (dex_await_boolean (gom_cursor_move_relative (cursor, -1), &error));
  g_assert_no_error (error);
  g_assert_cmpint (gom_cursor_get_column_int64 (cursor, 0), ==, 1000);
  g_assert_true (dex_await_boolean (gom_cursor_move_absolute (cursor, 10), &error));
  g_assert_no_error (error);
  g_assert_true (dex_await_boolean (gom_cursor_next (cursor), &error));
  g_assert_no_error (error);
  g_assert_true (dex_await_boolean (gom_cursor_move_relative (cursor, 2), &error));
  g_assert_no_error (error);
  g_assert_cmpint (gom_cursor_get_column_int64 (cursor, 0), ==, 14);
  g_assert_true (dex_await_boolean (gom_cursor_next (cursor), &error));
  g_assert_no_error (error);

  rewind = gom_cursor_rewind (cursor);
  next = gom_cursor_next (cursor);
  g_assert_true (dex_await (g_steal_pointer (&rewind), &error));
  g_assert_no_error (error);
  g_assert_true (dex_await_boolean (g_steal_pointer (&next), &error));
  g_assert_no_error (error);
  g_assert_cmpint (gom_cursor_get_column_int64 (cursor, 0), ==, 1);
  g_assert_true (dex_await (gom_cursor_close (cursor), &error));
  g_assert_no_error (error);
  g_clear_object (&cursor);
  g_clear_object (&query);

  query = test_sqlite_relation_query ("broken", FALSE);
  cursor = dex_await_object (gom_repository_query (repository, query), &error);
  g_assert_no_error (error);
  for (int i = 1; i <= 3; i++)
    {
      test_sqlite_next_id (cursor, i);
    }
  test_sqlite_await_error (gom_cursor_next (cursor), G_IO_ERROR, G_IO_ERROR_FAILED);
  g_assert_false (dex_await (gom_cursor_exhaust (cursor), &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_FAILED);
}

static void
test_list_item_loading_changed (GomEntityListItem  *item,
                                GParamSpec         *pspec,
                                GomEntityListModel *model)
{
  g_autoptr(GomEntityListItem) other = g_list_model_get_item (G_LIST_MODEL (model), 1);

  g_assert_nonnull (other);
  g_assert_false (gom_entity_list_item_get_loading (other));
}

static void
test_relations_entity_list_model_cancel (void)
{
  g_auto(TestSqliteContext) context = { 0 };
  g_autoptr(GError) error = NULL;
  g_autoptr(GomRegistry) registry = test_relations_create_registry ();
  g_autoptr(GomRepository) repository = NULL;
  g_autoptr(GomQueryBuilder) builder = gom_query_builder_new ();
  g_autoptr(GomQuery) query = NULL;
  g_autoptr(GomEntityListModel) model = NULL;
  g_autoptr(GomEntityListItem) item = NULL;
  g_autoptr(DexTaskGroup) group = dex_task_group_new (DEX_TASK_GROUP_FLAGS_NONE);
  g_autoptr(DexFuture) future = NULL;

  test_sqlite_init_with_sql (&context, "gom-list-cancel-XXXXXX",
                             "CREATE TABLE books (id INTEGER PRIMARY KEY, author_id INTEGER, title TEXT);"
                             "INSERT INTO books VALUES (1, 1, 'First'), (2, 1, 'Second');");

  repository = test_sqlite_context_create_repository (&context, registry, &error);
  g_assert_no_error (error);
  gom_query_builder_set_target_entity_type (builder, TEST_RELATION_BOOK_TYPE);
  query = gom_query_builder_build (builder, &error);
  g_assert_no_error (error);

  future = gom_repository_list_query (repository, query);
  g_assert_true (dex_task_group_add (group, dex_ref (future)));
  dex_task_group_cancel (group);
  g_assert_false (dex_await (g_steal_pointer (&future), &error));
  g_assert_nonnull (error);
  g_clear_error (&error);

  model = g_object_new (GOM_TYPE_ENTITY_LIST_MODEL,
                        "repository", repository,
                        "query", query,
                        NULL);
  g_assert_true (gom_entity_list_model_get_loading (model));
  g_assert_true (dex_await (gom_entity_list_model_reload (model), &error));
  g_assert_no_error (error);
  g_assert_cmpuint (g_list_model_get_n_items (G_LIST_MODEL (model)), ==, 2);
  g_clear_object (&model);

  model = dex_await_object (gom_repository_list_query (repository, query), &error);
  g_assert_no_error (error);
  g_assert_cmpuint (g_list_model_get_n_items (G_LIST_MODEL (model)), ==, 2);
  item = g_list_model_get_item (G_LIST_MODEL (model), 0);
  g_signal_connect_object (item,
                           "notify::loading",
                           G_CALLBACK (test_list_item_loading_changed),
                           model,
                           0);
  future = gom_entity_list_model_load_page (model, 0);
  gom_entity_list_model_cancel (model);
  gom_entity_list_model_cancel (model);
  g_assert_false (gom_entity_list_item_get_loading (item));
  g_assert_false (dex_await (g_steal_pointer (&future), &error));
  g_assert_nonnull (error);
  g_clear_error (&error);

  test_sqlite_await_error (gom_entity_list_model_reload (model), G_IO_ERROR, G_IO_ERROR_CANCELLED);
  test_sqlite_await_error (gom_entity_list_model_load_page (model, 0), G_IO_ERROR, G_IO_ERROR_CANCELLED);

  g_clear_object (&model);
  model = dex_await_object (gom_repository_list_query (repository, query), &error);
  g_assert_no_error (error);
  future = gom_entity_list_model_reload (model);
  gom_entity_list_model_cancel (model);
  g_assert_false (dex_await (g_steal_pointer (&future), &error));
  g_assert_nonnull (error);
  g_assert_false (gom_entity_list_model_get_loading (model));
}

static void
test_relations_entity_list_model_lazy_loading (void)
{
  g_autoptr(GError) error = NULL;
  g_autoptr(GomRegistry) registry = NULL;
  g_autoptr(GomRepository) repository = NULL;
  g_autoptr(GomSession) session = NULL;
  g_autoptr(GomQueryBuilder) builder = NULL;
  g_autoptr(GomQuery) query = NULL;
  g_autoptr(DexFuture) future = NULL;
  g_autoptr(GomEntityListModel) model = NULL;
  g_autoptr(GomEntityListItem) first = NULL;
  g_autoptr(GomEntityListItem) second = NULL;
  g_auto(TestSqliteContext) context = { 0 };
  sqlite3 *db = NULL;

  g_assert_true (test_sqlite_context_init (&context, "gom-relations-entity-list-lazy-XXXXXX", &error));

  test_sqlite_open (context.db_path, &db);
  test_sqlite_exec_ok (db,
                       "CREATE TABLE authors ("
                       "  id INTEGER PRIMARY KEY,"
                       "  name TEXT NOT NULL"
                       ");"
                       "CREATE TABLE books ("
                       "  id INTEGER PRIMARY KEY,"
                       "  author_id INTEGER NOT NULL,"
                       "  title TEXT NOT NULL"
                       ");"
                       "INSERT INTO authors (id, name) VALUES (1, 'Ada');"
                       "INSERT INTO books (id, author_id, title) VALUES "
                       "  (10, 1, 'First'),"
                       "  (11, 1, 'Second');");
  test_sqlite_close (db);

  registry = test_relations_create_registry ();
  repository = test_sqlite_context_create_repository (&context, registry, &error);
  g_assert_no_error (error);

  session = dex_await_object (gom_repository_begin_session (repository), &error);
  g_assert_no_error (error);
  g_assert_nonnull (session);

  builder = gom_query_builder_new ();
  gom_query_builder_set_target_entity_type (builder, TEST_RELATION_BOOK_TYPE);
  gom_query_builder_set_limit (builder, 1);
  gom_query_builder_add_ordering (builder, gom_ordering_new (gom_field_expression_new ("id"), GOM_SORT_ASCENDING));
  query = gom_query_builder_build (builder, &error);
  g_assert_no_error (error);
  g_assert_nonnull (query);

  future = gom_session_list_query (session, query);
  model = dex_await_object (g_steal_pointer (&future), &error);
  g_assert_no_error (error);
  g_assert_nonnull (model);

  dex_await (gom_entity_list_model_reload (model), &error);
  g_assert_no_error (error);
  g_assert_cmpuint (g_list_model_get_n_items (G_LIST_MODEL (model)), ==, 1);

  first = g_list_model_get_item (G_LIST_MODEL (model), 0);
  second = g_list_model_get_item (G_LIST_MODEL (model), 0);
  g_assert_nonnull (first);
  g_assert_true (first == second);
  g_assert_cmpuint (gom_entity_list_item_get_position (first), ==, 0);

  g_assert_true (dex_await (gom_entity_list_model_load_page (model, 0), &error));
  g_assert_no_error (error);

  g_assert_nonnull (gom_entity_list_item_dup_item (first));
  g_assert_false (gom_entity_list_item_get_loading (first));

}

static void
test_relations_entity_list_model_refreshes_snapshot (void)
{
  g_autoptr(GError) error = NULL;
  g_autoptr(GomRegistry) registry = NULL;
  g_autoptr(GomRepository) repository = NULL;
  g_autoptr(GomSession) session = NULL;
  g_autoptr(GomQueryBuilder) builder = NULL;
  g_autoptr(GomQuery) query = NULL;
  g_autoptr(DexFuture) future = NULL;
  g_autoptr(GomEntityListModel) model = NULL;
  g_autoptr(GomEntityListItem) first = NULL;
  g_autoptr(GomEntityListItem) second = NULL;
  g_autoptr(GomEntityListItem) refreshed_first = NULL;
  g_autoptr(GomEntity) deleted_book = NULL;
  g_auto(TestSqliteContext) context = { 0 };
  sqlite3 *db = NULL;

  g_assert_true (test_sqlite_context_init (&context, "gom-relations-entity-list-refresh-XXXXXX", &error));

  test_sqlite_open (context.db_path, &db);
  test_sqlite_exec_ok (db,
                       "CREATE TABLE authors ("
                       "  id INTEGER PRIMARY KEY,"
                       "  name TEXT NOT NULL"
                       ");"
                       "CREATE TABLE books ("
                       "  id INTEGER PRIMARY KEY,"
                       "  author_id INTEGER NOT NULL,"
                       "  title TEXT NOT NULL"
                       ");"
                       "INSERT INTO authors (id, name) VALUES (1, 'Ada');"
                       "INSERT INTO books (id, author_id, title) VALUES "
                       "  (10, 1, 'First'),"
                       "  (11, 1, 'Second');");
  test_sqlite_close (db);

  registry = test_relations_create_registry ();
  repository = test_sqlite_context_create_repository (&context, registry, &error);
  g_assert_no_error (error);

  session = dex_await_object (gom_repository_begin_session (repository), &error);
  g_assert_no_error (error);
  g_assert_nonnull (session);

  builder = gom_query_builder_new ();
  gom_query_builder_set_target_entity_type (builder, TEST_RELATION_BOOK_TYPE);
  gom_query_builder_add_ordering (builder, gom_ordering_new (gom_field_expression_new ("id"), GOM_SORT_ASCENDING));
  query = gom_query_builder_build (builder, &error);
  g_assert_no_error (error);
  g_assert_nonnull (query);

  future = gom_session_list_query (session, query);
  model = dex_await_object (g_steal_pointer (&future), &error);
  g_assert_no_error (error);
  g_assert_nonnull (model);

  dex_await (gom_entity_list_model_reload (model), &error);
  g_assert_no_error (error);
  g_assert_cmpuint (g_list_model_get_n_items (G_LIST_MODEL (model)), ==, 2);

  first = g_list_model_get_item (G_LIST_MODEL (model), 0);
  g_assert_nonnull (first);
  g_assert_true (dex_await (gom_entity_list_model_load_page (model, 0), &error));
  g_assert_no_error (error);
  g_assert_nonnull (gom_entity_list_item_dup_item (first));

  second = g_list_model_get_item (G_LIST_MODEL (model), 1);
  g_assert_nonnull (second);
  deleted_book = gom_entity_list_item_dup_item (second);
  g_assert_true (dex_await (gom_entity_list_model_load_page (model, 1), &error));
  g_assert_no_error (error);
  deleted_book = gom_entity_list_item_dup_item (second);
  g_assert_nonnull (deleted_book);

  g_assert_true (dex_await (gom_entity_delete (deleted_book), &error));
  g_assert_no_error (error);
  g_assert_true (dex_await (gom_session_flush (session), &error));
  g_assert_no_error (error);
  dex_await (gom_entity_list_model_refresh (model), &error);
  g_assert_no_error (error);
  g_assert_cmpuint (g_list_model_get_n_items (G_LIST_MODEL (model)), ==, 1);

  refreshed_first = g_list_model_get_item (G_LIST_MODEL (model), 0);
  g_assert_nonnull (refreshed_first);
  g_assert_true (first != refreshed_first);

}

static void
test_relations_entity_list_model_wrapper_outlives_model (void)
{
  g_autoptr(GError) error = NULL;
  g_autoptr(GomRegistry) registry = NULL;
  g_autoptr(GomRepository) repository = NULL;
  g_autoptr(GomSession) session = NULL;
  g_autoptr(GomQueryBuilder) builder = NULL;
  g_autoptr(GomQuery) query = NULL;
  g_autoptr(DexFuture) future = NULL;
  g_autoptr(GomEntityListModel) model = NULL;
  g_autoptr(GomEntityListItem) wrapper = NULL;
  g_auto(TestSqliteContext) context = { 0 };
  sqlite3 *db = NULL;

  g_assert_true (test_sqlite_context_init (&context, "gom-relations-entity-list-wrapper-XXXXXX", &error));

  test_sqlite_open (context.db_path, &db);
  test_sqlite_exec_ok (db,
                       "CREATE TABLE authors ("
                       "  id INTEGER PRIMARY KEY,"
                       "  name TEXT NOT NULL"
                       ");"
                       "CREATE TABLE books ("
                       "  id INTEGER PRIMARY KEY,"
                       "  author_id INTEGER NOT NULL,"
                       "  title TEXT NOT NULL"
                       ");"
                       "INSERT INTO authors (id, name) VALUES (1, 'Ada');"
                       "INSERT INTO books (id, author_id, title) VALUES (10, 1, 'First');");
  test_sqlite_close (db);

  registry = test_relations_create_registry ();
  repository = test_sqlite_context_create_repository (&context, registry, &error);
  g_assert_no_error (error);

  session = dex_await_object (gom_repository_begin_session (repository), &error);
  g_assert_no_error (error);
  g_assert_nonnull (session);

  builder = gom_query_builder_new ();
  gom_query_builder_set_target_entity_type (builder, TEST_RELATION_BOOK_TYPE);
  query = gom_query_builder_build (builder, &error);
  g_assert_no_error (error);
  g_assert_nonnull (query);

  future = gom_session_list_query (session, query);
  model = dex_await_object (g_steal_pointer (&future), &error);
  g_assert_no_error (error);
  g_assert_nonnull (model);

  dex_await (gom_entity_list_model_reload (model), &error);
  g_assert_no_error (error);
  wrapper = g_list_model_get_item (G_LIST_MODEL (model), 0);
  g_assert_nonnull (wrapper);
  g_assert_true (dex_await (gom_entity_list_model_load_page (model, 0), &error));
  g_assert_no_error (error);
  g_assert_nonnull (gom_entity_list_item_dup_item (wrapper));

  g_clear_object (&model);
  g_assert_nonnull (gom_entity_list_item_dup_item (wrapper));

}

static void
test_relations_delete_join_table_book (void)
{
  g_autoptr(GError) error = NULL;
  g_autoptr(GomRegistry) registry = NULL;
  g_autoptr(GomRepository) repository = NULL;
  g_autoptr(GObject) books = NULL;
  g_autoptr(GomEntity) book = NULL;
  g_auto(TestSqliteContext) context = { 0 };
  sqlite3 *db = NULL;

  g_assert_true (test_sqlite_context_init (&context, "gom-relations-delete-join-book-XXXXXX", &error));

  test_sqlite_open (context.db_path, &db);
  test_sqlite_exec_ok (db,
                       "CREATE TABLE authors ("
                       "  id INTEGER PRIMARY KEY,"
                       "  name TEXT NOT NULL"
                       ");"
                       "CREATE TABLE books ("
                       "  id INTEGER PRIMARY KEY,"
                       "  author_id INTEGER NOT NULL,"
                       "  title TEXT NOT NULL"
                       ");"
                       "CREATE TABLE tags ("
                       "  id INTEGER PRIMARY KEY,"
                       "  name TEXT NOT NULL"
                       ");"
                       "CREATE TABLE book_tags ("
                       "  book_id INTEGER NOT NULL,"
                       "  tag_id INTEGER NOT NULL"
                       ");"
                       "INSERT INTO authors (id, name) VALUES (1, 'Ada');"
                       "INSERT INTO books (id, author_id, title) VALUES (10, 1, 'First');"
                       "INSERT INTO tags (id, name) VALUES (100, 'gtk'), (101, 'sqlite');"
                       "INSERT INTO book_tags (book_id, tag_id) VALUES (10, 100), (10, 101);");
  test_sqlite_close (db);

  registry = test_relations_create_registry ();
  repository = test_sqlite_context_create_repository (&context, registry, &error);
  g_assert_no_error (error);

  books = dex_await_object (gom_repository_list_entities (repository,
                                                          TEST_RELATION_BOOK_TYPE,
                                                          gom_binary_expression_new_equal (gom_field_expression_new ("id"), gom_literal_expression_new_int64 (10)),
                                                          NULL),
                            &error);
  g_assert_no_error (error);
  g_assert_nonnull (books);
  book = g_list_model_get_item (G_LIST_MODEL (books), 0);
  g_assert_nonnull (book);

  if (!dex_await (gom_entity_delete (book), &error))
    g_error ("Join-table delete failed: %s", error->message);
  g_assert_no_error (error);

  test_sqlite_open (context.db_path, &db);
  g_assert_cmpint (test_sqlite_query_int64 (db, "SELECT COUNT(*) FROM book_tags"), ==, 0);
  g_assert_cmpint (test_sqlite_query_int64 (db, "SELECT COUNT(*) FROM books"), ==, 0);
  g_assert_cmpint (test_sqlite_query_int64 (db, "SELECT COUNT(*) FROM tags"), ==, 2);
  test_sqlite_close (db);

}

static void
test_relations_delete_join_table_tag (void)
{
  g_autoptr(GError) error = NULL;
  g_autoptr(GomRegistry) registry = NULL;
  g_autoptr(GomRepository) repository = NULL;
  g_autoptr(GObject) tags = NULL;
  g_autoptr(GomEntity) tag = NULL;
  g_auto(TestSqliteContext) context = { 0 };
  sqlite3 *db = NULL;

  g_assert_true (test_sqlite_context_init (&context, "gom-relations-delete-join-tag-XXXXXX", &error));

  test_sqlite_open (context.db_path, &db);
  test_sqlite_exec_ok (db,
                       "CREATE TABLE authors ("
                       "  id INTEGER PRIMARY KEY,"
                       "  name TEXT NOT NULL"
                       ");"
                       "CREATE TABLE books ("
                       "  id INTEGER PRIMARY KEY,"
                       "  author_id INTEGER NOT NULL,"
                       "  title TEXT NOT NULL"
                       ");"
                       "CREATE TABLE tags ("
                       "  id INTEGER PRIMARY KEY,"
                       "  name TEXT NOT NULL"
                       ");"
                       "CREATE TABLE book_tags ("
                       "  book_id INTEGER NOT NULL,"
                       "  tag_id INTEGER NOT NULL"
                       ");"
                       "INSERT INTO authors (id, name) VALUES (1, 'Ada');"
                       "INSERT INTO books (id, author_id, title) VALUES (10, 1, 'First');"
                       "INSERT INTO tags (id, name) VALUES (100, 'gtk'), (101, 'sqlite');"
                       "INSERT INTO book_tags (book_id, tag_id) VALUES (10, 100), (10, 101);");
  test_sqlite_close (db);

  registry = test_relations_create_registry ();
  repository = test_sqlite_context_create_repository (&context, registry, &error);
  g_assert_no_error (error);

  tags = dex_await_object (gom_repository_list_entities (repository,
                                                         TEST_RELATION_TAG_TYPE,
                                                         gom_binary_expression_new_equal (gom_field_expression_new ("id"), gom_literal_expression_new_int64 (100)),
                                                         NULL),
                           &error);
  g_assert_no_error (error);
  g_assert_nonnull (tags);
  tag = g_list_model_get_item (G_LIST_MODEL (tags), 0);
  g_assert_nonnull (tag);

  if (!dex_await (gom_entity_delete (tag), &error))
    g_error ("Join-table delete failed: %s", error->message);
  g_assert_no_error (error);

  test_sqlite_open (context.db_path, &db);
  g_assert_cmpint (test_sqlite_query_int64 (db, "SELECT COUNT(*) FROM book_tags"), ==, 1);
  g_assert_cmpint (test_sqlite_query_int64 (db, "SELECT COUNT(*) FROM tags"), ==, 1);
  g_assert_cmpint (test_sqlite_query_int64 (db, "SELECT COUNT(*) FROM books"), ==, 1);
  test_sqlite_close (db);

}

int
main (int   argc,
      char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  _g_test_add_func ("/Gom/Sqlite/relations-load", test_relations_repository_load);
  _g_test_add_func ("/Gom/Sqlite/relations-session-flush-relationship-change", test_relations_session_flush_relationship_change);
  _g_test_add_func ("/Gom/Sqlite/relations-query-model-refreshes-on-session-change", test_relations_query_model_refreshes_on_session_change);
  _g_test_add_func ("/Gom/Sqlite/entity-list-model/query-validation", test_relations_entity_list_model_query_validation);
  _g_test_add_func ("/Gom/Sqlite/cancel-read", test_relations_cancel_sqlite_read);
  _g_test_add_func ("/Gom/Sqlite/exhaust-cancelled-counted-cursor", test_relations_exhaust_cancelled_counted_cursor);
  _g_test_add_func ("/Gom/Sqlite/cursor-blob-heap-limit", test_relations_cursor_blob_heap_limit);
  _g_test_add_func ("/Gom/Sqlite/cursor-text-heap-limit", test_relations_cursor_text_heap_limit);
  _g_test_add_func ("/Gom/Sqlite/cursor-discriminator-heap-limit", test_relations_cursor_discriminator_heap_limit);
  _g_test_add_func ("/Gom/Sqlite/cursor-lock-timeout", test_relations_cursor_lock_timeout);
  _g_test_add_func ("/Gom/Sqlite/cursor-utf16-blob", test_relations_cursor_utf16_blob);
  _g_test_add_func ("/Gom/Sqlite/cursor-iteration", test_relations_cursor_iteration);
  _g_test_add_func ("/Gom/Sqlite/entity-list-model/cancel", test_relations_entity_list_model_cancel);
  _g_test_add_func ("/Gom/Sqlite/entity-list-model/lazy-loading", test_relations_entity_list_model_lazy_loading);
  _g_test_add_func ("/Gom/Sqlite/entity-list-model/refreshes-snapshot", test_relations_entity_list_model_refreshes_snapshot);
  _g_test_add_func ("/Gom/Sqlite/entity-list-model/wrapper-outlives-model", test_relations_entity_list_model_wrapper_outlives_model);
  _g_test_add_func ("/Gom/Sqlite/relations-delete-rule-nullify", test_relations_delete_rule_nullify);
  _g_test_add_func ("/Gom/Sqlite/relations-delete-rule-cascade", test_relations_delete_rule_cascade);
  _g_test_add_func ("/Gom/Sqlite/relations-delete-rule-deny", test_relations_delete_rule_deny);
  _g_test_add_func ("/Gom/Sqlite/relations-insert-missing-target", test_relations_insert_rejects_missing_foreign_key_target);
  _g_test_add_func ("/Gom/Sqlite/relations-update-missing-target", test_relations_update_rejects_missing_foreign_key_target);
  _g_test_add_func ("/Gom/Sqlite/relations-delete-join-table-book", test_relations_delete_join_table_book);
  _g_test_add_func ("/Gom/Sqlite/relations-delete-join-table-tag", test_relations_delete_join_table_tag);

  return g_test_run ();
}
