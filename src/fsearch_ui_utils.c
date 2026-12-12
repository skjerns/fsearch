/*
   FSearch - A fast file search utility
   Copyright © 2026 Christian Boxdörfer

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 2 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program; if not, see <http://www.gnu.org/licenses/>.
   */

#include "fsearch_ui_utils.h"
#include <math.h>

void
ui_utils_run_gtk_dialog_async(GtkWidget *parent,
                              GtkMessageType type,
                              GtkButtonsType buttons,
                              const gchar *primary_text,
                              const gchar *sec_text,
                              GCallback response_cb,
                              gpointer response_cb_data,
                              GDestroyNotify response_cb_data_free) {
    if (!primary_text) {
        if (response_cb_data_free) {
            response_cb_data_free(response_cb_data);
        }
        g_return_if_reached();
    }

    GtkWidget *dialog = gtk_message_dialog_new(GTK_WINDOW(parent),
                                               GTK_DIALOG_DESTROY_WITH_PARENT,
                                               type,
                                               buttons,
                                               primary_text,
                                               NULL);

    if (sec_text) {
        gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog), sec_text, NULL);
    }

    gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
    gtk_window_set_title(GTK_WINDOW(dialog), "");

    // connect_data so the dialog owns response_cb_data
    g_signal_connect_data(dialog,
                          "response",
                          G_CALLBACK(response_cb),
                          response_cb_data,
                          (GClosureNotify)response_cb_data_free,
                          0);
    gtk_widget_show(dialog);
}

static double
srgb_to_linear(double c) {
    return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4);
}

void
ui_utils_set_widget_color(GtkWidget *widget, const char *css_color) {
    g_return_if_fail(GTK_IS_WIDGET(widget));

    static GQuark provider_quark = 0;
    if (!provider_quark) {
        provider_quark = g_quark_from_static_string("fsearch-ui-utils-color-provider");
    }
    GtkCssProvider *provider = g_object_get_qdata(G_OBJECT(widget), provider_quark);
    if (!provider) {
        provider = gtk_css_provider_new();
        // Above the application's own CSS, so theme backgrounds/gradients don't win
        gtk_style_context_add_provider(gtk_widget_get_style_context(widget),
                                       GTK_STYLE_PROVIDER(provider),
                                       GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 1);
        g_object_set_qdata_full(G_OBJECT(widget), provider_quark, provider, g_object_unref);
    }

    GdkRGBA rgba;
    if (!css_color || !gdk_rgba_parse(&rgba, css_color)) {
        gtk_css_provider_load_from_data(provider, "", -1, NULL);
        return;
    }
    // Relative luminance (WCAG). The threshold sits above the formal black/white contrast crossover (~0.18) since
    // white text on medium tones reads better in practice.
    const double luminance = 0.2126 * srgb_to_linear(rgba.red) + 0.7152 * srgb_to_linear(rgba.green)
                           + 0.0722 * srgb_to_linear(rgba.blue);
    const char *text_color = luminance > 0.33 ? "#1E1E1E" : "#FFFFFF";

    g_autofree char *css = g_strdup_printf("* { background-image: none; background-color: %1$s; color: %2$s; "
                                           "border-color: shade(%1$s, 0.8); text-shadow: none; box-shadow: none; "
                                           "-gtk-icon-shadow: none; }\n"
                                           "*:hover { background-color: shade(%1$s, 1.08); }\n"
                                           "*:active { background-color: shade(%1$s, 0.92); }\n",
                                           css_color,
                                           text_color);
    gtk_css_provider_load_from_data(provider, css, -1, NULL);
}
