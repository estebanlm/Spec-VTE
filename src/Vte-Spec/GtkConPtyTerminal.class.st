Class {
	#name : 'GtkConPtyTerminal',
	#superclass : 'GtkWidget',
	#category : 'Vte-Spec-Backend',
	#package : 'Vte-Spec',
	#tag : 'Backend'
}

{ #category : 'terminal backend' }
GtkConPtyTerminal class >> ffiLibraryName [

	^ PulsarTerminalLibrary
]

{ #category : 'accessing' }
GtkConPtyTerminal class >> gType [

	^ self ffiCall: #(gsize pulsar_terminal_get_type ()) module: PulsarTerminalLibrary
]

{ #category : 'terminal backend' }
GtkConPtyTerminal class >> new [

	^ self terminalNew initialize
]

{ #category : 'terminal backend' }
GtkConPtyTerminal class >> terminalNew [

	^ self ffiCall: #(GtkConPtyTerminal *pulsar_terminal_new ()) module: PulsarTerminalLibrary
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> allowHyperlink: aBoolean [

	"OSC 8 hyperlinks are not supported by this backend yet."
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> charHeight [

	^ self ffiCall: #(int pulsar_terminal_get_char_height (self)) module: PulsarTerminalLibrary
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> charWidth [

	^ self ffiCall: #(int pulsar_terminal_get_char_width (self)) module: PulsarTerminalLibrary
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

	^ self ffiCall: #(int pulsar_terminal_get_column_count (self)) module: PulsarTerminalLibrary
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

	^ self ffiCall: #(void pulsar_terminal_copy_clipboard (self, gboolean 1)) module: PulsarTerminalLibrary
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> copyClipboardText [

	^ self ffiCall: #(void pulsar_terminal_copy_clipboard (self, gboolean 0)) module: PulsarTerminalLibrary
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> feed: aString [

	self feed: aString length: -1
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> feed: text length: length [

	^ self ffiCall: #(void pulsar_terminal_feed (self, const char *text, gssize length)) module: PulsarTerminalLibrary
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> feedBytes: bytes [

	self feedBytes: bytes length: bytes size
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> feedBytes: bytes length: length [

	^ self ffiCall: #(void pulsar_terminal_feed (self, ByteArray bytes, gssize length)) module: PulsarTerminalLibrary
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> feedChild: aString [

	| bytes |

	bytes := aString utf8Encoded.
	self feedChildBytes: bytes
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> feedChild: text length: length [

	^ self ffiCall: #(void pulsar_terminal_feed_child (self, const char *text, gssize length)) module: PulsarTerminalLibrary
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> feedChildBytes: bytes [

	| length |

	length := bytes size.
	self ffiCall: #(void pulsar_terminal_feed_child (self, ByteArray bytes, gssize length)) module: PulsarTerminalLibrary
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> ffiLibraryName [

	^ PulsarTerminalLibrary
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> hyperlinkCheckAt: aPoint [

	^ nil
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> pasteClipboard [

	^ self ffiCall: #(void pulsar_terminal_paste_clipboard (self)) module: PulsarTerminalLibrary
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> rowCount [

	^ self ffiCall: #(int pulsar_terminal_get_row_count (self)) module: PulsarTerminalLibrary
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> setColorsForeground: foreground background: background palette: palette paletteSize: paletteSize [

	^ self ffiCall: #(void pulsar_terminal_set_colors (self, const GdkRGBA *foreground, const GdkRGBA *background, void *palette, gsize paletteSize)) module: PulsarTerminalLibrary
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> size: aPoint [

	self sizeColumns: aPoint x rows: aPoint y
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> sizeColumns: columns rows: rows [

	^ self ffiCall: #(void pulsar_terminal_set_size (self, int columns, int rows)) module: PulsarTerminalLibrary
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> spawnWorkingDirectory: directory argv: argv callback: callback [
	| data |

	data := ExternalAddress null.
	^ self ffiCall: #(void pulsar_terminal_spawn_async (self, const char *directory, void *argv, GCallback callback, void *data)) module: PulsarTerminalLibrary
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> terminate [

	^ self ffiCall: #(void pulsar_terminal_terminate (self)) module: PulsarTerminalLibrary
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> vAdjustment [

	^ self ffiCall: #(GtkAdjustment *pulsar_terminal_get_vadjustment (self)) module: PulsarTerminalLibrary
]
