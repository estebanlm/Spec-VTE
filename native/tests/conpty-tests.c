#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "pulsar-pty.h"
typedef struct { PulsarPty *pty; char text[65536]; size_t used; } Capture;
static DWORD WINAPI read_output(void *data) {
    Capture *c = data; char bytes[4096]; int n;
    while ((n = pulsar_pty_read(c->pty,bytes,sizeof bytes)) > 0) {
        size_t keep = (size_t)n;
        if (keep > sizeof c->text - c->used - 1) keep = sizeof c->text - c->used - 1;
        memcpy(c->text+c->used,bytes,keep); c->used += keep;
    }
    c->text[c->used] = 0; return 0;
}
int main(void) {
    char error[256];
    const char *invalid[] = {"pulsar-deliberately-nonexistent-command.exe",NULL};
    PulsarPty *p = pulsar_pty_open(invalid,NULL,80,24,error,sizeof error);
    if (p || !strstr(error,"startup failed")) return 1;
    const char *argv[] = {"powershell.exe","-NoLogo","-NoProfile","-NonInteractive",
        "-Command","[Console]::WriteLine('pulsar-conpty-ready'); exit 7",NULL};
    p = pulsar_pty_open(argv,NULL,80,24,error,sizeof error);
    if (!p) { fprintf(stderr,"%s\n",error); return 1; }
    Capture capture = {.pty=p};
    HANDLE reader = CreateThread(NULL,0,read_output,&capture,0,NULL);
    if (!reader) return 1;
    pulsar_pty_resize(p,120,40);
    uint32_t status = pulsar_pty_wait(p);
    pulsar_pty_disconnect(p);
    if (WaitForSingleObject(reader,10000) != WAIT_OBJECT_0) { fprintf(stderr,"Output reader did not finish\n"); return 1; }
    CloseHandle(reader); pulsar_pty_free(p);
    if (status != 7 || !strstr(capture.text,"pulsar-conpty-ready")) {
        fprintf(stderr,"Unexpected exit %lu or output: %s\n",(unsigned long)status,capture.text); return 1;
    }
    puts("PASS: failed spawn, PowerShell output, resize, exit status and drained shutdown"); return 0;
}
