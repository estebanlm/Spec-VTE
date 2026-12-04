Class {
	#name : 'GtkConPtyTerminalBackend',
	#superclass : 'GtkTerminalBackend',
	#instVars : [
		'terminal',
		'processId',
		'spawnCallback',
		'spawning'
	],
	#category : 'Vte-Spec-Backend',
	#package : 'Vte-Spec',
	#tag : 'Backend'
}

{ #category : 'terminal backend' }
GtkConPtyTerminalBackend class >> supportsPlatform: aPlatform [

	^ aPlatform isWindows
]

{ #category : 'terminal backend' }
GtkConPtyTerminalBackend >> connectChildExitedOn: aWidget do: aBlock [

	terminal := aWidget.
	aWidget connectChildExited: [ :status |
		processId := nil.
		aBlock value: status ]
]

{ #category : 'terminal backend' }
GtkConPtyTerminalBackend >> spawnAsync: aCommand on: aWidget workingDirectory: directory arguments: arguments ready: readyBlock [

	| argv |

	(spawning = true or: [ processId notNil ]) ifTrue: [
		self error: 'This terminal already has a process or a pending spawn' ].
	terminal := aWidget.
	spawning := true.
	spawnCallback := GCallback
		signature: #(void (void *widget, int pid, void *error, gpointer user_data))
		block: [ :widget :pid :error :userData |
			spawning := false.
			error isNull
				ifTrue: [ processId := pid. readyBlock cull: aCommand cull: pid ]
				ifFalse: [ self error: 'Spawn failed: ', (GError fromHandle: error) messageString ] ].
	argv := ExternalAddress arrayOfStringsFrom: { aCommand }, (arguments ifNil: [ #() ]).
	[ [ aWidget spawnWorkingDirectory: directory argv: argv callback: spawnCallback ]
		on: Error do: [ :error | spawning := false. error pass ] ]
		ensure: [ argv freeArrayOfStrings ]
]

{ #category : 'terminal backend' }
GtkConPtyTerminalBackend >> terminateAllSpawns [

	terminal ifNotNil: [ terminal terminate ]
]

{ #category : 'terminal backend' }
GtkConPtyTerminalBackend >> terminateProcess: pid [

	processId = pid ifTrue: [ self terminateAllSpawns ]
]

{ #category : 'terminal backend' }
GtkConPtyTerminalBackend >> widgetClass [

	^ GtkConPtyTerminal
]
