#include "conpty-terminal.h"
#include "conpty-pty.h"
#include <vterm.h>
#include <math.h>
#include <string.h>

#define HISTORY_LIMIT 10000
#define OUTPUT_LIMIT (1024 * 1024)
#define OUTPUT_BATCH_LIMIT (64 * 1024)
typedef struct { int cols; VTermScreenCell cells[]; } HistoryLine;
typedef struct Session Session;
struct _ConptyTerminal {
    GtkDrawingArea parent_instance;
    VTerm *vt;
    VTermScreen *screen;
    VTermState *state;
    PangoFontDescription *font;
    GtkIMContext *im;
    GtkAdjustment *adjustment;
    GQueue history;
    int cols, rows, cw, ch, mouse_mode;
    VTermPos cursor;
    gboolean cursor_visible, alternate, selecting, selected, spawning, closing, stop_requested;
    int select_start_row, select_start_col, select_end_row, select_end_col;
    Session *session;
};
struct Session {
    gint references;
    GWeakRef widget;
    ConptyPty *pty;
    GAsyncQueue *writes;
    GMutex output_lock;
    GCond output_drained;
    GByteArray *output;
    gboolean scheduled, stopping;
    GThread *reader, *writer;
};
G_DEFINE_TYPE(ConptyTerminal, conpty_terminal, GTK_TYPE_DRAWING_AREA)
enum { CHILD_EXITED, BELL, N_SIGNALS };
static guint signals[N_SIGNALS];
static const char stop_write;
static GSource *terminal_dispatch_source_new(void) {
    /* Deliver before GTK redraw (priority 120), but leave a scheduling gap
     * between batches so a busy child cannot monopolize the main context. */
    GSource *source = g_timeout_source_new(1);
    g_source_set_priority(source, G_PRIORITY_HIGH_IDLE);
    return source;
}
static void session_unref(gpointer data) {
    Session *s = data;
    if (!g_atomic_int_dec_and_test(&s->references)) return;
    g_weak_ref_clear(&s->widget);
    g_async_queue_unref(s->writes); g_byte_array_unref(s->output);
    g_mutex_clear(&s->output_lock); g_cond_clear(&s->output_drained);
    conpty_pty_free(s->pty); g_free(s);
}

