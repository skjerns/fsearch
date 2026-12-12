// Fork: search profiles restrict the displayed results by path, on top of the normal query.

#include "fsearch_database_entry.h"
#include "fsearch_filter_manager.h"
#include "fsearch_profile.h"
#include "fsearch_query.h"
#include "fsearch_query_match_data.h"

#include <glib.h>

static void
test_profile_folder_rules(void) {
    const char *includes[] = {"/home/me/Nextcloud/", "/data", NULL};
    const char *excludes[] = {"/home/me/Nextcloud/.cache", NULL};
    g_autoptr(FsearchProfile) p = fsearch_profile_new("user", includes, excludes, NULL, 0);

    g_assert_false(fsearch_profile_matches_everything(p));
    g_assert_true(fsearch_profile_match_path(p, "/home/me/Nextcloud"));
    g_assert_true(fsearch_profile_match_path(p, "/home/me/Nextcloud/a/b.txt"));
    g_assert_true(fsearch_profile_match_path(p, "/data"));
    g_assert_true(fsearch_profile_match_path(p, "/data/x"));
    // Prefix of a name isn't a folder match
    g_assert_false(fsearch_profile_match_path(p, "/home/me/Nextcloud2/a"));
    g_assert_false(fsearch_profile_match_path(p, "/database"));
    g_assert_false(fsearch_profile_match_path(p, "/home/me/other"));
    // Excludes win over includes
    g_assert_false(fsearch_profile_match_path(p, "/home/me/Nextcloud/.cache"));
    g_assert_false(fsearch_profile_match_path(p, "/home/me/Nextcloud/.cache/x"));
    g_assert_true(fsearch_profile_match_path(p, "/home/me/Nextcloud/.cache2"));
}

static void
test_profile_exclude_only_and_globs(void) {
    const char *excludes[] = {"  ", "*/node_modules/*", "~/.cache", "/", NULL};
    g_autoptr(FsearchProfile) root_excluded = fsearch_profile_new("nothing", NULL, excludes, NULL, 0);
    // "/" excludes everything
    g_assert_false(fsearch_profile_match_path(root_excluded, "/etc/passwd"));

    const char *excludes_2[] = {"*/node_modules/*", "~/.cache", "*.tmp", NULL};
    g_autoptr(FsearchProfile) p = fsearch_profile_new("extended", NULL, excludes_2, NULL, 0);
    g_autofree char *home_cache_file = g_build_filename(g_get_home_dir(), ".cache", "vivaldi", "f", NULL);
    g_autofree char *home_file = g_build_filename(g_get_home_dir(), "notes.txt", NULL);

    g_assert_false(fsearch_profile_match_path(p, "/src/app/node_modules/lib/index.js"));
    g_assert_true(fsearch_profile_match_path(p, "/src/app/node_modules"));
    g_assert_false(fsearch_profile_match_path(p, home_cache_file));
    g_assert_false(fsearch_profile_match_path(p, "/x/y.tmp"));
    g_assert_true(fsearch_profile_match_path(p, home_file));

    // Empty / whitespace-only rules are dropped
    const char *blank[] = {"", "   ", NULL};
    g_autoptr(FsearchProfile) all = fsearch_profile_new("all", blank, blank, NULL, 0);
    g_assert_true(fsearch_profile_matches_everything(all));
    g_assert_null(fsearch_profile_get_includes(all)[0]);
    g_assert_true(fsearch_profile_match_path(all, "/anything"));
}

static void
test_profile_equal(void) {
    const char *a[] = {"/a", NULL};
    const char *b[] = {"/b", NULL};
    g_autoptr(GPtrArray) p1 = fsearch_profiles_new();
    g_autoptr(GPtrArray) p2 = fsearch_profiles_new();
    g_ptr_array_add(p1, fsearch_profile_new("x", a, NULL, NULL, 0));
    g_ptr_array_add(p2, fsearch_profile_new("x", a, NULL, NULL, 0));
    g_assert_true(fsearch_profiles_equal(p1, p2));

    g_autoptr(GPtrArray) p3 = fsearch_profiles_copy(p1);
    g_assert_true(fsearch_profiles_equal(p1, p3));

    g_ptr_array_add(p2, fsearch_profile_new("y", b, NULL, NULL, 0));
    g_assert_false(fsearch_profiles_equal(p1, p2));

    // NULL and an empty list are both "no profiles"
    g_autoptr(GPtrArray) empty = fsearch_profiles_new();
    g_assert_true(fsearch_profiles_equal(NULL, empty));
}

