#include "fsearch_profile_preferences_widget.h"

#include "fsearch_profile.h"

#include <glib/gi18n.h>
#include <string.h>

struct _FsearchProfilePreferencesWidget {
    GtkBox parent_instance;

    GtkListStore *model;
    GtkTreeView *list;
    GtkTreeSelection *selection;

    GtkWidget *remove_button;
    GtkWidget *up_button;
    GtkWidget *down_button;

    GtkWidget *editor;
    GtkWidget *name_entry;
    GtkWidget *color_button;
    GtkTextBuffer *include_buffer;
    GtkTextBuffer *exclude_buffer;

    // Set while the editor is filled from the selected row, so the change handlers don't write back
    bool loading;
};

enum { COL_NAME, COL_INCLUDES, COL_EXCLUDES, COL_COLOR, NUM_COLS };

G_DEFINE_FINAL_TYPE(FsearchProfilePreferencesWidget, fsearch_profile_preferences_widget, GTK_TYPE_BOX)

static char *
join_lines(const char *const *strv) {
    return strv ? g_strjoinv("\n", (GStrv)strv) : g_strdup("");
}

static bool
get_selected(FsearchProfilePreferencesWidget *self, GtkTreeIter *iter) {
    return gtk_tree_selection_get_selected(self->selection, NULL, iter);
}

static void
update_sensitivity(FsearchProfilePreferencesWidget *self) {
    GtkTreeIter iter;
    const bool selected = get_selected(self, &iter);
    bool first = false;
    bool last = false;
    if (selected) {
        GtkTreePath *path = gtk_tree_model_get_path(GTK_TREE_MODEL(self->model), &iter);
        first = gtk_tree_path_get_indices(path)[0] == 0;
        gtk_tree_path_free(path);
        GtkTreeIter next = iter;
        last = !gtk_tree_model_iter_next(GTK_TREE_MODEL(self->model), &next);
    }
    gtk_widget_set_sensitive(self->remove_button, selected);
    gtk_widget_set_sensitive(self->up_button, selected && !first);
    gtk_widget_set_sensitive(self->down_button, selected && !last);
    gtk_widget_set_sensitive(self->editor, selected);
}

static void
on_selection_changed(GtkTreeSelection *selection, gpointer user_data) {
    FsearchProfilePreferencesWidget *self = user_data;
    GtkTreeIter iter;
    g_autofree char *name = NULL;
    g_autofree char *includes = NULL;
    g_autofree char *excludes = NULL;
    g_autofree char *color = NULL;
    if (get_selected(self, &iter)) {
        gtk_tree_model_get(GTK_TREE_MODEL(self->model),
                           &iter,
                           COL_NAME,
                           &name,
                           COL_INCLUDES,
                           &includes,
                           COL_EXCLUDES,
                           &excludes,
                           COL_COLOR,
                           &color,
                           -1);
    }
    self->loading = true;
    gtk_entry_set_text(GTK_ENTRY(self->name_entry), name ? name : "");
    GdkRGBA rgba = {0.5, 0.5, 0.5, 1.0};
    if (color) {
        gdk_rgba_parse(&rgba, color);
    }
    gtk_color_chooser_set_rgba(GTK_COLOR_CHOOSER(self->color_button), &rgba);
    gtk_text_buffer_set_text(self->include_buffer, includes ? includes : "", -1);
    gtk_text_buffer_set_text(self->exclude_buffer, excludes ? excludes : "", -1);
    self->loading = false;
    update_sensitivity(self);
}

static void
on_name_changed(GtkEditable *editable, gpointer user_data) {
    FsearchProfilePreferencesWidget *self = user_data;
    GtkTreeIter iter;
    if (self->loading || !get_selected(self, &iter)) {
        return;
    }
    gtk_list_store_set(self->model, &iter, COL_NAME, gtk_entry_get_text(GTK_ENTRY(self->name_entry)), -1);
}

static void
on_color_set(GtkColorButton *button, gpointer user_data) {
    FsearchProfilePreferencesWidget *self = user_data;
    GtkTreeIter iter;
    if (self->loading || !get_selected(self, &iter)) {
        return;
    }
    GdkRGBA rgba;
    gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(button), &rgba);
    g_autofree char *color = g_strdup_printf("#%02X%02X%02X",
                                             (guint)(rgba.red * 255 + 0.5),
                                             (guint)(rgba.green * 255 + 0.5),
                                             (guint)(rgba.blue * 255 + 0.5));
    gtk_list_store_set(self->model, &iter, COL_COLOR, color, -1);
}

