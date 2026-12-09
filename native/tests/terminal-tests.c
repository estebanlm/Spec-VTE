#include "conpty-terminal.h"
#include <string.h>
#ifdef _WIN32
static const char *mouse_child;
static gboolean mouse_exited;
static int mouse_status;
static void mouse_child_exited(ConptyTerminal *terminal, int status, void *data) {
    (void)terminal; (void)data; mouse_status = status; mouse_exited = TRUE;
}
static void mouse_child_spawned(ConptyTerminal *terminal, int pid, GError *error, void *data) {
    (void)terminal; (void)data; g_assert_no_error(error); g_assert_cmpint(pid,>,0);
}
static void mouse_reporting(void) {
    ConptyTerminal *t = CONPTY_TERMINAL(g_object_ref_sink(conpty_terminal_new()));
    const char *argv[] = {mouse_child,NULL};
    mouse_exited = FALSE;
    g_signal_connect(t,"child-exited",G_CALLBACK(mouse_child_exited),NULL);
    conpty_terminal_spawn_async(t,NULL,argv,mouse_child_spawned,NULL);
    gboolean ready = FALSE;
    gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
    while (!ready && g_get_monotonic_time() < deadline) {
        while (g_main_context_iteration(NULL,FALSE)) {}
        char *text = conpty_terminal_dup_text(t);
        ready = strstr(text,"mouse-ready") != NULL; g_free(text);
        g_usleep(1000);
    }
    if (!ready) conpty_terminal_terminate(t);
    g_assert_true(ready);
    GListModel *controllers = gtk_widget_observe_controllers(GTK_WIDGET(t));
    GtkEventController *motion = NULL, *wheel = NULL;
    for (guint i = 0; i < g_list_model_get_n_items(controllers); i++) {
        GtkEventController *controller = g_list_model_get_item(controllers,i);
        if (GTK_IS_EVENT_CONTROLLER_MOTION(controller)) motion = g_object_ref(controller);
        if (GTK_IS_EVENT_CONTROLLER_SCROLL(controller)) wheel = g_object_ref(controller);
        g_object_unref(controller);
    }
    g_assert_nonnull(motion); g_assert_nonnull(wheel);
    /* A pointer over column 10, row 5 must address that TUI region, not (1,1). */
    g_signal_emit_by_name(motion,"motion",9.0 * conpty_terminal_get_char_width(t),
                          4.0 * conpty_terminal_get_char_height(t));
    gboolean handled = FALSE;
    g_signal_emit_by_name(wheel,"scroll",1.0,0.0,&handled);
    g_assert_false(handled);
    g_signal_emit_by_name(wheel,"scroll",0.0,-1.0,&handled);
    g_assert_true(handled);
    g_signal_emit_by_name(wheel,"scroll",0.0,1.0,&handled);
    g_assert_true(handled);
    conpty_terminal_feed_child(t,"\033[<0;10;5M\033[<0;10;5m",-1);
    g_object_unref(motion); g_object_unref(wheel); g_object_unref(controllers);
    deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
    while (!mouse_exited && g_get_monotonic_time() < deadline) {
        while (g_main_context_iteration(NULL,FALSE)) {}
        g_usleep(1000);
    }
    if (!mouse_exited) {
        char *text = conpty_terminal_dup_text(t);
        g_test_message("Synthetic mouse child screen: %s",text); g_free(text);
        conpty_terminal_terminate(t);
    }
    g_assert_true(mouse_exited); g_assert_cmpint(mouse_status,==,0);
    g_object_unref(t);
}
#endif
static void screen_and_resize(void) {
    ConptyTerminal *t = CONPTY_TERMINAL(g_object_ref_sink(conpty_terminal_new()));
    conpty_terminal_set_size(t,20,3);
    g_assert_cmpint(conpty_terminal_get_column_count(t),==,20);
    g_assert_cmpint(conpty_terminal_get_row_count(t),==,3);
    g_assert_cmpint(conpty_terminal_get_char_width(t),>,0);
    conpty_terminal_feed(t,"\033[31mhéllo\033[0m\r\nworld",-1);
    char *text = conpty_terminal_dup_text(t);
    g_assert_nonnull(strstr(text,"héllo")); g_assert_nonnull(strstr(text,"world")); g_free(text);
    conpty_terminal_feed(t,"\033[2J\033[Hclear",-1);
    text = conpty_terminal_dup_text(t);
    g_assert_nonnull(strstr(text,"clear")); g_assert_null(strstr(text,"world")); g_free(text);
    conpty_terminal_feed(t,"\033[?1049halternate\033[?1049l",-1);
    text = conpty_terminal_dup_text(t);
    g_assert_nonnull(strstr(text,"clear")); g_assert_null(strstr(text,"alternate")); g_free(text);
    conpty_terminal_set_size(t,30,5);
    g_assert_cmpint(conpty_terminal_get_row_count(t),==,5);
    g_object_unref(t);
}
static void font_selection(void) {
    ConptyTerminal *t = CONPTY_TERMINAL(g_object_ref_sink(conpty_terminal_new()));
    conpty_terminal_set_size(t,20,3);
    char *initial = conpty_terminal_dup_font(t);
    g_assert_nonnull(initial); g_free(initial);
    int h0 = conpty_terminal_get_char_height(t);
    g_assert_cmpint(conpty_terminal_get_char_width(t),>,0); g_assert_cmpint(h0,>,0);
    conpty_terminal_set_font(t,"Monospace 20");
    char *big = conpty_terminal_dup_font(t);
    g_assert_nonnull(strstr(big,"20"));
    int h1 = conpty_terminal_get_char_height(t);
    g_assert_cmpint(h1,>,h0);
    conpty_terminal_set_font(t,"Monospace 20"); /* same font: must not churn */
    g_assert_cmpint(conpty_terminal_get_char_height(t),==,h1);
    g_assert_cmpint(conpty_terminal_get_column_count(t),>,0);
    g_free(big);
    /* The GtkFontChooser path: a description (with features) is copied, not stolen. */
    PangoFontDescription *desc = pango_font_description_from_string("Monospace 14");
    pango_font_description_set_features(desc,"calt=off");
    conpty_terminal_set_font_description(t,desc);
    pango_font_description_free(desc);
    PangoFontDescription *kept = conpty_terminal_dup_font_description(t);
    char *kept_string = pango_font_description_to_string(kept);
    g_assert_nonnull(strstr(kept_string,"14"));
    g_assert_nonnull(strstr(kept_string,"calt=off"));
    g_assert_cmpint(conpty_terminal_get_char_height(t),>,0);
    g_free(kept_string); pango_font_description_free(kept);
    g_object_unref(t);
}
static void realize_and_draw(void) {
    GtkWidget *window = gtk_window_new();
    ConptyTerminal *t = CONPTY_TERMINAL(conpty_terminal_new());
    gtk_window_set_default_size(GTK_WINDOW(window),640,240);
    gtk_window_set_child(GTK_WINDOW(window),GTK_WIDGET(t));
    conpty_terminal_feed(t,"\033[31mred \033[1mbold\033[0m héllo 世界\r\nsecond line",-1);
    gtk_window_present(GTK_WINDOW(window));
    gint64 deadline = g_get_monotonic_time() + 150000;
    while (g_get_monotonic_time() < deadline) {
        while (g_main_context_iteration(NULL,FALSE)) {}
        g_usleep(1000);
    }
    g_assert_true(gtk_widget_get_realized(GTK_WIDGET(t)));
    g_assert_cmpint(conpty_terminal_get_column_count(t),>,1);
    gtk_window_destroy(GTK_WINDOW(window));
}
static void scrollback(void) {
    ConptyTerminal *t = CONPTY_TERMINAL(g_object_ref_sink(conpty_terminal_new()));
    conpty_terminal_set_size(t,20,3);
    conpty_terminal_feed(t,"one\r\ntwo\r\nthree\r\nfour\r\nfive",-1);
    GtkAdjustment *a = conpty_terminal_get_vadjustment(t);
    g_assert_cmpfloat(gtk_adjustment_get_upper(a),>,3);
    g_assert_cmpfloat(gtk_adjustment_get_value(a),==,gtk_adjustment_get_upper(a)-3);
    gtk_adjustment_set_value(a,0);
    conpty_terminal_feed(t,"\r\nsix",-1);
    g_assert_cmpfloat(gtk_adjustment_get_value(a),==,0);
    g_object_unref(t);
}
#ifndef _WIN32
static gboolean received_error;
static void failed(ConptyTerminal *t, int pid, GError *error, void *data) {
    (void)t; (void)data; g_assert_cmpint(pid,==,-1); g_assert_nonnull(error); received_error=TRUE;
}
static void unsupported_transport(void) {
    ConptyTerminal *t = CONPTY_TERMINAL(g_object_ref_sink(conpty_terminal_new()));
    const char *argv[] = {"unused",NULL};
    conpty_terminal_spawn_async(t,NULL,argv,failed,NULL);
    gint64 deadline = g_get_monotonic_time() + 5*G_TIME_SPAN_SECOND;
    while (!received_error && g_get_monotonic_time() < deadline) {
        while (g_main_context_iteration(NULL,FALSE)) {}
        g_usleep(1000);
    }
    g_assert_true(received_error); g_object_unref(t);
}
#endif
int main(int argc,char **argv) {
#ifdef _WIN32
    if (argc >= 3 && !strcmp(argv[argc-2],"--mouse-child")) {
        mouse_child = argv[argc-1]; argc -= 2;
    }
#endif
    g_test_init(&argc,&argv,NULL); gtk_init();
    g_test_add_func("/terminal/screen-resize-alternate",screen_and_resize);
    g_test_add_func("/terminal/font-selection",font_selection);
    g_test_add_func("/terminal/scrollback",scrollback);
    g_test_add_func("/terminal/realize-draw-destroy",realize_and_draw);
#ifdef _WIN32
    if (mouse_child) g_test_add_func("/terminal/conpty-mouse",mouse_reporting);
#endif
#ifndef _WIN32
    g_test_add_func("/terminal/unsupported-transport",unsupported_transport);
#endif
    return g_test_run();
}
