# ConPTY GTK4 terminal prototype

This library provides the Windows terminal widget for Spec-VTE. It combines
GTK4/Pango/Cairo, libvterm 0.3 and ConPTY. Linux and macOS continue to use VTE;
the Unix build here is for renderer development and deliberately cannot spawn
processes.

The public C ABI is in `include/conpty-terminal.h`. Calls to this API must be
made on the GTK main thread. Process startup and pipe I/O run on workers;
output and process notifications are delivered on GLib's default main context.
One widget owns one process session. Closing its native view terminates that
session. The API reports Windows process exit codes through `child-exited`.

## Build with MSYS2 GCC

Use the same environment and architecture as Pulsar's GTK4 libraries. For
UCRT64, run these commands in the **MSYS2 UCRT64** shell:

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-gcc \
  mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja \
  mingw-w64-ucrt-x86_64-pkgconf mingw-w64-ucrt-x86_64-gtk4 \
  mingw-w64-ucrt-x86_64-libvterm
cmake -S native -B build/native -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/native
ctest --test-dir build/native --output-on-failure
./build/native/terminal-demo.exe
```

For a MINGW64 Pulsar build, use the MINGW64 shell and corresponding
`mingw-w64-x86_64-*` packages throughout. Do not mix UCRT64 and MINGW64 DLLs.
The build targets the ConPTY API introduced in Windows 10 1809.

`libconpty-gtk4.dll`, GTK4, libvterm and their runtime DLLs must be
visible to the Windows DLL loader when Pharo starts. During development,
launch Pharo from the matching MSYS2 shell with the build directory on PATH.
For distribution, package the DLL and its dependencies alongside the existing
GTK runtime, respecting dependency licenses. Do not distribute an MSYS-linked
binary as a substitute for a MinGW/UCRT binary.

Pushing a `v*` tag runs `.github/workflows/release.yml`, which builds on
MSYS2/UCRT64 and attaches `conpty-gtk4-<tag>-ucrt64.zip` to the release. It
contains `bin/libconpty-gtk4.dll`, `bin/libvterm-0.dll`, `lib/libconpty-gtk4.dll.a`,
`include/conpty-terminal.h`, `LICENSE` and this README. GTK4 and its own
dependencies are deliberately *not* bundled: they come from the GTK runtime
already shipped with the app, and mixing two copies breaks the process.
`libvterm` is not part of that runtime, so it is shipped here instead. Unpack
both DLLs into the same directory that already holds `libgtk-4-1.dll`.

After loading the modified Spec-VTE sources, the presenter API stays:

```smalltalk
terminal := VteTerminalPresenter new.
terminal open.
terminal
    spawnAsync: 'powershell.exe'
    workingDirectory: nil
    arguments: #('-NoLogo').
```

The platform selector chooses `GtkConPtyTerminalBackend` on Windows and
`GtkVteTerminalBackend` elsewhere. Loading the Pharo classes does not load
either terminal's DLL; the selected widget loads its library when constructed.

## Validation

The renderer and its tests build on Unix with:

```sh
cmake -S native -B build/native -DCMAKE_BUILD_TYPE=Debug
cmake --build build/native
GSK_RENDERER=cairo GTK_A11Y=none xvfb-run -a \
  ctest --test-dir build/native --output-on-failure
```

Tests cover screen content, UTF-8, ANSI clear, alternate screen restoration,
resize, scrollback position, native widget realization/rendering/destruction,
and asynchronous failure of the Unix transport stub. Windows additionally
builds a process test for PowerShell output, failed startup, resize, exit status
and drained shutdown. `.github/workflows/native-terminal.yml` defines Linux
renderer and MSYS2/UCRT64 builds; adding the workflow does not mean it has run.

## Current limits

This is an initial implementation, not a validated replacement for VTE.
OSC 8 hyperlink activation, advanced keyboard protocols (including Kitty),
IME preedit display, configurable fonts, and terminal feature parity are still
pending. Clipboard HTML preserves text in a `pre` element, not cell styling.
Complex grapheme shaping and emoji need platform validation. Scrollback has a
10,000-line limit and no width reflow. The process transport inherits the
parent environment; it does not start a login shell automatically.

The GTK widget tests ran on Linux and the Win32 transport and process-test
executable cross-compiled with MinGW GCC.

Real Windows execution, Pharo/GTK integration, packaging and compatibility
with Codex, Claude Code, OpenCode and Pi still need validation. macOS continues
using the existing VTE path and has not been exercised here.

## References

- [Microsoft: Creating a pseudoconsole session](https://learn.microsoft.com/en-us/windows/console/creating-a-pseudoconsole-session)
- [Microsoft: ClosePseudoConsole](https://learn.microsoft.com/en-us/windows/console/closepseudoconsole)
- [MSYS2 libvterm package](https://packages.msys2.org/packages/mingw-w64-ucrt-x86_64-libvterm)
- [libvterm upstream](https://www.leonerd.org.uk/code/libvterm/)