static const char *
unused_default_color(FsearchProfilePreferencesWidget *self) {
    GtkTreeModel *model = GTK_TREE_MODEL(self->model);
    const guint n = (guint)gtk_tree_model_iter_n_children(model, NULL);
    // First palette color no profile uses yet, otherwise continue the cycle
    for (guint i = 0; i < 10; i++) {
        const char *candidate = fsearch_profile_get_default_color(i);
        bool used = false;
        GtkTreeIter iter;
        for (gboolean valid = gtk_tree_model_get_iter_first(model, &iter); valid && !used;
             valid = gtk_tree_model_iter_next(model, &iter)) {
            g_autofree char *c = NULL;
            gtk_tree_model_get(model, &iter, COL_COLOR, &c, -1);
            used = g_ascii_strcasecmp(c ? c : "", candidate) == 0;
        }
        if (!used) {
            return candidate;
        }
    }
    return fsearch_profile_get_default_color(n);
}

static void
on_buffer_changed(GtkTextBuffer *buffer, gpointer user_data) {
    FsearchProfilePreferencesWidget *self = user_data;
    GtkTreeIter iter;
    if (self->loading || !get_selected(self, &iter)) {
        return;
    }
    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(buffer, &start, &end);
    g_autofree char *text = gtk_text_buffer_get_text(buffer, &start, &end, FALSE);
    const int col = buffer == self->include_buffer ? COL_INCLUDES : COL_EXCLUDES;
    gtk_list_store_set(self->model, &iter, col, text, -1);
}

static bool
name_exists(FsearchProfilePreferencesWidget *self, const char *name) {
    GtkTreeModel *model = GTK_TREE_MODEL(self->model);
    GtkTreeIter iter;
    for (gboolean valid = gtk_tree_model_get_iter_first(model, &iter); valid;
         valid = gtk_tree_model_iter_next(model, &iter)) {
        g_autofree char *n = NULL;
        gtk_tree_model_get(model, &iter, COL_NAME, &n, -1);
        if (g_strcmp0(n, name) == 0) {
            return true;
        }
    }
    return false;
}

static void
on_add_clicked(GtkButton *button, gpointer user_data) {
    FsearchProfilePreferencesWidget *self = user_data;
    g_autofree char *name = NULL;
    for (int i = 1;; i++) {
        g_free(name);
        name = g_strdup_printf(_("Profile %d"), i);
        if (!name_exists(self, name)) {
            break;
        }
    }
    GtkTreeIter iter;
    gtk_list_store_insert_with_values(self->model,
                                      &iter,
                                      -1,
                                      COL_NAME,
                                      name,
                                      COL_INCLUDES,
                                      "",
                                      COL_EXCLUDES,
                                      "",
                                      COL_COLOR,
                                      unused_default_color(self),
                                      -1);
    gtk_tree_selection_select_iter(self->selection, &iter);
    gtk_widget_grab_focus(self->name_entry);
}

static void
on_remove_clicked(GtkButton *button, gpointer user_data) {
    FsearchProfilePreferencesWidget *self = user_data;
    GtkTreeIter iter;
    if (!get_selected(self, &iter)) {
        return;
    }
    GtkTreeIter next = iter;
    const bool has_next = gtk_tree_model_iter_next(GTK_TREE_MODEL(self->model), &next);
    GtkTreeIter prev = iter;
    const bool has_prev = gtk_tree_model_iter_previous(GTK_TREE_MODEL(self->model), &prev);
    gtk_list_store_remove(self->model, &iter);
    if (has_next) {
        // iter now points to the row after the removed one
        gtk_tree_selection_select_iter(self->selection, &iter);
    }
    else if (has_prev) {
        gtk_tree_selection_select_iter(self->selection, &prev);
    }
    on_selection_changed(self->selection, self);
}

static void
move_selected(FsearchProfilePreferencesWidget *self, bool up) {
    GtkTreeIter iter;
    if (!get_selected(self, &iter)) {
        return;
    }
    GtkTreeIter other = iter;
    const bool ok = up ? gtk_tree_model_iter_previous(GTK_TREE_MODEL(self->model), &other)
                       : gtk_tree_model_iter_next(GTK_TREE_MODEL(self->model), &other);
    if (ok) {
        gtk_list_store_swap(self->model, &iter, &other);
    }
    update_sensitivity(self);
}

static void
on_up_clicked(GtkButton *button, gpointer user_data) {
    move_selected(user_data, true);
}

static void
on_down_clicked(GtkButton *button, gpointer user_data) {
    move_selected(user_data, false);
}

