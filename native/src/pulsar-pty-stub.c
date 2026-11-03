/* Allows renderer validation on Unix; Unix deployments continue using VTE. */
#include <stdio.h>
#include "pulsar-pty.h"
PulsarPty *pulsar_pty_open(const char *const *argv, const char *cwd, int cols, int rows, char *error, size_t n) {
    (void)argv; (void)cwd; (void)cols; (void)rows;
    snprintf(error, n, "ConPTY is available only on Windows"); return NULL;
}
int pulsar_pty_read(PulsarPty *p, char *b, size_t n) { (void)p; (void)b; (void)n; return 0; }
int pulsar_pty_write(PulsarPty *p, const char *b, size_t n) { (void)p; (void)b; (void)n; return 0; }
void pulsar_pty_resize(PulsarPty *p, int c, int r) { (void)p; (void)c; (void)r; }
uint32_t pulsar_pty_pid(PulsarPty *p) { (void)p; return 0; }
uint32_t pulsar_pty_wait(PulsarPty *p) { (void)p; return 1; }
void pulsar_pty_terminate(PulsarPty *p) { (void)p; }
void pulsar_pty_disconnect(PulsarPty *p) { (void)p; }
void pulsar_pty_free(PulsarPty *p) { (void)p; }
