#include "fsearch_profile.h"

#include <string.h>

typedef struct {
    // Folder rule: prefix without trailing '/', the root folder is stored as ""
    char *prefix;
    size_t prefix_len;
    // Glob rule (prefix is NULL then)
    GPatternSpec *glob;
} FsearchProfileRule;

struct FsearchProfile {
    char *name;
    char *color;
    GStrv includes;
    GStrv excludes;

    GArray *include_rules;
    GArray *exclude_rules;

    volatile int ref_count;
};

static void
rule_clear(FsearchProfileRule *rule) {
    g_clear_pointer(&rule->prefix, g_free);
    g_clear_pointer(&rule->glob, g_pattern_spec_free);
}

static char *
expand_home(const char *pattern) {
    if (pattern[0] == '~' && (pattern[1] == '\0' || pattern[1] == '/')) {
        return g_strconcat(g_get_home_dir(), pattern + 1, NULL);
    }
    return g_strdup(pattern);
}

static GArray *
rules_new(const char *const *patterns) {
    GArray *rules = g_array_new(FALSE, TRUE, sizeof(FsearchProfileRule));
    g_array_set_clear_func(rules, (GDestroyNotify)rule_clear);
    for (const char *const *p = patterns; p && *p; p++) {
        g_autofree char *stripped = g_strstrip(g_strdup(*p));
        if (stripped[0] == '\0') {
            continue;
        }
        g_autofree char *expanded = expand_home(stripped);

        FsearchProfileRule rule = {0};
        if (strpbrk(expanded, "*?")) {
            rule.glob = g_pattern_spec_new(expanded);
        }
        else {
            size_t len = strlen(expanded);
            while (len > 0 && expanded[len - 1] == '/') {
                expanded[--len] = '\0';
            }
            rule.prefix = g_steal_pointer(&expanded);
            rule.prefix_len = len;
        }
        g_array_append_val(rules, rule);
    }
    return rules;
}

static bool
rule_match(const FsearchProfileRule *rule, const char *path, size_t path_len) {
    if (rule->glob) {
        return g_pattern_spec_match(rule->glob, path_len, path, NULL);
    }
    if (path_len < rule->prefix_len || memcmp(path, rule->prefix, rule->prefix_len) != 0) {
        return false;
    }
    return path[rule->prefix_len] == '\0' || path[rule->prefix_len] == '/';
}

static bool
rules_match_any(GArray *rules, const char *path, size_t path_len) {
    for (guint i = 0; i < rules->len; i++) {
        if (rule_match(&g_array_index(rules, FsearchProfileRule, i), path, path_len)) {
            return true;
        }
    }
    return false;
}

static GStrv
strv_copy_non_empty(const char *const *strv) {
    g_autoptr(GStrvBuilder) builder = g_strv_builder_new();
    for (const char *const *p = strv; p && *p; p++) {
        g_autofree char *stripped = g_strstrip(g_strdup(*p));
        if (stripped[0] != '\0') {
            g_strv_builder_add(builder, stripped);
        }
    }
    return g_strv_builder_end(builder);
}

// seaborn's "muted" palette
static const char *default_colors[] = {
    "#4878D0", "#EE854A", "#6ACC64", "#D65F5F", "#956CB4", "#8C613C", "#DC7EC0", "#797979", "#D5BB67", "#82C6E2",
};

const char *
fsearch_profile_get_default_color(guint idx) {
    return default_colors[idx % G_N_ELEMENTS(default_colors)];
}

// Accepts "#RGB" / "#RRGGBB" (any case), normalizes to upper case "#RRGGBB"; NULL if invalid
static char *
normalize_color(const char *color) {
    if (!color || color[0] != '#') {
        return NULL;
    }
    const size_t len = strlen(color);
    if (len != 4 && len != 7) {
        return NULL;
    }
    for (size_t i = 1; i < len; i++) {
        if (!g_ascii_isxdigit(color[i])) {
            return NULL;
        }
    }
    if (len == 4) {
        return g_ascii_strup((char[]){'#', color[1], color[1], color[2], color[2], color[3], color[3], '\0'}, -1);
    }
    return g_ascii_strup(color, -1);
}

