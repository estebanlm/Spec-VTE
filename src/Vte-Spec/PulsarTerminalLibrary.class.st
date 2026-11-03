Class {
	#name : 'PulsarTerminalLibrary',
	#superclass : 'FFILibrary',
	#category : 'Vte-Spec-Backend',
	#package : 'Vte-Spec',
	#tag : 'Backend'
}

{ #category : 'terminal backend' }
PulsarTerminalLibrary >> win32LibraryName [

	^ 'libpulsar-terminal-gtk4.dll'
]

{ #category : 'terminal backend' }
PulsarTerminalLibrary >> unix64LibraryName [

	^ FFIUnix64LibraryFinder findLibrary: 'libpulsar-terminal-gtk4.so'
]

{ #category : 'terminal backend' }
PulsarTerminalLibrary >> macLibraryName [

	self error: 'The ConPTY terminal backend is available only on Windows'
]
