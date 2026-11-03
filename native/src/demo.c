#include "pulsar-terminal.h"
static void ready(PulsarTerminal *t, int pid, GError *error, void *data) {
    (void)t; (void)data;
    if (error) g_printerr("%s\n", error->message); else g_print("Started PID %d\n", pid);
}
static void activate(GtkApplication *app, void *data) {
    (void)data;
    GtkWidget *window = gtk_application_window_new(app);
    GtkWidget *terminal = pulsar_terminal_new();
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(terminal,TRUE); gtk_widget_set_vexpand(terminal,TRUE);
    gtk_box_append(GTK_BOX(box),terminal);
    gtk_box_append(GTK_BOX(box),gtk_scrollbar_new(GTK_ORIENTATION_VERTICAL,pulsar_terminal_get_vadjustment(PULSAR_TERMINAL(terminal))));
    gtk_window_set_title(GTK_WINDOW(window),"Pulsar terminal prototype");
    gtk_window_set_default_size(GTK_WINDOW(window),960,640);
    gtk_window_set_child(GTK_WINDOW(window),box); gtk_window_present(GTK_WINDOW(window));
#ifdef _WIN32
    const char *argv[] = {"powershell.exe", "-NoLogo", NULL};
    pulsar_terminal_spawn_async(PULSAR_TERMINAL(terminal),NULL,argv,ready,NULL);
#else
    pulsar_terminal_feed(PULSAR_TERMINAL(terminal),"\033[35mPulsar GTK4 terminal\033[0m\r\nRenderer preview; process backend requires Windows.\r\n",-1);
    (void)ready;
#endif
}
int main(int argc, char **argv) {
    GtkApplication *app = gtk_application_new("org.pharo.PulsarTerminalDemo",G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app,"activate",G_CALLBACK(activate),NULL);
    int result = g_application_run(G_APPLICATION(app),argc,argv); g_object_unref(app); return result;
}
