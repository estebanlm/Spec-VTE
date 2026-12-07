#ifndef CONPTY_TERMINAL_H
#define CONPTY_TERMINAL_H
#include <gtk/gtk.h>
G_BEGIN_DECLS
#define CONPTY_TYPE_TERMINAL (conpty_terminal_get_type())
G_DECLARE_FINAL_TYPE(ConptyTerminal, conpty_terminal, CONPTY, TERMINAL, GtkDrawingArea)
typedef void (*ConptySpawnCallback)(ConptyTerminal *, int pid, GError *, void *);
GtkWidget *conpty_terminal_new(void);
void conpty_terminal_feed(ConptyTerminal *, const char *, gssize);
void conpty_terminal_feed_child(ConptyTerminal *, const char *, gssize);
void conpty_terminal_set_size(ConptyTerminal *, int columns, int rows);
/* Caller frees with g_free(). Only the visible screen, excluding history. */
char *conpty_terminal_dup_text(ConptyTerminal *);
int conpty_terminal_get_column_count(ConptyTerminal *);
int conpty_terminal_get_row_count(ConptyTerminal *);
int conpty_terminal_get_char_width(ConptyTerminal *);
int conpty_terminal_get_char_height(ConptyTerminal *);
GtkAdjustment *conpty_terminal_get_vadjustment(ConptyTerminal *);
void conpty_terminal_set_colors(ConptyTerminal *, const GdkRGBA *, const GdkRGBA *, const GdkRGBA *, gsize);
/* Font is a Pango font description, e.g. "CaskaydiaCove Nerd Font Mono 11".
 * Changing it recomputes the cell metrics and re-fits the grid to the widget.
 * The initial value comes from CONPTY_TERMINAL_FONT, falling back to "Monospace 11".
 * Prefer conpty_terminal_set_font_description() when the description comes from a
 * GtkFontChooser: it keeps features and variations that a string round-trip drops.
 * The library keeps its own copy, so the caller stays owner of its description. */
void conpty_terminal_set_font_description(ConptyTerminal *, PangoFontDescription *);
void conpty_terminal_set_font(ConptyTerminal *, const char *font_description);
/* Caller frees with g_free(). */
char *conpty_terminal_dup_font(ConptyTerminal *);
/* Caller frees with pango_font_description_free(). */
PangoFontDescription *conpty_terminal_dup_font_description(ConptyTerminal *);
void conpty_terminal_copy_clipboard(ConptyTerminal *, gboolean html);
void conpty_terminal_paste_clipboard(ConptyTerminal *);
void conpty_terminal_spawn_async(ConptyTerminal *, const char *cwd, const char *const *argv, ConptySpawnCallback, void *);
void conpty_terminal_terminate(ConptyTerminal *);
G_END_DECLS
#endif
