#pragma once

#include <gtk/gtk.h>

G_BEGIN_DECLS

#define FSEARCH_PROFILE_PREFERENCES_WIDGET_TYPE (fsearch_profile_preferences_widget_get_type())

G_DECLARE_FINAL_TYPE(FsearchProfilePreferencesWidget,
                     fsearch_profile_preferences_widget,
                     FSEARCH,
                     PROFILE_PREFERENCES_WIDGET,
                     GtkBox)

// profiles: GPtrArray of FsearchProfile*, not modified
FsearchProfilePreferencesWidget *
fsearch_profile_preferences_widget_new(GPtrArray *profiles);

// Returns a new GPtrArray of FsearchProfile* in the order shown in the list
GPtrArray *
fsearch_profile_preferences_widget_get_profiles(FsearchProfilePreferencesWidget *self);

G_END_DECLS
