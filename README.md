# Kotoba-Whisper

**Documentation and tutorial: <https://miyako.github.io/Kotoba-Whisper/>**

Japanese speech-to-text for 4D, powered by [Kotoba-Whisper v2.1](https://huggingface.co/K-Nakashin/kotoba-whisper-v2.1-faster-fp32)
running on CTranslate2.

The component (`Kotoba-Whisper.4dbase`) is a **CLI-backed component**: your host
code calls `cs.KotobaWhisper.Transcriber`, which runs the bundled native
executable `kotoba-cli` as a separate process and returns its JSON result. No
4D plug-in is installed, nothing is added to the plug-in folder, and inference
is fully local and offline: only the audio file path you pass is read, and no
audio or text ever leaves the machine.

```4d
var $tool : cs.KotobaWhisper.Transcriber
$tool:=cs.KotobaWhisper.Transcriber.new("macOS-universal"; \
  New object("model"; Folder("/DATA/models/kotoba-whisper-v2.1-fp32")))
var $result : Object
$result:=$tool.transcribe(File("/DATA/audio/interview.wav"); Null)
If ($result.ok)
  ALERT($result.value.text) // こんにちは、今日はいい天気ですね…
Else
  ALERT($result.error.code+": "+$result.error.message)
End if
```

## Requirements

| Item | Requirement |
| --- | --- |
| 4D | v20 LTS or later, interpreted or compiled, single-user or 4D Server |
| OS | macOS 13 or later (Apple silicon or Intel), Windows 11 x64, Windows 11 on ARM64 |
| Model | A prepared Kotoba-Whisper v2.1 CTranslate2 directory, about 3 GB, supplied by you |
| Memory | 8 GB RAM recommended (the FP32 model is loaded into RAM per call) |
| Audio | WAV, 16-bit PCM or 32-bit float; 16 kHz mono recommended |

The x64 macOS slice runs natively on Intel Macs and through Rosetta 2 on Apple
silicon. The Windows ARM64 executable is a native ARM64 image.

## Install

Dependency manager: add this repository, select release `0.1.2` and install
`Kotoba-Whisper.zip`.

Manual: copy the unpacked `Kotoba-Whisper.4dbase` into your host project's
`Components/` folder and restart 4D. The release ZIP contains the compiled
component: `Project/Kotoba-Whisper.4DZ`, the bundled executables in
`Resources/bin/`, the completion metadata and the third-party notices. The
interpreted class sources are stripped, which is normal for a Dependency
Manager release.

`Kotoba-Whisper.zip` is repacked from the notarized `Kotoba-Whisper.dmg`, so
both carry the same Developer ID signed macOS CLI. Drag the `.4dbase` out of the
mounted DMG if your download was quarantined, or unzip the release ZIP; the
executable starts without a Gatekeeper prompt because Apple accepted its
notarization.

## Prepare the model once

The model is not bundled because it is about 3 GB and has its own upstream
licence. Download it from Hugging Face and let the helper write the
`manifest.json` the CLI verifies:

```sh
python3 -m pip install huggingface_hub
hf download K-Nakashin/kotoba-whisper-v2.1-faster-fp32 \
  --revision 51f4361e97aa81ac09f9cf947b5145eda51c70d4 \
  --local-dir ~/models/kotoba-whisper-v2.1-fp32
python3 scripts/prepare-model.py --model-dir ~/models/kotoba-whisper-v2.1-fp32 \
  --model-id kotoba-whisper-v2.1-fp32
python3 scripts/prepare-model.py --model-dir ~/models/kotoba-whisper-v2.1-fp32 --check
```

`prepare-model.py` records each file with its size and SHA-256. The component's
`check()` method re-verifies that manifest against the directory before you run
`transcribe()`, so a truncated or partially copied model fails with
`model_missing` or `model_corrupt` instead of producing wrong text. The
downloaded weights remain subject to their own upstream terms; they are not
redistributed with this component.

## Quick start

```4d
var $target : Text
Case of
  : (Is macOS)
    $target:="macOS-universal"
  : (Is Windows)
    $target:="Windows-x64" // or "WindowsARM" on ARM64 devices
End case

var $model : 4D.Folder
$model:=Folder("/DATA/models/kotoba-whisper-v2.1-fp32")

var $tool : cs.KotobaWhisper.Transcriber
$tool:=cs.KotobaWhisper.Transcriber.new($target; New object("model"; $model; "language"; "ja"))

// Verify the model directory once, for example at startup or before a batch run.
var $check : Object
$check:=$tool.check(Null)
If (Not($check.ok))
  ALERT("Model problem: "+$check.error.code)
End if

// Transcribe one file.
var $result : Object
$result:=$tool.transcribe(File("/DATA/audio/interview.wav"); Null)
If ($result.ok)
  var $text : Text
  $text:=$result.value.text
  var $segments : Collection
  $segments:=$result.value.segments
End if
```

`$target` is required and never guessed from a processor name: an unsupported
value returns `unsupported_architecture` before any process starts.

### Methods

| Method | Purpose |
| --- | --- |
| `version()` probe | `kotoba-cli --version` prints `{"protocol":1,"version":"21.0.1","engine":"ctranslate2"}` |
| `new(target; options)` | `options.model` (Text path or `4D.Folder`), `options.language` (default `"ja"`), `options.timeout` (seconds, default 900) |
| `version()` | Bundle identity: `{"protocol":1,"version":"0.1.0","engine":"ctranslate2"}` |
| `check(options)` | Verify the model manifest: file list, sizes, SHA-256 |
| `info(options)` | Manifest summary without loading the model |
| `transcribe(audio; options)` | Transcribe one WAV file |
| `terminate()` | Always reports `{ok:true, running:false}`; each call owns its process |

`transcribe` accepts one `4D.File`. Per-call options override the constructor:
`model`, `language`, `timeout`, plus `initialPrompt`, `hotwords` and `beamSize`.

### Result shape

```json
{
  "protocol": 1, "ok": true,
  "text": "こんにちは、今日はいい天気ですね。",
  "language": "ja", "durationMs": 5707, "inferenceMs": 812,
  "segments": [{"id": "utt-000001", "t0": 0, "t1": 5707, "text": "こんにちは、…"}]
}
```

`t0`/`t1` are milliseconds from the start of the audio file, `text` is the
concatenation of the segment texts, and every call is synchronous: it returns
after the process exits. Errors are `{ok:false, error:{code, message {, details}}}`
and keep `stdout`, `stderr` and `exitCode` whenever the process actually started.

| Error code | Meaning |
| --- | --- |
| `invalid_argument` | Missing model or audio, unsupported argument type, bad `beamSize` |
| `missing_executable` | No bundled CLI for the requested target: reinstall the release ZIP |
| `unsupported_platform` / `unsupported_architecture` | Target not available on this machine |
| `launch_failed` | 4D could not create the system worker (permissions, quarantine) |
| `process_error` / `process_terminated` | System error, abnormal exit or timeout |
| `cli_error` | The CLI exited non-zero; `stderr` carries its JSON diagnostic |
| `invalid_protocol` | The response was not a JSON object with numeric `protocol` 1 |

## Working with audio

16 kHz mono WAV is ideal. Whisper resamples internally, but stay at 16 kHz to
keep decoding cheap; convert everything else before calling the component.

```sh
# macOS: any CoreAudio-readable file to 16 kHz mono WAV
afconvert -f WAVE -d LEI16@16000 -c 1 input.m4a output.wav

# Windows: with ffmpeg on PATH
ffmpeg -i input.mp3 -ac 1 -ar 16000 -c:a pcm_s16le output.wav
```

Expect roughly 0.1–0.3× real time on Apple silicon, and remember that short
clips are dominated by model load: the first call after a restart is the
slowest. Split hour-long recordings into files of a few minutes each, or raise
`options.timeout`.

## Building captions

```4d
var $srt : Text
$srt:=""
var $segment : Object
var $n : Integer
For each ($segment; $result.value.segments)
  $n:=$n+1
  $srt:=$srt+String($n)+"\r\n"
  $srt:=$srt+_SrtTime($segment.t0)+" --> "+_SrtTime($segment.t1)+"\r\n"
  $srt:=$srt+$segment.text+"\r\n\r\n"
End for each
File("/DATA/output/captions.srt").setText($srt)
```

`_SrtTime` converts milliseconds to `HH:MM:SS,mmm`.

## Microphone and streaming

The bundled CLI also supports microphone capture (`serve`, `devices`,
`permission`) and an NDJSON protocol for streaming recognition. The 4D component
exposes **synchronous file transcription only**: there is no event callback and
no background process kept alive between calls. For live captions, run
`kotoba-cli serve` yourself and consume its protocol from the language of your
choice.

## Options that usually help

| Option | Effect |
| --- | --- |
| `language` | Whisper language code; `"ja"` by default. Use `"en"`, `"zh"`, … only if the audio really is that language. |
| `initialPrompt` | Short Japanese context (names, terminology) that biases the first window. |
| `hotwords` | Comma-separated terms to boost, for example `新製品,四丁目`. |
| `beamSize` | 1–20, default 5. Lower is faster and less accurate. |

## Troubleshooting

| Symptom | Check |
| --- | --- |
| `model_missing` / `model_corrupt` | Run `check()`, then re-run `scripts/prepare-model.py --model-dir …` after a partial copy |
| `unsupported_format` in `stderr` | The file is not WAV, or uses an unsupported layout: convert it |
| `missing_executable` | The component was installed without `Resources/bin/`: install the release ZIP, not a source copy |
| `launch_failed` with POSX error 13 | The executable lost its permission bit or carries a quarantine attribute (manually copied binaries) |
| First call takes seconds | The model loads on every call; avoid one-file-per-process loops |
| `process_terminated` | The call exceeded `options.timeout`; split the audio or raise the timeout |

## Licence and redistribution

The component and CLI source are MIT licensed; see [LICENSE](LICENSE). Notices
for the compiled-in libraries (CTranslate2, jsoncpp, spdlog, cpu_features, ruy,
miniaudio, Apple libc++, MSVC runtime) are in
`component/Kotoba-Whisper/Resources/licenses/`. The model weights are downloaded
by you and are not redistributed here.

Releases listed in `release-policy.json` are signed. `0.1.2` is signed on both
platforms: macOS executables carry a Developer ID signature and the DMG and
standalone CLI ZIP are notarized by Apple (the DMG is stapled; the CLI ZIP
cannot be, so Gatekeeper validates it online). The Windows x64 and ARM64
executables are Authenticode signed by 株式会社フォーディー・ジャパン through a
central signing service. `0.1.1` has unsigned Windows executables and `0.1.0`
is unsigned on both platforms.

## For maintainers

- The documentation site in [site/](site/) is built with Astro Starlight and
  published at <https://miyako.github.io/Kotoba-Whisper/>. After editing it,
  run `npm ci && npm run deploy` in `site/`; this pushes the build to the
  `gh-pages` branch.
- [AGENTS.md](AGENTS.md) is the implementation and acceptance guide;
  [DESIGN.md](DESIGN.md) is the CLI contract (commands, NDJSON protocol v1, exit
  codes, model manifest).
- `python3 scripts/build_cli.py --root . --target <native target>` builds one
  native CLI; `python3 scripts/verify_linkage.py --root . --target <target>`
  proves the static linkage claim.
- `python3 scripts/test_4d.py`, `scripts/compile_component.py` and
  `scripts/accept_local.py` run the real tool4d source/compiled host checks. The
  host fixture needs a prepared model: pass `--model <dir>` or set
  `KOTOBA_MODEL`.
- Workflows: **CI** (branch/PR validation), combined **Build** (manual version bump and publication of the release assets:
  `kotoba-cli-macos-universal.zip`, `kotoba-cli-windows-x64.zip`,
  `kotoba-cli-windows-arm.zip`, `Kotoba-Whisper.zip`, plus the notarized
  `Kotoba-Whisper.dmg`, `Kotoba-Whisper-signing.json` and
  `Kotoba-Whisper.acceptance.json` evidence).

Deliberate deviations from the inherited CLI-component template:

- The C++ CLI builds from the repository root (`CMakeLists.txt`, `Sources/`,
  `include/`) instead of a `cli/` directory.
- Four native targets are supported: macOS x64 and arm64 (lipo'd into one
  universal binary), Windows x64 and Windows ARM64, instead of the template's
  three. `Resources/bin/WindowsARM/` holds the ARM64 executable.
- The model is never downloaded by the CLI: acquisition is an explicit
  Hugging Face download plus `scripts/prepare-model.py`, because `DESIGN.md`'s
  `models download` would require an HTTP client in a statically linked binary.


## Component package layout and releases

The authoritative component version is stored in the root `Info.plist` and is
synchronized with `package.json`, `template.json`, CLI metadata, documentation
and host contracts. Release archives contain `<repository>.4dbase/Contents/`
with `Contents/Info.plist` and the component resources under `Contents/`.

For tool4d 20.8 host acceptance only, `scripts/test_4d.py` stages a temporary
exact-byte runtime view with the archived `.4DZ`, `Resources`, and `Libraries`
adjacent to one another. This view is test-only and is never substituted for the
strict `Contents/`-based release ZIP.

Run **Build** on `main` with the optional semantic `mode` input (patch is the
default). One dispatch bumps and synchronizes the plist and other version
surfaces, commits the prepared source, validates that exact commit, and uses
the bumped version as the prefix-free tag. The former standalone version-bump
workflow is no longer used. Existing tags, releases and signing policy entries
are not rewritten.