static void update_adjustment(ConptyTerminal *t) {
    double old_upper = gtk_adjustment_get_upper(t->adjustment);
    double old_value = gtk_adjustment_get_value(t->adjustment);
    gboolean at_end = old_value >= old_upper - t->rows - 0.5;
    double count = t->alternate ? 0 : t->history.length;
    gtk_adjustment_configure(t->adjustment, at_end ? count : MIN(old_value, count),
                             0, count + t->rows, 1, t->rows, t->rows);
}
static int damage(VTermRect rect, void *user) { (void)rect; gtk_widget_queue_draw(GTK_WIDGET(user)); return 1; }
static int move_cursor(VTermPos pos, VTermPos old, int visible, void *user) {
    (void)old; ConptyTerminal *t = user; t->cursor = pos; t->cursor_visible = visible;
    gtk_widget_queue_draw(GTK_WIDGET(t)); return 1;
}
static int property(VTermProp prop, VTermValue *value, void *user) {
    ConptyTerminal *t = user;
    if (prop == VTERM_PROP_CURSORVISIBLE) t->cursor_visible = value->boolean;
    if (prop == VTERM_PROP_ALTSCREEN) { t->alternate = value->boolean; t->selected = FALSE; update_adjustment(t); }
    if (prop == VTERM_PROP_MOUSE) t->mouse_mode = value->number;
    return 1;
}
static int bell(void *user) { g_signal_emit(user, signals[BELL], 0); return 1; }
static int push_line(int cols, const VTermScreenCell *cells, void *user) {
    ConptyTerminal *t = user;
    HistoryLine *line = g_malloc(sizeof *line + (size_t)cols * sizeof *cells);
    line->cols = cols; memcpy(line->cells, cells, (size_t)cols * sizeof *cells);
    g_queue_push_tail(&t->history, line);
    if (t->history.length > HISTORY_LIMIT) {
        g_free(g_queue_pop_head(&t->history)); t->selected = FALSE;
    }
    return 1;
}
static int pop_line(int cols, VTermScreenCell *cells, void *user) {
    ConptyTerminal *t = user;
    HistoryLine *line = g_queue_pop_tail(&t->history);
    if (!line) return 0;
    memset(cells, 0, (size_t)cols * sizeof *cells);
    memcpy(cells, line->cells, (size_t)MIN(cols, line->cols) * sizeof *cells);
    g_free(line); return 1;
}
static const VTermScreenCallbacks screen_callbacks = {
    .damage = damage, .movecursor = move_cursor, .settermprop = property,
    .bell = bell, .sb_pushline = push_line, .sb_popline = pop_line
};
static void terminal_output(const char *bytes, size_t len, void *user) {
    ConptyTerminal *t = user;
    if (t->session) g_async_queue_push(t->session->writes, g_bytes_new(bytes, len));
}
void conpty_terminal_feed(ConptyTerminal *t, const char *bytes, gssize len) {
    if (!bytes) return;
    vterm_input_write(t->vt, bytes, len < 0 ? strlen(bytes) : (size_t)len);
    vterm_screen_flush_damage(t->screen); update_adjustment(t);
}
void conpty_terminal_feed_child(ConptyTerminal *t, const char *bytes, gssize len) {
    if (bytes && t->session) terminal_output(bytes, len < 0 ? strlen(bytes) : (size_t)len, t);
}
static gboolean consume_output(void *data) {
    Session *s = data;
    g_mutex_lock(&s->output_lock);
    gsize length = MIN(s->output->len, OUTPUT_BATCH_LIMIT);
    GBytes *bytes = g_bytes_new(s->output->data, length);
    g_byte_array_remove_range(s->output, 0, (guint)length);
    gboolean more = s->output->len != 0;
    s->scheduled = more;
    g_cond_broadcast(&s->output_drained);
    g_mutex_unlock(&s->output_lock);
    ConptyTerminal *t = g_weak_ref_get(&s->widget);
    if (t) { conpty_terminal_feed(t, g_bytes_get_data(bytes, NULL), (gssize)length); g_object_unref(t); }
    g_bytes_unref(bytes); return more ? G_SOURCE_CONTINUE : G_SOURCE_REMOVE;
}
static void *read_worker(void *data) {
    Session *s = data; char bytes[8192]; int n;
    while ((n = conpty_pty_read(s->pty, bytes, sizeof bytes)) > 0) {
        g_mutex_lock(&s->output_lock);
        while (s->output->len >= OUTPUT_LIMIT && !s->stopping) g_cond_wait(&s->output_drained, &s->output_lock);
        if (!s->stopping) {
            g_byte_array_append(s->output, (const guint8 *)bytes, (guint)n);
            if (!s->scheduled) {
                s->scheduled = TRUE;
                /* An attached source never runs inline on this worker. */
                GSource *source = terminal_dispatch_source_new();
                g_atomic_int_inc(&s->references);
                g_source_set_callback(source, consume_output, s, session_unref);
                g_source_attach(source, g_main_context_default()); g_source_unref(source);
            }
        }
        g_mutex_unlock(&s->output_lock);
    }
    return NULL;
}
static void *write_worker(void *data) {
    Session *s = data;
    for (;;) {
        gpointer item = g_async_queue_pop(s->writes);
        if (item == &stop_write) break;
        GBytes *bytes = item; gsize len; const char *text = g_bytes_get_data(bytes, &len);
        conpty_pty_write(s->pty, text, len); g_bytes_unref(bytes);
    }
    return NULL;
}
typedef struct { Session *session; uint32_t status; } ExitEvent;
static gboolean child_done(void *data) {
    ExitEvent *event = data; Session *s = event->session;
    /* Drain bounded batches before announcing exit; a pending output source
     * may also help drain, but the final bytes must precede child-exited. */
    if (consume_output(s) == G_SOURCE_CONTINUE) return G_SOURCE_CONTINUE;
    ConptyTerminal *t = g_weak_ref_get(&s->widget);
    if (t) {
        if (t->session == s) { t->session = NULL; g_signal_emit(t, signals[CHILD_EXITED], 0, (int)event->status); }
        g_object_unref(t);
    }
    session_unref(s); g_free(event); return G_SOURCE_REMOVE;
}
static void *reap_worker(void *data) {
    Session *s = data; uint32_t status = conpty_pty_wait(s->pty);
    /* Drain reader remains active throughout ClosePseudoConsole. */
    conpty_pty_disconnect(s->pty);
    g_async_queue_push(s->writes, (gpointer)&stop_write);
    g_thread_join(s->writer); g_thread_join(s->reader);
    GSource *source = terminal_dispatch_source_new();
    ExitEvent *event = g_new(ExitEvent, 1); *event = (ExitEvent){s, status};
    g_source_set_callback(source, child_done, event, NULL);
    g_source_attach(source, g_main_context_default()); g_source_unref(source); return NULL;
}
void conpty_terminal_terminate(ConptyTerminal *t) {
    if (t->spawning) t->stop_requested = TRUE;
    if (!t->session) return;
    g_mutex_lock(&t->session->output_lock);
    t->session->stopping = TRUE; g_cond_broadcast(&t->session->output_drained);
    g_mutex_unlock(&t->session->output_lock);
    conpty_pty_terminate(t->session->pty);
}

