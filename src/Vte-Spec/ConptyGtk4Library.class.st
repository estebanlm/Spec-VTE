Class {
	#name : 'ConptyGtk4Library',
	#superclass : 'FFILibrary',
	#instVars : [
		'runner'
	],
	#category : 'Vte-Spec-Backend',
	#package : 'Vte-Spec',
	#tag : 'Backend'
}

{ #category : 'terminal backend' }
ConptyGtk4Library >> macLibraryName [

	self error: 'The ConPTY terminal backend is available only on Windows'
]

{ #category : 'accessing' }
ConptyGtk4Library >> runner [

	^ runner ifNil: [ 
		runner := TFProcessLocalWorker new
			defaultWorker: GObjectLibrary naturalRunner;
			yourself ]
]

{ #category : 'terminal backend' }
ConptyGtk4Library >> unix64LibraryName [

	self error: 'The ConPTY terminal backend is available only on Windows'
]

{ #category : 'terminal backend' }
ConptyGtk4Library >> win32LibraryName [

	^ 'libconpty-gtk4.dll'
]
