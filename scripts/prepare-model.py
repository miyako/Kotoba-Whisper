"""Builds the application level `manifest.json` for an installed model.

The manifest is authoritative: the CLI verifies the declared files, their sizes
and their SHA-256 digests before loading a checkpoint. This script generates it
from the actual bytes, so the digests always describe the checkpoint that is
installed next to the manifest.

Typical use after downloading a converted CTranslate2 checkpoint:

    python3 scripts/prepare-model.py \
      --model-dir build/models/kotoba-whisper-v2.1-fp32 \
      --model-id kotoba-whisper-v2.1-fp32 \
      --display-name "Kotoba Whisper v2.1 FP32" \
      --quantization float32 \
      --compute-type float32 \
      --source-repository K-Nakashin/kotoba-whisper-v2.1-faster-fp32 \
      --source-revision 51f4361e97aa81ac09f9cf947b5145eda51c70d4

`--check` re-verifies an existing manifest without rewriting it, which is what a
release pipeline needs before it packages a component.

`--download` performs the explicit Hugging Face acquisition step and writes the
manifest in one go, so a developer and a CI job use exactly the same code path:

    python3 scripts/prepare-model.py --download --model-dir build/models/kotoba-whisper-v2.1-fp32

The CLI itself never downloads model files: it has no HTTP client and only reads
the prepared directory.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import pathlib
import sys

REQUIRED_FILES = ("model.bin", "config.json", "tokenizer.json", "preprocessor_config.json")
OPTIONAL_FILES = (
    "tokenizer_config.json",
    "special_tokens_map.json",
    "added_tokens.json",
    "vocabulary.json",
)

SCHEMA_VERSION = 1
MINIMUM_ENGINE_VERSION = "4.7.1"
SUPPORTED_ARCHITECTURES = ("whisper",)


def sha256_file(path: pathlib.Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def build_files(model_dir: pathlib.Path):
    files = []
    missing = [name for name in REQUIRED_FILES if not (model_dir / name).is_file()]
    if missing:
        raise SystemExit(f"Model directory is incomplete, missing: {', '.join(missing)}")
    for name in REQUIRED_FILES + OPTIONAL_FILES:
        path = model_dir / name
        if not path.is_file():
            continue
        files.append(
            {
                "path": name,
                "required": name in REQUIRED_FILES,
                "size": path.stat().st_size,
                "sha256": sha256_file(path),
            }
        )
    return files


def read_preprocessor(model_dir: pathlib.Path) -> dict:
    path = model_dir / "preprocessor_config.json"
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        raise SystemExit(f"preprocessor_config.json is unreadable: {error}")


def build_manifest(args) -> dict:
    model_dir = pathlib.Path(args.model_dir).expanduser().resolve()
    if not model_dir.is_dir():
        raise SystemExit(f"Not a model directory: {model_dir}")
    preprocessor = read_preprocessor(model_dir)
    mel_bins = int(preprocessor.get("feature_size", 0))
    if mel_bins != 128:
        raise SystemExit(
            f"preprocessor_config.json declares feature_size={mel_bins}; "
            "this engine requires 128 mel bins"
        )
    sample_rate = int(preprocessor.get("sampling_rate", 0))
    if sample_rate != 16000:
        raise SystemExit(f"preprocessor_config.json declares sampling_rate={sample_rate}")
    return {
        "schemaVersion": SCHEMA_VERSION,
        "modelId": args.model_id,
        "displayName": args.display_name,
        "modelFamily": "kotoba-whisper",
        "modelVersion": args.model_version,
        "architecture": args.architecture,
        "engine": {
            "name": "CTranslate2",
            "minimumVersion": MINIMUM_ENGINE_VERSION,
            "format": "ctranslate2",
        },
        "source": {
            "repository": args.source_repository,
            "revision": args.source_revision,
            "license": args.license,
        },
        "quantization": {
            "format": args.quantization,
            "defaultCpuComputeType": args.compute_type,
            "defaultAcceleratorComputeType": None,
        },
        "audio": {
            "sampleRate": sample_rate,
            "channels": 1,
            "sampleFormat": "float32",
            "melBins": mel_bins,
        },
        "capabilities": {
            "transcription": True,
            "translation": False,
            "segmentTimestamps": True,
            "wordTimestamps": False,
            "streaming": False,
            "speakerDiarization": False,
            "punctuation": True,
        },
        "languages": ["ja"],
        "files": build_files(model_dir),
    }


def download(args, model_dir: pathlib.Path) -> None:
    """Fetch the converted checkpoint from Hugging Face at a pinned revision."""
    try:
        from huggingface_hub import snapshot_download
    except ImportError:
        raise SystemExit(
            'Model download needs huggingface_hub: python3 -m pip install "huggingface_hub[cli]"')
    model_dir.mkdir(parents=True, exist_ok=True)
    allow = list(REQUIRED_FILES + OPTIONAL_FILES)
    snapshot_download(
        repo_id=args.source_repository,
        revision=args.source_revision,
        local_dir=str(model_dir),
        allow_patterns=allow,
        local_dir_use_symlinks=False,
    )
    print(f"downloaded {args.source_repository}@{args.source_revision} into {model_dir}")


def verify(model_dir: pathlib.Path, manifest: dict) -> int:
    failures = []
    for entry in manifest.get("files", []):
        path = model_dir / entry["path"]
        if not path.is_file():
            if entry.get("required", True):
                failures.append(f"missing {entry['path']}")
            continue
        size = path.stat().st_size
        if entry.get("size") is not None and size != entry["size"]:
            failures.append(f"size mismatch for {entry['path']}: {size} != {entry['size']}")
        if entry.get("sha256"):
            digest = sha256_file(path)
            if digest != entry["sha256"]:
                failures.append(f"sha256 mismatch for {entry['path']}")
    for failure in failures:
        print(f"FAIL {failure}", file=sys.stderr)
    return 1 if failures else 0


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--model-dir", required=True)
    parser.add_argument("--model-id")
    parser.add_argument("--display-name", default="Kotoba Whisper v2.1")
    parser.add_argument("--model-version", default="2.1")
    parser.add_argument("--architecture", default="whisper", choices=SUPPORTED_ARCHITECTURES)
    parser.add_argument("--quantization", default="float32")
    parser.add_argument("--compute-type", default="float32")
    parser.add_argument("--source-repository", default="K-Nakashin/kotoba-whisper-v2.1-faster-fp32")
    parser.add_argument("--source-revision", default="51f4361e97aa81ac09f9cf947b5145eda51c70d4")
    parser.add_argument("--license", default="Apache-2.0")
    parser.add_argument("--check", action="store_true", help="verify the existing manifest only")
    parser.add_argument("--download", action="store_true",
                        help="fetch the pinned Hugging Face checkpoint before writing the manifest")
    args = parser.parse_args(argv)

    model_dir = pathlib.Path(args.model_dir).expanduser().resolve()
    manifest_path = model_dir / "manifest.json"
    if args.check:
        if not manifest_path.is_file():
            raise SystemExit(f"No manifest to verify: {manifest_path}")
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        return verify(model_dir, manifest)

    if args.download:
        download(args, model_dir)
    if not args.model_id:
        raise SystemExit("--model-id is required when writing a manifest")
    manifest = build_manifest(args)
    manifest_path.write_text(
        json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
    )
    total = sum(entry["size"] for entry in manifest["files"])
    print(f"wrote {manifest_path} ({len(manifest['files'])} files, {total} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
