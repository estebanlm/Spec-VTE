"
I retain the existing VTE process implementation for Unix platforms.
"
Class {
	#name : 'GtkVteTerminalBackend',
	#superclass : 'GtkTerminalBackend',
	#instVars : [
		'programs',
		'spawnCallback'
	],
	#pools : [
		'GSpawnFlags'
	],
	#category : 'Vte-Spec-Backend',
	#package : 'Vte-Spec',
	#tag : 'Backend'
}

{ #category : 'testing' }
GtkVteTerminalBackend class >> supportsPlatform: aPlatform [

	^ aPlatform isWindows not
]

{ #category : 'signaling' }
GtkVteTerminalBackend >> connectChildExitedOn: aWidget do: aBlock [

	aWidget connectChildExited: [ :status |
		programs ifNotNil: [ programs removeAll ].
		aBlock value: status ]
]

{ #category : 'processes' }
GtkVteTerminalBackend >> spawnAsync: aCommand on: aWidget workingDirectory: workingDirectory arguments: arguments ready: readyBlock [

	programs ifNil: [ programs := OrderedCollection new ].
	spawnCallback := GCallback
		signature: #(void (void *selfHandle, int pid, void *error, gpointer user_data))
		block: [ :selfHandle :pid :error :user_data |
			error isNull ifFalse: [
				self error: ('Spawn failed: {1}' format: { (GError fromHandle: error) messageString }) ].
			programs add: { aCommand. pid }.
			readyBlock cull: aCommand cull: pid ].

	aWidget
		spawnAsyncDefaultWorkingDirectory: workingDirectory
		command: aCommand
		arguments: (arguments ifNil: [ #() ])
		spawnFlags: G_SPAWN_DEFAULT
		childSetup: ExternalAddress null
		childSetupData: ExternalAddress null
		childDestroyNotify: GCallback null
		timeout: -1
		cancellable: ExternalAddress null
		callback: spawnCallback
		data: ExternalAddress null
]

{ #category : 'processes' }
GtkVteTerminalBackend >> terminateAllSpawns [

	programs ifNil: [ ^ self ].
	programs do: [ :eachTuple |
		self terminateProcess: eachTuple second ]
]

{ #category : 'processes' }
GtkVteTerminalBackend >> terminateProcess: pid [

	^ self ffiCall: #(int kill(int pid, int 15)) module: LibC
]

{ #category : 'building' }
GtkVteTerminalBackend >> widgetClass [

	^ VteTerminal
]
