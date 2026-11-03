#include "pulsar-terminal.h"
#include <string.h>
static void screen_and_resize(void) {
    PulsarTerminal *t = PULSAR_TERMINAL(g_object_ref_sink(pulsar_terminal_new()));
    pulsar_terminal_set_size(t,20,3);
    g_assert_cmpint(pulsar_terminal_get_column_count(t),==,20);
    g_assert_cmpint(pulsar_terminal_get_row_count(t),==,3);
    g_assert_cmpint(pulsar_terminal_get_char_width(t),>,0);
    pulsar_terminal_feed(t,"\033[31mhéllo\033[0m\r\nworld",-1);
    char *text = pulsar_terminal_dup_text(t);
    g_assert_nonnull(strstr(text,"héllo")); g_assert_nonnull(strstr(text,"world")); g_free(text);
    pulsar_terminal_feed(t,"\033[2J\033[Hclear",-1);
    text = pulsar_terminal_dup_text(t);
    g_assert_nonnull(strstr(text,"clear")); g_assert_null(strstr(text,"world")); g_free(text);
    pulsar_terminal_feed(t,"\033[?1049halternate\033[?1049l",-1);
    text = pulsar_terminal_dup_text(t);
    g_assert_nonnull(strstr(text,"clear")); g_assert_null(strstr(text,"alternate")); g_free(text);
    pulsar_terminal_set_size(t,30,5);
    g_assert_cmpint(pulsar_terminal_get_row_count(t),==,5);
    g_object_unref(t);
}
static void realize_and_draw(void) {
    GtkWidget *window = gtk_window_new();
    PulsarTerminal *t = PULSAR_TERMINAL(pulsar_terminal_new());
    gtk_window_set_default_size(GTK_WINDOW(window),640,240);
    gtk_window_set_child(GTK_WINDOW(window),GTK_WIDGET(t));
    pulsar_terminal_feed(t,"\033[31mred \033[1mbold\033[0m héllo 世界\r\nsecond line",-1);
    gtk_window_present(GTK_WINDOW(window));
    gint64 deadline = g_get_monotonic_time() + 150000;
    while (g_get_monotonic_time() < deadline) {
        while (g_main_context_iteration(NULL,FALSE)) {}
        g_usleep(1000);
    }
    g_assert_true(gtk_widget_get_realized(GTK_WIDGET(t)));
    g_assert_cmpint(pulsar_terminal_get_column_count(t),>,1);
    gtk_window_destroy(GTK_WINDOW(window));
}
static void scrollback(void) {
    PulsarTerminal *t = PULSAR_TERMINAL(g_object_ref_sink(pulsar_terminal_new()));
    pulsar_terminal_set_size(t,20,3);
    pulsar_terminal_feed(t,"one\r\ntwo\r\nthree\r\nfour\r\nfive",-1);
    GtkAdjustment *a = pulsar_terminal_get_vadjustment(t);
    g_assert_cmpfloat(gtk_adjustment_get_upper(a),>,3);
    g_assert_cmpfloat(gtk_adjustment_get_value(a),==,gtk_adjustment_get_upper(a)-3);
    gtk_adjustment_set_value(a,0);
    pulsar_terminal_feed(t,"\r\nsix",-1);
    g_assert_cmpfloat(gtk_adjustment_get_value(a),==,0);
    g_object_unref(t);
}
#ifndef _WIN32
static gboolean received_error;
static void failed(PulsarTerminal *t, int pid, GError *error, void *data) {
    (void)t; (void)data; g_assert_cmpint(pid,==,-1); g_assert_nonnull(error); received_error=TRUE;
}
static void unsupported_transport(void) {
    PulsarTerminal *t = PULSAR_TERMINAL(g_object_ref_sink(pulsar_terminal_new()));
    const char *argv[] = {"unused",NULL};
    pulsar_terminal_spawn_async(t,NULL,argv,failed,NULL);
    gint64 deadline = g_get_monotonic_time() + 5*G_TIME_SPAN_SECOND;
    while (!received_error && g_get_monotonic_time() < deadline) {
        while (g_main_context_iteration(NULL,FALSE)) {}
        g_usleep(1000);
    }
    g_assert_true(received_error); g_object_unref(t);
}
#endif
int main(int argc,char **argv) {
    g_test_init(&argc,&argv,NULL); gtk_init();
    g_test_add_func("/terminal/screen-resize-alternate",screen_and_resize);
    g_test_add_func("/terminal/scrollback",scrollback);
    g_test_add_func("/terminal/realize-draw-destroy",realize_and_draw);
#ifndef _WIN32
    g_test_add_func("/terminal/unsupported-transport",unsupported_transport);
#endif
    return g_test_run();
}