typedef struct { char **argv; char *cwd; int cols, rows; ConptySpawnCallback callback; void *data; } SpawnRequest;
static void request_free(SpawnRequest *r) { g_strfreev(r->argv); g_free(r->cwd); g_free(r); }
static void spawn_worker(GTask *task, gpointer source, gpointer data, GCancellable *cancel) {
    (void)source; (void)cancel; SpawnRequest *r = data; char error[256];
    ConptyPty *pty = conpty_pty_open((const char *const *)r->argv, r->cwd, r->cols, r->rows, error, sizeof error);
    if (pty) g_task_return_pointer(task, pty, NULL);
    else g_task_return_new_error(task, G_IO_ERROR, G_IO_ERROR_FAILED, "%s", error);
}
static void spawn_done(GObject *object, GAsyncResult *result, gpointer data) {
    (void)data; ConptyTerminal *t = CONPTY_TERMINAL(object); GTask *task = G_TASK(result);
    SpawnRequest *r = g_task_get_task_data(task); GError *error = NULL;
    ConptyPty *pty = g_task_propagate_pointer(task, &error); t->spawning = FALSE;
    if (pty) {
        Session *s = g_new0(Session, 1); s->references = 1; s->pty = pty;
        s->writes = g_async_queue_new(); s->output = g_byte_array_new();
        g_mutex_init(&s->output_lock); g_cond_init(&s->output_drained); g_weak_ref_init(&s->widget, t);
        t->session = s;
        conpty_pty_resize(pty, t->cols, t->rows);
        s->reader = g_thread_new("conpty-read", read_worker, s);
        s->writer = g_thread_new("conpty-write", write_worker, s);
        g_thread_unref(g_thread_new("conpty-reap", reap_worker, s));
    }
    if (pty && (t->closing || t->stop_requested)) {
        conpty_terminal_terminate(t);
        error = g_error_new_literal(G_IO_ERROR, G_IO_ERROR_CANCELLED, "Terminal stopped during process startup");
    }
    if (r->callback) r->callback(t, pty && !error ? (int)conpty_pty_pid(pty) : -1, error, r->data);
    g_clear_error(&error);
}
void conpty_terminal_spawn_async(ConptyTerminal *t, const char *cwd, const char *const *argv, ConptySpawnCallback callback, void *data) {
    if (t->closing || t->session || t->spawning || !argv || !argv[0]) {
        GError *error = g_error_new_literal(G_IO_ERROR, G_IO_ERROR_PENDING, "Terminal already has a process or invalid command");
        if (callback) callback(t, -1, error, data);
        g_error_free(error); return;
    }
    SpawnRequest *r = g_new0(SpawnRequest, 1);
    r->argv = g_strdupv((char **)argv); r->cwd = g_strdup(cwd); r->cols = t->cols; r->rows = t->rows;
    r->callback = callback; r->data = data; t->spawning = TRUE; t->stop_requested = FALSE;
    GTask *task = g_task_new(t, NULL, spawn_done, NULL);
    g_task_set_task_data(task, r, (GDestroyNotify)request_free);
    g_task_run_in_thread(task, spawn_worker); g_object_unref(task);
}

