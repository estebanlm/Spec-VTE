"Run in a Pharo image with this Spec-VTE checkout loaded. No terminal widget
is constructed and no terminal native library is loaded by these checks."
| unixClass windowsBackend first second |
unixClass := OSPlatform current isWindows
    ifTrue: [ GtkConPtyTerminalBackend ]
    ifFalse: [ GtkVteTerminalBackend ].
first := GtkTerminalBackend forCurrentPlatform.
second := GtkTerminalBackend forCurrentPlatform.
self assert: first class = unixClass.
self deny: first == second.
windowsBackend := GtkTerminalBackend forPlatform: WinPlatform new.
self assert: windowsBackend class = GtkConPtyTerminalBackend.
self assert: windowsBackend widgetClass = GtkConPtyTerminal.
self assert: VteTerminalPresenter adapterName = #TerminalAdapter.
Stdio stdout nextPutAll: 'PASS: platform selection, independent backend instances, presenter adapter compatibility'; lf.
