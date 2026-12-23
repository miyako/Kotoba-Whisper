---
title: Prepare the model
description: Download Kotoba-Whisper v2.1 and write the manifest the component verifies.
---

The model is not part of the component. You download it once, then add a
`manifest.json` that records the size and SHA-256 of every file.

You need Python 3 and about 3 GB of free disk space.

## 1. Download

```sh
python3 -m pip install huggingface_hub
hf download K-Nakashin/kotoba-whisper-v2.1-faster-fp32 \
  --revision 51f4361e97aa81ac09f9cf947b5145eda51c70d4 \
  --local-dir ~/models/kotoba-whisper-v2.1-fp32
```

## 2. Write the manifest

```sh
curl -fsSLO https://raw.githubusercontent.com/miyako/Kotoba-Whisper/0.1.2/scripts/prepare-model.py
python3 prepare-model.py \
  --model-dir ~/models/kotoba-whisper-v2.1-fp32 \
  --model-id kotoba-whisper-v2.1-fp32 \
  --display-name "Kotoba Whisper v2.1 FP32"
```

`--model-id` is required.

On Windows, use `py` instead of `python3`, `curl.exe` instead of `curl`, put each
command on one line, and use `%USERPROFILE%\models\kotoba-whisper-v2.1-fp32` as
the folder.

## 3. Verify

```sh
python3 prepare-model.py --model-dir ~/models/kotoba-whisper-v2.1-fp32 --check
```

No output and exit status 0 mean every file matches. From 4D, `check()` does the
same verification and also loads the model.

The weights are distributed by their publisher on
[Hugging Face](https://huggingface.co/K-Nakashin/kotoba-whisper-v2.1-faster-fp32)
under Apache-2.0 and are not redistributed with this component.

Next: [the tutorial](../tutorial/).
