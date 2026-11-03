#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef NTDDI_VERSION
#define NTDDI_VERSION 0x0A000006
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <string.h>
#include "pulsar-pty.h"

struct PulsarPty {
    HPCON console;
    HANDLE input, output, process;
    DWORD pid;
    SRWLOCK lock;
};

static wchar_t *utf16(const char *s) {
    if (!s) return NULL;
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, NULL, 0);
    if (!n) return NULL;
    wchar_t *w = calloc((size_t)n, sizeof *w);
    if (w) MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, w, n);
    return w;
}

/* Quote each argument according to the Windows CRT backslash/quote rules.
 * Always quote, including empty strings. No shell expansion is involved. */
static wchar_t *command_line(const char *const *argv) {
    size_t capacity = 1;
    for (size_t i = 0; argv[i]; i++) capacity += 2 * strlen(argv[i]) + 4;
    wchar_t *result = calloc(capacity, sizeof *result), *out = result;
    if (!result) return NULL;
    for (size_t i = 0; argv[i]; i++) {
        wchar_t *arg = utf16(argv[i]);
        if (!arg) { free(result); return NULL; }
        if (i) *out++ = L' ';
        *out++ = L'"';
        for (wchar_t *p = arg; ; ) {
            size_t slashes = 0;
            while (*p == L'\\') { slashes++; p++; }
            size_t count = (*p == L'"' || !*p) ? slashes * 2 : slashes;
            while (count--) *out++ = L'\\';
            if (!*p) break;
            if (*p == L'"') *out++ = L'\\';
            *out++ = *p++;
        }
        *out++ = L'"';
        free(arg);
    }
    *out = 0;
    return result;
}

PulsarPty *pulsar_pty_open(const char *const *argv, const char *cwd,
                         int cols, int rows, char *error, size_t error_size) {
    HANDLE in_read = NULL, out_write = NULL;
    PulsarPty *p = calloc(1, sizeof *p);
    STARTUPINFOEXW startup = {0};
    PROCESS_INFORMATION process = {0};
    wchar_t *line = NULL, *directory = NULL;
    SIZE_T bytes = 0;
    DWORD failure = ERROR_INVALID_PARAMETER;
    if (!p || !argv || !argv[0] || cols < 1 || rows < 1 || cols > 32767 || rows > 32767) goto fail;
    InitializeSRWLock(&p->lock);
    if (!CreatePipe(&in_read, &p->input, NULL, 0) ||
        !CreatePipe(&p->output, &out_write, NULL, 0)) { failure = GetLastError(); goto fail; }
    HRESULT hr = CreatePseudoConsole((COORD){(SHORT)cols, (SHORT)rows}, in_read, out_write, 0, &p->console);
    if (FAILED(hr)) { failure = (DWORD)hr; goto fail; }
    CloseHandle(in_read); in_read = NULL;
    CloseHandle(out_write); out_write = NULL;
    InitializeProcThreadAttributeList(NULL, 1, 0, &bytes);
    startup.lpAttributeList = malloc(bytes);
    if (!startup.lpAttributeList) { failure = ERROR_NOT_ENOUGH_MEMORY; goto fail; }
    if (!InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &bytes)) {
        free(startup.lpAttributeList); startup.lpAttributeList = NULL;
        failure = GetLastError(); goto fail;
    }
    if (!UpdateProcThreadAttribute(startup.lpAttributeList, 0,
            PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE, p->console, sizeof p->console, NULL, NULL)) {
        failure = GetLastError(); goto fail;
    }
    line = command_line(argv);
    directory = utf16(cwd);
    if (!line || (cwd && !directory)) { failure = ERROR_NO_UNICODE_TRANSLATION; goto fail; }
    startup.StartupInfo.cb = sizeof startup;
    if (!CreateProcessW(NULL, line, NULL, NULL, FALSE, EXTENDED_STARTUPINFO_PRESENT,
                        NULL, directory, &startup.StartupInfo, &process)) {
        failure = GetLastError(); goto fail;
    }
    CloseHandle(process.hThread);
    p->process = process.hProcess; p->pid = process.dwProcessId;
    DeleteProcThreadAttributeList(startup.lpAttributeList);
    free(startup.lpAttributeList); free(line); free(directory);
    return p;
fail:
    if (error && error_size) snprintf(error, error_size, "ConPTY startup failed (Windows error %lu)", (unsigned long)failure);
    if (startup.lpAttributeList) { DeleteProcThreadAttributeList(startup.lpAttributeList); free(startup.lpAttributeList); }
    free(line); free(directory);
    if (in_read) CloseHandle(in_read);
    if (out_write) CloseHandle(out_write);
    if (p) {
        /* No reader exists yet: close the read end before closing ConPTY. */
        if (p->output) { CloseHandle(p->output); p->output = NULL; }
        if (p->console) ClosePseudoConsole(p->console);
        if (p->input) CloseHandle(p->input);
        free(p);
    }
    return NULL;
}

int pulsar_pty_read(PulsarPty *p, char *bytes, size_t size) {
    DWORD n = 0;
    return ReadFile(p->output, bytes, (DWORD)size, &n, NULL) ? (int)n : 0;
}
int pulsar_pty_write(PulsarPty *p, const char *bytes, size_t size) {
    while (size) {
        DWORD n = 0;
        DWORD chunk = size > 0x7fffffff ? 0x7fffffff : (DWORD)size;
        if (!WriteFile(p->input, bytes, chunk, &n, NULL) || !n) return 0;
        bytes += n; size -= n;
    }
    return 1;
}
void pulsar_pty_resize(PulsarPty *p, int cols, int rows) {
    if (cols < 1 || rows < 1 || cols > 32767 || rows > 32767) return;
    AcquireSRWLockShared(&p->lock);
    if (p->console) ResizePseudoConsole(p->console, (COORD){(SHORT)cols, (SHORT)rows});
    ReleaseSRWLockShared(&p->lock);
}
uint32_t pulsar_pty_pid(PulsarPty *p) { return p->pid; }
uint32_t pulsar_pty_wait(PulsarPty *p) {
    DWORD status = 1;
    WaitForSingleObject(p->process, INFINITE);
    GetExitCodeProcess(p->process, &status);
    return status;
}
void pulsar_pty_terminate(PulsarPty *p) { TerminateProcess(p->process, 1); }
void pulsar_pty_disconnect(PulsarPty *p) {
    AcquireSRWLockExclusive(&p->lock);
    HPCON console = p->console; p->console = NULL;
    ReleaseSRWLockExclusive(&p->lock);
    if (console) ClosePseudoConsole(console);
}
void pulsar_pty_free(PulsarPty *p) {
    CloseHandle(p->input); CloseHandle(p->output); CloseHandle(p->process); free(p);
}
