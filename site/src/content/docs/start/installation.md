---
title: Installation
description: Requirements and how to add the component to a 4D project.
---

Kotoba-Whisper for 4D is a component. Your code calls
`cs.KotobaWhisper.Transcriber`, which runs the bundled `kotoba-cli` executable as
a separate process. No 4D plug-in is involved.

## Requirements

| Item | Requirement |
| --- | --- |
| 4D | v20 LTS or later. The Dependency manager needs 4D 20 R6 or later. |
| macOS | 13 or later, Apple silicon or Intel |
| Windows | Windows 11, x64 or ARM64 |
| Model | [Prepared once](../model/), about 3 GB |
| Memory | 8 GB RAM recommended |
| Audio | WAV, 16-bit PCM or 32-bit float |

The automated 4D acceptance tests run on Apple silicon. The Intel and Windows
executables are built and tested as command-line tools, but loading the component
in 4D on those machines has not been verified by the release pipeline.

## With the Dependency manager

Add the component to `Project/Sources/dependencies.json` in your host project:

```json
{
  "dependencies": {
    "Kotoba-Whisper": {
      "github": "miyako/Kotoba-Whisper",
      "version": "0.1.1"
    }
  }
}
```

You can do the same from **Design > Project Dependencies**. Restart the project
afterwards.

## Manually

1. Download `Kotoba-Whisper.zip` from the
   [releases page](https://github.com/miyako/Kotoba-Whisper/releases).
2. Unzip it and copy `Kotoba-Whisper.4dbase` into your project's `Components`
   folder.
3. Restart 4D.

On macOS you can use `Kotoba-Whisper.dmg` instead. It is notarized and stapled.

:::note
Install a release, not a copy of the source repository. The source tree does not
contain the executables, so calls fail with `missing_executable`.
:::

Next: [prepare the model](../model/).
