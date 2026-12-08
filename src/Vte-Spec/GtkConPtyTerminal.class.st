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

	^ self ffiCall: #(gsize conpty_terminal_get_type ()) module: ConptyGtk4Library
]

{ #category : 'terminal backend' }
GtkConPtyTerminal class >> new [

	^ self terminalNew initialize
]

{ #category : 'terminal backend' }
GtkConPtyTerminal class >> terminalNew [

	^ self ffiCall: #(GtkConPtyTerminal *conpty_terminal_new ()) module: ConptyGtk4Library
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> allowHyperlink: aBoolean [

	"OSC 8 hyperlinks are not supported by this backend yet."
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> charHeight [

	^ self ffiCall: #(int conpty_terminal_get_char_height (self)) module: ConptyGtk4Library
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> charWidth [

	^ self ffiCall: #(int conpty_terminal_get_char_width (self)) module: ConptyGtk4Library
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

	^ self ffiCall: #(int conpty_terminal_get_column_count (self)) module: ConptyGtk4Library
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

	^ self ffiCall: #(void conpty_terminal_copy_clipboard (self, gboolean 1)) module: ConptyGtk4Library
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> copyClipboardText [

	^ self ffiCall: #(void conpty_terminal_copy_clipboard (self, gboolean 0)) module: ConptyGtk4Library
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> feed: aString [

	self feed: aString length: -1
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> feed: text length: length [

	^ self ffiCall: #(void conpty_terminal_feed (self, const char *text, gssize length)) module: ConptyGtk4Library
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

	| length |

	length := bytes size.
	self ffiCall: #(void conpty_terminal_feed_child (self, ByteArray bytes, gssize length)) module: ConptyGtk4Library
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> ffiLibraryName [

	^ ConptyGtk4Library
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> font: aPangoFontDescription [

	self ffiCall: #(void conpty_terminal_set_font_description (self, PangoFontDescription *aPangoFontDescription)) module: ConptyGtk4Library
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> fontNamed: aString [

	self ffiCall: #(void conpty_terminal_set_font (self, const char *aString)) module: ConptyGtk4Library
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> hyperlinkCheckAt: aPoint [

	^ nil
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> pasteClipboard [

	^ self ffiCall: #(void conpty_terminal_paste_clipboard (self)) module: ConptyGtk4Library
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> rowCount [

	^ self ffiCall: #(int conpty_terminal_get_row_count (self)) module: ConptyGtk4Library
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> setColorsForeground: foreground background: background palette: palette paletteSize: paletteSize [

	^ self ffiCall: #(void conpty_terminal_set_colors (self, const GdkRGBA *foreground, const GdkRGBA *background, void *palette, gsize paletteSize)) module: ConptyGtk4Library
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> size: aPoint [

	self sizeColumns: aPoint x rows: aPoint y
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> sizeColumns: columns rows: rows [

	^ self ffiCall: #(void conpty_terminal_set_size (self, int columns, int rows)) module: ConptyGtk4Library
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> spawnWorkingDirectory: directory argv: argv callback: callback [
	| data |

	data := ExternalAddress null.
	^ self ffiCall: #(void conpty_terminal_spawn_async (self, const char *directory, void *argv, GCallback callback, void *data)) module: ConptyGtk4Library
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> terminate [

	^ self ffiCall: #(void conpty_terminal_terminate (self)) module: ConptyGtk4Library
]

{ #category : 'terminal backend' }
GtkConPtyTerminal >> vAdjustment [

	^ self ffiCall: #(GtkAdjustment *conpty_terminal_get_vadjustment (self)) module: ConptyGtk4Library
]