static void
on_add_folder_clicked(GtkButton *button, gpointer user_data) {
    FsearchProfilePreferencesWidget *self = user_data;
    GtkTextBuffer *buffer = g_object_get_data(G_OBJECT(button), "buffer");
    GtkWindow *parent = GTK_WINDOW(gtk_widget_get_toplevel(GTK_WIDGET(self)));

    GtkFileChooserNative *chooser = gtk_file_chooser_native_new(_("Select folder"),
                                                                parent,
                                                                GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER,
                                                                _("_Select"),
                                                                _("_Cancel"));
    gtk_native_dialog_set_modal(GTK_NATIVE_DIALOG(chooser), TRUE);
    if (gtk_native_dialog_run(GTK_NATIVE_DIALOG(chooser)) == GTK_RESPONSE_ACCEPT) {
        g_autofree char *path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(chooser));
        if (path) {
            // Shorten the home folder to "~", it's expanded again when the profile is used
            const char *home = g_get_home_dir();
            const size_t home_len = strlen(home);
            g_autofree char *line = NULL;
            if (strncmp(path, home, home_len) == 0 && (path[home_len] == '/' || path[home_len] == '\0')) {
                line = g_strconcat("~", path + home_len, NULL);
            }
            else {
                line = g_strdup(path);
            }

            GtkTextIter end;
            gtk_text_buffer_get_end_iter(buffer, &end);
            if (!gtk_text_iter_is_start(&end) && gtk_text_iter_get_line_offset(&end) != 0) {
                gtk_text_buffer_insert(buffer, &end, "\n", -1);
            }
            gtk_text_buffer_insert(buffer, &end, line, -1);
        }
    }
    g_object_unref(chooser);
}

static GtkWidget *
create_rules_editor(FsearchProfilePreferencesWidget *self, const char *title, GtkTextBuffer **buffer_out) {
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);

    GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *label = gtk_label_new(title);
    gtk_label_set_xalign(GTK_LABEL(label), 0.0f);
    gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
    gtk_box_pack_start(GTK_BOX(header), label, TRUE, TRUE, 0);

    GtkWidget *add_folder = gtk_button_new_with_mnemonic(_("Add _Folder…"));
    gtk_box_pack_end(GTK_BOX(header), add_folder, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), header, FALSE, FALSE, 0);

    GtkWidget *text_view = gtk_text_view_new();
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(text_view), TRUE);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(text_view), 4);
    gtk_text_view_set_top_margin(GTK_TEXT_VIEW(text_view), 4);
    GtkWidget *scrolled = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(scrolled), GTK_SHADOW_IN);
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scrolled), 100);
    gtk_container_add(GTK_CONTAINER(scrolled), text_view);
    gtk_box_pack_start(GTK_BOX(box), scrolled, TRUE, TRUE, 0);

    GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(text_view));
    g_signal_connect(buffer, "changed", G_CALLBACK(on_buffer_changed), self);
    g_object_set_data(G_OBJECT(add_folder), "buffer", buffer);
    g_signal_connect(add_folder, "clicked", G_CALLBACK(on_add_folder_clicked), self);

    *buffer_out = buffer;
    return box;
}

static GtkWidget *
icon_button(const char *icon_name, const char *tooltip, GCallback callback, gpointer user_data) {
    GtkWidget *button = gtk_button_new_from_icon_name(icon_name, GTK_ICON_SIZE_BUTTON);
    gtk_widget_set_tooltip_text(button, tooltip);
    g_signal_connect(button, "clicked", callback, user_data);
    return button;
}

