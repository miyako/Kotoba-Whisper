---
title: Command line
description: Use kotoba-cli without 4D.
---

Each release also ships the executable on its own:
`kotoba-cli-macos-universal.zip`, `kotoba-cli-windows-x64.zip` and
`kotoba-cli-windows-arm.zip`.

```sh
kotoba-cli check --model ~/models/kotoba-whisper-v2.1-fp32
kotoba-cli transcribe --model ~/models/kotoba-whisper-v2.1-fp32 \
  --input meeting.wav --format srt --output meeting.srt
```

| Command | Purpose |
| --- | --- |
| `transcribe` | Transcribe a WAV file |
| `check` | Verify and load a model |
| `models list`, `info`, `validate` | Inspect model folders |
| `serve` | Transcribe a microphone or PCM stream, as NDJSON events |
| `devices`, `permission` | Microphone devices and access |
| `backends`, `doctor` | Environment diagnostics |

`--format` accepts `text`, `json` (one object), `jsonl`, `srt` and `vtt`. Add
`--json-errors` for structured errors on standard output. Run
`kotoba-cli --help` for every option.

The protocol and model manifest are described in
[DESIGN.md](https://github.com/miyako/Kotoba-Whisper/blob/main/DESIGN.md), a design
specification that also covers features this build does not implement.
