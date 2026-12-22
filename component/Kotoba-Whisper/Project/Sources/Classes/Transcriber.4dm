// Transcribes Japanese speech with the bundled kotoba-cli executable
// (Kotoba-Whisper v2.1 through CTranslate2). The class is a thin, validating
// wrapper: audio decoding, feature extraction, inference and text formatting
// happen in the native CLI, so this component needs no native plug-in.

property _cli : cs._CLI
property _model : Variant
property _language : Text
property _timeout : Integer

// $target: "macOS-universal", "Windows-x64" or "WindowsARM".
// $options.model: Text path or 4D.Folder of a prepared model directory.
// $options.language: inference language, "ja" by default.
// $options.timeout: wall clock budget in seconds for one CLI call.
Class constructor($target : Text; $options : Object)
	This._cli:=cs._CLI.new("kotoba-cli"; $target)
	This._model:=Null
	This._language:="ja"
	This._timeout:=900
	If ($options#Null)
		// 4D evaluates both sides of "|": OB Instance of must not see a Text.
		Case of
			: (Value type($options.model)=Is text)
				This._model:=$options.model
			: (Value type($options.model)#Is object)
			: (OB Instance of($options.model; 4D.Folder))
				This._model:=$options.model
		End case
		If (Value type($options.language)=Is text)
			This._language:=$options.language
		End if
		If ((Value type($options.timeout)=Is real) | (Value type($options.timeout)=Is longint))
			This._timeout:=$options.timeout
		End if
	End if

Function get language()->$language : Text
	$language:=This._language

Function set language($language : Text)
	If (Value type($language)=Is text)
		This._language:=$language
	End if

Function get model()->$model : Variant
	$model:=This._model

Function set model($model : Variant)
	Case of
		: (Value type($model)=Is text)
			This._model:=$model
		: (Value type($model)#Is object)
		: (OB Instance of($model; 4D.Folder))
			This._model:=$model
	End case

// Reports the bundled CLI identity: {"protocol":1,"version":"0.1.0","engine":"ctranslate2"}
Function version()->$result : Object
	$result:=This._decode(This._cli.execute(New collection("--version"); 60))

// Verifies the model directory manifest (files, sizes and SHA-256 digests).
// This is the "is the model usable" probe; it does not run inference.
Function check($options : Object)->$result : Object
	var $arguments : Collection
	$arguments:=New collection("check")
	$result:=This._prepare($arguments; $options; "check")
	If (Not($result.ok))
		return $result
	End if
	$result:=This._decode(This._cli.execute($arguments; $result.timeout))

// Describes the model directory manifest without hashing every file.
Function info($options : Object)->$result : Object
	var $arguments : Collection
	$arguments:=New collection("models"; "info")
	$result:=This._prepare($arguments; $options; "info")
	If (Not($result.ok))
		return $result
	End if
	// Reading the manifest is quick, so only an explicit per-call budget applies.
	var $timeout : Integer
	$timeout:=120
	If (($options#Null) && ((Value type($options.timeout)=Is real) || (Value type($options.timeout)=Is longint)))
		$timeout:=$options.timeout
	End if
	$result:=This._decode(This._cli.execute($arguments; $timeout))

// Transcribes a WAV file and returns {"text":…,"language":…,"durationMs":…,"segments":[…]}
// $options.language, $options.initialPrompt, $options.hotwords, $options.beamSize,
// $options.model and $options.timeout override the instance defaults.
Function transcribe($audio : Variant; $options : Object)->$result : Object
	var $arguments : Collection
	var $format : Text
	$format:="json"
	// The result is decoded as JSON, so no other CLI format can be requested here.
	If (($options#Null) && ($options.format#Null))
		If ((Value type($options.format)#Is text) || ($options.format#"json"))
			return New object("ok"; False; "error"; New object("code"; "invalid_argument"; "message"; "format is not supported: build captions from value.segments"))
		End if
	End if
	var $isFile : Boolean
	$isFile:=False
	If (Value type($audio)=Is object)
		$isFile:=OB Instance of($audio; 4D.File)
	End if
	If (Not($isFile))
		return New object("ok"; False; "error"; New object("code"; "invalid_argument"; "message"; "transcribe requires a 4D.File audio file"))
	End if
	If (Not($audio.exists))
		return New object("ok"; False; "error"; New object("code"; "invalid_argument"; "message"; "audio file does not exist"; "details"; $audio.path))
	End if
	$arguments:=New collection("transcribe"; "--input"; $audio; "--format"; $format)
	$result:=This._prepare($arguments; $options; "transcribe")
	If (Not($result.ok))
		return $result
	End if
	$result:=This._decode(This._cli.execute($arguments; $result.timeout))
	If (Not($result.ok))
		return $result
	End if
	If (Value type($result.value.text)#Is text)
		$result.ok:=False
		$result.error:=New object("code"; "invalid_protocol"; "message"; "CLI transcript must contain a text field")
	End if

// Stops any long lived worker. This component runs one CLI process per call, so
// a fresh instance can call terminate() without holding a stored handle.
Function terminate()->$result : Object
	$result:=New object("ok"; True; "running"; False)

// Appends model/language options. Returns {ok; timeout}, or {ok; error} when
// validation fails.
Function _prepare($arguments : Collection; $options : Object; $command : Text)->$result : Object
	var $model; $value : Variant
	var $language; $prompt; $hotwords : Text
	$model:=This._model
	$language:=This._language
	var $timeout : Integer
	$timeout:=This._timeout
	If ($options#Null)
		Case of
			: (Value type($options.model)=Is text)
				$model:=$options.model
			: (Value type($options.model)#Is object)
			: (OB Instance of($options.model; 4D.Folder))
				$model:=$options.model
		End case
		If (Value type($options.language)=Is text)
			$language:=$options.language
		End if
		If ((Value type($options.timeout)=Is real) | (Value type($options.timeout)=Is longint))
			$timeout:=$options.timeout
		End if
	End if
	If ($model=Null)
		return New object("ok"; False; "error"; New object("code"; "invalid_argument"; "message"; $command+" requires a model folder (Text path or 4D.Folder)"))
	End if
	$arguments.push("--model")
	$arguments.push($model)
	If (($command="transcribe") && ($language#""))
		$arguments.push("--language")
		$arguments.push($language)
	End if
	If ($options#Null)
		If (Value type($options.initialPrompt)=Is text)
			$prompt:=$options.initialPrompt
			If ($prompt#"")
				$arguments.push("--initial-prompt")
				$arguments.push($prompt)
			End if
		End if
		If (Value type($options.hotwords)=Is text)
			$hotwords:=$options.hotwords
			If ($hotwords#"")
				$arguments.push("--hotwords")
				$arguments.push($hotwords)
			End if
		End if
		If ((Value type($options.beamSize)=Is real) | (Value type($options.beamSize)=Is longint))
			If ($options.beamSize<1)
				return New object("ok"; False; "error"; New object("code"; "invalid_argument"; "message"; "beamSize must be a positive integer"))
			End if
			$arguments.push("--beam-size")
			$arguments.push(String($options.beamSize))
		End if
	End if
	return New object("ok"; True; "timeout"; $timeout)

// Parses one NDJSON/JSON envelope: protocol must be numeric 1 and ok must be true.
Function _decode($result : Object)->$decoded : Object
	var $payload : Variant
	var $previous : Text
	var $parseErrors : Collection
	var CLI_LastErrors : Collection
	If (Not($result.ok))
		return $result
	End if
	$previous:=Method called on error(ek local)
	CLI_LastErrors:=Null
	ON ERR CALL("_CaptureError"; ek local)
	$payload:=JSON Parse($result.stdout)
	ON ERR CALL($previous; ek local)
	$parseErrors:=CLI_LastErrors
	CLI_LastErrors:=Null
	If ($parseErrors#Null)
		$result.ok:=False
		$result.error:=New object("code"; "invalid_protocol"; "message"; "CLI response must be a JSON object"; "details"; $parseErrors)
		return $result
	End if
	If (Value type($payload)#Is object)
		$result.ok:=False
		$result.error:=New object("code"; "invalid_protocol"; "message"; "CLI response must be a JSON object")
		return $result
	End if
	// 4D Boolean expressions do not short-circuit, so the protocol type is
	// validated in its own step before the numeric comparison.
	If ((Value type($payload.protocol)#Is real) & (Value type($payload.protocol)#Is longint))
		$result.ok:=False
		$result.error:=New object("code"; "invalid_protocol"; "message"; "Unsupported CLI protocol version")
		return $result
	End if
	If ($payload.protocol#1)
		$result.ok:=False
		$result.error:=New object("code"; "invalid_protocol"; "message"; "Unsupported CLI protocol version")
		return $result
	End if
	// `--version` and `models info` omit the flag; an explicit false is failure.
	If (Value type($payload.ok)=Is boolean)
		If (Not($payload.ok))
			$result.ok:=False
			$result.error:=New object("code"; "cli_error"; "message"; "CLI reported failure"; "details"; $payload)
			return $result
		End if
	End if
	$result.value:=$payload
	$decoded:=$result