static void
fsearch_profile_preferences_widget_init(FsearchProfilePreferencesWidget *self) {
    gtk_orientable_set_orientation(GTK_ORIENTABLE(self), GTK_ORIENTATION_VERTICAL);
    gtk_box_set_spacing(GTK_BOX(self), 12);
    gtk_container_set_border_width(GTK_CONTAINER(self), 12);

    GtkWidget *intro = gtk_label_new(
        _("Profiles only change which results are shown, the index stays the same. Press Shift+Tab in the main "
          "window (or click the profile indicator next to the search field or in the status bar) to switch to the "
          "next profile. The first profile is the default one."));
    gtk_label_set_line_wrap(GTK_LABEL(intro), TRUE);
    gtk_label_set_xalign(GTK_LABEL(intro), 0.0f);
    gtk_label_set_max_width_chars(GTK_LABEL(intro), 60);
    gtk_box_pack_start(GTK_BOX(self), intro, FALSE, FALSE, 0);

    GtkWidget *content = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_box_pack_start(GTK_BOX(self), content, TRUE, TRUE, 0);

    // Profile list
    GtkWidget *list_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_pack_start(GTK_BOX(content), list_box, FALSE, TRUE, 0);

    self->model = gtk_list_store_new(NUM_COLS, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING);
    self->list = GTK_TREE_VIEW(gtk_tree_view_new_with_model(GTK_TREE_MODEL(self->model)));
    GtkTreeViewColumn *column = gtk_tree_view_column_new();
    gtk_tree_view_column_set_title(column, _("Profile"));
    // Color swatch in front of the name
    GtkCellRenderer *swatch = gtk_cell_renderer_text_new();
    g_object_set(swatch, "text", "\u25CF", NULL);
    gtk_tree_view_column_pack_start(column, swatch, FALSE);
    gtk_tree_view_column_add_attribute(column, swatch, "foreground", COL_COLOR);
    GtkCellRenderer *name_renderer = gtk_cell_renderer_text_new();
    gtk_tree_view_column_pack_start(column, name_renderer, TRUE);
    gtk_tree_view_column_add_attribute(column, name_renderer, "text", COL_NAME);
    gtk_tree_view_append_column(self->list, column);
    self->selection = gtk_tree_view_get_selection(self->list);
    gtk_tree_selection_set_mode(self->selection, GTK_SELECTION_BROWSE);
    g_signal_connect(self->selection, "changed", G_CALLBACK(on_selection_changed), self);

    GtkWidget *list_scrolled = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(list_scrolled), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(list_scrolled), GTK_SHADOW_IN);
    gtk_scrolled_window_set_min_content_width(GTK_SCROLLED_WINDOW(list_scrolled), 160);
    gtk_container_add(GTK_CONTAINER(list_scrolled), GTK_WIDGET(self->list));
    gtk_box_pack_start(GTK_BOX(list_box), list_scrolled, TRUE, TRUE, 0);

    GtkWidget *toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(toolbar), GTK_STYLE_CLASS_LINKED);
    gtk_widget_set_margin_top(toolbar, 6);
    gtk_box_pack_start(GTK_BOX(toolbar),
                       icon_button("list-add-symbolic", _("Add profile"), G_CALLBACK(on_add_clicked), self),
                       FALSE,
                       FALSE,
                       0);
    self->remove_button = icon_button("list-remove-symbolic", _("Remove profile"), G_CALLBACK(on_remove_clicked), self);
    gtk_box_pack_start(GTK_BOX(toolbar), self->remove_button, FALSE, FALSE, 0);
    self->up_button = icon_button("go-up-symbolic", _("Move up"), G_CALLBACK(on_up_clicked), self);
    gtk_box_pack_start(GTK_BOX(toolbar), self->up_button, FALSE, FALSE, 0);
    self->down_button = icon_button("go-down-symbolic", _("Move down"), G_CALLBACK(on_down_clicked), self);
    gtk_box_pack_start(GTK_BOX(toolbar), self->down_button, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(list_box), toolbar, FALSE, FALSE, 0);

    // Editor for the selected profile
    self->editor = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_box_pack_start(GTK_BOX(content), self->editor, TRUE, TRUE, 0);

    GtkWidget *name_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_box_pack_start(GTK_BOX(name_box), gtk_label_new_with_mnemonic(_("_Name")), FALSE, FALSE, 0);
    self->name_entry = gtk_entry_new();
    g_signal_connect(self->name_entry, "changed", G_CALLBACK(on_name_changed), self);
    gtk_box_pack_start(GTK_BOX(name_box), self->name_entry, TRUE, TRUE, 0);
    self->color_button = gtk_color_button_new();
    gtk_color_chooser_set_use_alpha(GTK_COLOR_CHOOSER(self->color_button), FALSE);
    gtk_color_button_set_title(GTK_COLOR_BUTTON(self->color_button), _("Profile color"));
    gtk_widget_set_tooltip_text(self->color_button, _("Color of the profile indicator"));
    g_signal_connect(self->color_button, "color-set", G_CALLBACK(on_color_set), self);
    gtk_box_pack_start(GTK_BOX(name_box), self->color_button, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(self->editor), name_box, FALSE, FALSE, 0);

    gtk_box_pack_start(
        GTK_BOX(self->editor),
        create_rules_editor(self,
                            _("Only show results in (one folder or pattern per line, empty = everywhere):"),
                            &self->include_buffer),
        TRUE,
        TRUE,
        0);
    gtk_box_pack_start(GTK_BOX(self->editor),
                       create_rules_editor(self, _("Hide results in:"), &self->exclude_buffer),
                       TRUE,
                       TRUE,
                       0);

    GtkWidget *help = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(help),
                         _("<small>A folder also covers everything inside it, <tt>~</tt> is your home folder. Lines "
                           "with <tt>*</tt> or <tt>?</tt> are patterns matched against the full path, e.g. "
                           "<tt>*/node_modules/*</tt> (<tt>*</tt> also matches <tt>/</tt>).</small>"));
    gtk_label_set_line_wrap(GTK_LABEL(help), TRUE);
    gtk_label_set_xalign(GTK_LABEL(help), 0.0f);
    gtk_label_set_max_width_chars(GTK_LABEL(help), 50);
    gtk_style_context_add_class(gtk_widget_get_style_context(help), GTK_STYLE_CLASS_DIM_LABEL);
    gtk_box_pack_start(GTK_BOX(self->editor), help, FALSE, FALSE, 0);

    gtk_widget_show_all(GTK_WIDGET(self));
}

