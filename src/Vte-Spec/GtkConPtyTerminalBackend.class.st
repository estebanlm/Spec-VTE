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
GtkConPtyTerminalBackend >> commandLineFor: aCommand arguments: aCollection [

	| command arguments |

	command := self resolveCommand: aCommand.
	arguments := aCollection ifNil: [ #() ].
	(self isBatchFile: command)
		ifTrue: [ ^ { 'cmd.exe'. '/c'. command }, arguments ].
	^ { command }, arguments
]

{ #category : 'terminal backend' }
GtkConPtyTerminalBackend >> connectChildExitedOn: aWidget do: aBlock [

	terminal := aWidget.
	aWidget connectChildExited: [ :status |
		processId := nil.
		aBlock value: status ]
]

{ #category : 'terminal backend' }
GtkConPtyTerminalBackend >> isBatchFile: aCommand [

	^ #( 'bat' 'cmd' ) includes: aCommand asFileReference extension asLowercase
]

{ #category : 'terminal backend' }
GtkConPtyTerminalBackend >> resolveCommand: aCommand [
	"Answer aCommand as an executable path, searching PATH with PATHEXT when it is a bare name."
	| separator extensions directories |

	aCommand ifEmpty: [ ^ aCommand ].
	aCommand asFileReference isFile ifTrue: [ ^ aCommand ].
	separator := OSPlatform current isWindows ifTrue: [ $; ] ifFalse: [ $: ].
	extensions := OSPlatform current isWindows
		ifTrue: [ (OSEnvironment current at: 'PATHEXT' ifAbsent: [ '.COM;.EXE;.BAT;.CMD' ]) substrings: ';' ]
		ifFalse: [ #( '' ) ].
	directories := (OSEnvironment current at: 'PATH' ifAbsent: [ '' ])
		substrings: (String with: separator).
	directories do: [ :eachDirectory |
		extensions do: [ :eachExtension |
			| candidate |
			candidate := eachDirectory asFileReference / (aCommand , eachExtension).
			candidate isFile ifTrue: [ ^ candidate fullName ] ] ].
	^ aCommand
]

{ #category : 'terminal backend' }
GtkConPtyTerminalBackend >> spawnAsync: aCommand on: aWidget workingDirectory: directory arguments: arguments ready: readyBlock [

	| argv commandLine |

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
	commandLine := self commandLineFor: aCommand arguments: arguments.
	argv := ExternalAddress arrayOfStringsFrom: commandLine.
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
