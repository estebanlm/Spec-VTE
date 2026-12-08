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

## Build with MSYS2

Use the same environment and architecture as the GTK4 libraries of the app that
loads this DLL. Releases are built with **CLANG64**; run these commands in the
**MSYS2 CLANG64** shell:

```sh
pacman -S --needed mingw-w64-clang-x86_64-gcc \
  mingw-w64-clang-x86_64-cmake mingw-w64-clang-x86_64-ninja \
  mingw-w64-clang-x86_64-pkgconf mingw-w64-clang-x86_64-gtk4 \
  mingw-w64-clang-x86_64-libvterm
cmake -S native -B build/native -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/native
ctest --test-dir build/native --output-on-failure
./build/native/terminal-demo.exe
```

UCRT64 builds and loads equally (verified: identical exported ABI, identical
dependency set, and both load against the same GTK4 runtime): the library is
plain C and neither toolchain adds compiler-specific runtime DLLs. What matters
is not mixing subsystems inside one process — pick one for the build *and* for
every dependency DLL you ship. MINGW64 is expected to behave the same way but
has not been exercised here. The build targets the ConPTY API introduced in
Windows 10 1809.

`libconpty-gtk4.dll`, GTK4, libvterm and their runtime DLLs must be
visible to the Windows DLL loader when Pharo starts. During development,
launch Pharo from the matching MSYS2 shell with the build directory on PATH.
For distribution, package the DLL and its dependencies alongside the existing
GTK runtime, respecting dependency licenses. Do not distribute an MSYS-linked
binary as a substitute for a MinGW/UCRT binary.

Pushing a `v*` tag runs `.github/workflows/release.yml`, which builds on
MSYS2/CLANG64 and attaches `conpty-gtk4-<tag>-clang64.zip` to the release. It
contains `bin/libconpty-gtk4.dll`, `bin/libvterm-0.dll`, `lib/libconpty-gtk4.dll.a`,
`include/conpty-terminal.h`, `LICENSE` and this README. GTK4 and its own
dependencies are deliberately *not* bundled: they come from the GTK runtime
already shipped with the app, and mixing two copies breaks the process.
`libvterm` is not part of that runtime, so it is shipped here instead. Unpack
both DLLs into the same directory that already holds `libgtk-4-1.dll`, and
*replace* any `libvterm-0.dll` already there rather than keeping two: every
MSYS2 subsystem uses the same soname, so a stale copy from a different subsystem
is indistinguishable by name and silently wins the search.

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

## Fonts

A font is a Pango font description. Set it with
`conpty_terminal_set_font_description()` — that takes the description a
`GtkFontChooser` hands you directly, and the library keeps its own copy — or
with `conpty_terminal_set_font()` and a string such as
`"CaskaydiaCove Nerd Font Mono 12"`. Read the current value back with
`conpty_terminal_dup_font()` or `conpty_terminal_dup_font_description()`. The
initial font comes from the `CONPTY_TERMINAL_FONT` environment variable and
falls back to `Monospace 11`. Changing it recomputes the cell metrics and
re-fits the grid to the widget.

From Pharo the same controls are `fontNamed:` and `font:` on the terminal
adapter, chosen to match the selectors the VTE backend already answers.

Pick a monospace font that carries the glyphs your programs need. On Windows
Pango resolves fonts through the win32/DirectWrite backend, and on this machine
only `CaskaydiaCove Nerd Font Mono` among the installed monospace fonts covered
the private-use powerline and icon code points; `Consolas`, `Cascadia Mono`,
`Cascadia Code`, `Lucida Console` and `Courier New` did not.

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
and drained shutdown. That process test is environment-sensitive: it needs
`powershell.exe` reachable in `PATH`, and its captured screen can be wiped by
the shell's own clear-screen and window-title sequences. `.github/workflows/release.yml` is the only workflow in
this repository: it builds MSYS2/CLANG64 and publishes a release on a `v*` tag.
There is no CI job for the Unix renderer, so the Unix tests above have to be run
by hand.

## Current limits

This is an initial implementation, not a validated replacement for VTE.
OSC 8 hyperlink activation, advanced keyboard protocols (including Kitty) and
IME preedit display are still pending; terminal feature parity is not complete.
Clipboard HTML preserves text in a `pre` element, not cell styling.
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
- [MSYS2 libvterm package](https://packages.msys2.org/packages/mingw-w64-clang-x86_64-libvterm)
- [libvterm upstream](https://www.leonerd.org.uk/code/libvterm/)
