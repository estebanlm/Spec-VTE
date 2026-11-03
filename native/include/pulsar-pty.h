#ifndef PULSAR_PTY_H
#define PULSAR_PTY_H
#include <stddef.h>
#include <stdint.h>
typedef struct PulsarPty PulsarPty;
/* UTF-8 argv, including executable, terminated by NULL. */
PulsarPty *pulsar_pty_open(const char *const *argv, const char *cwd,
                         int cols, int rows, char *error, size_t error_size);
int pulsar_pty_read(PulsarPty *, char *, size_t);
int pulsar_pty_write(PulsarPty *, const char *, size_t);
void pulsar_pty_resize(PulsarPty *, int cols, int rows);
uint32_t pulsar_pty_pid(PulsarPty *);
uint32_t pulsar_pty_wait(PulsarPty *);
void pulsar_pty_terminate(PulsarPty *);
/* Called by reaper while reader continues draining output. */
void pulsar_pty_disconnect(PulsarPty *);
/* Call only after reader and writer have stopped. */
void pulsar_pty_free(PulsarPty *);
#endif