static gboolean cell_at(ConptyTerminal *t, int logical_row, int col, VTermScreenCell *cell) {
    memset(cell, 0, sizeof *cell);
    if (col < 0 || col >= t->cols || logical_row < 0) return FALSE;
    int history = t->alternate ? 0 : (int)t->history.length;
    if (logical_row < history) {
        HistoryLine *line = g_queue_peek_nth(&t->history, (guint)logical_row);
        if (col >= line->cols) return FALSE;
        *cell = line->cells[col]; return TRUE;
    }
    if (logical_row - history >= t->rows) return FALSE;
    return vterm_screen_get_cell(t->screen, (VTermPos){logical_row - history, col}, cell);
}
static void color(cairo_t *cr, VTermScreen *screen, VTermColor c) {
    vterm_screen_convert_color_to_rgb(screen, &c);
    cairo_set_source_rgb(cr, c.rgb.red / 255., c.rgb.green / 255., c.rgb.blue / 255.);
}
static gboolean is_selected(ConptyTerminal *t, int row, int col) {
    if (!t->selected) return FALSE;
    int a = t->select_start_row * t->cols + t->select_start_col;
    int b = t->select_end_row * t->cols + t->select_end_col;
    int p = row * t->cols + col;
    return p >= MIN(a,b) && p <= MAX(a,b);
}
static void draw(GtkDrawingArea *area, cairo_t *cr, int width, int height, void *data) {
    (void)data; ConptyTerminal *t = CONPTY_TERMINAL(area);
    VTermColor fg, bg; vterm_state_get_default_colors(t->state, &fg, &bg);
    color(cr, t->screen, bg); cairo_paint(cr);
    PangoLayout *layout = gtk_widget_create_pango_layout(GTK_WIDGET(t), NULL);
    pango_layout_set_font_description(layout, t->font);
    int start = t->alternate ? 0 : (int)gtk_adjustment_get_value(t->adjustment);
    int history = t->alternate ? 0 : (int)t->history.length;
    for (int row = 0; row < MIN(t->rows, height / t->ch); row++) {
        for (int col = 0; col < MIN(t->cols, width / t->cw); col++) {
            VTermScreenCell cell;
            if (!cell_at(t, start + row, col, &cell)) continue;
            if (cell.chars[0] == (uint32_t)-1) continue;
            gboolean invert = cell.attrs.reverse ^ is_selected(t, start + row, col);
            gboolean cursor = t->cursor_visible && start + row == history + t->cursor.row && col == t->cursor.col;
            if (cursor) invert = !invert;
            color(cr, t->screen, invert ? cell.fg : cell.bg);
            cairo_rectangle(cr, col * t->cw, row * t->ch, MAX(1,cell.width) * t->cw, t->ch); cairo_fill(cr);
            if (!cell.chars[0] || cell.attrs.conceal) continue;
            char text[VTERM_MAX_CHARS_PER_CELL * 6 + 1]; int n = 0;
            for (int i = 0; i < VTERM_MAX_CHARS_PER_CELL && cell.chars[i]; i++)
                if (g_unichar_validate(cell.chars[i])) n += g_unichar_to_utf8(cell.chars[i], text + n);
            text[n] = 0; pango_layout_set_text(layout, text, n);
            PangoAttrList *attrs = pango_attr_list_new();
            if (cell.attrs.bold) pango_attr_list_insert(attrs, pango_attr_weight_new(PANGO_WEIGHT_BOLD));
            if (cell.attrs.italic) pango_attr_list_insert(attrs, pango_attr_style_new(PANGO_STYLE_ITALIC));
            if (cell.attrs.underline) pango_attr_list_insert(attrs, pango_attr_underline_new(PANGO_UNDERLINE_SINGLE));
            if (cell.attrs.strike) pango_attr_list_insert(attrs, pango_attr_strikethrough_new(TRUE));
            pango_layout_set_attributes(layout, attrs); pango_attr_list_unref(attrs);
            color(cr, t->screen, invert ? cell.bg : cell.fg);
            cairo_move_to(cr, col * t->cw, row * t->ch); pango_cairo_show_layout(cr, layout);
        }
    }
    g_object_unref(layout);
}
static void update_cell_metrics(ConptyTerminal *t) {
    PangoContext *context = gtk_widget_get_pango_context(GTK_WIDGET(t));
    PangoFontMetrics *metrics = pango_context_get_metrics(context, t->font, pango_context_get_language(context));
    int cw = PANGO_PIXELS_CEIL(pango_font_metrics_get_approximate_digit_width(metrics));
    int ch = PANGO_PIXELS_CEIL(pango_font_metrics_get_ascent(metrics) + pango_font_metrics_get_descent(metrics));
    pango_font_metrics_unref(metrics);
    /* approximate_digit_width is only an estimate and often disagrees with the real
     * advance width of a monospaced glyph, which leaves hairline gaps between
     * box-drawing characters and drifts the grid. Measure an actual run instead. */
    PangoLayout *layout = pango_layout_new(context);
    pango_layout_set_font_description(layout, t->font);
    pango_layout_set_text(layout, "MMMMMMMMMM", -1);
    int pw = 0, ph = 0;
    pango_layout_get_size(layout, &pw, &ph);
    g_object_unref(layout);
    if (pw > 0) cw = PANGO_PIXELS_CEIL((double)pw / 10.);
    t->cw = MAX(1, cw); t->ch = MAX(1, ch);
}
void conpty_terminal_set_size(ConptyTerminal *t, int cols, int rows) {
    cols = CLAMP(cols, 1, 32767); rows = CLAMP(rows, 1, 32767);
    if (cols == t->cols && rows == t->rows) return;
    t->cols = cols; t->rows = rows; t->selected = FALSE;
    vterm_set_size(t->vt, rows, cols); vterm_screen_flush_damage(t->screen);
    if (t->session) conpty_pty_resize(t->session->pty, cols, rows);
    update_adjustment(t); gtk_widget_queue_draw(GTK_WIDGET(t));
}
static void resized(GtkDrawingArea *area, int width, int height, void *data) {
    (void)data; ConptyTerminal *t = CONPTY_TERMINAL(area);
    conpty_terminal_set_size(t, MAX(1, width / t->cw), MAX(1, height / t->ch));
}
static VTermModifier modifiers(GdkModifierType state) {
    return ((state & GDK_SHIFT_MASK) ? VTERM_MOD_SHIFT : 0) |
           ((state & GDK_CONTROL_MASK) ? VTERM_MOD_CTRL : 0) |
           ((state & GDK_ALT_MASK) ? VTERM_MOD_ALT : 0);
}
static gboolean key_pressed(GtkEventControllerKey *controller, guint key, guint code, GdkModifierType state, void *data) {
    (void)code; ConptyTerminal *t = data;
    if ((state & (GDK_CONTROL_MASK | GDK_SHIFT_MASK)) == (GDK_CONTROL_MASK | GDK_SHIFT_MASK)) {
        if (key == GDK_KEY_C || key == GDK_KEY_c) { conpty_terminal_copy_clipboard(t, FALSE); return TRUE; }
        if (key == GDK_KEY_V || key == GDK_KEY_v) { conpty_terminal_paste_clipboard(t); return TRUE; }
    }
    VTermKey vtkey = VTERM_KEY_NONE;
    switch (key) {
    case GDK_KEY_Return: case GDK_KEY_KP_Enter: vtkey = VTERM_KEY_ENTER; break;
    case GDK_KEY_Tab: case GDK_KEY_ISO_Left_Tab: vtkey = VTERM_KEY_TAB; break;
    case GDK_KEY_BackSpace: vtkey = VTERM_KEY_BACKSPACE; break;
    case GDK_KEY_Escape: vtkey = VTERM_KEY_ESCAPE; break;
    case GDK_KEY_Up: vtkey = VTERM_KEY_UP; break;
    case GDK_KEY_Down: vtkey = VTERM_KEY_DOWN; break;
    case GDK_KEY_Left: vtkey = VTERM_KEY_LEFT; break;
    case GDK_KEY_Right: vtkey = VTERM_KEY_RIGHT; break;
    case GDK_KEY_Insert: vtkey = VTERM_KEY_INS; break;
    case GDK_KEY_Delete: vtkey = VTERM_KEY_DEL; break;
    case GDK_KEY_Home: vtkey = VTERM_KEY_HOME; break;
    case GDK_KEY_End: vtkey = VTERM_KEY_END; break;
    case GDK_KEY_Page_Up: vtkey = VTERM_KEY_PAGEUP; break;
    case GDK_KEY_Page_Down: vtkey = VTERM_KEY_PAGEDOWN; break;
    default: if (key >= GDK_KEY_F1 && key <= GDK_KEY_F35) vtkey = VTERM_KEY_FUNCTION(key - GDK_KEY_F1 + 1);
    }
    if (vtkey != VTERM_KEY_NONE) { vterm_keyboard_key(t->vt, vtkey, modifiers(state)); return TRUE; }
    if (!(state & (GDK_CONTROL_MASK | GDK_ALT_MASK)) &&
        gtk_im_context_filter_keypress(t->im, gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(controller)))) return TRUE;
    gunichar ch = gdk_keyval_to_unicode(key);
    if (ch) { vterm_keyboard_unichar(t->vt, ch, modifiers(state)); return TRUE; }
    return FALSE;
}
static void commit(GtkIMContext *im, const char *text, gpointer data) {
    (void)im; ConptyTerminal *t = data;
    for (const char *p = text; *p; p = g_utf8_next_char(p)) vterm_keyboard_unichar(t->vt, g_utf8_get_char(p), VTERM_MOD_NONE);
}
static void focus_enter(GtkEventControllerFocus *c, void *data) { (void)c; gtk_im_context_focus_in(CONPTY_TERMINAL(data)->im); }
static void focus_leave(GtkEventControllerFocus *c, void *data) { (void)c; gtk_im_context_focus_out(CONPTY_TERMINAL(data)->im); }
static void point(ConptyTerminal *t, double x, double y, int *row, int *col) {
    *row = CLAMP((int)(y / t->ch), 0, t->rows - 1);
    *col = CLAMP((int)(x / t->cw), 0, t->cols - 1);
}
static void pressed(GtkGestureClick *g, int n, double x, double y, void *data) {
    (void)n; ConptyTerminal *t = data; gtk_widget_grab_focus(GTK_WIDGET(t)); int row, col; point(t,x,y,&row,&col);
    guint button = gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(g));
    GdkModifierType state = gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(g));
    if (t->mouse_mode && !(state & GDK_SHIFT_MASK)) {
        vterm_mouse_move(t->vt, row, col, modifiers(state)); vterm_mouse_button(t->vt, button, TRUE, modifiers(state));
    } else if (button == 1) {
        row += t->alternate ? 0 : (int)gtk_adjustment_get_value(t->adjustment);
        t->select_start_row = t->select_end_row = row; t->select_start_col = t->select_end_col = col;
        t->selecting = t->selected = TRUE; gtk_widget_queue_draw(GTK_WIDGET(t));
    }
}
static void released(GtkGestureClick *g, int n, double x, double y, void *data) {
    (void)n; (void)x; (void)y; ConptyTerminal *t = data;
    if (t->selecting) t->selecting = FALSE;
    else if (t->mouse_mode) vterm_mouse_button(t->vt, gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(g)), FALSE,
        modifiers(gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(g))));
}
static void motion(GtkEventControllerMotion *controller, double x, double y, void *data) {
    ConptyTerminal *t = data; int row,col; point(t,x,y,&row,&col);
    if (t->selecting) {
        t->select_end_row = row + (t->alternate ? 0 : (int)gtk_adjustment_get_value(t->adjustment));
        t->select_end_col = col; gtk_widget_queue_draw(GTK_WIDGET(t));
    } else if (t->mouse_mode) vterm_mouse_move(t->vt, row, col,
        modifiers(gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(controller))));
}
static gboolean scroll(GtkEventControllerScroll *controller, double dx, double dy, void *data) {
    (void)dx; ConptyTerminal *t = data;
    if (dy == 0) return FALSE;
    if (t->mouse_mode) {
        VTermModifier mod = modifiers(gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(controller)));
        int button = dy < 0 ? 4 : 5;
        /* Wheel steps are presses only; there is no wheel-button release. */
        vterm_mouse_button(t->vt, button, TRUE, mod);
    } else gtk_adjustment_set_value(t->adjustment, gtk_adjustment_get_value(t->adjustment) + dy * 3);
    return TRUE;
}
static void paste_done(GObject *clipboard, GAsyncResult *result, void *data) {
    ConptyTerminal *t = data; char *text = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(clipboard), result, NULL);
    if (text) {
        vterm_keyboard_start_paste(t->vt); conpty_terminal_feed_child(t, text, -1); vterm_keyboard_end_paste(t->vt); g_free(text);
    }
    g_object_unref(t);
}
void conpty_terminal_paste_clipboard(ConptyTerminal *t) {
    gdk_clipboard_read_text_async(gtk_widget_get_clipboard(GTK_WIDGET(t)), NULL, paste_done, g_object_ref(t));
}
void conpty_terminal_copy_clipboard(ConptyTerminal *t, gboolean html) {
    if (!t->selected) return;
    int a = t->select_start_row * t->cols + t->select_start_col;
    int b = t->select_end_row * t->cols + t->select_end_col;
    GString *text = g_string_new(NULL);
    for (int p = MIN(a,b); p <= MAX(a,b); p++) {
        VTermScreenCell cell;
        if (p > MIN(a,b) && p % t->cols == 0) g_string_append_c(text, '\n');
        if (cell_at(t, p / t->cols, p % t->cols, &cell) && cell.chars[0] != (uint32_t)-1) {
            if (!cell.chars[0]) g_string_append_c(text, ' ');
            for (int j = 0; j < VTERM_MAX_CHARS_PER_CELL && cell.chars[j]; j++)
                if (g_unichar_validate(cell.chars[j])) g_string_append_unichar(text, cell.chars[j]);
        }
    }
    GdkClipboard *clipboard = gtk_widget_get_clipboard(GTK_WIDGET(t));
    if (html) {
        char *escaped = g_markup_escape_text(text->str, text->len);
        char *markup = g_strconcat("<pre>", escaped, "</pre>", NULL);
        GBytes *bytes = g_bytes_new_take(markup, strlen(markup));
        GdkContentProvider *provider = gdk_content_provider_new_for_bytes("text/html", bytes);
        gdk_clipboard_set_content(clipboard, provider); g_object_unref(provider); g_bytes_unref(bytes); g_free(escaped);
    } else gdk_clipboard_set_text(clipboard, text->str);
    g_string_free(text, TRUE);
}
void conpty_terminal_set_colors(ConptyTerminal *t, const GdkRGBA *fg, const GdkRGBA *bg, const GdkRGBA *palette, gsize size) {
    VTermColor f,b; vterm_state_get_default_colors(t->state, &f,&b);
    if (!fg && size >= 8) fg = &palette[7];
    if (!bg && size) bg = &palette[0];
    if (fg) vterm_color_rgb(&f, (uint8_t)(fg->red*255), (uint8_t)(fg->green*255), (uint8_t)(fg->blue*255));
    if (bg) vterm_color_rgb(&b, (uint8_t)(bg->red*255), (uint8_t)(bg->green*255), (uint8_t)(bg->blue*255));
    vterm_screen_set_default_colors(t->screen,&f,&b);
    for (gsize i=0; i < MIN(size,256); i++) {
        VTermColor c; vterm_color_rgb(&c, (uint8_t)(palette[i].red*255), (uint8_t)(palette[i].green*255), (uint8_t)(palette[i].blue*255));
        vterm_state_set_palette_color(t->state, (int)i, &c);
    }
    gtk_widget_queue_draw(GTK_WIDGET(t));
}
void conpty_terminal_set_font_description(ConptyTerminal *t, PangoFontDescription *description) {
    if (!description) return;
    if (t->font && pango_font_description_equal(t->font, description)) return;
    pango_font_description_free(t->font);
    t->font = pango_font_description_copy(description);
    update_cell_metrics(t);
    t->selected = FALSE;
    int width = gtk_widget_get_width(GTK_WIDGET(t)), height = gtk_widget_get_height(GTK_WIDGET(t));
    if (width > 0 && height > 0) conpty_terminal_set_size(t, MAX(1, width / t->cw), MAX(1, height / t->ch));
    gtk_widget_queue_draw(GTK_WIDGET(t));
}
void conpty_terminal_set_font(ConptyTerminal *t, const char *font_description) {
    if (!font_description) return;
    PangoFontDescription *description = pango_font_description_from_string(font_description);
    conpty_terminal_set_font_description(t, description);
    pango_font_description_free(description);
}
char *conpty_terminal_dup_font(ConptyTerminal *t) { return pango_font_description_to_string(t->font); }
PangoFontDescription *conpty_terminal_dup_font_description(ConptyTerminal *t) { return pango_font_description_copy(t->font); }
char *conpty_terminal_dup_text(ConptyTerminal *t) {
    gsize capacity = ((gsize)t->cols * VTERM_MAX_CHARS_PER_CELL * 6 + 1) * t->rows + 1;
    char *text = g_malloc(capacity);
    size_t n = vterm_screen_get_text(t->screen, text, capacity - 1, (VTermRect){0,t->rows,0,t->cols});
    text[n] = 0; return text;
}
int conpty_terminal_get_column_count(ConptyTerminal *t) { return t->cols; }
int conpty_terminal_get_row_count(ConptyTerminal *t) { return t->rows; }
int conpty_terminal_get_char_width(ConptyTerminal *t) { return t->cw; }
int conpty_terminal_get_char_height(ConptyTerminal *t) { return t->ch; }
GtkAdjustment *conpty_terminal_get_vadjustment(ConptyTerminal *t) { return t->adjustment; }
static void adjustment_changed(GtkAdjustment *a, void *data) { (void)a; gtk_widget_queue_draw(GTK_WIDGET(data)); }
static void realize(GtkWidget *widget) {
    GTK_WIDGET_CLASS(conpty_terminal_parent_class)->realize(widget);
    gtk_im_context_set_client_widget(CONPTY_TERMINAL(widget)->im, widget);
}
static void unrealize(GtkWidget *widget) {
    ConptyTerminal *t = CONPTY_TERMINAL(widget);
    if (t->im) {
        gtk_im_context_focus_out(t->im);
        gtk_im_context_set_client_widget(t->im, NULL);
    }
    GTK_WIDGET_CLASS(conpty_terminal_parent_class)->unrealize(widget);
}
static void dispose(GObject *object) {
    ConptyTerminal *t = CONPTY_TERMINAL(object);
    /* Unrealize is temporary during libpanel maximize/reparent. The process
     * belongs to the widget object, not to one realization of its native view. */
    t->closing = TRUE;
    conpty_terminal_terminate(t);
    if (t->session) { g_weak_ref_set(&t->session->widget, NULL); t->session = NULL; }
    if (t->im) gtk_im_context_set_client_widget(t->im, NULL);
    g_clear_object(&t->im); g_clear_object(&t->adjustment);
    G_OBJECT_CLASS(conpty_terminal_parent_class)->dispose(object);
}
static void finalize(GObject *object) {
    ConptyTerminal *t = CONPTY_TERMINAL(object);
    vterm_free(t->vt); pango_font_description_free(t->font); g_queue_clear_full(&t->history, g_free);
    G_OBJECT_CLASS(conpty_terminal_parent_class)->finalize(object);
}
static void conpty_terminal_class_init(ConptyTerminalClass *klass) {
    G_OBJECT_CLASS(klass)->dispose = dispose; G_OBJECT_CLASS(klass)->finalize = finalize;
    GTK_WIDGET_CLASS(klass)->realize = realize;
    GTK_WIDGET_CLASS(klass)->unrealize = unrealize;
    signals[CHILD_EXITED] = g_signal_new("child-exited", G_TYPE_FROM_CLASS(klass), G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_INT);
    signals[BELL] = g_signal_new("bell", G_TYPE_FROM_CLASS(klass), G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 0);
}
static void conpty_terminal_init(ConptyTerminal *t) {
    t->cols = 80; t->rows = 24; t->cursor_visible = TRUE;
    g_queue_init(&t->history);
    t->vt = vterm_new(t->rows, t->cols); vterm_set_utf8(t->vt, TRUE);
    t->screen = vterm_obtain_screen(t->vt); t->state = vterm_obtain_state(t->vt);
    t->adjustment = g_object_ref_sink(gtk_adjustment_new(0,0,t->rows,1,t->rows,t->rows));
    vterm_screen_set_callbacks(t->screen, &screen_callbacks, t);
    vterm_output_set_callback(t->vt, terminal_output, t);
    vterm_screen_enable_altscreen(t->screen, TRUE); vterm_screen_reset(t->screen, TRUE);
    const char *requested_font = g_getenv("CONPTY_TERMINAL_FONT");
    t->font = pango_font_description_from_string(
        requested_font && *requested_font ? requested_font : "Monospace 11");
    update_cell_metrics(t);
    gtk_widget_set_focusable(GTK_WIDGET(t), TRUE);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(t),draw,NULL,NULL);
    g_signal_connect(t,"resize",G_CALLBACK(resized),NULL);
    g_signal_connect_object(t->adjustment,"value-changed",G_CALLBACK(adjustment_changed),t,0);
    t->im = gtk_im_multicontext_new();
    g_signal_connect(t->im,"commit",G_CALLBACK(commit),t);
    GtkEventController *key = gtk_event_controller_key_new();
    g_signal_connect(key,"key-pressed",G_CALLBACK(key_pressed),t); gtk_widget_add_controller(GTK_WIDGET(t),key);
    GtkEventController *focus = gtk_event_controller_focus_new();
    g_signal_connect(focus,"enter",G_CALLBACK(focus_enter),t); g_signal_connect(focus,"leave",G_CALLBACK(focus_leave),t);
    gtk_widget_add_controller(GTK_WIDGET(t),focus);
    GtkGesture *click = gtk_gesture_click_new(); gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click),0);
    g_signal_connect(click,"pressed",G_CALLBACK(pressed),t); g_signal_connect(click,"released",G_CALLBACK(released),t);
    gtk_widget_add_controller(GTK_WIDGET(t),GTK_EVENT_CONTROLLER(click));
    GtkEventController *move = gtk_event_controller_motion_new();
    g_signal_connect(move,"motion",G_CALLBACK(motion),t); gtk_widget_add_controller(GTK_WIDGET(t),move);
    GtkEventController *wheel = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
    g_signal_connect(wheel,"scroll",G_CALLBACK(scroll),t); gtk_widget_add_controller(GTK_WIDGET(t),wheel);
}
GtkWidget *conpty_terminal_new(void) { return g_object_new(CONPTY_TYPE_TERMINAL,NULL); }
