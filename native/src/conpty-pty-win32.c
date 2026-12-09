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
#include "conpty-pty.h"

typedef HRESULT (WINAPI *CreateConsole)(COORD, HANDLE, HANDLE, DWORD, HPCON *);
typedef HRESULT (WINAPI *ResizeConsole)(HPCON, COORD);
typedef void (WINAPI *CloseConsole)(HPCON);
static INIT_ONCE runtime_once = INIT_ONCE_STATIC_INIT;
static CreateConsole create_console = CreatePseudoConsole;
static ResizeConsole resize_console = ResizePseudoConsole;
static CloseConsole close_console = ClosePseudoConsole;
static DWORD runtime_error;
static const char runtime_anchor;

/* Prefer the app-local Microsoft redistributable, never a DLL from the current
 * directory or PATH. Keep it loaded: sessions and reapers retain its handles. */
static BOOL CALLBACK initialize_runtime(PINIT_ONCE once, PVOID parameter, PVOID *context) {
    (void)once; (void)parameter; (void)context;
    HMODULE owner = NULL;
    wchar_t path[32768];
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCWSTR)&runtime_anchor, &owner)) {
        runtime_error = GetLastError(); return TRUE;
    }
    DWORD length = GetModuleFileNameW(owner, path, ARRAYSIZE(path));
    if (!length || length >= ARRAYSIZE(path)) {
        runtime_error = length ? ERROR_INSUFFICIENT_BUFFER : GetLastError(); return TRUE;
    }
    wchar_t *name = wcsrchr(path, L'\\');
    if (!name || (size_t)(name + 1 - path) + ARRAYSIZE(L"conpty.dll") > ARRAYSIZE(path)) {
        runtime_error = ERROR_INSUFFICIENT_BUFFER; return TRUE;
    }
    wcscpy(name + 1, L"conpty.dll");
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) {
        DWORD error = GetLastError();
        if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) runtime_error = error;
        return TRUE; /* No bundled runtime: retain the system implementation. */
    }
    HMODULE runtime = LoadLibraryExW(path, NULL, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (!runtime) { runtime_error = GetLastError(); return TRUE; }
    CreateConsole create = (CreateConsole)GetProcAddress(runtime, "ConptyCreatePseudoConsole");
    ResizeConsole resize = (ResizeConsole)GetProcAddress(runtime, "ConptyResizePseudoConsole");
    CloseConsole close = (CloseConsole)GetProcAddress(runtime, "ConptyClosePseudoConsole");
    if (!create || !resize || !close) {
        runtime_error = ERROR_PROC_NOT_FOUND; FreeLibrary(runtime); return TRUE;
    }
    create_console = create; resize_console = resize; close_console = close;
    return TRUE;
}

struct ConptyPty {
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

ConptyPty *conpty_pty_open(const char *const *argv, const char *cwd,
                         int cols, int rows, char *error, size_t error_size) {
    HANDLE in_read = NULL, out_write = NULL;
    ConptyPty *p = calloc(1, sizeof *p);
    STARTUPINFOEXW startup = {0};
    PROCESS_INFORMATION process = {0};
    wchar_t *line = NULL, *directory = NULL;
    SIZE_T bytes = 0;
    DWORD failure = ERROR_INVALID_PARAMETER;
    if (!p || !argv || !argv[0] || cols < 1 || rows < 1 || cols > 32767 || rows > 32767) goto fail;
    InitOnceExecuteOnce(&runtime_once, initialize_runtime, NULL, NULL);
    if (runtime_error) { failure = runtime_error; goto fail; }
    InitializeSRWLock(&p->lock);
    if (!CreatePipe(&in_read, &p->input, NULL, 0) ||
        !CreatePipe(&p->output, &out_write, NULL, 0)) { failure = GetLastError(); goto fail; }
    HRESULT hr = create_console((COORD){(SHORT)cols, (SHORT)rows}, in_read, out_write, 0, &p->console);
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
    /* NULL standard handles ask ConPTY to supply its own, even when the host's
     * stdout/stderr are redirected. bInheritHandles alone does not ensure this. */
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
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
        if (p->console) close_console(p->console);
        if (p->input) CloseHandle(p->input);
        free(p);
    }
    return NULL;
}

int conpty_pty_read(ConptyPty *p, char *bytes, size_t size) {
    DWORD n = 0;
    return ReadFile(p->output, bytes, (DWORD)size, &n, NULL) ? (int)n : 0;
}
int conpty_pty_write(ConptyPty *p, const char *bytes, size_t size) {
    while (size) {
        DWORD n = 0;
        DWORD chunk = size > 0x7fffffff ? 0x7fffffff : (DWORD)size;
        if (!WriteFile(p->input, bytes, chunk, &n, NULL) || !n) return 0;
        bytes += n; size -= n;
    }
    return 1;
}
void conpty_pty_resize(ConptyPty *p, int cols, int rows) {
    if (cols < 1 || rows < 1 || cols > 32767 || rows > 32767) return;
    AcquireSRWLockShared(&p->lock);
    if (p->console) resize_console(p->console, (COORD){(SHORT)cols, (SHORT)rows});
    ReleaseSRWLockShared(&p->lock);
}
uint32_t conpty_pty_pid(ConptyPty *p) { return p->pid; }
uint32_t conpty_pty_wait(ConptyPty *p) {
    DWORD status = 1;
    WaitForSingleObject(p->process, INFINITE);
    GetExitCodeProcess(p->process, &status);
    return status;
}
void conpty_pty_terminate(ConptyPty *p) { TerminateProcess(p->process, 1); }
void conpty_pty_disconnect(ConptyPty *p) {
    AcquireSRWLockExclusive(&p->lock);
    HPCON console = p->console; p->console = NULL;
    ReleaseSRWLockExclusive(&p->lock);
    if (console) close_console(console);
}
void conpty_pty_free(ConptyPty *p) {
    CloseHandle(p->input); CloseHandle(p->output); CloseHandle(p->process); free(p);
}
