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
        if (command == 'f') {
            char chunk[4096];
            for (size_t i = 0; i < sizeof chunk; i++) chunk[i] = 'x';
            chunk[sizeof chunk - 2] = '\r'; chunk[sizeof chunk - 1] = '\n';
            for (int i = 0; i < 64; i++)
                if (!WriteFile(output, chunk, sizeof chunk, &count, NULL)) return 3;
            const char final[] = "\r\nsession-final-output\r\n";
            if (!WriteFile(output, final, sizeof final - 1, &count, NULL)) return 3;
            return 0;
        }
        if (command == 'p') {
            const char reply[] = "session-pong\r\n";
            if (!WriteFile(output, reply, sizeof reply - 1, &count, NULL)) return 3;
        }
    }
    return 4;
}