FsearchProfile *
fsearch_profile_new(const char *name,
                    const char *const *includes,
                    const char *const *excludes,
                    const char *color,
                    guint palette_idx) {
    FsearchProfile *profile = g_new0(FsearchProfile, 1);
    profile->name = g_strdup(name ? name : "");
    profile->color = normalize_color(color);
    if (!profile->color) {
        profile->color = g_strdup(fsearch_profile_get_default_color(palette_idx));
    }
    profile->includes = strv_copy_non_empty(includes);
    profile->excludes = strv_copy_non_empty(excludes);
    profile->include_rules = rules_new((const char *const *)profile->includes);
    profile->exclude_rules = rules_new((const char *const *)profile->excludes);
    profile->ref_count = 1;
    return profile;
}

static void
fsearch_profile_free(FsearchProfile *profile) {
    g_clear_pointer(&profile->name, g_free);
    g_clear_pointer(&profile->color, g_free);
    g_clear_pointer(&profile->includes, g_strfreev);
    g_clear_pointer(&profile->excludes, g_strfreev);
    g_clear_pointer(&profile->include_rules, g_array_unref);
    g_clear_pointer(&profile->exclude_rules, g_array_unref);
    g_free(profile);
}

FsearchProfile *
fsearch_profile_ref(FsearchProfile *profile) {
    if (!profile || g_atomic_int_get(&profile->ref_count) <= 0) {
        return NULL;
    }
    g_atomic_int_inc(&profile->ref_count);
    return profile;
}

void
fsearch_profile_unref(FsearchProfile *profile) {
    if (!profile || g_atomic_int_get(&profile->ref_count) <= 0) {
        return;
    }
    if (g_atomic_int_dec_and_test(&profile->ref_count)) {
        fsearch_profile_free(profile);
    }
}

const char *
fsearch_profile_get_name(FsearchProfile *profile) {
    g_return_val_if_fail(profile, NULL);
    return profile->name;
}

const char *
fsearch_profile_get_color(FsearchProfile *profile) {
    g_return_val_if_fail(profile, NULL);
    return profile->color;
}

const char *const *
fsearch_profile_get_includes(FsearchProfile *profile) {
    g_return_val_if_fail(profile, NULL);
    return (const char *const *)profile->includes;
}

const char *const *
fsearch_profile_get_excludes(FsearchProfile *profile) {
    g_return_val_if_fail(profile, NULL);
    return (const char *const *)profile->excludes;
}

bool
fsearch_profile_matches_everything(FsearchProfile *profile) {
    return !profile || (profile->include_rules->len == 0 && profile->exclude_rules->len == 0);
}

bool
fsearch_profile_match_path(FsearchProfile *profile, const char *path) {
    if (fsearch_profile_matches_everything(profile)) {
        return true;
    }
    if (!path) {
        return false;
    }
    const size_t path_len = strlen(path);
    if (profile->include_rules->len > 0 && !rules_match_any(profile->include_rules, path, path_len)) {
        return false;
    }
    return !rules_match_any(profile->exclude_rules, path, path_len);
}

bool
fsearch_profile_equal(FsearchProfile *p1, FsearchProfile *p2) {
    if (p1 == p2) {
        return true;
    }
    if (!p1 || !p2) {
        return false;
    }
    return g_strcmp0(p1->name, p2->name) == 0 && g_strcmp0(p1->color, p2->color) == 0
        && g_strv_equal((const char *const *)p1->includes, (const char *const *)p2->includes)
        && g_strv_equal((const char *const *)p1->excludes, (const char *const *)p2->excludes);
}

GPtrArray *
fsearch_profiles_new(void) {
    return g_ptr_array_new_with_free_func((GDestroyNotify)fsearch_profile_unref);
}

GPtrArray *
fsearch_profiles_copy(GPtrArray *profiles) {
    GPtrArray *copy = fsearch_profiles_new();
    for (guint i = 0; profiles && i < profiles->len; i++) {
        g_ptr_array_add(copy, fsearch_profile_ref(g_ptr_array_index(profiles, i)));
    }
    return copy;
}

bool
fsearch_profiles_equal(GPtrArray *p1, GPtrArray *p2) {
    const guint len1 = p1 ? p1->len : 0;
    const guint len2 = p2 ? p2->len : 0;
    if (len1 != len2) {
        return false;
    }
    for (guint i = 0; i < len1; i++) {
        if (!fsearch_profile_equal(g_ptr_array_index(p1, i), g_ptr_array_index(p2, i))) {
            return false;
        }
    }
    return true;
}
