"
I am a GTK4 terminal widget backed by Windows ConPTY, implemented by the external `conpty_terminal` C widget and bound through `ConptyGtk4Library`. I exist so a GTK terminal can run a real console child process on Windows, where GTK's VTE backend is not available; `GtkConPtyTerminalBackend` chooses me for that platform, while `GtkVteTerminalBackend` covers the others.

I present the child's output, whether fed as bytes or text, and forward user input to the child. I expose the terminal surface around it: font, foreground/background and palette colours, column and row sizing, clipboard copy and paste, and notification when the child exits. Most of that state lives in the native widget, since I am a thin FFI wrapper over a single native handle; the backend owns the spawned process and its lifecycle.

My main collaborators are `GtkConPtyTerminalBackend`, which uses me as its widget class, spawns a child on my handle and connects my child-exited signal, and `GtkTerminalAdapter`, which reaches me through the backend to feed, resize and terminate. `ConptyGtk4Library` supplies the primitives I call.

Typical use is indirect, through the terminal adapter, which picks the backend appropriate to the platform:

```smalltalk
adapter := GtkTerminalAdapter new.
adapter
    spawnAsync: 'cmd.exe'
    workingDirectory: nil
    arguments: #()
    ready: [ :command :pid | ""child is running"" ].
adapter feedChild: 'dir', String cr
```

Create me with `GtkConPtyTerminal new`, which allocates and initializes the native widget. I stay a live handle for as long as the widget does, and `terminate` asks that widget to end its child process rather than disposing of me.
"
Class {
	#name : 'GtkConPtyTerminal',
	#superclass : 'GtkWidget',
	#category : 'Vte-Spec-Backend',
	#package : 'Vte-Spec',
	#tag : 'Backend'
}

{ #category : 'terminal backend' }
GtkConPtyTerminal class >> ffiLibraryName [

	^ ConptyGtk4Library
]

{ #category : 'accessing' }
GtkConPtyTerminal class >> gType [

	^ self ffiCall: #(gsize conpty_terminal_get_type ())
]

{ #category : 'terminal backend' }
GtkConPtyTerminal class >> new [

	^ self terminalNew initialize
]

{ #category : 'terminal backend' }
GtkConPtyTerminal class >> terminalNew [

	^ self ffiCall: #(GtkConPtyTerminal *conpty_terminal_new ())
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> allowHyperlink: aBoolean [

	"OSC 8 hyperlinks are not supported by this backend yet."
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> charHeight [

	^ self ffiCall: #(int conpty_terminal_get_char_height (self))
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> charWidth [

	^ self ffiCall: #(int conpty_terminal_get_char_width (self))
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> colorForeground: foreground background: background palette: paletteArray [

	| palette |

	palette := paletteArray isEmpty
		ifTrue: [ ExternalAddress null ]
		ifFalse: [ ByteArray
			new: GdkRGBA structureSize * paletteArray size
			streamContents: [ :stream |
				paletteArray do: [ :each | stream << each asGdkRGBA getHandle ] ] ].
	self
		setColorsForeground: (foreground ifNotNil: [ :color | color asGdkRGBA ])
		background: (background ifNotNil: [ :color | color asGdkRGBA ])
		palette: palette
		paletteSize: paletteArray size
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> columnCount [

	^ self ffiCall: #(int conpty_terminal_get_column_count (self))
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> connectChildExited: aBlock [

	self
		connect: 'child-exited'
		signature: #(void (void *selfHandle, int status, gpointer user_data))
		do: [ :handle :status :userData | aBlock value: status ]
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> copyClipboardHTML [

	^ self ffiCall: #(void conpty_terminal_copy_clipboard (self, gboolean 1))
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> copyClipboardText [

	^ self ffiCall: #(void conpty_terminal_copy_clipboard (self, gboolean 0))
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> feed: aString [

	self feed: aString length: -1
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> feed: text length: length [

	^ self ffiCall: #(void conpty_terminal_feed (self, const char *text, gssize length))
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> feedBytes: bytes [

	self feedBytes: bytes length: bytes size
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> feedBytes: bytes length: length [

	^ self ffiCall: #(void conpty_terminal_feed (self, ByteArray bytes, gssize length)) module: ConptyGtk4Library
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> feedChild: aString [

	| bytes |

	bytes := aString utf8Encoded.
	self feedChildBytes: bytes
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> feedChild: text length: length [

	^ self ffiCall: #(void conpty_terminal_feed_child (self, const char *text, gssize length)) module: ConptyGtk4Library
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> feedChildBytes: bytes [

	self feedChildBytes: bytes length: bytes size
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> feedChildBytes: bytes length: length [
	self 
		ffiCall: #(void conpty_terminal_feed_child (self, ByteArray bytes, gssize length)) 
		module: ConptyGtk4Library
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> ffiLibraryName [

	^ ConptyGtk4Library
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> font: aPangoFontDescription [

	self ffiCall: #(void conpty_terminal_set_font_description (self, PangoFontDescription *aPangoFontDescription))
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> fontNamed: aString [

	self ffiCall: #(void conpty_terminal_set_font (self, const char *aString))
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> hyperlinkCheckAt: aPoint [

	^ nil
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> pasteClipboard [

	^ self ffiCall: #(void conpty_terminal_paste_clipboard (self))
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> rowCount [

	^ self ffiCall: #(int conpty_terminal_get_row_count (self))
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> setColorsForeground: foreground background: background palette: palette paletteSize: paletteSize [

	^ self ffiCall: #(void conpty_terminal_set_colors (
		self, 
		const GdkRGBA *foreground, 
		const GdkRGBA *background, 
		void *palette,
		gsize paletteSize))
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> size: aPoint [

	self sizeColumns: aPoint x rows: aPoint y
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> sizeColumns: columns rows: rows [

	^ self ffiCall: #(void conpty_terminal_set_size (self, int columns, int rows))
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> spawnWorkingDirectory: directory argv: argv callback: callback [
	
	self ffiCall: #(void conpty_terminal_spawn_async (
		self, 
		const char *directory, 
		void *argv, 
		GCallback callback, 
NULL))
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> terminate [

	^ self ffiCall: #(void conpty_terminal_terminate (self))
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> vAdjustment [

	^ self ffiCall: #(GtkAdjustment *conpty_terminal_get_vadjustment (self))
]