static void
test_profile_color(void) {
    g_autoptr(FsearchProfile) explicit_color = fsearch_profile_new("a", NULL, NULL, "#12abEF", 0);
    g_assert_cmpstr(fsearch_profile_get_color(explicit_color), ==, "#12ABEF");

    g_autoptr(FsearchProfile) short_color = fsearch_profile_new("b", NULL, NULL, "#1aF", 0);
    g_assert_cmpstr(fsearch_profile_get_color(short_color), ==, "#11AAFF");

    // Missing or invalid colors fall back to the default palette, by index
    g_autoptr(FsearchProfile) no_color = fsearch_profile_new("c", NULL, NULL, NULL, 1);
    g_assert_cmpstr(fsearch_profile_get_color(no_color), ==, fsearch_profile_get_default_color(1));
    g_autoptr(FsearchProfile) bad_color = fsearch_profile_new("d", NULL, NULL, "#12345G", 2);
    g_assert_cmpstr(fsearch_profile_get_color(bad_color), ==, fsearch_profile_get_default_color(2));
    g_assert_cmpstr(fsearch_profile_get_default_color(0), ==, fsearch_profile_get_default_color(10));

    // The color is part of the profile's identity (a change must be saved / applied)
    g_autoptr(FsearchProfile) other_color = fsearch_profile_new("a", NULL, NULL, "#000000", 0);
    g_assert_false(fsearch_profile_equal(explicit_color, other_color));
}

static bool
query_matches(FsearchQuery *query, FsearchDatabaseEntry *entry) {
    FsearchQueryMatchData *match_data = fsearch_query_match_data_new(NULL, NULL);
    fsearch_query_match_data_set_entry(match_data, entry);
    const bool result = fsearch_query_match(query, match_data);
    fsearch_query_match_data_free(match_data);
    return result;
}

static void
test_query_with_profile(void) {
    FsearchDatabaseEntry *root = db_entry_new(DATABASE_INDEX_PROPERTY_FLAG_NONE, "", NULL, DATABASE_ENTRY_TYPE_FOLDER);
    FsearchDatabaseEntry *home = db_entry_new(DATABASE_INDEX_PROPERTY_FLAG_NONE, "home", root, DATABASE_ENTRY_TYPE_FOLDER);
    FsearchDatabaseEntry *cloud =
        db_entry_new(DATABASE_INDEX_PROPERTY_FLAG_NONE, "Nextcloud", home, DATABASE_ENTRY_TYPE_FOLDER);
    FsearchDatabaseEntry *cache = db_entry_new(DATABASE_INDEX_PROPERTY_FLAG_NONE, ".cache", home, DATABASE_ENTRY_TYPE_FOLDER);
    FsearchDatabaseEntry *doc = db_entry_new(DATABASE_INDEX_PROPERTY_FLAG_NONE, "report.txt", cloud, DATABASE_ENTRY_TYPE_FILE);
    FsearchDatabaseEntry *junk = db_entry_new(DATABASE_INDEX_PROPERTY_FLAG_NONE, "report.txt", cache, DATABASE_ENTRY_TYPE_FILE);

    FsearchFilterManager *filters = fsearch_filter_manager_new_with_defaults();
    const char *includes[] = {"/home/Nextcloud", NULL};
    g_autoptr(FsearchProfile) user = fsearch_profile_new("user", includes, NULL, NULL, 0);
    g_autoptr(FsearchProfile) all = fsearch_profile_new("all", NULL, NULL, NULL, 0);

    g_autoptr(FsearchQuery) q_all = fsearch_query_new("report", NULL, filters, 0, "test");
    fsearch_query_set_profile(q_all, all);
    g_assert_null(q_all->profile);
    g_assert_true(query_matches(q_all, doc));
    g_assert_true(query_matches(q_all, junk));

    g_autoptr(FsearchQuery) q_user = fsearch_query_new("report", NULL, filters, 0, "test");
    fsearch_query_set_profile(q_user, user);
    g_assert_true(query_matches(q_user, doc));
    g_assert_false(query_matches(q_user, junk));

    // An empty query must not take the "match everything" shortcut when a profile restricts the results
    g_autoptr(FsearchQuery) q_empty = fsearch_query_new("", NULL, filters, 0, "test");
    g_assert_true(fsearch_query_matches_everything(q_empty));
    fsearch_query_set_profile(q_empty, user);
    g_assert_false(fsearch_query_matches_everything(q_empty));
    g_assert_true(query_matches(q_empty, cloud));
    g_assert_false(query_matches(q_empty, cache));

    fsearch_filter_manager_unref(filters);
    db_entry_free(junk);
    db_entry_free(doc);
    db_entry_free(cache);
    db_entry_free(cloud);
    db_entry_free(home);
    db_entry_free(root);
}

int
main(int argc, char **argv) {
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/FSearch/profile/folder_rules", test_profile_folder_rules);
    g_test_add_func("/FSearch/profile/exclude_only_and_globs", test_profile_exclude_only_and_globs);
    g_test_add_func("/FSearch/profile/equal", test_profile_equal);
    g_test_add_func("/FSearch/profile/color", test_profile_color);
    g_test_add_func("/FSearch/profile/query", test_query_with_profile);
    return g_test_run();
}
