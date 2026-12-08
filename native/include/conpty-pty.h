#ifndef CONPTY_PTY_H
#define CONPTY_PTY_H
#include <stddef.h>
#include <stdint.h>
typedef struct ConptyPty ConptyPty;
/* UTF-8 argv, including executable, terminated by NULL. */
ConptyPty *conpty_pty_open(const char *const *argv, const char *cwd,
                         int cols, int rows, char *error, size_t error_size);
int conpty_pty_read(ConptyPty *, char *, size_t);
int conpty_pty_write(ConptyPty *, const char *, size_t);
void conpty_pty_resize(ConptyPty *, int cols, int rows);
uint32_t conpty_pty_pid(ConptyPty *);
uint32_t conpty_pty_wait(ConptyPty *);
void conpty_pty_terminate(ConptyPty *);
/* Called by reaper while reader continues draining output. */
void conpty_pty_disconnect(ConptyPty *);
/* Call only after reader and writer have stopped. */
void conpty_pty_free(ConptyPty *);
#endif
