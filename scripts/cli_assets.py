#!/usr/bin/env python3
"""Build and verify the standalone CLI release assets.

The component archive `Kotoba-Whisper.zip` is one of four release assets. The
other three carry the same executables to users who only want the command line
tool, with the exact names the release notes promise:

    kotoba-cli-macos-universal.zip   Resources/bin/macOS/kotoba-cli
    kotoba-cli-windows-x64.zip       Resources/bin/Windows/kotoba-cli.exe
    kotoba-cli-windows-arm.zip       Resources/bin/WindowsARM/kotoba-cli.exe

Each ZIP holds exactly one regular file at its root, mode 0755, with a fixed
1980-01-01 timestamp so the bytes are reproducible. `dist/cli-assets.json`
records the hash, the size, the ZIP member list, the native build manifests the
executable came from, and the signing state. A release fails closed when that
record is missing, stale or inconsistent with the ZIP bytes.
"""
from __future__ import annotations

import argparse
import io
import json
import os
from pathlib import Path
import stat
import struct
import sys
import zipfile

from build_provenance import verify as verify_manifest
from ci_config import ROOT, load_config
from package_component import write_zip


SCHEMA = 1
ASSETS = (
    ("kotoba-cli-macos-universal.zip", "macOS"),
    ("kotoba-cli-windows-x64.zip", "Windows"),
    ("kotoba-cli-windows-arm.zip", "WindowsARM"),
)
MACHO_MAGIC = 0xCAFEBABE
CPU_X86_64 = 0x01000007
CPU_ARM64 = 0x0100000C


def sha256_bytes(data):
    import hashlib
    return hashlib.sha256(data).hexdigest()


def sha256_file(path):
    digest = __import__("hashlib").sha256()
    with Path(path).open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def universal_slices(path):
    """Return the Mach-O architectures of a universal binary (ordered, exact)."""
    data = Path(path).read_bytes()
    if len(data) < 8:
        raise ValueError("CLI executable is truncated: " + str(path))
    magic, count = struct.unpack_from(">II", data, 0)
    if magic != MACHO_MAGIC or count < 1 or count > 8:
        raise ValueError("macOS CLI asset must be a universal Mach-O binary: " + str(path))
    slices = []
    for index in range(count):
        offset = 8 + index * 20
        if offset + 20 > len(data):
            raise ValueError("universal Mach-O header is truncated: " + str(path))
        cpu, _, slice_offset, slice_size, _ = struct.unpack_from(">IIIII", data, offset)
        if slice_offset < 28 or slice_size == 0 or slice_offset + slice_size > len(data):
            raise ValueError("universal Mach-O slice bounds are invalid: " + str(path))
        if cpu == CPU_X86_64:
            slices.append("x86_64")
        elif cpu == CPU_ARM64:
            slices.append("arm64")
        else:
            raise ValueError("universal Mach-O has an unexpected CPU type 0x%08X" % cpu)
    if sorted(slices) != ["arm64", "x86_64"]:
        raise ValueError("macOS CLI asset must contain exactly the Intel and ARM slices")
    return slices


def asset_entry(root, name, folder, config):
    member = config["cli"] + ("".join((".exe",)) if folder.startswith("Windows") else "")
    source = Path(root) / "component" / config["repository"] / "Resources" / "bin" / folder / member
    if not source.is_file() or source.is_symlink():
        raise ValueError("missing native CLI resource: " + str(source))
    data = source.read_bytes()
    if not data:
        raise ValueError("empty native CLI resource: " + str(source))
    stream = io.BytesIO()
    write_zip(stream, [(member, data, 0o755)])
    payload = stream.getvalue()
    entry = {
        "path": "dist/" + name,
        "sha256": sha256_bytes(payload),
        "bytes": len(payload),
        "members": [member],
        "source": source.relative_to(root).as_posix(),
        "source_sha256": sha256_bytes(data),
        "source_bytes": len(data),
        "signed": False,
        "notarization": {"status": "not_applicable"},
    }
    if folder == "macOS":
        entry["slices"] = universal_slices(source)
    return entry, payload


def manifests(root, targets):
    config = load_config(root, initialized=True)
    recorded = {}
    for target in targets:
        suffix = ".exe" if target.startswith("windows") else ""
        executable = Path(root) / "build" / target / (config["cli"] + suffix)
        manifest = verify_manifest(root, target, executable)
        recorded[target] = {
            "execution": manifest.get("execution"),
            "binary_sha256": manifest.get("binary_sha256"),
        }
    return recorded


