#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>

/* A raw-input TUI stand-in: request the same mouse modes as OpenCode and verify
 * that SGR reports written by the host survive ConPTY without translation/loss. */
int main(void) {
    HANDLE input = GetStdHandle(STD_INPUT_HANDLE), output = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD input_mode, output_mode, count;
    if (!GetConsoleMode(input, &input_mode) || !GetConsoleMode(output, &output_mode)) return 1;
    if (!SetConsoleMode(input, ENABLE_VIRTUAL_TERMINAL_INPUT) ||
        !SetConsoleMode(output, ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING)) return 2;
    const char modes[] = "\033[?1000h\033[?1002h\033[?1003h\033[?1006h";
    if (!WriteFile(output, modes, sizeof modes - 1, &count, NULL)) return 3;
    const char ready[] = "mouse-ready";
    if (!WriteFile(output, ready, sizeof ready - 1, &count, NULL)) return 3;
    const char expected[] = "\033[<64;10;5M\033[<65;10;5M\033[<0;10;5M\033[<0;10;5m";
    char received[1024] = {0};
    size_t used = 0;
    while (!strstr(received, expected)) {
        if (used == sizeof received - 1) return 5;
        if (!ReadFile(input, received + used, (DWORD)(sizeof received - 1 - used), &count, NULL) || !count) return 4;
        used += count;
        received[used] = 0;
    }
    const char reset[] = "\033[?1003l\033[?1002l\033[?1000l\033[?1006l";
    WriteFile(output, reset, sizeof reset - 1, &count, NULL);
    SetConsoleMode(input, input_mode); SetConsoleMode(output, output_mode);
    return 0;
}
