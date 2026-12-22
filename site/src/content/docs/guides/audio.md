---
title: Prepare audio
description: Convert recordings to the WAV format the CLI reads.
---

Only WAV input is supported: 16-bit PCM or 32-bit float. 16 kHz mono is ideal;
other rates and channel counts are resampled.

```sh
# macOS, built in
afconvert -f WAVE -d LEI16@16000 -c 1 input.m4a output.wav

# Any platform with ffmpeg installed
ffmpeg -i input.mp3 -ac 1 -ar 16000 -c:a pcm_s16le output.wav
```

## Long recordings

Audio is decoded in consecutive 30 second windows, so a sentence that crosses a
window boundary may be split. A call is limited to 900 seconds by default. For
long material, set `timeout` on the constructor or split the file at pauses:

```4d
$tool:=cs.KotobaWhisper.Transcriber.new($target; {model: $model; timeout: 3600})
```

## Speed

Every call loads the 3 GB model before decoding, so many very short files cost
more than a few longer ones. Speed depends on your processor; measure with your
own audio. `inferenceMs` in the result reports decoding time without the load.
