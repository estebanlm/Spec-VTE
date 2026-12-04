Class {
	#name : 'ConptyGtk4Library',
	#superclass : 'FFILibrary',
	#category : 'Vte-Spec-Backend',
	#package : 'Vte-Spec',
	#tag : 'Backend'
}

{ #category : 'terminal backend' }
ConptyGtk4Library >> win32LibraryName [

	^ 'libconpty-gtk4.dll'
]

{ #category : 'terminal backend' }
ConptyGtk4Library >> unix64LibraryName [

	^ FFIUnix64LibraryFinder findLibrary: 'libconpty-gtk4.so'
]

{ #category : 'terminal backend' }
ConptyGtk4Library >> macLibraryName [

	self error: 'The ConPTY terminal backend is available only on Windows'
]
