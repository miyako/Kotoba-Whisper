//%attributes = {"invisible":true}
var $ignored : Integer
var $parameter; $name; $target : Text
var $folderPath : Text
var $request; $result; $report : Object
var $tool : cs.KotobaWhisper.Transcriber
var $requestFile; $statusFile; $audioFile : 4D.File
var $modelFolder : 4D.Folder
var $renamedExecutable : 4D.File
var $invalid : Variant
var HOST_StatusFile : 4D.File
var HOST_Phase : Text
var HOST_PreviousHandler : Text
$ignored:=Get database parameter(User param value; $parameter)
If (Is Windows)
	$requestFile:=File($parameter; fk platform path)
Else
	$requestFile:=File($parameter; fk posix path)
End if
$request:=JSON Parse($requestFile.getText())
If (Is Windows)
	$statusFile:=File($request.status; fk platform path)
Else
	$statusFile:=File($request.status; fk posix path)
End if
$statusFile.setText("{\"success\":false,\"phase\":\"starting\"}")
HOST_StatusFile:=$statusFile
HOST_Phase:="constructor"
HOST_PreviousHandler:=Method called on error(ek local)
ON ERR CALL("Host_error"; ek local)
$target:="macOS-universal"
If (Is Windows)
	$target:="Windows-x64"
End if
// The model is not redistributed with the component: the host supplies the
// prepared directory, and the component only validates and forwards it.
$modelFolder:=Null
If (Value type($request.model)=Is text)
	If (Is Windows)
		$modelFolder:=Folder($request.model; fk platform path)
	Else
		$modelFolder:=Folder($request.model; fk posix path)
	End if
End if
$tool:=cs.KotobaWhisper.Transcriber.new($target; New object("model"; $modelFolder; "timeout"; 600))
$audioFile:=Folder("/PACKAGE").folder("fixtures").file("ja.wav")
$report:=New object("success"; True; "finished"; False; "cases"; New collection; "failed"; New collection)
$report.compiled:=$tool._cli.compiled
HOST_Phase:="renamed executable"
If (Is Windows)
	$renamedExecutable:=File($request.executable; fk platform path)
Else
	$renamedExecutable:=File($request.executable; fk posix path)
End if
$report.renamedExecutable:=cs.KotobaWhisper._Process.new().execute($renamedExecutable; New collection("--version"))
If (Not($report.renamedExecutable.ok))
	$report.success:=False
	$report.failed.push("F1")
