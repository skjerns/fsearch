#pragma once

#include <glib.h>
#include <stdbool.h>

// A search profile restricts which results are *displayed*, without touching the index: every profile searches the
// same database, the profile is only an extra condition on the full path of each result.
//
// Each rule is one of
// - a folder (e.g. "~/Nextcloud" or "/home/me/.cache"): matches the folder itself and everything below it
// - a glob pattern, if it contains '*' or '?' (e.g. "*/node_modules/*"): matched against the full path, '*' also
//   matches '/'
// A leading "~" is expanded to the home directory.
//
// A result is shown if it matches at least one include rule (or there are no include rules) and no exclude rule.
typedef struct FsearchProfile FsearchProfile;

// color: CSS color of the profile's indicator (e.g. "#4878D0"); NULL or empty picks the default palette color for
// palette_idx (usually the profile's position in the list)
FsearchProfile *
fsearch_profile_new(const char *name,
                    const char *const *includes,
                    const char *const *excludes,
                    const char *color,
                    guint palette_idx);

FsearchProfile *
fsearch_profile_ref(FsearchProfile *profile);

void
fsearch_profile_unref(FsearchProfile *profile);

const char *
fsearch_profile_get_name(FsearchProfile *profile);

// "#RRGGBB"
const char *
fsearch_profile_get_color(FsearchProfile *profile);

// Default indicator colors (seaborn's "muted" palette), cycled by idx
const char *
fsearch_profile_get_default_color(guint idx);

// NULL terminated, as entered by the user (unexpanded)
const char *const *
fsearch_profile_get_includes(FsearchProfile *profile);

const char *const *
fsearch_profile_get_excludes(FsearchProfile *profile);

// true if the profile has no rules, i.e. it shows everything
bool
fsearch_profile_matches_everything(FsearchProfile *profile);

bool
fsearch_profile_match_path(FsearchProfile *profile, const char *path);

bool
fsearch_profile_equal(FsearchProfile *p1, FsearchProfile *p2);

// Helpers for arrays of profiles (GPtrArray with fsearch_profile_unref as free func)
GPtrArray *
fsearch_profiles_new(void);

GPtrArray *
fsearch_profiles_copy(GPtrArray *profiles);

bool
fsearch_profiles_equal(GPtrArray *p1, GPtrArray *p2);

G_DEFINE_AUTOPTR_CLEANUP_FUNC(FsearchProfile, fsearch_profile_unref)
