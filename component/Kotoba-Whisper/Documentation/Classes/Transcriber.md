# Transcriber

`cs.KotobaWhisper.Transcriber` transcribes Japanese speech with Kotoba-Whisper
v2.1 (CTranslate2) through the bundled `kotoba-cli` executable. The component is
a CLI-backed component: the native executable runs as a separate process, so no
4D plug-in is installed in the host. Within the component the class is
`cs.Transcriber`; hosts use the namespace from the component settings.

```4d
cs.KotobaWhisper.Transcriber.new(target : Text; options : Object) : cs.KotobaWhisper.Transcriber
```

| Parameter | Meaning |
| --- | --- |
| `target` | `"macOS-universal"` (macOS), `"Windows-x64"` or `"WindowsARM"` (Windows). Another value returns `unsupported_architecture`; no processor-name heuristic is used. |
| `options.model` | Prepared model directory as `Text` path or `4D.Folder`. Required by `check`, `info` and `transcribe`. |
| `options.language` | Inference language, `"ja"` by default. |
| `options.timeout` | Wall clock budget in seconds for one CLI call, 900 by default. |

The Whisper model (about 3 GB) is **not** bundled: prepare a directory with
`python3 scripts/prepare-model.py --model-dir <dir> --model-id kotoba-whisper-v2.1-fp32`, keep it beside your data and
pass it as `options.model`.

## Methods

| Method | Result |
| --- | --- |
| `version()` | `value` = `{protocol:1, version:"21.0.2", engine:"ctranslate2"}` |
| `info(options)` | Model directory manifest summary from `models info` |
| `check(options)` | Manifest verification (files, sizes, SHA-256) before inference |
| `transcribe(audio : 4D.File; options)` | `value` = `{protocol:1, ok:true, text, language, durationMs, inferenceMs, segments:[…]}` |
| `terminate()` | `{ok:true, running:false}`; each call owns its process, so nothing stays running |

`transcribe` also accepts `options.initialPrompt`, `options.hotwords` and
`options.beamSize`. `options.model`, `options.language` and `options.timeout`
override the constructor values.

`segments` entries are `{id:"utt-000001", t0:ms, t1:ms, text}` with offsets from
the start of the audio file; `text` is the concatenation of the segment texts.

Every call is synchronous: it closes stdin, waits for the process and returns
once the CLI has exited. The CLI decodes the audio (16-bit PCM or float WAV), so
the host needs no codec of its own.

```4d
var $tool : cs.KotobaWhisper.Transcriber
var $audio : 4D.File
var $model : 4D.Folder
var $target : Text
$target:="macOS-universal"
If (Is Windows)
  $target:="Windows-x64"
End if
$model:=Folder("/DATA/models/kotoba-whisper-v2.1-fp32")
$audio:=File("/DATA/audio/interview.wav")
$tool:=cs.KotobaWhisper.Transcriber.new($target; New object("model"; $model))
$result:=$tool.transcribe($audio; Null)
If ($result.ok)
  ALERT($result.value.text)
Else
  ALERT($result.error.code+": "+$result.error.message)
End if
```

## Result and error shape

Success is `{ok:true, stdout:Text, stderr:Text, exitCode:0, value:Object}`.
Failures have `ok:false` and `error:{code, message {, details}}`; process results
retain `stdout`, `stderr` and `exitCode` when the process started, while argument
and prelaunch failures have no `exitCode`.

| Code | Meaning |
| --- | --- |
| `invalid_argument` | Missing model/audio, unsupported argument type or `beamSize` |
| `missing_executable` | The bundled CLI for the requested target is absent |
| `unsupported_platform`, `unsupported_architecture` | Target not available on this host |
| `launch_failed` | 4D could not start the process |
| `process_error`, `process_terminated` | System error, abnormal termination or timeout |
| `cli_error` | The CLI exited non-zero; `stderr` carries the JSON diagnostic |
| `invalid_protocol` | Response was not a JSON object with numeric protocol 1 |

A CLI that rejects input names the offending field and value in `stderr`. The
protocol version is validated as numeric before comparison with 1, so Boolean
and Null versions are rejected instead of raising a 4D type error. Audio paths,
model paths and prompts are passed as literal argument data, never through a
shell.

Unsupported media (MP3, MP4, …) arrives as `cli_error` carrying the CLI's
`unsupported_format` diagnostic; convert to 16 kHz mono WAV first.

`_decode` and `_cli` are implementation details; underscore names are not an
access-control boundary in 4D.
