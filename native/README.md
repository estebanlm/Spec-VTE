# ConPTY GTK4 terminal prototype

This library provides the Windows terminal widget for Spec-VTE. It combines
GTK4/Pango/Cairo, libvterm 0.3 and ConPTY. Linux and macOS continue to use VTE;
the Unix build here is for renderer development and deliberately cannot spawn
processes.

The public C ABI is in `include/conpty-terminal.h`. Calls to this API must be
made on the GTK main thread. Process startup and pipe I/O run on workers;
output and process notifications are delivered on GLib's default main context.
One widget object owns one process session. Disposing that widget (or explicitly
terminating it) ends the session. Temporary unrealize/re-realize cycles, including
libpanel maximize/restore and reparenting, must not terminate it or mark it closed.
Only the input method's native-widget binding follows realize/unrealize; it is
attached after realization and detached before unrealization/disposal so Win32
IME hooks do not outlive their surface or context.
The API reports Windows process exit codes through `child-exited`.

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

### ConPTY runtime and Windows 10 mouse support

Release archives also include Microsoft's `conpty.dll` and `OpenConsole.exe`
from the MIT-licensed `Microsoft.Windows.Console.ConPTY` NuGet package
(currently pinned to `1.25.261109001`). Keep **both** files alongside
`libconpty-gtk4.dll`. The transport loads this app-local runtime by absolute path;
it does not search the current directory or PATH for `conpty.dll`. Creation,
resize and close all use the same runtime.

This is necessary on Windows 10: the system ConPTY in build 19045 consumes TUI
mouse-mode requests and does not provide the mouse-input path OpenCode needs.
The redistributable supports Windows 10 build 17763 and newer and preserves
OpenCode's mouse modes and SGR wheel/click input. Without a bundled runtime,
the transport falls back to the system ConPTY, with that system's limitations.
A bundled runtime that exists but cannot load is an error, not a silent fallback.

For a local build, extract the package, put
`runtimes/win-x64/native/conpty.dll` and
`build/native/runtimes/x64/OpenConsole.exe` in one directory, and configure with:

```sh
cmake -S native -B build/native -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCONPTY_RUNTIME_DIR="C:/path/to/conpty-runtime"
```

The two files are copied into the build directory and included by `cmake --install`.
Distributions must also retain `licenses/ConPTY.txt`. After replacing a native
terminal DLL or runtime, restart Pharo; existing widgets and sessions keep their
already-loaded code and runtime.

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
contains `bin/libconpty-gtk4.dll`, `bin/libvterm-0.dll`, `bin/conpty.dll`,
`bin/OpenConsole.exe`, `licenses/ConPTY.txt`, `lib/libconpty-gtk4.dll.a`,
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

With `CONPTY_RUNTIME_DIR` configured, Windows also runs `conpty-mouse` and
`conpty-widget-mouse`. They verify OpenCode-style mode negotiation, raw SGR
wheel/click/release transport, and motion/wheel controller handling through the
actual widget, including coordinates, both wheel directions, no wheel release,
and ignoring a zero vertical delta. The existing PowerShell test also exercises
startup with redirected host standard handles.

If `libpanel-1` is available at configure time, Windows runtime builds additionally
run `conpty-panel-lifecycle`: a real `PanelDock`/`PanelFrame`/`PanelWidget` fixture
maximizes and restores a live terminal repeatedly, proves the child remains
responsive and focusable after each reparent, and verifies that releasing the
terminal view releases the widget and stops the child. It also covers maximization and release
while asynchronous startup is still pending. Libpanel is a test-only dependency;
the terminal library itself does not link to it.

Terminal output and child-exit delivery use GLib priority `G_PRIORITY_HIGH_IDLE`
(100), ahead of GTK redraw work (normally 120). Default idle priority (200)
can be starved by continuous redraws in a repository browser. Output delivery is
limited to 64 KiB per dispatch and uses a 1 ms timeout source, leaving scheduling
gaps for rendering under sustained output. Final output is drained in batches
before `child-exited` is emitted; the 1 MiB reader backpressure limit remains.
Pharo's `GQueueIdle>>gIdleAddFull:` must likewise use priority 100.

The panel suite includes `output-before-redraw`: it keeps a priority-120 source
ready continuously and proves that terminal startup output, input/reply, a
256 KiB output burst, and child-exit delivery still work while ordinary
priority-200 idle work cannot run. It also checks that the final output marker
is present when the exit notification arrives and that redraw work gets turns.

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

Windows 10 execution of rendering, PowerShell transport, and the mouse-mode/SGR
widget path is covered by the native tests. Physical trackpad use in Pharo,
packaging and broader compatibility
with Codex, Claude Code, OpenCode and Pi still need validation. macOS continues
using the existing VTE path and has not been exercised here.

## References

- [Microsoft: Creating a pseudoconsole session](https://learn.microsoft.com/en-us/windows/console/creating-a-pseudoconsole-session)
- [Microsoft: ClosePseudoConsole](https://learn.microsoft.com/en-us/windows/console/closepseudoconsole)
- [MSYS2 libvterm package](https://packages.msys2.org/packages/mingw-w64-clang-x86_64-libvterm)
- [libvterm upstream](https://www.leonerd.org.uk/code/libvterm/)
