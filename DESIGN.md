# **KotobaWhisper — Full Developer Implementation Specification**

Technical design and implementation contract · Version 1.0 · 21 December 2026

**Project:** Native Japanese speech recognition component for 4D\
**Component:** `KotobaWhisper.4dbase`\
**Executable:** `kotoba-whisper-cli`\
**Inference engine:** CTranslate2\
**Implementation language:** C++17\
**Target platforms:** macOS Universal and Windows x64\
**Runtime requirement:** No Python dependencies\
**Initial model:** Kotoba-Whisper v2.1, converted to CTranslate2 INT8 and FP16

## **1. Project objectives**

### **1.1 Purpose**

Develop a native 4D component providing Japanese automatic speech recognition (ASR), based on the Kotoba-Whisper model family.

The component consists of two independently testable deliverables:

1. A native command-line inference executable.
2. A 4D component providing an object-oriented API and managing CLI processes through `4D.SystemWorker`.

The executable must be usable independently of 4D.

The 4D component must not contain inference logic. It is responsible for configuration, process lifecycle, IPC, event dispatch, error handling and conversion of native results into 4D objects.

### **1.2 Functional requirements**

The initial release must support:

- Transcription of existing audio files.
- Microphone-based transcription.
- Japanese language recognition.
- Automatic speech segmentation.
- Segment-level timestamps.
- Optional provisional transcription.
- JSON, JSONL, TXT, SRT and VTT output.
- INT8, FP16 and FP32 model variants.
- Persistent transcription sessions.
- Multiple concurrent independent sessions.
- Model validation.
- Model metadata inspection.
- Native audio decoding.
- Offline operation after model installation.

### **1.3 Non-goals**

The initial release will not implement:

- Model training or fine-tuning.
- GPU inference.
- Native neural streaming.
- Speaker diarization.
- Translation into another language.
- General-purpose multilingual ASR guarantees.
- A Python embedding or scripting interface.
- A network inference server.
- A graphical audio editor.

The architecture must nevertheless allow additional model families and inference backends to be added later.

## **2. Repository and deliverable structure**

Suggested repository:

```
KotobaWhisper/
│
├── KotobaWhisper.4dbase
│
├── Sources/
│   ├── cli/
│   ├── core/
│   ├── audio/
│   ├── whisper/
│   ├── inference/
│   ├── protocol/
│   ├── models/
│   ├── platform/
│   └── tests/
│
├── include/
│   └── kotoba/
│
├── cmake/
│
├── third_party/
│
├── models/
│   ├── manifests/
│   └── README.md
│
├── scripts/
│   ├── convert-models/
│   ├── build-macos/
│   ├── build-windows/
│   └── verify-linkage/
│
├── tests/
│   ├── fixtures/
│   ├── integration/
│   ├── protocol/
│   └── golden/
│
├── CMakeLists.txt
├── CMakePresets.json
├── LICENSE
└── README.md
```

The 4D component and native executable must have independent versioning, but the component must declare the minimum compatible CLI protocol version.

### **2.1 Release artifacts**

```
KotobaWhisper-macOS.zip
  KotobaWhisper.4dbase
  Resources/macOS/kotoba-whisper-cli

KotobaWhisper-Windows-x64.zip
  KotobaWhisper.4dbase
  Resources/Windows/kotoba-whisper-cli.exe

KotobaWhisper-Models.zip
  manifests/
  README.md
```

Model weights are distributed separately.

## **3. Technology decisions**

| Area               | Required technology                              |
| ------------------ | ------------------------------------------------ |
| Implementation     | C++17                                            |
| Build system       | CMake                                            |
| Inference          | CTranslate2                                      |
| Audio decoding     | FFmpeg libraries or an equivalent native decoder |
| Microphone         | miniaudio                                        |
| Resampling         | libsamplerate or equivalent                      |
| JSON               | JsonCpp                                          |
| IPC                | JSON Lines                                       |
| Process management | 4D.SystemWorker                                  |
| Model metadata     | JSON                                             |
| Unit testing       | Catch2 or GoogleTest                             |
| CI                 | macOS and Windows native runners                 |

### **3.1 Why C++17**

The inference engine is already implemented in C++. Direct integration avoids a Rust/C++ FFI boundary and reduces build complexity.

C++17 also provides:

- `std::filesystem`
- `std::optional`
- `std::variant`
- `std::string_view`
- `std::shared_ptr`
- Modern concurrency primitives.

No C++20 requirement should be introduced in the first release.

### **3.2 Dependency policy**

Every third-party dependency must be:

- Pinned to a specific version or commit.
- Built reproducibly.
- Included in the source or build dependency manifest.
- Compatible with the target platforms.
- Licensed for redistribution.
- Available without a Python runtime.

The build must not silently download dependencies during compilation.

CTranslate2 must be pinned to a known tested commit, not an unbounded branch.

## **4. Model architecture and compatibility**

### **4.1 Model family**

The initial implementation must support the CTranslate2 Whisper architecture, not a generic encoder-decoder adapter with assumptions about arbitrary models.

The v1 model identifier is:

```
kotoba-whisper-v2.1-faster
```

Source repository:

