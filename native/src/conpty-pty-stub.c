/* Allows renderer validation on Unix; Unix deployments continue using VTE. */
#include <stdio.h>
#include "conpty-pty.h"
ConptyPty *conpty_pty_open(const char *const *argv, const char *cwd, int cols, int rows, char *error, size_t n) {
    (void)argv; (void)cwd; (void)cols; (void)rows;
    snprintf(error, n, "ConPTY is available only on Windows"); return NULL;
}
int conpty_pty_read(ConptyPty *p, char *b, size_t n) { (void)p; (void)b; (void)n; return 0; }
int conpty_pty_write(ConptyPty *p, const char *b, size_t n) { (void)p; (void)b; (void)n; return 0; }
void conpty_pty_resize(ConptyPty *p, int c, int r) { (void)p; (void)c; (void)r; }
uint32_t conpty_pty_pid(ConptyPty *p) { (void)p; return 0; }
uint32_t conpty_pty_wait(ConptyPty *p) { (void)p; return 1; }
void conpty_pty_terminate(ConptyPty *p) { (void)p; }
void conpty_pty_disconnect(ConptyPty *p) { (void)p; }
void conpty_pty_free(ConptyPty *p) { (void)p; }