static void
fsearch_profile_preferences_widget_dispose(GObject *object) {
    FsearchProfilePreferencesWidget *self = FSEARCH_PROFILE_PREFERENCES_WIDGET(object);
    g_clear_object(&self->model);
    G_OBJECT_CLASS(fsearch_profile_preferences_widget_parent_class)->dispose(object);
}

static void
fsearch_profile_preferences_widget_class_init(FsearchProfilePreferencesWidgetClass *klass) {
    G_OBJECT_CLASS(klass)->dispose = fsearch_profile_preferences_widget_dispose;
}

FsearchProfilePreferencesWidget *
fsearch_profile_preferences_widget_new(GPtrArray *profiles) {
    FsearchProfilePreferencesWidget *self = g_object_new(FSEARCH_PROFILE_PREFERENCES_WIDGET_TYPE, NULL);
    for (guint i = 0; profiles && i < profiles->len; i++) {
        FsearchProfile *profile = g_ptr_array_index(profiles, i);
        g_autofree char *includes = join_lines(fsearch_profile_get_includes(profile));
        g_autofree char *excludes = join_lines(fsearch_profile_get_excludes(profile));
        gtk_list_store_insert_with_values(self->model,
                                          NULL,
                                          -1,
                                          COL_NAME,
                                          fsearch_profile_get_name(profile),
                                          COL_INCLUDES,
                                          includes,
                                          COL_EXCLUDES,
                                          excludes,
                                          COL_COLOR,
                                          fsearch_profile_get_color(profile),
                                          -1);
    }
    GtkTreeIter first;
    if (gtk_tree_model_get_iter_first(GTK_TREE_MODEL(self->model), &first)) {
        gtk_tree_selection_select_iter(self->selection, &first);
    }
    on_selection_changed(self->selection, self);
    return self;
}

GPtrArray *
fsearch_profile_preferences_widget_get_profiles(FsearchProfilePreferencesWidget *self) {
    g_return_val_if_fail(FSEARCH_IS_PROFILE_PREFERENCES_WIDGET(self), NULL);

    GPtrArray *profiles = fsearch_profiles_new();
    g_autoptr(GHashTable) names = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);

    GtkTreeModel *model = GTK_TREE_MODEL(self->model);
    GtkTreeIter iter;
    for (gboolean valid = gtk_tree_model_get_iter_first(model, &iter); valid;
         valid = gtk_tree_model_iter_next(model, &iter)) {
        g_autofree char *name = NULL;
        g_autofree char *includes = NULL;
        g_autofree char *excludes = NULL;
        g_autofree char *color = NULL;
        gtk_tree_model_get(model,
                           &iter,
                           COL_NAME,
                           &name,
                           COL_INCLUDES,
                           &includes,
                           COL_EXCLUDES,
                           &excludes,
                           COL_COLOR,
                           &color,
                           -1);

        // The window remembers the active profile by name, so names must be non-empty and unique
        g_autofree char *base_name = g_strstrip(g_strdup(name ? name : ""));
        if (base_name[0] == '\0') {
            g_free(base_name);
            base_name = g_strdup_printf(_("Profile %u"), profiles->len + 1);
        }
        g_autofree char *unique_name = g_strdup(base_name);
        for (int i = 2; g_hash_table_contains(names, unique_name); i++) {
            g_free(unique_name);
            unique_name = g_strdup_printf("%s (%d)", base_name, i);
        }
        g_hash_table_add(names, g_strdup(unique_name));

        g_auto(GStrv) include_lines = g_strsplit(includes ? includes : "", "\n", -1);
        g_auto(GStrv) exclude_lines = g_strsplit(excludes ? excludes : "", "\n", -1);
        g_ptr_array_add(profiles,
                        fsearch_profile_new(unique_name,
                                            (const char *const *)include_lines,
                                            (const char *const *)exclude_lines,
                                            color,
                                            profiles->len));
    }
    return profiles;
}
