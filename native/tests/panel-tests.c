#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "conpty-terminal.h"
#include <libpanel.h>
#include <string.h>

static const char *session_child;
typedef struct {
    GtkWindow *window;
    PanelWidget *panel;
    ConptyTerminal *terminal;
    HANDLE process;
    GError *spawn_error;
    int spawn_count, exit_count, unrealize_count;
    gboolean final_output_seen;
} Fixture;

static void pump(void) {
    g_main_context_iteration(NULL, FALSE);
    g_usleep(1000);
}
static void pump_for(int milliseconds) {
    gint64 deadline = g_get_monotonic_time() + milliseconds * 1000;
    while (g_get_monotonic_time() < deadline) pump();
}
static void spawned(ConptyTerminal *terminal, int pid, GError *error, void *data) {
    (void)terminal; Fixture *f = data; f->spawn_count++;
    if (error) f->spawn_error = g_error_copy(error);
    else {
        f->process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)pid);
        g_assert_nonnull(f->process);
    }
}
static void exited(ConptyTerminal *terminal, int status, void *data) {
    (void)status; Fixture *f = data; f->exit_count++;
    char *text = conpty_terminal_dup_text(terminal);
    f->final_output_seen = strstr(text, "session-final-output") != NULL; g_free(text);
}
static void unrealized(GtkWidget *widget, void *data) {
    (void)widget; ((Fixture *)data)->unrealize_count++;
}
static gboolean wait_text(Fixture *f, const char *expected) {
    gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
    while (g_get_monotonic_time() < deadline) {
        pump();
        char *text = conpty_terminal_dup_text(f->terminal);
        gboolean found = strstr(text, expected) != NULL; g_free(text);
        if (found) return TRUE;
        if (f->spawn_error || f->exit_count) return FALSE;
    }
    return FALSE;
}
static void create_fixture(Fixture *f) {
    /* This is the actual libpanel maximize path, not a synthetic size change. */
    GtkBuilder *builder = gtk_builder_new_from_string(
        "<interface><object class='PanelDock' id='dock'><child type='center'>"
        "<object class='PanelFrame' id='frame'/></child></object></interface>", -1);
    GtkWidget *dock = GTK_WIDGET(gtk_builder_get_object(builder, "dock"));
    PanelFrame *frame = PANEL_FRAME(gtk_builder_get_object(builder, "frame"));
    f->window = GTK_WINDOW(gtk_window_new());
    gtk_window_set_default_size(f->window, 640, 320);
    gtk_window_set_child(f->window, dock);
    f->panel = PANEL_WIDGET(panel_widget_new());
    panel_widget_set_can_maximize(f->panel, TRUE);
    f->terminal = CONPTY_TERMINAL(conpty_terminal_new());
    panel_widget_set_child(f->panel, GTK_WIDGET(f->terminal));
    panel_frame_add(frame, f->panel);
    g_object_unref(builder);
    g_signal_connect(f->terminal, "unrealize", G_CALLBACK(unrealized), f);
    g_signal_connect(f->terminal, "child-exited", G_CALLBACK(exited), f);
    gtk_window_present(f->window);
    pump_for(100);
    g_assert_true(gtk_widget_get_realized(GTK_WIDGET(f->terminal)));
}
static void start_child(Fixture *f) {
    const char *argv[] = {session_child, NULL};
    conpty_terminal_spawn_async(f->terminal, NULL, argv, spawned, f);
}
static void check_alive(Fixture *f) {
    g_assert_nonnull(gtk_widget_get_ancestor(GTK_WIDGET(f->terminal), PANEL_TYPE_DOCK));
    g_assert_true(gtk_widget_get_root(GTK_WIDGET(f->terminal)) == GTK_ROOT(f->window));
    g_assert_true(gtk_widget_grab_focus(GTK_WIDGET(f->terminal)));
    g_assert_no_error(f->spawn_error);
    g_assert_cmpint(f->spawn_count, ==, 1);
    g_assert_cmpint(f->exit_count, ==, 0);
    g_assert_cmpuint(WaitForSingleObject(f->process, 0), ==, WAIT_TIMEOUT);
    conpty_terminal_feed(f->terminal, "\033[2J\033[H", -1);
    conpty_terminal_feed_child(f->terminal, "p", 1);
    g_assert_true(wait_text(f, "session-pong"));
}
static void close_fixture(Fixture *f) {
    gpointer weak = f->terminal;
    g_object_add_weak_pointer(G_OBJECT(f->terminal), &weak);
    /* Release the view explicitly: a retained panel/frame must not keep this
     * fixture's terminal alive after the application removes its content. */
    panel_widget_set_child(f->panel, NULL);
    gtk_window_destroy(f->window);
    gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
    while (weak && g_get_monotonic_time() < deadline) pump();
    g_assert_null(weak);
    if (f->process) {
        g_assert_cmpuint(WaitForSingleObject(f->process, 5000), ==, WAIT_OBJECT_0);
        CloseHandle(f->process);
    }
    g_clear_error(&f->spawn_error);
    /* Reapers and their completion idles must finish before the stack fixture
     * goes away (the disposed terminal has detached the session's weak ref). */
    pump_for(100);
}
static void maximize_running_child(void) {
    Fixture f = {0}; create_fixture(&f); start_child(&f);
    g_assert_true(wait_text(&f, "session-ready"));
    check_alive(&f);
    for (int i = 0; i < 3; i++) {
        int before = f.unrealize_count;
        panel_widget_maximize(f.panel); pump_for(100);
        g_assert_cmpint(f.unrealize_count, >, before);
        g_assert_true(gtk_widget_get_realized(GTK_WIDGET(f.terminal)));
        check_alive(&f);
        panel_widget_unmaximize(f.panel); pump_for(100);
        check_alive(&f);
    }
    close_fixture(&f);
}
static void maximize_pending_spawn(void) {
    Fixture f = {0}; create_fixture(&f); start_child(&f);
    /* No main-context iteration: spawn_done cannot have run yet. */
    panel_widget_maximize(f.panel);
    g_assert_true(wait_text(&f, "session-ready"));
    check_alive(&f);
    panel_widget_unmaximize(f.panel); pump_for(100);
    check_alive(&f); close_fixture(&f);
}
static void close_pending_spawn(void) {
    Fixture f = {0}; create_fixture(&f); start_child(&f);
    close_fixture(&f);
    g_assert_cmpint(f.spawn_count, ==, 1);
}
static gboolean redraw_ready(void *data) {
    (*(guint *)data)++;
    return G_SOURCE_CONTINUE;
}
static gboolean idle_ran(void *data) {
    *(gboolean *)data = TRUE;
    return G_SOURCE_REMOVE;
}
static void output_before_redraw(void) {
    Fixture f = {0}; create_fixture(&f);
    guint redraws = 0;
    gboolean low_idle_ran = FALSE;
    GSource *redraw = g_idle_source_new(), *idle = g_idle_source_new();
    /* Model a frame clock that is always ready: priority-200 work cannot run. */
    g_source_set_priority(redraw, G_PRIORITY_HIGH_IDLE + 20);
    g_source_set_callback(redraw, redraw_ready, &redraws, NULL);
    g_source_attach(redraw, NULL);
    g_source_set_callback(idle, idle_ran, &low_idle_ran, NULL);
    g_source_attach(idle, NULL);
    start_child(&f);
    gboolean ready = wait_text(&f, "session-ready");
    gboolean replied = FALSE;
    if (ready) {
        conpty_terminal_feed_child(f.terminal, "p", 1);
        replied = wait_text(&f, "session-pong");
        /* More than one output batch, followed by immediate exit. */
        conpty_terminal_feed_child(f.terminal, "f", 1);
    } else conpty_terminal_terminate(f.terminal);
    gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
    while (!f.exit_count && g_get_monotonic_time() < deadline) pump();
    gboolean exited_before_redraw_idle = f.exit_count == 1;
    g_source_destroy(redraw); g_source_unref(redraw);
    g_source_destroy(idle); g_source_unref(idle);
    close_fixture(&f);
    g_assert_true(ready); g_assert_true(replied);
    g_assert_true(exited_before_redraw_idle);
    g_assert_true(f.final_output_seen);
    g_assert_false(low_idle_ran);
    g_assert_cmpuint(redraws, >, 0);
}
int main(int argc, char **argv) {
    g_assert_cmpint(argc, >=, 2);
    session_child = argv[1];
    memmove(argv + 1, argv + 2, (size_t)(argc - 1) * sizeof *argv); argc--;
    g_test_init(&argc, &argv, NULL); gtk_init(); panel_init();
    g_test_add_func("/terminal/panel/maximize-running-child", maximize_running_child);
    g_test_add_func("/terminal/panel/maximize-pending-spawn", maximize_pending_spawn);
    g_test_add_func("/terminal/panel/close-pending-spawn", close_pending_spawn);
    g_test_add_func("/terminal/panel/output-before-redraw", output_before_redraw);
    return g_test_run();
}
