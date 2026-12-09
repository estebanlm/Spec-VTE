#define WIN32_LEAN_AND_MEAN
#include <windows.h>

int main(void) {
    HANDLE input = GetStdHandle(STD_INPUT_HANDLE), output = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD count;
    if (!SetConsoleMode(input, ENABLE_VIRTUAL_TERMINAL_INPUT) ||
        !SetConsoleMode(output, ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING)) return 1;
    const char ready[] = "session-ready\r\n";
    if (!WriteFile(output, ready, sizeof ready - 1, &count, NULL)) return 2;
    char command;
    while (ReadFile(input, &command, 1, &count, NULL) && count) {
        if (command == 'q') return 0;
        if (command == 'p') {
            const char reply[] = "session-pong\r\n";
            if (!WriteFile(output, reply, sizeof reply - 1, &count, NULL)) return 3;
        }
    }
    return 4;
}