[K-Nakashin/kotoba-whisper-v2.1-faster-fp32](https://huggingface.co/K-Nakashin/kotoba-whisper-v2.1-faster-fp32?utm_source=chatgpt.com)

The repository identifies itself as a Japanese faster-whisper/CTranslate2 model and supplies the model weights, tokenizer and Whisper configuration assets.&#x20;

[image](https://www.google.com/s2/favicons?domain=https://huggingface.co\&sz=32)

Hugging Face



### **4.2 Model version distinction**

The component must not confuse the v2.1 checkpoint with the v2.2 pipeline.

Kotoba-Whisper v2.2 is based on v2.0 and adds a pipeline involving:

- A punctuation model.
- A speaker-diarization pipeline.
- External diarization model assets.

These are additional processing components, not simply features obtained by loading a v2.1 Whisper checkpoint. The upstream pipeline also uses dependencies outside CTranslate2.&#x20;

[image](https://www.google.com/s2/favicons?domain=https://huggingface.co\&sz=32)

Hugging Face+2



Consequently:

| Capability                    | v1 implementation |
| ----------------------------- | ----------------- |
| Kotoba v2.1 Whisper inference | Required          |
| Japanese transcription        | Required          |
| Segment timestamps            | Required          |
| Word alignment                | Experimental      |
| Punctuation post-processing   | Not required      |
| Speaker diarization           | Not supported     |
| Kotoba v2.2 full pipeline     | Future extension  |

The public API should reserve extension points for punctuation and diarization without exposing nonfunctional options.

### **4.3 Quantization policy**

Three model distributions are required.

| Model                      | Compute type | Primary purpose                     |
| -------------------------- | ------------ | ----------------------------------- |
| `kotoba-whisper-v2.1-int8` | INT8         | Default CPU inference               |
| `kotoba-whisper-v2.1-fp16` | FP16         | Alternative storage/accelerator use |
| `kotoba-whisper-v2.1-fp32` | FP32         | Accuracy reference                  |

The CTranslate2 CPU backend's FP16 behavior must be documented accurately: FP16 storage does not guarantee native FP16 computation or lower runtime memory. The existing CTranslate2 integration specifically recommends INT8 for CPU inference, including Apple Silicon.&#x20;

[image](https://www.google.com/s2/favicons?domain=https://github.com\&sz=32)

GitHub



`--compute-type auto` must therefore resolve to:

```
INT8 model on CPU:
    int8

FP16 model on CPU:
    float32 execution where required by CTranslate2

FP32 model on CPU:
    float32
```

The actual selected compute type must be reported by the `ready` event.

Do not silently convert an explicitly requested unsupported type.

### **4.4 Conversion workflow**

Model conversion is a developer/release operation. The published CLI must not require Python.

The release pipeline must:

1. Pin the original model revision.
2. Download the original Transformers checkpoint.
3. Convert it to CTranslate2 FP32.
4. Produce INT8 and FP16 variants using the supported CTranslate2 conversion/quantization tooling.
5. Copy the tokenizer and preprocessing metadata.
6. Validate the resulting directory.
7. Calculate SHA-256 hashes for every artifact.
8. Run transcription regression tests.
9. Publish the resulting manifest.

The existing faster-whisper FP32 repository is the reference checkpoint for comparison, not an instruction to feed an already-converted CTranslate2 directory back into a Transformers converter.

Example conversion from the original Transformers checkpoint:

```
ct2-transformers-converter \
  --model kotoba-tech/kotoba-whisper-v2.1 \
  --output_dir build/kotoba-whisper-v2.1-fp32 \
  --quantization float32 \
  --copy_files tokenizer.json \
               tokenizer_config.json \
               special_tokens_map.json \
               added_tokens.json \
               preprocessor_config.json
```

The INT8 and FP16 conversion stages must use the exact supported converter interface for the pinned CTranslate2 release. The build engineer must not assume that every quantization operation accepts an existing CTranslate2 directory as input.

**Important:** the command above is a release-pipeline sketch. The precise upstream source repository and revision must be verified to contain the intended v2.1 Transformers checkpoint before this command is adopted. The supplied faster-whisper repository is already a converted artifact.

### **4.5 Model compatibility registry**

The registry is the authoritative capability declaration.

Example:

```
{
  "schemaVersion": 1,
  "models": [
    {
      "id": "kotoba-whisper-v2.1-fp32",
      "family": "kotoba-whisper",
      "revision": "pinned-release-revision",
      "architecture": "whisper",
      "engine": "ctranslate2",
      "quantization": "float32",
      "languages": ["ja"],
      "tasks": ["transcribe"],
      "inputSampleRate": 16000,
      "inputChannels": 1,
      "timestamps": ["segments"],
      "wordAlignment": "experimental",
      "streaming": false,
      "diarization": false,
      "punctuation": "model-native",
      "status": "supported"
    },
    {
      "id": "kotoba-whisper-v2.1-int8",
      "family": "kotoba-whisper",
      "revision": "pinned-release-revision",
      "architecture": "whisper",
      "engine": "ctranslate2",
      "quantization": "int8",
      "languages": ["ja"],
      "tasks": ["transcribe"],
      "inputSampleRate": 16000,
      "inputChannels": 1,
      "timestamps": ["segments"],
      "wordAlignment": "experimental",
      "streaming": false,
      "diarization": false,
      "status": "supported"
    },
    {
      "id": "kotoba-whisper-v2.1-fp16",
      "family": "kotoba-whisper",
      "revision": "pinned-release-revision",
      "architecture": "whisper",
      "engine": "ctranslate2",
      "quantization": "float16",
      "languages": ["ja"],
      "tasks": ["transcribe"],
      "inputSampleRate": 16000,
      "inputChannels": 1,
      "timestamps": ["segments"],
      "wordAlignment": "experimental",
      "streaming": false,
      "diarization": false,
      "status": "supported"
    }
  ]
}
```

The `revision` value must be replaced by the actual immutable revision before release. A branch name such as `main` is not an acceptable production pin.

## **5. Model manifest specification**

Every installed model directory must contain a `manifest.json`.

This is separate from the CTranslate2-generated `config.json`.

### **5.1 Manifest schema**

```
{
  "schemaVersion": 1,
  "modelId": "kotoba-whisper-v2.1-int8",
  "displayName": "Kotoba Whisper v2.1 INT8",
  "modelFamily": "kotoba-whisper",
  "modelVersion": "2.1",
  "architecture": "whisper",
  "engine": {
    "name": "CTranslate2",
    "minimumVersion": "4.7.1",
    "format": "ctranslate2"
  },
  "source": {
    "repository": "K-Nakashin/kotoba-whisper-v2.1-faster-fp32",
    "revision": "PINNED_REVISION",
    "license": "Apache-2.0"
  },
  "quantization": {
    "format": "int8",
    "defaultCpuComputeType": "int8",
    "defaultAcceleratorComputeType": null
  },
  "audio": {
    "sampleRate": 16000,
    "channels": 1,
    "sampleFormat": "float32",
    "melBins": 128
  },
  "capabilities": {
    "transcription": true,
    "translation": false,
    "segmentTimestamps": true,
    "wordTimestamps": false,
    "streaming": false,
    "speakerDiarization": false,
    "punctuation": true
  },
  "languages": ["ja"],
  "files": [
    {
      "path": "model.bin",
      "required": true,
      "sha256": "REPLACE_WITH_RELEASE_HASH"
    },
    {
      "path": "config.json",
      "required": true,
      "sha256": "REPLACE_WITH_RELEASE_HASH"
    },
    {
      "path": "tokenizer.json",
      "required": true,
      "sha256": "REPLACE_WITH_RELEASE_HASH"
    },
    {
      "path": "preprocessor_config.json",
      "required": true,
      "sha256": "REPLACE_WITH_RELEASE_HASH"
    },
    {
      "path": "tokenizer_config.json",
      "required": true,
      "sha256": "REPLACE_WITH_RELEASE_HASH"
    }
  ]
}
```

This is an application-level manifest example. The actual `files` array must be generated from the converted checkpoint, not copied blindly from the example.

### **5.2 Manifest validation**

The model loader must verify:

- Manifest schema version.
- Model identifier.
- Supported architecture.
- CTranslate2 compatibility.
- Quantization format.
- Required file existence.
- File sizes.
- SHA-256 checksums.
- Tokenizer availability.
- Audio preprocessing configuration.
- Model configuration consistency.

The model must not be loaded if the manifest declares an incompatible architecture.

### **5.3 Model directory**

```
kotoba-whisper-v2.1-int8/
    manifest.json
    config.json
    model.bin
    tokenizer.json
    tokenizer_config.json
    special_tokens_map.json
    added_tokens.json
    preprocessor_config.json
    vocabulary.json
```

Some files may be optional depending on the actual checkpoint. The manifest is authoritative.

### **5.4 Model discovery**

Search locations in order:

1. Explicit `--model` path.
2. Explicit `--cache-dir`.
3. Component model directory.
4. Platform user model directory.

Suggested user directories:

```
macOS:
~/Library/Application Support/KotobaWhisper/Models/

Windows:
%LOCALAPPDATA%\KotobaWhisper\Models\
```

The executable must never silently download model files.

`models download` is an explicit user operation.

## **6. CLI specification**

### **6.1 Executable identity**

| Property           | Value                    |
| ------------------ | ------------------------ |
| macOS              | `kotoba-whisper-cli`     |
| Windows            | `kotoba-whisper-cli.exe` |
| CLI protocol       | NDJSON v1                |
| Model architecture | Whisper                  |
| Inference engine   | CTranslate2              |

The CLI must be independently executable.

It must not rely on:

- PATH-based executable resolution.
- Shell scripts.
- Python.
- Environment-specific virtual environments.
- A locally installed CTranslate2 library.

### **6.2 Commands**

The following command set is mandatory:

```
kotoba-whisper-cli --version
kotoba-whisper-cli --help

kotoba-whisper-cli devices

kotoba-whisper-cli permission
kotoba-whisper-cli permission --request

kotoba-whisper-cli backends

kotoba-whisper-cli models list
kotoba-whisper-cli models info --model PATH
kotoba-whisper-cli models validate --model PATH
kotoba-whisper-cli models download --id MODEL_ID

kotoba-whisper-cli check --model PATH

kotoba-whisper-cli transcribe \
    --model PATH \
    --input AUDIO_FILE

kotoba-whisper-cli serve \
    --model PATH

kotoba-whisper-cli doctor
```

The command structure follows the established Parakeet CLI conventions.&#x20;

[image](https://www.google.com/s2/favicons?domain=https://github.com\&sz=32)

GitHub+1



### **6.3 Global options**

| Argument        | Type | Default | Description                             |
| --------------- | ---- | ------- | --------------------------------------- |
| `--help`, `-h`  | Flag | false   | Display help                            |
| `--version`     | Flag | false   | Display version                         |
| `--verbose`     | Flag | false   | Enable verbose diagnostics              |
| `--log-level`   | Enum | `warn`  | Diagnostic level                        |
| `--json-errors` | Flag | false   | Structured error output where supported |

Allowed log levels:

```
trace
debug
info
warn
error
off
```

Diagnostics always go to stderr.

### **6.4 Common inference arguments**

| Argument                        | Type    | Default       |
| ------------------------------- | ------- | ------------- |
| `--model`                       | Path    | Required      |
| `--model-id`                    | String  | Manifest ID   |
| `--model-type`                  | Enum    | `whisper`     |
| `--language`                    | String  | `ja`          |
| `--backend`                     | Enum    | `cpu`         |
| `--device`                      | String  | `default`     |
| `--compute-type`                | Enum    | `auto`        |
| `--threads`                     | Integer | `0`           |
| `--beam-size`                   | Integer | `5`           |
| `--best-of`                     | Integer | `5`           |
| `--temperature`                 | Float   | `0`           |
| `--patience`                    | Float   | `1.0`         |
| `--length-penalty`              | Float   | `1.0`         |
| `--repetition-penalty`          | Float   | `1.0`         |
| `--no-repeat-ngram-size`        | Integer | `0`           |
| `--initial-prompt`              | String  | Empty         |
| `--hotwords`                    | String  | Empty         |
| `--condition-on-previous-text`  | Flag    | false         |
| `--compression-ratio-threshold` | Float   | `2.4`         |
| `--log-prob-threshold`          | Float   | `-1.0`        |
| `--no-speech-threshold`         | Float   | `0.6`         |
| `--suppress-blank`              | Flag    | true          |
| `--suppress-tokens`             | String  | Model default |

The exact parameter mapping must be verified against the pinned CTranslate2 Whisper API.

In particular, `best-of`, temperature fallback and no-speech thresholds must not be accepted if the implementation does not actually implement their semantics.

### **6.5 Audio arguments**

| Argument          | Type    | Default                |
| ----------------- | ------- | ---------------------- |
| `--source`        | Enum    | `mic`                  |
| `--input`         | Path    | Required for file mode |
| `--sample-rate`   | Integer | `16000`                |
| `--channels`      | Integer | `1`                    |
| `--sample-format` | Enum    | `s16le`                |
| `--device-id`     | String  | `default`              |
| `--timestamps`    | Enum    | `segments`             |
| `--format`        | Enum    | `json`                 |
| `--output`        | Path    | stdout                 |

Supported formats:

```
source:
    mic
    stdin

sample-format:
    s16le
    f32le

timestamps:
    none
    segments
    words

format:
    text
    json
    jsonl
    srt
    vtt
```

`words` is accepted only if the selected model and alignment implementation support it. Otherwise return an unsupported-capability error.

### **6.6 Segmentation arguments**

| Argument                | Type    | Default         |
| ----------------------- | ------- | --------------- |
| `--strategy`            | Enum    | `vad-utterance` |
| `--vad`                 | Enum    | `energy`        |
| `--vad-threshold-db`    | Float   | `-45`           |
| `--vad-margin-db`       | Float   | `10`            |
| `--vad-hangover-ms`     | Integer | `600`           |
| `--pre-roll-ms`         | Integer | `300`           |
| `--min-utterance-ms`    | Integer | `200`           |
| `--max-utterance-ms`    | Integer | `20000`         |
| `--partial-interval-ms` | Integer | `0`             |
| `--max-queue-ms`        | Integer | `5000`          |
| `--chunk-ms`            | Integer | `0`             |
| `--stats-interval-ms`   | Integer | `0`             |

Allowed strategy:

```
vad-utterance
offline-chunked
```

Do not expose `native-stream` as a supported mode in v1.

The distinction between VAD segmentation and genuine model streaming must be maintained. The reference TranscribePsy2 specification explicitly distinguishes utterance-based decoding from native streaming and requires honest latency reporting.&#x20;

[image](https://www.google.com/s2/favicons?domain=https://github.com\&sz=32)

GitHub+1



### **6.7 Argument validation**

The CLI must reject:

- Missing required arguments.
- Unknown arguments.
- Invalid enum values.
- Negative thread counts.
- Beam sizes below one.
- Invalid temperature values.
- Invalid VAD timing relationships.
- Unsupported compute types.
- Unsupported model types.
- Unsupported language codes.
- Unsupported diarization requests.
- Unsupported word timestamp requests.
- Invalid paths.
- Invalid combinations of `--input` and `--source`.

Recommended validation ranges:

| Option                  | Range       |
| ----------------------- | ----------- |
| `--threads`             | 0–256       |
| `--beam-size`           | 1–20        |
| `--best-of`             | 1–20        |
| `--temperature`         | 0.0–1.0     |
| `--vad-threshold-db`    | -90–0       |
| `--vad-margin-db`       | 0–40        |
| `--vad-hangover-ms`     | 0–10000     |
| `--pre-roll-ms`         | 0–5000      |
| `--min-utterance-ms`    | 100–10000   |
| `--max-utterance-ms`    | 1000–120000 |
| `--partial-interval-ms` | 0–10000     |
| `--max-queue-ms`        | 1000–60000  |

`--max-utterance-ms` must be greater than or equal to `--min-utterance-ms`.

### **6.8 Exit codes**

| Code | Meaning                          |
| ---- | -------------------------------- |
| 0    | Successful completion            |
| 2    | Invalid arguments/configuration  |
| 3    | Model load/compatibility failure |
| 4    | Audio/device/permission failure  |
| 5    | Inference/protocol failure       |
| 6    | Download/network failure         |
| 7    | Output failure                   |
| 130  | Interrupted                      |

The mapping should match the conventions already used by Parakeet.&#x20;

[image](https://www.google.com/s2/favicons?domain=https://github.com\&sz=32)

GitHub



### **6.9 One-shot transcription**

```
kotoba-whisper-cli transcribe \
    --model ./Models/kotoba-whisper-v2.1-int8 \
    --input ./meeting.wav \
    --language ja \
    --backend cpu \
    --compute-type int8 \
    --timestamps segments \
    --beam-size 5 \
    --format json \
    --output ./meeting.json
```

Expected behavior:

1. Validate model.
2. Load model once.
3. Decode audio.
4. Normalize to mono 16 kHz.
5. Extract Whisper features.
6. Run encoder-decoder inference.
7. Decode Japanese tokens.
8. Produce segment timestamps.
9. Write output.
10. Exit with code 0.

### **6.10 Persistent transcription**

```
kotoba-whisper-cli serve \
    --model ./Models/kotoba-whisper-v2.1-int8 \
    --source mic \
    --language ja \
    --backend cpu \
    --compute-type int8 \
    --strategy vad-utterance \
    --timestamps segments \
    --format jsonl
```

The process remains alive until stopped.

The model must be loaded only once per process.

There must be one inference worker per model instance initially.

The design follows the one-process-per-session model used by Parakeet and TranscribePsy2.&#x20;

[image](https://www.google.com/s2/favicons?domain=https://github.com\&sz=32)

GitHub+1



### **6.11 stdin audio mode**

The initial stdin audio implementation must not mix arbitrary binary PCM and JSON control lines on the same stream.

Use:

```
kotoba-whisper-cli serve \
    --model ./Models/kotoba-whisper-v2.1-int8 \
    --source stdin \
    --sample-rate 16000 \
    --channels 1 \
    --sample-format s16le \
    --language ja
```

In this mode:

- stdin is binary audio only.
- EOF means graceful stop.
- Control commands are disabled.
- No JSON control parsing is performed on stdin.

Microphone mode uses JSON control messages on stdin.

This separation avoids ambiguous framing and is consistent with the existing TranscribePsy2 design requirements.&#x20;

[image](https://www.google.com/s2/favicons?domain=https://github.com\&sz=32)

GitHub+1



## **7. JSONL protocol specification**

### **7.1 Protocol identity**

```
Protocol name: KotobaWhisper IPC
Version: 1
Encoding: UTF-8
Framing: NDJSON
Line terminator: LF
Transport: stdin/stdout
Diagnostics: stderr
```

The protocol should follow the existing Parakeet event vocabulary so that the 4D integration can reuse established patterns.

Use:

```
{
  "protocol": 1,
  "kind": "event-name",
  "seq": 1,
  "session": "session-uuid",
  "timestamp": "2026-12-21T17:00:00+09:00"
}
```

All event fields are case-sensitive.

The canonical vocabulary is:

- `protocol`
- `kind`
- `seq`
- `session`
- `timestamp`
- `t0`
- `t1`
- `isFinal`
- `speakerId`

Do not introduce alternative field spellings such as `start`, `end`, `is_final` or `speaker_id` in the v1 wire protocol.

### **7.2 Framing requirements**

1. Each event is exactly one JSON object.
2. Each event ends with LF.
3. UTF-8 is mandatory.
4. Every event has a monotonically increasing `seq`.
5. Every event includes a session identifier.
6. Every event is flushed immediately.
7. Maximum event size is 256 KiB.
8. stdout contains protocol events only.
9. stderr contains all diagnostic output.
10. Malformed control messages must not crash the process.

The 4D receiver must accept fragmented callbacks, multiple events in a callback, and incomplete trailing lines.&#x20;

[image](https://www.google.com/s2/favicons?domain=https://github.com\&sz=32)

GitHub+1



### **7.3 Event catalogue**

| Event     | Purpose                            |
| --------- | ---------------------------------- |
| `ready`   | Model and audio source initialized |
| `status`  | Session state transition           |
| `speech`  | VAD speech onset/offset            |
| `partial` | Replaceable provisional transcript |
| `final`   | Committed transcript               |
| `stats`   | Performance statistics             |
| `warning` | Nonfatal condition                 |
| `error`   | Runtime error                      |
| `stopped` | Session termination                |

### **7.4&#x20;**`ready`**&#x20;schema**

```
{
  "protocol": 1,
  "kind": "ready",
  "seq": 1,
  "session": "session-uuid",
  "timestamp": "2026-12-21T17:00:00+09:00",
  "version": "1.0.0",
  "model": "kotoba-whisper-v2.1-int8",
  "modelType": "whisper",
  "modelVersion": "2.1",
  "engine": "ctranslate2",
  "engineVersion": "4.7.1",
  "language": "ja",
  "backend": "cpu",
  "device": "default",
  "requestedComputeType": "auto",
  "computeType": "int8",
  "source": "mic",
  "sampleRate": 16000,
  "channels": 1,
  "strategy": "vad-utterance",
  "effectiveChunkMs": null,
  "capabilities": {
    "transcription": true,
    "segmentTimestamps": true,
    "wordTimestamps": false,
    "partial": true,
    "streaming": false,
    "diarization": false
  }
}
```

`ready` is mandatory and must be emitted only after:

- Model loading succeeds.
- Audio input initializes successfully.
- VAD initializes successfully.
- All configuration validation succeeds.

A process that fails before `ready` must emit a structured error if possible, write diagnostics to stderr and exit nonzero.

### **7.5&#x20;**`status`**&#x20;schema**

```
{
  "protocol": 1,
  "kind": "status",
  "seq": 2,
  "session": "session-uuid",
  "timestamp": "2026-12-21T17:00:00+09:00",
  "state": "listening"
}
```

Allowed states:

```
starting
listening
paused
processing
stopping
stopped
```

State transitions:

```
starting
   |
   v
listening <----> paused
   |
   v
processing
   |
   v
listening
   |
   v
stopping
   |
   v
stopped
```

`processing` is informational. It must not imply that audio capture has stopped.

### **7.6&#x20;**`speech`**&#x20;schema**

```
{
  "protocol": 1,
  "kind": "speech",
  "seq": 3,
  "session": "session-uuid",
  "timestamp": "2026-12-21T17:00:00+09:00",
  "state": "started",
  "id": "utt-000001",
  "t0": 1200
}
```

Allowed states:

```
started
ended
```

Speech events are optional lifecycle notifications.

### **7.7&#x20;**`partial`**&#x20;schema**

```
{
  "protocol": 1,
  "kind": "partial",
  "seq": 4,
  "session": "session-uuid",
  "timestamp": "2026-12-21T17:00:00+09:00",
  "id": "utt-000001",
  "t0": 1200,
  "t1": 3100,
  "text": "今日は天気が",
  "language": "ja",
  "isFinal": false
}
```

A partial is a replaceable hypothesis.

For the same utterance ID, a newer partial replaces the previous partial entirely.

Partial text must never be appended directly to the committed transcript.

### **7.8&#x20;**`final`**&#x20;schema**

```
{
  "protocol": 1,
  "kind": "final",
  "seq": 5,
  "session": "session-uuid",
  "timestamp": "2026-12-21T17:00:00+09:00",
  "id": "utt-000001",
  "t0": 1200,
  "t1": 4820,
  "text": "今日は天気がいいですね。",
  "language": "ja",
  "isFinal": true,
  "durationMs": 3620,
  "speakerId": null,
  "tokens": []
}
```

Time units:

- `t0`: integer milliseconds.
- `t1`: integer milliseconds.
- `durationMs`: integer milliseconds.

All times are relative to the original session audio clock.

Do not derive timestamps from the wall clock or transcription completion time.

The `tokens` field is reserved for optional alignment metadata. An empty array is mandatory when no token-level information is provided.

A final event may be emitted without a preceding partial.

Each utterance ID may have exactly one final event.

### **7.9 Token alignment schema**

When word alignment is supported:

```
{
  "protocol": 1,
  "kind": "final",
  "seq": 6,
  "session": "session-uuid",
  "timestamp": "2026-12-21T17:00:00+09:00",
  "id": "utt-000002",
  "t0": 4820,
  "t1": 7200,
  "text": "明日は晴れるでしょう。",
  "language": "ja",
  "isFinal": true,
  "durationMs": 2380,
  "speakerId": null,
  "tokens": [
    {
      "text": "明日",
      "start": 4820,
      "end": 5400,
      "confidence": null
    },
    {
      "text": "は",
      "start": 5400,
      "end": 5520,
      "confidence": null
    },
    {
      "text": "晴れる",
      "start": 5520,
      "end": 6500,
      "confidence": null
    }
  ]
}
```

These are illustrative alignment values, not expected model output.

Japanese segmentation is not equivalent to whitespace tokenization. The implementation must distinguish:

- Whisper model tokens.
- Text tokenizer tokens.
- Linguistic words.
- Character-level alignment.

The `tokens` property should only be populated with the alignment representation actually supported by the implementation.

### **7.10&#x20;**`stats`**&#x20;schema**

```
{
  "protocol": 1,
  "kind": "stats",
  "seq": 7,
  "session": "session-uuid",
  "timestamp": "2026-12-21T17:00:00+09:00",
  "audioSeconds": 12.4,
  "processedSeconds": 2.1,
  "queueDepth": 0,
  "droppedSamples": 0,
  "modelLoadSeconds": 1.8,
  "inferenceSeconds": 1.1,
  "rtf": 0.169
}
```

RTF:

\\[ RTF = \frac{\text{processing time}}{\text{audio duration}} \\]

RTF below 1.0 indicates processing faster than real time.

### **7.11&#x20;**`warning`**&#x20;schema**

```
{
  "protocol": 1,
  "kind": "warning",
  "seq": 8,
  "session": "session-uuid",
  "timestamp": "2026-12-21T17:00:00+09:00",
  "code": "audio_overrun",
  "message": "Audio backlog exceeded configured capacity",
  "details": {
    "queueDepth": 5,
    "droppedSamples": 0
  }
}
```

Warnings must never be used to conceal a fatal failure.

### **7.12&#x20;**`error`**&#x20;schema**

```
{
  "protocol": 1,
  "kind": "error",
  "seq": 9,
  "session": "session-uuid",
  "timestamp": "2026-12-21T17:00:00+09:00",
  "code": "model_incompatible",
  "message": "The selected model is not supported",
  "fatal": true,
  "details": {
    "model": "unknown-model"
  }
}
```

Error codes:

```
invalid_arguments
invalid_configuration
model_not_found
model_incompatible
model_corrupt
model_checksum_failed
unsupported_quantization
unsupported_language
unsupported_capability
audio_decode_failed
audio_device_not_found
permission_denied
audio_overrun
audio_device_lost
feature_extraction_failed
inference_failed
protocol_error
output_error
internal_error
```

### **7.13&#x20;**`stopped`**&#x20;schema**

```
{
  "protocol": 1,
  "kind": "stopped",
  "seq": 10,
  "session": "session-uuid",
  "timestamp": "2026-12-21T17:00:00+09:00",
  "reason": "requested",
  "audioSeconds": 12.4,
  "wallSeconds": 4.8,
  "segments": 3
}
```

Reasons:

```
requested
eof
interrupted
error
```

### **7.14 Control protocol**

Microphone mode accepts:

```
{"cmd":"pause"}
{"cmd":"resume"}
{"cmd":"flush"}
{"cmd":"get_stats"}
{"cmd":"stop"}
```

Optional future extension:

```
{
  "cmd": "set_hotwords",
  "hotwords": ["CTranslate2", "Kotoba Whisper", "4D"]
}
```

The v1 implementation should treat hotwords as startup configuration unless dynamic prompt replacement has been tested.

Control behavior:

| Command     | Required behavior                              |
| ----------- | ---------------------------------------------- |
| `pause`     | Stop accepting new microphone audio            |
| `resume`    | Resume audio capture                           |
| `flush`     | Finalize current utterance, keep session alive |
| `get_stats` | Emit immediate statistics                      |
| `stop`      | Graceful shutdown                              |

Unknown commands produce a nonfatal protocol error.

A `stop` operation must:

1. Stop capture.
2. Finalize buffered audio.
3. Drain the inference queue.
4. Emit pending final events.
5. Emit `stopped`.
6. Exit normally.

This is an important invariant for the 4D transcript accumulator.&#x20;

[image](https://www.google.com/s2/favicons?domain=https://github.com\&sz=32)

GitHub+1



## **8. C++ implementation specification**

### **8.1 Namespace**

All application classes belong to:

```
namespace kotoba {
}
```

Subnamespaces:

```
kotoba::audio
kotoba::model
kotoba::inference
kotoba::protocol
kotoba::platform
kotoba::cli
```

### **8.2 Source layout**

```
Sources/
  cli/
    main.cpp
    arguments.cpp
    commands.cpp

  core/
    application.cpp
    session.cpp
    configuration.cpp
    error.cpp

  audio/
    audio_decoder.cpp
    audio_capture.cpp
    audio_resampler.cpp
    audio_buffer.cpp
    audio_ring_buffer.cpp
    vad.cpp
    segmenter.cpp

  whisper/
    whisper_frontend.cpp
    whisper_tokens.cpp
    whisper_timestamps.cpp
    whisper_decoder.cpp

  inference/
    ctranslate2_engine.cpp
    engine_factory.cpp
    inference_worker.cpp

  model/
    model_manifest.cpp
    model_registry.cpp
    model_validator.cpp
    model_loader.cpp

  protocol/
    event.cpp
    event_writer.cpp
    command_reader.cpp
    jsonl.cpp

  platform/
    macos.cpp
    windows.cpp
    paths.cpp
    permissions.cpp

  tests/
```

### **8.3 Error interface**

File: `include/kotoba/error.hpp`

```
#pragma once

#include <string>
#include <optional>

namespace kotoba {

enum class ErrorCategory {
    Arguments,
    Configuration,
    Model,
    Audio,
    Permission,
    Inference,
    Protocol,
    Output,
    Network,
    Internal
};

struct Error {
    ErrorCategory category;
    std::string code;
    std::string message;
    bool fatal = true;
    std::optional<std::string> detail;
};

}
```

All public interfaces must return structured errors.

Do not use exceptions as the only error-reporting mechanism across the application boundary.

Third-party exceptions must be caught and converted into `Error`.

### **8.4 Audio buffer**

File: `include/kotoba/audio_buffer.hpp`

```
#pragma once

#include <cstdint>
#include <vector>
#include <string>

namespace kotoba::audio {

struct AudioBuffer {
    std::vector<float> samples;

    uint32_t sample_rate = 16000;
    uint32_t channels = 1;

    uint64_t start_sample = 0;

    double duration_seconds() const;

    bool valid() const;
};

}
```

Internal inference audio must be:

```
Sample rate: 16000 Hz
Channels: 1
Format: float32
Range: normalized floating point
```

### **8.5 Audio decoder**

File: `include/kotoba/audio_decoder.hpp`

```
#pragma once

#include <filesystem>
#include <optional>

#include "audio_buffer.hpp"
#include "error.hpp"

namespace kotoba::audio {

struct AudioMetadata {
    uint32_t sample_rate;
    uint32_t channels;
    uint64_t frame_count;
    double duration_seconds;
    std::string format;
};

class AudioDecoder {
public:
    virtual ~AudioDecoder() = default;

    virtual bool supports(
        const std::filesystem::path& path
    ) const = 0;

    virtual std::optional<AudioMetadata> inspect(
        const std::filesystem::path& path,
        Error& error
    ) = 0;

    virtual bool decode(
        const std::filesystem::path& path,
        AudioBuffer& output,
        Error& error
    ) = 0;
};

}
```

Implementations:

```
WavDecoder
FlacDecoder
Mp3Decoder
AacDecoder
```

If FFmpeg is selected, its required codec libraries must be statically linked and their licenses must be reviewed.

WAV support is mandatory for v1.

FLAC and MP3 support should be included if the selected decoder configuration can be distributed reliably on both platforms.

### **8.6 Audio resampler**

```
#pragma once

#include "audio_buffer.hpp"
#include "error.hpp"

namespace kotoba::audio {

class AudioResampler {
public:
    bool normalize(
        const AudioBuffer& input,
        AudioBuffer& output,
        uint32_t target_sample_rate,
        Error& error
    );

private:
    bool mix_to_mono(
        const AudioBuffer& input,
        AudioBuffer& output,
        Error& error
    );
};

}
```

Requirements:

- Correct channel mixing.
- Anti-alias filtering.
- No sample clipping caused by resampling.
- Consistent output duration.
- No timestamp discontinuity.
- Deterministic behavior for identical inputs.

### **8.7 VAD interface**

```
#pragma once

#include <vector>
#include <cstdint>

namespace kotoba::audio {

struct VADOptions {
    float threshold_db = -45.0f;
    float margin_db = 10.0f;

    uint32_t hangover_ms = 600;
    uint32_t pre_roll_ms = 300;

    uint32_t min_utterance_ms = 200;
    uint32_t max_utterance_ms = 20000;
};

struct SpeechRange {
    uint64_t start_sample;
    uint64_t end_sample;
};

class VoiceActivityDetector {
public:
    virtual ~VoiceActivityDetector() = default;

    virtual bool configure(
        const VADOptions& options
    ) = 0;

    virtual std::vector<SpeechRange> process(
        const float* samples,
        size_t count
    ) = 0;

    virtual std::vector<SpeechRange> flush() = 0;

    virtual void reset() = 0;
};

}
```

Use an energy-based detector initially.

Silero VAD can be evaluated as a later alternative, but it should not become a hidden mandatory dependency of the Whisper inference path.

### **8.8 Segmenter**

```
#pragma once

#include <string>
#include <cstdint>
#include <vector>

#include "audio_buffer.hpp"
#include "vad.hpp"

namespace kotoba::audio {

struct AudioSegment {
    std::string id;

    AudioBuffer audio;

    uint64_t start_sample = 0;
    uint64_t end_sample = 0;

    bool final = false;
};

class Segmenter {
public:
    bool configure(const VADOptions& options);

    std::vector<AudioSegment> push(
        const AudioBuffer& input
    );

    std::vector<AudioSegment> flush();

    void reset();

private:
    VoiceActivityDetector* vad_ = nullptr;
};

}
```

A segmenter must preserve the original audio clock.

Do not reset timestamps to zero for every utterance.

### **8.9 Model manifest interface**

```
#pragma once

#include <string>
#include <vector>
#include <filesystem>

namespace kotoba::model {

struct ModelFile {
    std::filesystem::path relative_path;
    uint64_t size_bytes;
    std::string sha256;
    bool required;
};

struct ModelManifest {
    uint32_t schema_version;

    std::string model_id;
    std::string display_name;
    std::string architecture;
    std::string quantization;

    std::string engine;
    std::string engine_minimum_version;

    std::string model_version;
    std::string language;

    uint32_t sample_rate;
    uint32_t mel_bins;

    std::vector<ModelFile> files;
};

}
```

### **8.10 Model validator**

```
#pragma once

#include <filesystem>
#include "model_manifest.hpp"
#include "error.hpp"

namespace kotoba::model {

struct ValidationResult {
    bool valid = false;

    std::vector<std::string> missing_files;
    std::vector<std::string> invalid_files;
    std::vector<std::string> warnings;
};

class ModelValidator {
public:
    ValidationResult validate(
        const std::filesystem::path& directory,
        const ModelManifest& manifest,
        Error& error
    );

    bool verify_hashes(
        const std::filesystem::path& directory,
        const ModelManifest& manifest,
        Error& error
    );
};

}
```

Validation must occur before inference initialization.

### **8.11 Inference options**

```
#pragma once

#include <string>
#include <vector>
#include <optional>

namespace kotoba::inference {

struct DecodeOptions {
    std::string language = "ja";

    uint32_t beam_size = 5;

    float patience = 1.0f;
    float length_penalty = 1.0f;
    float repetition_penalty = 1.0f;

    uint32_t no_repeat_ngram_size = 0;

    bool condition_on_previous_text = false;
    bool suppress_blank = true;

    std::string initial_prompt;

    std::vector<std::string> hotwords;
};

}
```

The decoder must map only supported options to the CTranslate2 API.

### **8.12 Transcript types**

```
#pragma once

#include <string>
#include <vector>
#include <optional>
#include <cstdint>

namespace kotoba::inference {

struct WordAlignment {
    std::string text;

    uint64_t start_ms = 0;
    uint64_t end_ms = 0;

    std::optional<float> confidence;
};

struct TranscriptSegment {
    std::string id;

    uint64_t start_ms = 0;
    uint64_t end_ms = 0;

    std::string text;
    std::string language = "ja";

    std::optional<std::string> speaker_id;

    std::vector<WordAlignment> words;
};

struct Transcript {
    std::string language = "ja";

    std::vector<TranscriptSegment> segments;

    double audio_seconds = 0.0;
    double processing_seconds = 0.0;
};

}
```

### **8.13 Engine interface**

File: `include/kotoba/inference/asr_engine.hpp`

```
#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "error.hpp"
#include "audio_buffer.hpp"
#include "decode_options.hpp"
#include "transcript.hpp"

namespace kotoba::inference {

struct EngineCapabilities {
    bool transcription = true;
    bool segment_timestamps = true;
    bool word_timestamps = false;
    bool partial_hypotheses = true;
    bool native_streaming = false;
    bool diarization = false;
};

struct EngineInfo {
    std::string engine_name;
    std::string engine_version;
    std::string model_id;
    std::string compute_type;
    std::string backend;
};

class ASREngine {
public:
    virtual ~ASREngine() = default;

    virtual bool load(
        const std::filesystem::path& model_path,
        Error& error
    ) = 0;

    virtual EngineCapabilities capabilities() const = 0;

    virtual EngineInfo info() const = 0;

    virtual bool transcribe(
        const audio::AudioBuffer& audio,
        const DecodeOptions& options,
        Transcript& result,
        Error& error
    ) = 0;

    virtual void cancel() = 0;

    virtual void unload() = 0;
};

}
```

The interface deliberately exposes utterance transcription rather than pretending the model implements token-by-token streaming.

### **8.14 CTranslate2 implementation**

File: `include/kotoba/inference/ctranslate2_whisper.hpp`

```
#pragma once

#include <memory>
#include <filesystem>

#include "asr_engine.hpp"

namespace kotoba::inference {

class CTranslate2Whisper final : public ASREngine {
public:
    CTranslate2Whisper();
    ~CTranslate2Whisper() override;

    CTranslate2Whisper(
        const CTranslate2Whisper&
    ) = delete;

    CTranslate2Whisper& operator=(
        const CTranslate2Whisper&
    ) = delete;

    bool load(
        const std::filesystem::path& model_path,
        Error& error
    ) override;

    EngineCapabilities capabilities() const override;

    EngineInfo info() const override;

    bool transcribe(
        const audio::AudioBuffer& audio,
        const DecodeOptions& options,
        Transcript& result,
        Error& error
    ) override;

    void cancel() override;

    void unload() override;

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

}
```

Use the PIMPL pattern to prevent CTranslate2 headers from leaking into unrelated application code.

The implementation must:

- Instantiate the appropriate CTranslate2 Whisper model class.
- Use the matching tokenizer.
- Apply the Whisper language and transcription task prefix.
- Generate tokens with supported decoding options.
- Interpret special tokens correctly.
- Recover segment timing from the supported Whisper timestamp/alignment mechanism.
- Return structured transcription results.

**Critical implementation gate:** CTranslate2's upstream public C++ API must be inspected at the pinned revision before writing `Impl`. Do not invent method signatures based on the Python API. The CTranslate2 repository already contains a native integration project and a pinned 4.7.1 source tree that should serve as the starting point.&#x20;

[image](https://www.google.com/s2/favicons?domain=https://github.com\&sz=32)

GitHub+1



### **8.15 Engine factory**

```
#pragma once

#include <memory>
#include <string>

#include "asr_engine.hpp"

namespace kotoba::inference {

class EngineFactory {
public:
    static std::unique_ptr<ASREngine> create(
        const std::string& architecture,
        const std::string& engine
    );
};

}
```

The first release registers:

```
architecture: whisper
engine: ctranslate2
implementation: CTranslate2Whisper
```

### **8.16 Inference worker**

```
#pragma once

#include <atomic>
#include <memory>
#include <thread>

#include "asr_engine.hpp"
#include "audio_buffer.hpp"

namespace kotoba::inference {

class InferenceWorker {
public:
    explicit InferenceWorker(
        std::unique_ptr<ASREngine> engine
    );

    ~InferenceWorker();

    bool start();

    bool submit(
        audio::AudioBuffer audio
    );

    void stop(bool drain);

    void cancel();

    bool is_running() const;

private:
    void run();

    std::atomic<bool> running_{false};
    std::atomic<bool> stopping_{false};

    std::thread worker_;
    std::unique_ptr<ASREngine> engine_;
};

}
```

Rules:

- One worker per model instance.
- No concurrent calls into the same engine instance unless the pinned API explicitly guarantees thread safety.
- Bounded queues.
- No silent sample dropping.
- Graceful stop drains pending work.
- Hard cancellation does not promise final transcription.

### **8.17 Session interface**

```
#pragma once

#include <memory>
#include <string>

#include "asr_engine.hpp"
#include "audio_buffer.hpp"

namespace kotoba {

enum class SessionState {
    Starting,
    Listening,
    Paused,
    Processing,
    Stopping,
    Stopped,
    Failed
};

class Session {
public:
    Session();
    ~Session();

    bool start(Error& error);

    bool pause(Error& error);

    bool resume(Error& error);

    bool flush(Error& error);

    bool stop(Error& error);

    void cancel();

    SessionState state() const;

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

}
```

### **8.18 Protocol writer**

```
#pragma once

#include <cstdint>
#include <string>
#include <mutex>

#include <json/json.h>

namespace kotoba::protocol {

class EventWriter {
public:
    explicit EventWriter(std::string session_id);

    bool write(Json::Value event);

    uint64_t next_sequence() const;

private:
    std::string session_id_;

    uint64_t sequence_ = 0;

    std::mutex mutex_;
};

}
```

Only one serialized event writer may assign sequence numbers.

The writer must:

- Validate event structure.
- Add the common envelope.
- Serialize UTF-8 JSON.
- Append LF.
- Flush stdout.
- Never write diagnostics to stdout.

### **8.19 Command reader**

```
#pragma once

#include <string>
#include <optional>

#include <json/json.h>

namespace kotoba::protocol {

struct ControlCommand {
    std::string command;
    Json::Value parameters;
};

class CommandReader {
public:
    std::optional<ControlCommand> read();

    bool valid(
        const ControlCommand& command
    ) const;
};

}
```

It must handle:

- Partial input lines.
- Multiple commands per read.
- Invalid JSON.
- Oversized commands.
- EOF.
- Unknown commands.

### **8.20 Application**

```
#pragma once

namespace kotoba::cli {

class Application {
public:
    int run(int argc, char** argv);

private:
    int run_transcribe();
    int run_serve();
    int run_check();
    int run_models();
    int run_devices();
    int run_permission();
    int run_doctor();
};

}
```

`main.cpp` should only instantiate the application and translate unhandled exceptions into the standard error/exit-code contract.

## **9. CMake and static linkage specification**

### **9.1 Build requirements**

The native executable must be self-contained with respect to third-party runtime dependencies.

Required:

- C++17.
- CMake 3.24 or later.
- Static CTranslate2.
- Static JsonCpp.
- Static audio decoder dependencies.
- Static resampler dependencies.
- Static audio capture dependency.
- No external Python installation.
- No CTranslate2 DLL or dylib dependency.
- No OpenMP DLL dependency.

The build must explicitly verify that the resulting executable does not depend on external third-party runtime libraries.

### **9.2 CTranslate2 source integration**

Use the existing project:

[miyako/CTranslate2](https://github.com/miyako/CTranslate2?utm_source=chatgpt.com)

Its repository currently provides:

- A CTranslate2 4.7.1 source tree.
- JsonCpp 1.9.8.
- Native C++ integration sources.
- Build documentation.

[image](https://www.google.com/s2/favicons?domain=https://github.com\&sz=32)

GitHub

Recommended integration:

```
third_party/
    CTranslate2/
        upstream/
        patches/
        CMakeLists.txt

    JsonCpp/
        upstream/

    miniaudio/
        upstream/

    libsamplerate/
        upstream/

    ffmpeg/
        upstream/
```

Do not duplicate the entire existing CTranslate2 repository into another independently maintained implementation.

Prefer a pinned submodule or reproducible source archive.

### **9.3 Top-level CMake**

`CMakeLists.txt`:

```
cmake_minimum_required(VERSION 3.24)

project(
    KotobaWhisper
    VERSION 1.0.0
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(KOTOBA_BUILD_TESTS
       "Build tests" ON)

option(KOTOBA_STATIC_DEPS
       "Use static third-party dependencies" ON)

option(KOTOBA_ENABLE_MICROPHONE
       "Enable microphone input" ON)

option(KOTOBA_ENABLE_FFMPEG
       "Enable FFmpeg decoding" ON)

option(KOTOBA_ENABLE_WORD_ALIGNMENT
       "Enable experimental word alignment" OFF)

add_subdirectory(third_party/CTranslate2)

add_subdirectory(Sources)
```

This is the project's own build structure. Third-party CMake targets and options must be taken from the pinned dependency checkouts.

### **9.4 Executable target**

```
add_executable(
    kotoba-whisper-cli
    cli/main.cpp
    cli/application.cpp
)

target_include_directories(
    kotoba-whisper-cli
    PRIVATE
    ${PROJECT_SOURCE_DIR}/include
)

target_compile_features(
    kotoba-whisper-cli
    PRIVATE
    cxx_std_17
)

target_link_libraries(
    kotoba-whisper-cli
    PRIVATE
    kotoba_core
    kotoba_audio
    kotoba_inference
    kotoba_protocol
)
```

### **9.5 Library boundaries**

Create these internal targets:

```
add_library(kotoba_core STATIC ...)

add_library(kotoba_audio STATIC ...)

add_library(kotoba_model STATIC ...)

add_library(kotoba_inference STATIC ...)

add_library(kotoba_protocol STATIC ...)
```

Only the inference target should directly include CTranslate2 headers.

### **9.6 macOS configuration**

Required architectures:

```
arm64
x86_64
```

Universal build:

```
cmake -S . -B build/macos-universal \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
  -DCMAKE_BUILD_TYPE=Release

cmake --build build/macos-universal \
  --config Release
```

Important requirements:

- Build all static dependencies for both architectures.
- Never link an arm64-only library into the Universal executable.
- Do not rely on Homebrew-installed runtime libraries.
- Use macOS system frameworks where appropriate.
- Set a documented minimum deployment target.
- Sign and notarize the distributed executable as required by the release process.

The build pipeline must inspect the final binary:

```
lipo -info kotoba-whisper-cli

otool -L kotoba-whisper-cli
```

### **9.7 Windows configuration**

Target:

```
Windows x64
MSVC
```

Configure:

```
cmake -S . -B build/windows-x64 \
  -A x64 \
  -DCMAKE_BUILD_TYPE=Release

cmake --build build/windows-x64 \
  --config Release
```

Runtime configuration:

```
set(
    CMAKE_MSVC_RUNTIME_LIBRARY
    "MultiThreaded$<$<CONFIG:Debug>:Debug>"
)
```

For Release builds, this selects `/MT`.

Required:

- Static CRT.
- Static third-party dependencies.
- No CTranslate2 DLL.
- No OpenMP runtime DLL.
- No CUDA dependency.
- No dependency on user-installed DLLs.

Verify the executable:

```
dumpbin /DEPENDENTS kotoba-whisper-cli.exe
```

Windows system libraries are permitted.

### **9.8 CPU instruction sets**

The binary must not require AVX-512 or VNNI to start.

Recommended approach:

- Generic x86-64 baseline.
- Runtime CPU capability detection.
- CTranslate2-supported CPU kernel selection.
- ARM64 NEON support.
- Optional architecture-specific optimization only where safely dispatched.

A binary compiled with an aggressive CPU instruction target must not crash on an otherwise supported Intel/AMD computer.

### **9.9 OpenMP**

OpenMP deserves particular attention.

CTranslate2 can use parallel execution, but the final static-link configuration must be verified for both target platforms.

The build must not accidentally introduce:

```
libomp.dylib
libgomp.so
libiomp5md.dll
vcomp140.dll
```

If a supported static OpenMP configuration cannot be produced, use the tested single-thread or native-thread configuration instead.

### **9.10 Static-linkage acceptance**

The release process must include automated dependency checks.

macOS:

```
otool -L kotoba-whisper-cli
```

Windows:

```
dumpbin /DEPENDENTS kotoba-whisper-cli.exe
```

Fail the build if any unapproved third-party dynamic dependency is found.

### **9.11 CMake presets**

`CMakePresets.json`:

```
{
  "version": 6,
  "configurePresets": [
    {
      "name": "macos-universal",
      "generator": "Ninja",
      "binaryDir": "${sourceDir}/build/macos-universal",
      "cacheVariables": {
        "CMAKE_BUILD_TYPE": "Release",
        "CMAKE_OSX_ARCHITECTURES": "arm64;x86_64",
        "KOTOBA_STATIC_DEPS": "ON",
        "KOTOBA_BUILD_TESTS": "ON"
      }
    },
    {
      "name": "windows-x64",
      "generator": "Visual Studio 17 2022",
      "architecture": "x64",
      "binaryDir": "${sourceDir}/build/windows-x64",
      "cacheVariables": {
        "KOTOBA_STATIC_DEPS": "ON",
        "KOTOBA_BUILD_TESTS": "ON"
      }
    }
  ],
  "buildPresets": [
    {
      "name": "macos-universal",
      "configurePreset": "macos-universal"
    },
    {
      "name": "windows-x64",
      "configurePreset": "windows-x64",
      "configuration": "Release"
    }
  ]
}
```

The presets must be exercised in CI. They are not substitutes for checking the actual upstream CMake option names.

## **10. Audio processing and inference implementation**

### **10.1 Audio processing**

All audio must be converted to:

```
16,000 Hz
Mono
Float32
```

The original sample clock must be retained.

The CLI must not assume that the microphone device already provides the model's required format.

### **10.2 Microphone capture**

The capture layer must:

- Enumerate input devices.
- Identify the default input.
- Open an explicit device by ID.
- Handle device disconnection.
- Handle microphone permission failures.
- Provide bounded buffers.
- Avoid running inference on the capture callback thread.

The capture callback must only copy audio into a bounded ring buffer.

### **10.3 VAD strategy**

V1 uses energy-based VAD.

Suggested initial parameters:

```
Frame length:           20 ms
Speech threshold:      -45 dB
Noise margin:           10 dB
Minimum speech:         200 ms
Silence hangover:       600 ms
Pre-roll:               300 ms
Maximum utterance:      20 seconds
```

These are starting values, not universal recognition settings.

The implementation should benchmark:

- Quiet speech.
- Noisy rooms.
- Different microphones.
- Short Japanese utterances.
- Long Japanese speech.
- Background music.

### **10.4 Utterance boundary handling**

The segmenter must:

- Preserve pre-roll audio.
- Avoid clipping initial consonants.
- Avoid clipping final syllables.
- Retain the session sample clock.
- Finalize on silence.
- Finalize at maximum utterance length.
- Avoid duplicate speech across adjacent segments.

When a maximum-length cut is necessary, attempt to select a nearby low-energy boundary.

### **10.5 Provisional transcription**

Whisper does not provide the same native streaming interface as an EOU or cache-aware streaming model.

Therefore, provisional output must use controlled re-decoding.

Algorithm:

1. Detect speech onset.
2. Accumulate audio.
3. At the configured partial interval, decode the available utterance.
4. Emit a replaceable `partial`.
5. Continue collecting audio.
6. Decode again as required.
7. At speech completion, produce the authoritative final.
8. Emit `final`.

The default should be:

```
--partial-interval-ms 0
```

This avoids unnecessary repeated inference.

### **10.6 Long-form audio**

For offline files, use a chunked strategy.

Requirements:

- Preserve chronological ordering.
- Use appropriate context between chunks.
- Avoid duplicated words at boundaries.
- Avoid missing words at boundaries.
- Preserve segment timestamps relative to the original file.
- Record chunk-level processing statistics.

Do not assume that simply splitting a recording into fixed five-second WAV files is sufficient for Whisper.

### **10.7 Timestamp implementation**

Segment timestamps are mandatory.

Word-level timestamps are optional and must remain experimental until the native implementation has been validated.

The implementation should investigate the Whisper alignment-head metadata and the alignment functionality available in the pinned CTranslate2 release.

Do not substitute token emission order for actual acoustic alignment.

### **10.8 Japanese text handling**

The implementation must preserve:

- UTF-8.
- Japanese punctuation.
- Full-width characters.
- Half-width characters.
- Mixed Japanese and Latin text.
- Numbers.
- Proper nouns.
- Newlines where applicable.

The tokenizer must be loaded from the checkpoint's actual tokenizer assets.

Do not hardcode Japanese token mappings.

### **10.9 Punctuation**

The initial model's existing transcription output should be preserved.

Do not implement a simplistic punctuation insertion algorithm.

The v2.2 punctuation component can be evaluated later as a separately versioned post-processing module.

## **11. 4D component specification**

### **11.1 Identity**

| Property     | Value                          |
| ------------ | ------------------------------ |
| Component    | `KotobaWhisper.4dbase`         |
| Namespace    | `KotobaWhisper`                |
| Public class | `cs.KotobaWhisper.Transcriber` |
| Executable   | `kotoba-whisper-cli`           |
| IPC          | NDJSON v1                      |
| Worker       | `4D.SystemWorker`              |
| Platform     | macOS Universal / Windows x64  |

The architecture follows the established TranscribePsy2 and Parakeet design: the 4D class is a thin facade over one long-lived CLI process per session.&#x20;

[image](https://www.google.com/s2/favicons?domain=https://github.com\&sz=32)

GitHub+1



### **11.2 Component resource layout**

```
KotobaWhisper.4dbase/
    manifest.json

    Resources/
        bin/
            macOS/
                kotoba-whisper-cli

            Windows/
                kotoba-whisper-cli.exe

        models/
            README.md

        schemas/
            protocol-v1.json
            model-manifest-v1.json

        documentation/
            README.md
```

The executable must be resolved relative to the component resources.

Never use PATH to find it.

### **11.3 Public class contract**

Class:

```
cs.KotobaWhisper.Transcriber
```

Constructor:

```
$transcriber:=cs.KotobaWhisper.Transcriber.new()
```

The constructor must:

1. Detect the host platform.
2. Resolve the bundled executable.
3. Verify executable existence.
4. Read CLI version metadata if needed.
5. Initialize local state.
6. Allocate a unique generation token.
7. Not start inference.

### **11.4 Public properties**

The following properties should be exposed read-only where possible:

| Property         | Type       | Description                  |
| ---------------- | ---------- | ---------------------------- |
| `status`         | Text       | Current state                |
| `session`        | Text       | Session UUID                 |
| `model`          | Text       | Selected model               |
| `language`       | Text       | Active language              |
| `backend`        | Text       | Actual backend               |
| `computeType`    | Text       | Actual compute type          |
| `error`          | Object     | Latest error                 |
| `stats`          | Object     | Latest statistics            |
| `transcript`     | Collection | Committed segments           |
| `utteranceCount` | Integer    | Number of committed segments |
| `isRunning`      | Boolean    | Running state                |
| `isReady`        | Boolean    | Ready received               |
| `isFinished`     | Boolean    | Session finished             |

### **11.5 Method contracts**

#### `new()`

```
$transcriber:=cs.KotobaWhisper.Transcriber.new()
```

Return: `cs.KotobaWhisper.Transcriber`

Creates an instance without launching a process.

#### `version()`

```
$version:=$transcriber.version()
```

Return:

```
{
  "version": "1.0.0",
  "protocol": 1,
  "engine": "ctranslate2"
}
```

#### `models()`

```
$models:=$transcriber.models()
```

Return: Collection of locally installed model manifests.

#### `modelInfo(modelPath)`

```
$info:=$transcriber.modelInfo($modelPath)
```

Return: Model metadata and declared capabilities.

#### `validate(modelPath)`

```
$validation:=$transcriber.validate($modelPath)
```

Return:

```
{
  "valid": true,
  "model": "kotoba-whisper-v2.1-int8",
  "errors": [],
  "warnings": []
}
```

#### `devices()`

```
$devices:=$transcriber.devices()
```

Return:

```
[
  {
    "id": "default",
    "name": "Default microphone",
    "kind": "input",
    "isDefault": true
  }
]
```

#### `permission(request)`

```
$permission:=$transcriber.permission(False)
```

Return:

```
{
  "available": true,
  "granted": true,
  "requestSupported": true
}
```

`permission(True)` requests permission where supported.

Permission must not be requested implicitly during object construction.

#### `setOptions(options)`

```
$transcriber.setOptions($options)
```

Return: Updated configuration object.

The method must validate options locally and reject invalid types or unsupported combinations.

Options cannot be changed while a session is active unless the option is explicitly declared runtime-mutable.

#### `start(options; events)`

```
$state:=$transcriber.start($options; $events)
```

Return immediately:

```
{
  "status": "starting",
  "session": "session-uuid",
  "isRunning": false,
  "isReady": false
}
```

The return value represents the initial state, not successful inference startup.

The object transitions to `running` only after receiving a valid `ready` event.

#### `pause()`

Send:

```
{"cmd":"pause"}
```

Return: Command acceptance state.

#### `resume()`

Send:

```
{"cmd":"resume"}
```

Return: Command acceptance state.

#### `flush()`

Send:

```
{"cmd":"flush"}
```

Return: Command acceptance state.

The session remains alive.

#### `stop()`

Send:

```
{"cmd":"stop"}
```

Return immediately with stopping state.

The method must not block waiting for the entire shutdown.

#### `terminate()`

Immediately terminate the child process.

No final transcript guarantee.

Must be safe during database shutdown.

#### `transcribeFile(path; options)`

```
$result:=$transcriber.transcribeFile(
    $audioFile;
    $options
)
```

Return:

```
{
  "language": "ja",
  "audioSeconds": 12.4,
  "processingSeconds": 2.1,
  "segments": [
    {
      "id": "utt-000001",
      "start": 0.0,
      "end": 4.82,
      "text": "今日は天気がいいですね。"
    }
  ]
}
```

This is a one-shot operation.

The initial implementation may execute the CLI synchronously for file transcription, but must not block the 4D UI thread. If the host API does not provide a suitable asynchronous one-shot method, use a worker.

#### `isRunning()`

Return Boolean.

#### `getStatus()`

Return the latest state snapshot.

#### `getStats()`

Return the latest statistics object.

#### `getTranscript()`

Return committed transcript segments only.

#### `clearTranscript()`

Clear the component's local transcript accumulator.

It must not alter audio already submitted to the CLI.

#### `close()`

Gracefully stop the session, release the worker and dispose of local state.

### **11.6 Event callbacks**

Required callbacks:

| Callback      | Payload           |
| ------------- | ----------------- |
| `onReady`     | Ready event       |
| `onStatus`    | Status event      |
| `onSpeech`    | Speech event      |
| `onPartial`   | Partial event     |
| `onFinal`     | Final event       |
| `onStats`     | Stats event       |
| `onWarning`   | Warning event     |
| `onError`     | Error event       |
| `onTerminate` | Termination event |

Example:

```
var $events : Object

$events:=New object

$events.onReady:=Formula(
    LOG EVENT("KotobaWhisper ready")
)

$events.onPartial:=Formula(
    LOG EVENT(This.text)
)

$events.onFinal:=Formula(
    LOG EVENT(This.text)
)

$events.onError:=Formula(
    ALERT(This.message)
)

$events.onTerminate:=Formula(
    LOG EVENT("KotobaWhisper stopped")
)
```

Callbacks receive immutable event snapshots.

The callback implementation must not modify the internal protocol parser's working state.

### **11.7 Start options**

Canonical 4D option names use camelCase.

```
var $options : Object

$options:=New object

$options.model:="/Users/me/Models/kotoba-whisper-v2.1-int8"

$options.language:="ja"
$options.backend:="cpu"
$options.device:="default"
$options.computeType:="int8"

$options.threads:=0
$options.beamSize:=5

$options.source:="mic"
$options.strategy:="vad-utterance"

$options.timestamps:="segments"

$options.vad:="energy"
$options.vadThresholdDb:=-45
$options.vadHangoverMs:=600
$options.preRollMs:=300

$options.minUtteranceMs:=200
$options.maxUtteranceMs:=20000

$options.partialIntervalMs:=0
$options.maxQueueMs:=5000
```

The component translates camelCase to the exact CLI arguments.

For example:

```
computeType       -> --compute-type
beamSize          -> --beam-size
vadThresholdDb    -> --vad-threshold-db
vadHangoverMs     -> --vad-hangover-ms
preRollMs         -> --pre-roll-ms
maxUtteranceMs    -> --max-utterance-ms
```

### **11.8 Session architecture**

```
4D Application
    |
    +-- cs.KotobaWhisper.Transcriber
            |
            +-- Session worker
                    |
                    +-- 4D.SystemWorker
                            |
                            +-- kotoba-whisper-cli
                                    |
                                    +-- Model
                                    +-- Audio capture
                                    +-- VAD
                                    +-- Inference
                                    +-- Event writer
```

Rules:

- One CLI per active session.
- One model instance per CLI.
- One SystemWorker per session.
- No HTTP.
- No TCP.
- No file polling.
- No shell wrappers.
- No executable PATH lookup.
- No model reload for every utterance.

### **11.9 Worker lifecycle**

The implementation must follow this sequence.

**Startup**

1. Validate options.
2. Validate model path.
3. Resolve executable.
4. Create a session generation token.
5. Launch `4D.SystemWorker`.
6. Begin parsing stdout and stderr.
7. Wait for `ready`.
8. Transition to running.
9. Dispatch callbacks.

**Graceful shutdown**

1. Send stop.
2. Receive final segments.
3. Receive stopped event.
4. Wait for process termination.
5. Release worker resources.
6. Mark session finished.
7. Dispatch termination callback.

**Forced termination**

1. Terminate process.
2. Discard incomplete partials.
3. Preserve already committed final segments.
4. Release worker.
5. Mark session terminated.
6. Dispatch termination callback.

### **11.10 Multiple sessions**

Multiple `Transcriber` instances may run independently.

The implementation must not share mutable model state across CLI processes.

Memory use must be considered before starting a second session.

A future shared-model process can be considered separately, but must not complicate v1.

### **11.11 Callback safety**

The parser must never execute arbitrary user callback code inline if doing so could block stdout processing.

Recommended architecture:

```
SystemWorker output
       |
       v
Incremental JSONL parser
       |
       v
Immutable event queue
       |
       v
4D callback dispatcher
       |
       v
Application callback
```

Use a generation token to prevent callbacks from an obsolete session being delivered to a newer session.

These lifecycle and callback rules follow the existing TranscribePsy2 implementation guidance.&#x20;

[image](https://www.google.com/s2/favicons?domain=https://github.com\&sz=32)

GitHub+1



## **12. 4D process-launching and IPC requirements**

### **12.1 Executable resolution**

The component must resolve the executable using its own installed resource path.

```
Resources/bin/macOS/kotoba-whisper-cli
Resources/bin/Windows/kotoba-whisper-cli.exe
```

Do not use:

```
PATH
cmd.exe /c
powershell.exe -Command
/bin/sh
/bin/bash
```

Do not construct a shell command string and pass it to a shell.

Arguments must be passed as distinct process arguments using the supported `4D.SystemWorker` process-launch interface.

This prevents path quoting errors and command injection.

### **12.2 Incremental stdout parser**

The parser must maintain a residual buffer.

Pseudo-code:

```
class JsonLineParser {
public:
    std::vector<Json::Value> feed(
        const std::string& bytes
    );

    bool has_error() const;

private:
    std::string residual_;
    size_t max_frame_size_ = 256 * 1024;
};
```

Behavior:

- Append incoming bytes.
- Extract complete LF-terminated records.
- Parse each complete record.
- Preserve incomplete trailing data.
- Reject oversized frames.
- Reject malformed JSON.
- Validate protocol version.
- Validate sequence ordering.

The 4D implementation must perform the same operation on fragmented `onData` callback strings.

### **12.3 Sequence validation**

The first event must have:

```
seq = 1
```

Each subsequent event must have:

```
seq = previous seq + 1
```

A missing sequence number is a protocol error.

The component must not silently ignore out-of-order events.

### **12.4 Transcript accumulation**

Maintain two separate collections:

```
partials
finals
```

For every partial:

```
partials[id] = newPartial
```

For every final:

```
finals.append(final)
partials.remove(id)
```

The final collection is authoritative.

A final must never be appended twice.

### **12.5 stderr handling**

stderr is diagnostic only.

A non-empty stderr stream is not automatically an error.

The component must use:

- Structured error events.
- Process exit code.
- Process termination notification.
- Startup timeout.
- Session state.

### **12.6 Startup timeout**

Recommended default:

```
startupTimeoutMs = 120000
```

This accounts for initial model loading.

If the process has not emitted `ready` within the configured timeout:

1. Report a startup timeout.
2. Attempt graceful stop if protocol initialization is available.
3. Terminate after a short grace period.
4. Release the worker.
5. Preserve the startup error.

### **12.7 Graceful shutdown timeout**

Recommended:

```
stopTimeoutMs = 30000
```

If shutdown exceeds the timeout:

1. Report a warning.
2. Terminate the process.
3. Mark the session as interrupted.
4. Preserve completed final events.

### **12.8 Session state**

The internal state object should contain:

```
{
  "status": "running",
  "generation": 1,
  "session": "session-uuid",
  "model": "kotoba-whisper-v2.1-int8",
  "language": "ja",
  "backend": "cpu",
  "computeType": "int8",
  "error": null,
  "utteranceCount": 3,
  "transcript": [],
  "partials": [],
  "stats": {},
  "startedAt": null,
  "finishedAt": null,
  "isReady": true,
  "isRunning": true,
  "isFinished": false
}
```

The component should return snapshots rather than references to mutable internal state.

## **13. Output format specifications**

The CLI must support five output formats for one-shot transcription.

### **13.1 JSON**

```
{
  "model": "kotoba-whisper-v2.1-int8",
  "language": "ja",
  "audio": {
    "duration": 12.4,
    "sampleRate": 16000,
    "channels": 1
  },
  "processing": {
    "duration": 2.1,
    "rtf": 0.169
  },
  "segments": [
    {
      "id": "utt-000001",
      "start": 0.0,
      "end": 4.82,
      "text": "今日は天気がいいですね。"
    }
  ]
}
```

### **13.2 JSONL**

One final event per line, with a final summary event.

```
{"protocol":1,"kind":"final","seq":1,"session":"...","id":"utt-000001","t0":0,"t1":4820,"text":"今日は天気がいいですね。","language":"ja","isFinal":true}
{"protocol":1,"kind":"complete","seq":2,"session":"...","audioSeconds":4.82,"segments":1}
```

`complete` is permitted only for one-shot output. It is not a replacement for `stopped` in persistent-session IPC.

### **13.3 TXT**

```
今日は天気がいいですね。
明日は晴れるでしょう。
```

### **13.4 SRT**

```
1
00:00:00,000 --> 00:00:04,820
今日は天気がいいですね。

2
00:00:04,820 --> 00:00:07,200
明日は晴れるでしょう。
```

### **13.5 VTT**

```
WEBVTT

00:00:00.000 --> 00:00:04.820
今日は天気がいいですね。

00:00:04.820 --> 00:00:07.200
明日は晴れるでしょう。
```

All subtitle timestamps must use the original recording timeline.

## **14. Testing specification**

Testing is divided into six independent groups.

1. Native unit tests.
2. Model compatibility tests.
3. Audio regression tests.
4. Protocol tests.
5. Platform distribution tests.
6. 4D integration tests.

All groups are release gates.

### **14.1 Unit tests**

| ID     | Test                                | Expected result     |
| ------ | ----------------------------------- | ------------------- |
| UT-001 | Parse valid manifest                | Success             |
| UT-002 | Reject unsupported manifest version | Error               |
| UT-003 | Missing model file                  | Error               |
| UT-004 | Incorrect SHA-256                   | Error               |
| UT-005 | Invalid model architecture          | Error               |
| UT-006 | Audio mono conversion               | Correct output      |
| UT-007 | Stereo channel mixing               | Correct output      |
| UT-008 | 48 kHz resampling                   | 16 kHz output       |
| UT-009 | 44.1 kHz resampling                 | 16 kHz output       |
| UT-010 | Empty audio                         | Controlled error    |
| UT-011 | Invalid VAD settings                | Rejected            |
| UT-012 | Segment timestamp continuity        | Correct             |
| UT-013 | UTF-8 Japanese serialization        | Correct             |
| UT-014 | Invalid UTF-8 input                 | Controlled error    |
| UT-015 | JSONL frame size exceeded           | Controlled error    |
| UT-016 | Sequence generation                 | Strictly increasing |
| UT-017 | Duplicate final event               | Rejected            |
| UT-018 | Partial replacement                 | Correct             |
| UT-019 | Graceful stop                       | Queue drained       |
| UT-020 | Forced cancellation                 | No final guarantee  |

### **14.2 Model tests**

Run the same audio corpus against:

```
kotoba-whisper-v2.1-fp32
kotoba-whisper-v2.1-int8
kotoba-whisper-v2.1-fp16
```

Tests:

| ID     | Test                              |
| ------ | --------------------------------- |
| MT-001 | FP32 model loads                  |
| MT-002 | INT8 model loads                  |
| MT-003 | FP16 model loads                  |
| MT-004 | Tokenizer loads                   |
| MT-005 | Japanese task prefix works        |
| MT-006 | Japanese language selection works |
| MT-007 | Encoder inference succeeds        |
| MT-008 | Decoder inference succeeds        |
| MT-009 | Timestamp extraction succeeds     |
| MT-010 | Empty speech detection works      |
| MT-011 | Long-form transcription succeeds  |
| MT-012 | Quantization regression measured  |

The INT8 and FP16 variants must be compared with FP32 using the same audio and decoding configuration.

### **14.3 Audio regression corpus**

Create a licensed, version-controlled test corpus.

Suggested layout:

```
tests/fixtures/
    ja/
        short/
        medium/
        long/
        noisy/
        mixed-language/
        silence/
        multiple-speakers/
        numbers/
        proper-nouns/
        punctuation/
```

Each fixture must have:

```
audio.wav
reference.txt
metadata.json
```

Example metadata:

```
{
  "id": "ja-short-001",
  "language": "ja",
  "durationSeconds": 5.2,
  "sampleRate": 48000,
  "channels": 2,
  "category": "short",
  "reference": "今日は天気がいいですね。"
}
```

Use a normalized Japanese character error rate (CER) metric.

\\[ CER = \frac{S+D+I}{N} \\]

Where:

- \\(S\\): substitutions.
- \\(D\\): deletions.
- \\(I\\): insertions.
- \\(N\\): reference character count.

The normalization procedure must be fixed and documented. Do not inconsistently normalize punctuation, whitespace or numerals between reference and hypothesis.

### **14.4 Initial recognition acceptance thresholds**

These are proposed project gates, not claims about existing model performance.

| Metric                      | Requirement                                               |
| --------------------------- | --------------------------------------------------------- |
| FP32 model loading          | 100% successful on supported fixtures                     |
| INT8 model loading          | 100% successful                                           |
| FP16 model loading          | 100% successful                                           |
| INT8 CER regression vs FP32 | No more than 2 percentage points on the validation corpus |
| Empty input                 | Controlled error                                          |
| Silence                     | No fabricated speech                                      |
| Timestamp ordering          | Strictly nondecreasing                                    |
| Transcript Unicode          | Valid UTF-8                                               |
| Long recording              | No missing audio intervals                                |
| Duplicate final events      | Zero                                                      |
| Silent audio loss           | Zero                                                      |

The CER threshold should be measured against a fixed corpus before release.

### **14.5 Performance tests**

Measure independently:

- Model load time.
- Peak resident memory.
- Audio decoding time.
- Feature extraction time.
- Encoder time.
- Decoder time.
- Total inference time.
- Real-time factor.
- Startup time.
- Idle memory.
- CPU utilization.

Required test environments:

| Platform     | Test           |
| ------------ | -------------- |
| macOS arm64  | INT8 inference |
| macOS x86_64 | INT8 inference |
| Windows x64  | INT8 inference |
| macOS arm64  | FP16 and FP32  |
| Windows x64  | FP16 and FP32  |

Do not set arbitrary performance guarantees before collecting baseline measurements.

### **14.6 Protocol tests**

| ID     | Test                 | Expected result             |
| ------ | -------------------- | --------------------------- |
| PT-001 | Ready event          | Valid JSONL                 |
| PT-002 | Status event         | Correct state               |
| PT-003 | Partial event        | Valid schema                |
| PT-004 | Final event          | Valid schema                |
| PT-005 | Stats event          | Valid schema                |
| PT-006 | Error event          | Valid schema                |
| PT-007 | Stop command         | Graceful exit               |
| PT-008 | Pause command        | Capture paused              |
| PT-009 | Resume command       | Capture resumed             |
| PT-010 | Flush command        | Current utterance finalized |
| PT-011 | Unknown command      | Nonfatal error              |
| PT-012 | Invalid JSON command | Nonfatal protocol error     |
| PT-013 | Partial input line   | Buffered correctly          |
| PT-014 | Multiple commands    | Processed in order          |
| PT-015 | EOF                  | Graceful stop               |
| PT-016 | Large output         | No frame corruption         |
| PT-017 | Unicode              | Japanese preserved          |
| PT-018 | Sequence gap         | Detected                    |
| PT-019 | Duplicate final      | Detected                    |
| PT-020 | stdout diagnostics   | Zero occurrences            |

### **14.7 CLI acceptance tests**

| ID      | Test                            |
| ------- | ------------------------------- |
| CLI-001 | `--help`                        |
| CLI-002 | `--version`                     |
| CLI-003 | `devices`                       |
| CLI-004 | `permission`                    |
| CLI-005 | `backends`                      |
| CLI-006 | `models list`                   |
| CLI-007 | `models info`                   |
| CLI-008 | `models validate`               |
| CLI-009 | `check`                         |
| CLI-010 | WAV transcription               |
| CLI-011 | FLAC transcription, if included |
| CLI-012 | MP3 transcription, if included  |
| CLI-013 | Microphone session              |
| CLI-014 | stdin PCM                       |
| CLI-015 | JSON output                     |
| CLI-016 | JSONL output                    |
| CLI-017 | TXT output                      |
| CLI-018 | SRT output                      |
| CLI-019 | VTT output                      |
| CLI-020 | Offline operation               |

### **14.8 Static-linkage tests**

| ID     | Test             | Requirement                     |
| ------ | ---------------- | ------------------------------- |
| SL-001 | macOS arm64      | No third-party dylib dependency |
| SL-002 | macOS x86_64     | No third-party dylib dependency |
| SL-003 | Universal binary | Both architectures present      |
| SL-004 | Windows x64      | No third-party DLL dependency   |
| SL-005 | CTranslate2      | Statically linked               |
| SL-006 | JsonCpp          | Statically linked               |
| SL-007 | C++ runtime      | Static on Windows               |
| SL-008 | OpenMP           | No unapproved runtime DLL       |
| SL-009 | CPU baseline     | No mandatory AVX-512            |
| SL-010 | Python           | No runtime dependency           |

### **14.9 4D acceptance tests**

| ID     | Test                    | Expected result            |
| ------ | ----------------------- | -------------------------- |
| 4D-001 | Instantiate class       | Success                    |
| 4D-002 | Resolve macOS CLI       | Correct path               |
| 4D-003 | Resolve Windows CLI     | Correct path               |
| 4D-004 | Read CLI version        | Correct metadata           |
| 4D-005 | Validate model          | Correct result             |
| 4D-006 | Enumerate devices       | Collection                 |
| 4D-007 | Start session           | Starting state             |
| 4D-008 | Receive ready           | Running state              |
| 4D-009 | Receive partial         | Callback                   |
| 4D-010 | Receive final           | Callback and accumulation  |
| 4D-011 | Receive stats           | Stats updated              |
| 4D-012 | Pause                   | Paused                     |
| 4D-013 | Resume                  | Listening                  |
| 4D-014 | Flush                   | Final emitted              |
| 4D-015 | Stop                    | Graceful completion        |
| 4D-016 | Terminate               | Forced termination         |
| 4D-017 | CLI crash               | Error callback             |
| 4D-018 | Malformed JSON          | Controlled failure         |
| 4D-019 | Concurrent sessions     | Independent state          |
| 4D-020 | Database shutdown       | Workers released           |
| 4D-021 | Old generation callback | Ignored                    |
| 4D-022 | Duplicate start         | Explicit rejection         |
| 4D-023 | Invalid model path      | Immediate validation error |
| 4D-024 | Unicode transcript      | Correct Japanese text      |

### **14.10 Release acceptance**

A release is acceptable only when:

- Both platform builds pass.
- All mandatory unit tests pass.
- All model loading tests pass.
- The INT8 model is validated.
- Audio regression results are recorded.
- All JSONL tests pass.
- All 4D lifecycle tests pass.
- Static linkage is verified.
- Model manifests contain real checksums.
- The release contains no Python runtime dependency.

## **15. Continuous integration and release engineering**

### **15.1 CI targets**

```
macOS:
    arm64
    x86_64
    universal

Windows:
    x64
```

The Universal binary must be tested on both architectures, not merely inspected with `lipo`.

### **15.2 CI stages**

```
1. Checkout pinned sources
       |
2. Verify dependency revisions
       |
3. Configure CMake
       |
4. Build third-party dependencies
       |
5. Build kotoba-whisper-cli
       |
6. Run unit tests
       |
7. Run protocol tests
       |
8. Verify static linkage
       |
9. Package executable
       |
10. Test on clean machine
       |
11. Publish release
```

### **15.3 Reproducibility**

The release pipeline must record:

- Git commit.
- CTranslate2 revision.
- JsonCpp revision.
- Compiler version.
- CMake version.
- Operating system.
- Target architecture.
- Build configuration.
- Model source revision.
- Model SHA-256 values.
- CLI protocol version.

### **15.4 Clean-machine verification**

The release must be tested on machines without:

- Python.
- PyTorch.
- Transformers.
- CTranslate2 installed globally.
- FFmpeg installed globally.
- Homebrew dependencies.
- Development toolchains.

The CLI must load the model and transcribe a supplied WAV file on these machines.

## **16. Implementation milestones and deliverables**

The development should be organized around verifiable engineering milestones rather than building all features simultaneously.

1. **M1 — CTranslate2 native proof of concept**

   Deliverables:
   - Pinned CTranslate2 source.
   - Static C++ build.
   - FP32 Kotoba checkpoint loader.
   - Whisper tokenizer integration.
   - Correct Japanese transcription from WAV.
   - Basic segment timing.
   - macOS arm64 executable.

   First critical milestone

   Exit criterion: a standalone native executable transcribes a known Japanese WAV without Python.
2. **M2 — Model and quantization support**

   Deliverables:
   - FP32 model.
   - INT8 model.
   - FP16 model.
   - Manifest generator.
   - SHA-256 validation.
   - Model compatibility registry.
   - CER regression report.

   Exit criterion: all three model variants load and produce validated results.
3. **M3 — Production CLI**

   Deliverables:
   - Complete command parser.
   - WAV transcription.
   - Audio decoding.
   - Audio normalization.
   - VAD.
   - Persistent microphone sessions.
   - JSONL protocol.
   - Graceful shutdown.
   - Statistics and diagnostics.

   Exit criterion: CLI independently usable without 4D.
4. **M4 — Cross-platform distribution**

   Deliverables:
   - macOS Universal.
   - Windows x64.
   - Static dependency verification.
   - Clean-machine testing.
   - Release packaging.

   Exit criterion: both platforms operate without installed development dependencies.
5. **M5 — 4D component**

   Deliverables:
   - `KotobaWhisper.4dbase`.
   - `cs.KotobaWhisper.Transcriber`.
   - SystemWorker integration.
   - JSONL event parser.
   - Callback dispatch.
   - Transcript accumulation.
   - Session lifecycle management.

   Exit criterion: a 4D application can transcribe microphone input and receive Japanese final segments.
6. **M6 — Quality and release**

   Deliverables:
   - Complete acceptance suite.
   - Performance benchmarks.
   - Japanese recognition regression report.
   - Developer documentation.
   - User documentation.
   - Versioned release artifacts.

   Exit criterion: all mandatory release gates pass.

## **17. Explicit engineering decisions**

The following decisions are normative. Developers should not reinterpret them independently.

| Decision                 | Required choice                |
| ------------------------ | ------------------------------ |
| Component architecture   | Thin 4D facade + native CLI    |
| CLI implementation       | C++17                          |
| Inference                | CTranslate2                    |
| CTranslate2 integration  | Static                         |
| Model architecture       | Whisper                        |
| Initial checkpoint       | Kotoba-Whisper v2.1            |
| Default quantization     | INT8                           |
| Additional quantizations | FP16 and FP32                  |
| Audio input              | Native decoding and microphone |
| Internal audio           | 16 kHz mono float32            |
| Segmentation             | Energy VAD                     |
| Inference strategy       | VAD utterance decoding         |
| IPC                      | Versioned NDJSON               |
| Process lifecycle        | One CLI per session            |
| 4D integration           | `4D.SystemWorker`              |
| macOS                    | Universal arm64 + x86_64       |
| Windows                  | x64                            |
| Runtime dependencies     | No Python                      |
| Model distribution       | Separate from component        |
| Speaker diarization      | Out of scope for v1            |
| Word alignment           | Experimental                   |
| Native streaming         | Not claimed                    |

## **18. Outstanding technical verification gates**

There are five items that must be verified against actual source code and model artifacts before the implementation is considered fully specified at the binary/API level.

| Item                        | Required investigation                                          | Risk   |
| --------------------------- | --------------------------------------------------------------- | ------ |
| CTranslate2 Whisper C++ API | Exact model, tokenizer and generation interfaces                | High   |
| Whisper frontend            | Exact Mel filters, normalization and padding                    | High   |
| Timestamp alignment         | Alignment-head and timestamp extraction support                 | High   |
| Model conversion            | Reproducible v2.1 FP32/INT8/FP16 pipeline                       | Medium |
| Static CTranslate2 build    | Actual target names, compiler flags and transitive dependencies | Medium |

These are deliberate source-verification gates. Inventing CTranslate2 API signatures or unverified CMake options would make a supposedly complete specification less useful to the developer.

### **18.1 Primary source repositories**

The implementation team must treat these as authoritative references.

1. [TranscribePsy2 DESIGN.md](https://github.com/miyako/Transcribepsy2/blob/main/DESIGN.md?utm_source=chatgpt.com) — session lifecycle, native CLI, process architecture, audio buffering and 4D integration.
2. [Parakeet DESIGN.md](https://github.com/miyako/Parakeet/blob/main/DESIGN.md?utm_source=chatgpt.com) — CLI contracts, JSONL vocabulary, exit codes and public component interface.
3. [miyako/CTranslate2](https://github.com/miyako/CTranslate2?utm_source=chatgpt.com) — native CTranslate2 integration, pinned source and static build foundation.
4. [OpenNMT/CTranslate2](https://github.com/OpenNMT/CTranslate2?utm_source=chatgpt.com) — upstream inference engine.
5. [Kotoba Whisper v2.1 FP32](https://huggingface.co/K-Nakashin/kotoba-whisper-v2.1-faster-fp32?utm_source=chatgpt.com) — initial converted checkpoint.
6. [Kotoba Whisper v2.2](https://huggingface.co/kotoba-tech/kotoba-whisper-v2.2?utm_source=chatgpt.com) — future model and pipeline compatibility.

## **19. Final definition of done**

# **KotobaWhisper 1.0**

Implementation specification

A developer should be able to implement the project without making architectural decisions or inventing public interfaces.

**Deliverables**

- `KotobaWhisper.4dbase`
- `kotoba-whisper-cli`
- CTranslate2 static integration
- FP32, INT8 and FP16 model support
- Complete JSONL protocol
- Native audio processing
- Japanese transcription
- 4D class and callback API
- macOS Universal and Windows x64
- Automated tests and release pipeline

**Primary success criterion**

A clean macOS or Windows machine, with no Python installation and no globally installed inference dependencies, can run the native CLI, load the separately installed INT8 model, transcribe Japanese audio and deliver timestamped results to a 4D application.

**My strongest implementation recommendation:** make M1 an absolute gate. Get the existing FP32 CTranslate2 checkpoint working through the native C++ API before spending time on audio capture, VAD, JSONL or 4D integration. That single experiment will establish whether the proposed engine/model combination is viable and expose the most consequential compatibility issues early.