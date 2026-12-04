"
I select the platform implementation used by GtkTerminalAdapter. A backend
owns process management and supplies a GTK terminal widget implementing the
widget protocol used by the adapter. I do not load a native library during
selection. Subclasses opt into platforms through supportsPlatform:.
"
Class {
	#name : 'GtkTerminalBackend',
	#superclass : 'Object',
	#category : 'Vte-Spec-Backend',
	#package : 'Vte-Spec',
	#tag : 'Backend'
}

{ #category : 'instance creation' }
GtkTerminalBackend class >> forCurrentPlatform [

	^ self forPlatform: OSPlatform current
]

{ #category : 'instance creation' }
GtkTerminalBackend class >> forPlatform: aPlatform [
	| candidates |

	candidates := self allSubclasses select: [ :each | each supportsPlatform: aPlatform ].
	candidates isEmpty ifTrue: [
		self error: 'No GTK terminal backend is installed for this platform. Windows requires a GTK4 terminal widget with ConPTY support.' ].
	candidates size = 1 ifFalse: [
		self error: 'More than one GTK terminal backend supports this platform' ].
	^ candidates anyOne new
]

{ #category : 'testing' }
GtkTerminalBackend class >> supportsPlatform: aPlatform [

	^ false
]

{ #category : 'signaling' }
GtkTerminalBackend >> connectChildExitedOn: aWidget do: aBlock [

	self subclassResponsibility
]

{ #category : 'processes' }
GtkTerminalBackend >> spawnAsync: aCommand on: aWidget workingDirectory: workingDirectory arguments: arguments ready: readyBlock [

	self subclassResponsibility
]

{ #category : 'processes' }
GtkTerminalBackend >> terminateAllSpawns [

	self subclassResponsibility
]

{ #category : 'processes' }
GtkTerminalBackend >> terminateProcess: aProcessIdentifier [

	self subclassResponsibility
]

{ #category : 'building' }
GtkTerminalBackend >> widgetClass [

	^ self subclassResponsibility
]
