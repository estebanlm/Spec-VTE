#ifndef PULSAR_TERMINAL_H
#define PULSAR_TERMINAL_H
#include <gtk/gtk.h>
G_BEGIN_DECLS
#define PULSAR_TYPE_TERMINAL (pulsar_terminal_get_type())
G_DECLARE_FINAL_TYPE(PulsarTerminal, pulsar_terminal, PULSAR, TERMINAL, GtkDrawingArea)
typedef void (*PulsarSpawnCallback)(PulsarTerminal *, int pid, GError *, void *);
GtkWidget *pulsar_terminal_new(void);
void pulsar_terminal_feed(PulsarTerminal *, const char *, gssize);
void pulsar_terminal_feed_child(PulsarTerminal *, const char *, gssize);
void pulsar_terminal_set_size(PulsarTerminal *, int columns, int rows);
/* Caller frees with g_free(). Only the visible screen, excluding history. */
char *pulsar_terminal_dup_text(PulsarTerminal *);
int pulsar_terminal_get_column_count(PulsarTerminal *);
int pulsar_terminal_get_row_count(PulsarTerminal *);
int pulsar_terminal_get_char_width(PulsarTerminal *);
int pulsar_terminal_get_char_height(PulsarTerminal *);
GtkAdjustment *pulsar_terminal_get_vadjustment(PulsarTerminal *);
void pulsar_terminal_set_colors(PulsarTerminal *, const GdkRGBA *, const GdkRGBA *, const GdkRGBA *, gsize);
void pulsar_terminal_copy_clipboard(PulsarTerminal *, gboolean html);
void pulsar_terminal_paste_clipboard(PulsarTerminal *);
void pulsar_terminal_spawn_async(PulsarTerminal *, const char *cwd, const char *const *argv, PulsarSpawnCallback, void *);
void pulsar_terminal_terminate(PulsarTerminal *);
G_END_DECLS
#endif
