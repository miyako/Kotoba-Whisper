---
title: 'Tutorial: from recording to captions'
description: Transcribe a Japanese recording in 4D, write an SRT file, then process a folder.
---

In this tutorial you transcribe a Japanese recording, turn it into SRT captions
and then process a whole folder. Allow about 15 minutes, plus the model download.

Before you start, [install the component](../installation/) and
[prepare the model](../model/) in `models/kotoba-whisper-v2.1-fp32` inside your
home folder.

## 1. Add a recording

Put a short Japanese recording at `Resources/sample.wav` in your project. To use
the recording this project is tested with:

```sh
curl -fL --create-dirs -o Resources/sample.wav \
  https://raw.githubusercontent.com/miyako/Kotoba-Whisper/0.1.1/tests/host/fixtures/ja.wav
```

If your own recording is not WAV, [convert it](../../guides/audio/).

## 2. Check the model

Create a project method named `Transcribe_demo`:

```4d
var $target : Text
$target:="macOS-universal"
If (Is Windows)
  $target:="Windows-x64"  // use "WindowsARM" on ARM64 devices
End if

var $model : 4D.Folder
$model:=Folder(fk home folder).folder("models/kotoba-whisper-v2.1-fp32")

var $tool : cs.KotobaWhisper.Transcriber
$tool:=cs.KotobaWhisper.Transcriber.new($target; {model: $model})

var $result : Object
$result:=$tool.check(Null)
If (Not($result.ok))
  ALERT("Model problem: "+$result.error.message)
  return
End if
```

`check()` hashes all the model files and loads the model, so call it once at
startup rather than before every file.

## 3. Transcribe

Add to the same method:

```4d
var $audio : 4D.File
$audio:=File("/RESOURCES/sample.wav")

$result:=$tool.transcribe($audio; Null)
If (Not($result.ok))
  ALERT($result.error.code+": "+$result.error.message)
  return
End if

ALERT($result.value.text)
```

Run the method. With the sample recording you see:

> こんにちは、今日はいい天気ですね、音声認識のテストをしています。

`$result.value` also holds `durationMs`, `inferenceMs` and `segments`.

## 4. Write captions

Each segment has `t0` and `t1` in milliseconds. SRT needs `HH:MM:SS,mmm`, so add
a second project method named `SrtTime`:

```4d
#DECLARE($ms : Integer)->$stamp : Text
$stamp:=String($ms\3600000; "00")+":"+String(($ms%3600000)\60000; "00")
$stamp:=$stamp+":"+String(($ms%60000)\1000; "00")+","+String($ms%1000; "000")
```

Then replace the `ALERT($result.value.text)` line in `Transcribe_demo` with:

```4d
var $segment : Object
var $srt : Text
var $n : Integer
For each ($segment; $result.value.segments)
  $n:=$n+1
  $srt:=$srt+String($n)+"\r\n"+SrtTime($segment.t0)+" --> "+SrtTime($segment.t1)+"\r\n"+$segment.text+"\r\n\r\n"
End for each
$audio.parent.file($audio.name+".srt").setText($srt; "UTF-8")
```

Run it again. `Resources/sample.srt` now contains:

```text
1
00:00:00,000 --> 00:00:05,420
こんにちは、今日はいい天気ですね、音声認識のテストをしています。
```

## 5. Process a folder

Put some WAV files in `Resources/recordings` and add:

```4d
var $file : 4D.File
var $transcripts : Collection
$transcripts:=[]
For each ($file; Folder("/RESOURCES/recordings").files(fk ignore invisible))
  If ($file.extension=".wav")
    $result:=$tool.transcribe($file; Null)
    If ($result.ok)
      $transcripts.push({file: $file.fullName; text: $result.value.text})
    Else
      $transcripts.push({file: $file.fullName; error: $result.error.code})
    End if
  End if
End for each
```

Each call starts a process and loads the model again, and it blocks until it
finishes. In an application with a user interface, run this loop in a worker or a
separate process.

## 6. Names and terminology

You can give the model context for unusual names:

```4d
$result:=$tool.transcribe($audio; {initialPrompt: "四丁目商事の山田さん"})
```

:::caution
Keep the prompt to names and terms, and compare the output with and without it.
A prompt that repeats words spoken in the recording can make the model skip
speech: with the sample recording, the prompt `音声認識のテスト` returns only
`音声認識のテストをしています。` and drops the greeting.
:::

## Where next

- [API reference](../../reference/api/) for every method and option
- [Errors](../../reference/errors/) for what each code means
