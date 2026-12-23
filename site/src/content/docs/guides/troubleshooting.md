---
title: Troubleshooting
description: Common problems and what to check.
---

| Symptom | What to do |
| --- | --- |
| `missing_executable` | Install a [release](../../start/installation/), not a source copy. |
| `launch_failed` | The executable lost its permission bit or is quarantined. Reinstall from the release. |
| `cli_error` mentioning `unsupported_format` | [Convert the file to WAV](../audio/). |
| `cli_error` mentioning the model | Run `check()`, then [verify the model folder](../../start/model/). |
| `process_terminated` | The call exceeded `timeout`. Raise it or split the audio. |
| Words or sentences are missing | Remove `initialPrompt` and `hotwords` and compare. Release 0.1.1 is especially prone to this; upgrade. |
| `hotwords` changes nothing | Release 0.1.1 accepts the option but does not apply it; upgrade. |
| `format: "srt"` is rejected (`invalid_protocol` in 0.1.1) | The class reads JSON only. Build captions from `segments` as in the [tutorial](../../start/tutorial/). |

Still stuck? [Open an issue](https://github.com/miyako/Kotoba-Whisper/issues) with
`$result.stderr` and your platform. Do not attach recordings you are not free to
share.