End if
If ($request.expectCompiled#$report.compiled)
	$report.success:=False
	$report.failed.push("F2")
End if
HOST_Phase:="model presence"
If ($modelFolder=Null)
	$report.success:=False
	$report.failed.push("F3")
	$report.error:="the host test requires a prepared model directory (request.model)"
End if
HOST_Phase:="feature cases"
If ($modelFolder#Null)
	If (Not($audioFile.exists))
		$report.success:=False
		$report.failed.push("F4")
		$report.error:="bundled fixture audio is missing: "+$audioFile.path
	Else
		$result:=$tool.transcribe($audioFile; Null)
		$report.cases.push($result)
		If (Not($result.ok))
			$report.success:=False
			$report.failed.push("F5")
		Else
			If (Value type($result.value.text)#Is text)
				$report.success:=False
				$report.failed.push("F6")
			Else
				If ($result.value.text="")
					$report.success:=False
					$report.failed.push("F7")
				End if
			End if
			If (Value type($result.value.segments)#Is collection)
				$report.success:=False
				$report.failed.push("F8")
			End if
		End if
	End if
End if
HOST_Phase:="version"
$result:=$tool.version()
$report.version:=$result
If (Not($result.ok))
	$report.success:=False
	$report.failed.push("F9")
Else
	If ($result.value.version#"21.0.0")
		$report.success:=False
		$report.failed.push("F10")
	End if
End if
HOST_Phase:="model check"
If ($modelFolder#Null)
	$result:=$tool.check(Null)
	$report.check:=$result
	If (Not($result.ok))
		$report.success:=False
		$report.failed.push("F11")
	End if
End if
HOST_Phase:="missing model"
$result:=cs.KotobaWhisper.Transcriber.new($target; Null).transcribe($audioFile; Null)
$report.missingModel:=$result
If ($result.ok | ($result.error.code#"invalid_argument"))
	$report.success:=False
	$report.failed.push("F12")
End if
HOST_Phase:="missing audio"
$result:=$tool.transcribe(File("/nonexistent/audio.wav"; fk posix path); Null)
$report.missingAudio:=$result
If ($result.ok | ($result.error.code#"invalid_argument"))
	$report.success:=False
	$report.failed.push("F13")
End if
HOST_Phase:="options"
$result:=$tool.transcribe($audioFile; New object("format"; "srt"))
$report.format:=$result
If ($result.ok | ($result.error.code#"invalid_argument"))
	$report.success:=False
	$report.failed.push("F16")
End if
If (($tool._prepare(New collection; New object("model"; "m"; "timeout"; 45); "check").timeout#45) | ($tool._prepare(New collection; New object("model"; "m"); "check").timeout#600))
	$report.success:=False
	$report.failed.push("F17")
End if
// A Text model path is accepted, and a Text audio path is an ordinary error.
$result:=cs.KotobaWhisper.Transcriber.new($target; New object("model"; $request.model)).info(Null)
$report.textModel:=$result
If (Not($result.ok))
	$report.success:=False
	$report.failed.push("F18")
End if
$result:=$tool.transcribe("audio.wav"; Null)
If ($result.ok | ($result.error.code#"invalid_argument"))
	$report.success:=False
	$report.failed.push("F19")
End if
HOST_Phase:="missing executable"
$result:=cs.KotobaWhisper._CLI.new("missing-cli"; $target).execute(New collection("--version"))
$report.missing:=$result
If ($result.error.code#"missing_executable")
	$report.success:=False
	$report.failed.push("F14")
End if
$result:=cs.KotobaWhisper.Transcriber.new("unsupported-arm-target"; Null).version()
$report.unsupported:=$result
If ($result.error.code#"unsupported_architecture")
	$report.success:=False
	$report.failed.push("F15")
End if
HOST_Phase:="launch failure"
$result:=cs.KotobaWhisper._Process.new().execute($requestFile; New collection)
$report.launch:=$result
If ($result.error.code#"launch_failed")
	$report.success:=False
	$report.failed.push("F16")
End if
HOST_Phase:="malformed protocol"
$result:=$tool._decode(New object("ok"; True; "stdout"; "not json"; "stderr"; ""; "exitCode"; 0))
$report.protocol:=$result
If ($result.error.code#"invalid_protocol")
	$report.success:=False
	$report.failed.push("F17")
End if
$report.protocolTypes:=New collection
For each ($name; New collection("{\"protocol\":true,\"version\":\"0.1.0\"}"; "{\"protocol\":false,\"version\":\"0.1.0\"}"))
	$result:=$tool._decode(New object("ok"; True; "stdout"; $name; "stderr"; ""; "exitCode"; 0))
	$report.protocolTypes.push($result)
	If ($result.ok | ($result.error.code#"invalid_protocol"))
		$report.success:=False
		$report.failed.push("F18")
	End if
End for each
$result:=$tool._decode(New object("ok"; True; "stdout"; "{\"protocol\":null,\"version\":\"0.1.0\"}"; "stderr"; ""; "exitCode"; 0))
$report.protocolNull:=$result
If ($result.ok | ($result.error.code#"invalid_protocol"))
	$report.success:=False
	$report.failed.push("F19")
End if
$report.protocolScalars:=New collection
For each ($name; New collection("true"; "false"; "null"; "1"; "[]"))
	$result:=$tool._decode(New object("ok"; True; "stdout"; $name; "stderr"; ""; "exitCode"; 0))
	$report.protocolScalars.push($result)
	If ($result.ok | ($result.error.code#"invalid_protocol"))
		$report.success:=False
		$report.failed.push("F20")
	End if
End for each
$result:=$tool._decode(New object("ok"; True; "stdout"; "{\"protocol\":1,\"ok\":false,\"message\":\"invalid\"}"; "stderr"; ""; "exitCode"; 0))
$report.protocolFailure:=$result
If ($result.ok | ($result.error.code#"cli_error"))
	$report.success:=False
	$report.failed.push("F21")
End if
HOST_Phase:="File argument"
$result:=cs.KotobaWhisper._CLI.new("kotoba-cli"; $target).execute(New collection("models"; "info"; "--model"; $audioFile))
$report.fileArgument:=$result
If ($result.error.code#"cli_error")
	$report.success:=False
	$report.failed.push("F22")
Else
	// The diagnostic must echo the offending path, which proves the File argument
	// reached the CLI verbatim. macOS receives a POSIX path, Windows a platform path.
	$report.audioPath:=New object("platform"; $audioFile.platformPath; "posix"; Convert path system to POSIX($audioFile.platformPath))
	If (Position($audioFile.platformPath; $result.stderr; *)=0)
		If (Position(Convert path system to POSIX($audioFile.platformPath); $result.stderr; *)=0)
			$report.success:=False
			$report.failed.push("F23")
		End if
	End if
End if
$report.rejectedArguments:=New collection
HOST_Phase:="scalar arguments"
For each ($invalid; New collection(123; 1.25; True; False; Null; Current date; Current time; New collection; New object))
	$result:=cs.KotobaWhisper._Process.new().execute($requestFile; New collection($invalid))
	$report.rejectedArguments.push(New object("type"; Value type($invalid); "result"; $result))
	If ($result.ok | ($result.error.code#"invalid_argument"))
		$report.success:=False
		$report.failed.push("F24")
	End if
End for each
$report.rejectedNul:=New collection
HOST_Phase:="NUL arguments"
For each ($name; New collection(Char(0)+"prefix"; "middle"+Char(0)+"suffix"; "trailing"+Char(0)))
	$result:=cs.KotobaWhisper._Process.new().execute($requestFile; New collection($name))
	$report.rejectedNul.push($result)
	If ($result.ok | ($result.error.code#"invalid_argument"))
		$report.success:=False
		$report.failed.push("F25")
	End if
End for each
$report.missingFile:=cs.KotobaWhisper._Process.new().execute(Null; New collection)
$report.missingArguments:=cs.KotobaWhisper._Process.new().execute($requestFile; Null)
If ($report.missingFile.ok | ($report.missingFile.error.code#"invalid_argument"))
	$report.success:=False
	$report.failed.push("F26")
End if
If ($report.missingArguments.ok | ($report.missingArguments.error.code#"invalid_argument"))
	$report.success:=False
	$report.failed.push("F27")
End if
HOST_Phase:="Folder argument"
If ($modelFolder#Null)
	// Passing the 4D.Folder itself proves the adapter converts an object to its
	// platform path; the manifest summary shows the same model was read.
	// `check` hashes the whole 3 GB model, so it needs a budget above the
	// adapter's default 30 seconds: a hosted runner killed it mid-hash and the
	// envelope came back as process_terminated instead of a protocol frame.
	$result:=$tool._decode(cs.KotobaWhisper._CLI.new("kotoba-cli"; $target).execute(New collection("check"; "--model"; $modelFolder); 300))
	$report.folderArgument:=$result
	If (Not($result.ok))
		$report.success:=False
		$report.failed.push("F28")
	Else
		If ($result.value.modelId#"kotoba-whisper-v2.1-fp32")
			$report.success:=False
			$report.failed.push("F29")
		End if
	End if
End if
$report.finished:=True
ON ERR CALL(HOST_PreviousHandler; ek local)
$statusFile.setText(JSON Stringify($report))
HOST_StatusFile:=Null
HOST_Phase:=""
HOST_PreviousHandler:=""
QUIT 4D
