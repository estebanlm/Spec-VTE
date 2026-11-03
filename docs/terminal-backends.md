# Terminal backends

`VteTerminalPresenter` keeps its name, selectors and announcements.
`GtkTerminalAdapter` remains the Spec adapter selected by `#TerminalAdapter`.
Its backend is selected lazily, once per adapter, before requesting a native
widget class. Selection itself must not load a native terminal library.

`GtkTerminalBackend` chooses exactly one installed subclass supporting the
current OS. No match and ambiguous matches produce explicit errors.
`GtkVteTerminalBackend` retains VTE's asynchronous spawn callback and POSIX
termination implementation on non-Windows platforms. The existing VTE package
still loads as Smalltalk source; this change does not change the baseline.

`GtkConPtyTerminalBackend` selects `GtkConPtyTerminal` on Windows. The native
prototype in `native/` supplies the GTK4 widget and ConPTY process transport.
See [native build and current limits](../native/README.md). The Windows
implementation is present as source but has not been executed on Windows.

## Backend contract

- `widgetClass` returns the GTK widget wrapper class.
- `connectChildExitedOn:do:` forwards process exit status.
- `spawnAsync:on:workingDirectory:arguments:ready:` starts the command without
  blocking GTK, and calls the ready block with the command and process ID.
- `terminateAllSpawns` and `terminateProcess:` own platform-specific cleanup.

The widget still implements the protocol consumed by the adapter: display
`feed:` / `feedBytes:`, child input `feedChild:`, dimensions and cell metrics,
clipboard text/HTML, palette, hyperlinks, and `vAdjustment` for the scrollbar.
That contract must be implemented by the Windows wrapper. Existing VTE FFI
methods must not be called on a Windows widget.

## Windows native build

Use GCC from MSYS2, matching the architecture and runtime environment used by
Pulsar's GTK4 DLLs (UCRT64 or MINGW64). Do not mix GTK libraries from those
environments or link against the MSYS POSIX runtime. Expose a C ABI for Pharo
FFI. The widget will combine GTK4 rendering, a VT engine and Win32 ConPTY.

The native implementation must define ownership of handles and callback data,
marshal widget updates to the GTK main context, quote Windows command-line
arguments, resize the pseudoconsole, and drain process output during shutdown.
Exit status is platform-specific: POSIX wait status and Windows process exit
codes are not numerically interchangeable.

## Validation of this refactor

Pharo 14 parsed the package methods and loaded the backend and Windows FFI classes in an
isolated image with GTK type placeholders. Selection of VTE and Windows without loading terminal native libraries, and
rejection of ambiguous backends were checked.
`tests/check-backend-selection.st` provides selection checks for an image with
the modified project loaded.
The native widget additionally compiled and passed its Unix renderer tests.
The Win32 transport cross-compiled with MinGW. These checks do not validate
Pharo/native integration, Windows execution, or macOS.
