---
title: Transcriber API
description: Methods, options and results of cs.KotobaWhisper.Transcriber.
---

## Constructor

```4d
cs.KotobaWhisper.Transcriber.new(target : Text; options : Object)
```

`target` is `"macOS-universal"`, `"Windows-x64"` or `"WindowsARM"`.

| Option | Type | Default | Meaning |
| --- | --- | --- | --- |
| `model` | `4D.Folder` or Text path | none | Prepared model folder. Required by `check`, `info` and `transcribe`. |
| `language` | Text | `"ja"` | Language code. The bundled model targets Japanese. |
| `timeout` | Integer | `900` | Seconds allowed for `check` and `transcribe`. |

`model` and `language` are also properties you can set later.

## Methods

| Method | `value` on success |
| --- | --- |
| `version()` | `{protocol, version, engine}` |
| `info(options)` | Manifest summary: identity, source, file count, total size, `valid`. Does not load the model. |
| `check(options)` | Verifies sizes and SHA-256, loads the model: `{ok, modelId, computeType, verifiedFiles, totalBytes, loadSeconds, …}` |
| `transcribe(audio : 4D.File; options)` | `{ok, text, language, durationMs, inferenceMs, segments, …}` |
| `terminate()` | Returns `{ok: true, running: false}`. Each call owns its process. |

All calls are synchronous.

## Per-call options

| Option | Used by | Meaning |
| --- | --- | --- |
| `model` | `info`, `check`, `transcribe` | Overrides the instance folder. |
| `language` | `transcribe` | Overrides the instance language. |
| `timeout` | | Set it on the constructor; per-call values are not applied in 0.1.1. |
| `initialPrompt` | `transcribe` | Names and terms as context. [Use with care](../../start/tutorial/#6-names-and-terminology). |
| `beamSize` | `transcribe` | 1 to 20, default 5. Lower is faster. |
| `hotwords` | `transcribe` | Accepted but has no effect in 0.1.1. |

## Result

```json
{
  "ok": true,
  "exitCode": 0,
  "stdout": "…",
  "stderr": "",
  "value": {
    "protocol": 1,
    "ok": true,
    "language": "ja",
    "durationMs": 5707,
    "inferenceMs": 2253,
    "text": "こんにちは、今日はいい天気ですね、音声認識のテストをしています。",
    "segments": [
      { "id": "utt-000001", "t0": 0, "t1": 5420, "text": "こんにちは、…" }
    ]
  }
}
```

`t0` and `t1` are milliseconds from the start of the file.

On failure `ok` is `false` and `error` holds `code`, `message` and sometimes
`details`. See [Errors](../errors/).