def assemble(root=ROOT, targets=None):
    root = Path(root).resolve()
    dist = root / "dist"
    if dist.is_symlink():
        raise ValueError("dist must not be a symlink")
    dist.mkdir(parents=True, exist_ok=True)
    record_path = dist / "cli-assets.json"
    if record_path.is_symlink():
        raise ValueError("dist/cli-assets.json must not be a symlink")
    config = load_config(root, initialized=True)
    entries = []
    payloads = []
    for name, folder in ASSETS:
        entry, payload = asset_entry(root, name, folder, config)
        entries.append(entry)
        payloads.append((name, payload))
    builds = manifests(root, ("macos-x64", "macos-arm64", "windows-x64", "windows-arm64"))
    record = {
        "schema": SCHEMA,
        "version": config["version"],
        "cli": config["cli"],
        "assets": entries,
        "builds": builds,
    }
    for name, payload in payloads:
        destination = dist / name
        temporary = dist / ("." + name + ".partial")
        temporary.write_bytes(payload)
        os.chmod(temporary, 0o644)
        temporary.replace(destination)
    record_path.write_text(json.dumps(record, indent=2) + "\n", encoding="utf-8")
    print("wrote " + ", ".join("dist/" + name for name, _ in payloads)
          + " and dist/cli-assets.json")
    return record


def read_record(root):
    record_path = Path(root) / "dist" / "cli-assets.json"
    if not record_path.is_file() or record_path.is_symlink():
        raise ValueError("dist/cli-assets.json is missing; run cli_assets.py assemble")
    record = json.loads(record_path.read_text(encoding="utf-8"))
    if record.get("schema") != SCHEMA or not isinstance(record.get("assets"), list):
        raise ValueError("dist/cli-assets.json has an unsupported shape")
    expected = [name for name, _ in ASSETS]
    if [entry.get("path") for entry in record["assets"]] != ["dist/" + name for name in expected]:
        raise ValueError("dist/cli-assets.json must list exactly the three CLI assets")
    return record


def asset_paths(root):
    return [Path(root) / "dist" / name for name, _ in ASSETS]


def verify(root=ROOT, signing=None):
    """Verify the recorded assets against their bytes, and optionally signing."""
    root = Path(root).resolve()
    record = read_record(root)
    proofs = None
    if signing is not None:
        proof_path = Path(signing)
        if not proof_path.is_file() or proof_path.is_symlink():
            raise ValueError("signing proof is missing: " + str(proof_path))
        proofs = json.loads(proof_path.read_text(encoding="utf-8")).get("cliAsset")
        if not isinstance(proofs, dict):
            raise ValueError("signing proof does not describe the macOS CLI asset")
    for entry in record["assets"]:
        path = root / entry["path"]
        if not path.is_file() or path.is_symlink() or path.stat().st_size == 0:
            raise ValueError("CLI asset must be a regular nonempty file: " + entry["path"])
        if path.stat().st_size != entry["bytes"] or sha256_file(path) != entry["sha256"]:
            raise ValueError("CLI asset does not match dist/cli-assets.json: " + entry["path"])
        with zipfile.ZipFile(path) as archive:
            names = archive.namelist()
            if names != entry["members"]:
                raise ValueError("CLI asset members changed: " + entry["path"])
            info = archive.getinfo(entry["members"][0])
            if (info.external_attr >> 16) & 0o777 != 0o755:
                raise ValueError("CLI asset member must be executable: " + entry["path"])
            if sha256_bytes(archive.read(entry["members"][0])) != entry["source_sha256"]:
                raise ValueError("CLI asset payload differs from its recorded source: " + entry["path"])
        if entry["path"] == "dist/" + ASSETS[0][0] and proofs is not None:
            if entry.get("signed") is not True or entry["sha256"] != proofs.get("sha256"):
                raise ValueError("macOS CLI asset is not the notarized asset named by the signing proof")
            if entry["notarization"].get("status") != "Accepted":
                raise ValueError("macOS CLI asset is not notarized")
    if proofs is not None:
        macos = record["assets"][0]
        if macos.get("signed") is not True:
            raise ValueError("dist/cli-assets.json still records an unsigned macOS CLI asset")
    return record


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("command", choices=("assemble", "verify"))
    parser.add_argument("--root", type=Path, default=ROOT)
    parser.add_argument("--signing", type=Path,
                        help="Apple signing proof that must name the notarized macOS asset")
    args = parser.parse_args(argv)
    try:
        if args.command == "assemble":
            assemble(args.root)
        else:
            verify(args.root, args.signing)
    except (ValueError, OSError, KeyError, TypeError, zipfile.BadZipFile) as error:
        print("CLI asset " + args.command + " failed: " + str(error), file=sys.stderr)
        return 1
    print("CLI assets verified: " + ", ".join(name for name, _ in ASSETS))
    return 0


if __name__ == "__main__":
    sys.exit(main())
