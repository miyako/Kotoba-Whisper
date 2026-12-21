#!/usr/bin/env python3
"""Build the native kotoba-cli executable for one target and record provenance.

Targets are host-native only: this CLI links CTranslate2 statically and cannot be
cross-built between architectures by CMake alone, so each target is produced on
its own hosted runner (macOS Intel, macOS ARM64, Windows x64, Windows ARM64).

The produced binary is checked for static linkage, replayed against
`tests/cli-contract.json` when it runs on this host, and described by
`build/<target>/build-manifest.json`, which binds the CLI source digest, Git
commit and binary SHA256 for the release assembly step.
"""

import argparse
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess

from ci_config import ROOT, TARGETS, load_config
from build_provenance import record, source_digest
import verify_linkage


MACOS_DEPLOYMENT_TARGET = "13.0"


def native_target():
    system = platform.system()
    machine = platform.machine().lower()
    architecture = {"x86_64": "x64", "amd64": "x64", "arm64": "arm64", "aarch64": "arm64"}.get(machine)
    if system == "Darwin" and architecture in ("x64", "arm64"):
        # A translated x86 process on ARM is not a native Intel runner.
        translated = subprocess.run(
            ["sysctl", "-in", "sysctl.proc_translated"], capture_output=True, text=True, check=False)
        if translated.stdout.strip() == "1":
            raise ValueError("Rosetta translation is not a native build host")
        return "macos-" + architecture
    if system == "Windows" and architecture == "x64":
        if os.environ.get("PROCESSOR_ARCHITEW6432", "").lower() in ("arm64", "aarch64"):
            raise ValueError("Windows ARM emulation is not a native x64 build host")
        return "windows-x64"
    if system == "Windows" and architecture == "arm64":
        return "windows-arm64"
    raise ValueError(f"unsupported native host: {system}/{machine}")


def smoke_test(executable, version, contract, prefix=()):
    data = json.loads(Path(contract).read_text(encoding="utf-8"))
    cases = data.get("cases") if isinstance(data, dict) else None
    if not isinstance(data, dict) or data.get("schema") != 1 or not isinstance(cases, list) or not cases:
        raise ValueError("CLI contract must contain schema:1 and nonempty cases")
    if (not any(isinstance(case, dict) and case.get("exitCode") == 0
                and case.get("args") != ["--version"] for case in cases)
            or not any(isinstance(case, dict) and type(case.get("exitCode")) is int
                       and case["exitCode"] > 0 for case in cases)):
        raise ValueError("CLI contract needs feature success and failure vectors, not only --version")
    for case in cases:
        if (not isinstance(case, dict) or not isinstance(case.get("args"), list)
                or any(not isinstance(arg, str) for arg in case["args"])
                or type(case.get("exitCode")) is not int):
            raise ValueError("invalid CLI contract arguments/status")
        def expected(field):
            value = case[field]
            if isinstance(value, dict):
                value = json.loads(json.dumps(value).replace("$VERSION", version))
                return (json.dumps(value, ensure_ascii=False, separators=(",", ":")) + "\n").encode("utf-8")
            if not isinstance(value, str):
                raise ValueError("CLI contract streams must be Text or JSON objects")
            return value.encode("utf-8")
        def stream_matches(field, actual):
            pattern_key = field + "Pattern"
            if pattern_key in case:
                if field in case or not isinstance(case[pattern_key], str) or not case[pattern_key]:
                    raise ValueError("choose an exact stream or a nonempty stream Pattern, not both")
                try:
                    return re.fullmatch(case[pattern_key], actual.decode("utf-8")) is not None
                except (UnicodeDecodeError, re.error) as error:
                    raise ValueError("invalid UTF-8 stream or contract regex: " + str(error)) from error
            return actual == expected(field)
        result = subprocess.run([*prefix, str(executable), *case["args"]],
                                input=case.get("stdin", "").encode("utf-8"),
                                capture_output=True, timeout=60)
        if (result.returncode != case["exitCode"] or not stream_matches("stdout", result.stdout)
                or not stream_matches("stderr", result.stderr)):
            raise ValueError(f"CLI contract failed: {case['args']!r}: {result!r}")


def require_cmake():
    if shutil.which("cmake") is None:
        raise ValueError("cmake is required to build kotoba-cli")
    version = subprocess.run(["cmake", "--version"], check=True, capture_output=True, text=True).stdout
    match = re.search(r"\bcmake version (\d+)\.(\d+)\.(\d+)", version)
    if not match or tuple(map(int, match.groups())) < (3, 24, 0):
        raise ValueError("cmake 3.24 or newer is required")


def source_root(root):
    """The CLI source either lives in `cli/` or builds the repository root."""
    candidate = Path(root) / "cli"
    if (candidate / "CMakeLists.txt").is_file():
        return candidate
    if (Path(root) / "CMakeLists.txt").is_file():
        return Path(root)
    raise ValueError("initialized CLI source is missing")


def build(root, target, language=None, cross=False):
    root = Path(root).resolve()
    config = load_config(root, initialized=True, repository=os.environ.get("GITHUB_REPOSITORY"))
    native = native_target()
    if target not in TARGETS or native != target:
        raise ValueError("requested target does not match the native host architecture")
    if cross:
        raise ValueError("--cross is unsupported: CTranslate2 links statically per target, "
                         "build each target on its own native runner")
    selected = config["language"]
    if selected != "cpp":
        raise ValueError("this repository builds the cpp CLI")
    if language is not None and language != selected:
        raise ValueError("requested language does not match template.json")
    source = source_root(root)
    output = root / "build" / target
    if any(path.is_symlink() for path in [output, *output.parents]):
        raise ValueError("CLI build output must not traverse symlinks")
    output.mkdir(parents=True, exist_ok=True)
    executable = output / (config["cli"] + (".exe" if target.startswith("windows") else ""))
    executable.unlink(missing_ok=True)
    cmake = output / "cmake"
    env = os.environ.copy()
    original_digest = source_digest(root)
    require_cmake()
    if target.startswith("macos"):
        env["MACOSX_DEPLOYMENT_TARGET"] = MACOS_DEPLOYMENT_TARGET
        environment_options = ["-DCMAKE_OSX_ARCHITECTURES=" + ("arm64" if target == "macos-arm64" else "x86_64")]
    elif target == "windows-arm64":
        environment_options = ["-A", "ARM64"]
    else:
        environment_options = ["-A", "x64"]
    commands = [
        ["cmake", "-S", str(source), "-B", str(cmake),
         "-DCMAKE_BUILD_TYPE=Release", *environment_options],
        ["cmake", "--build", str(cmake), "--config", "Release", "--parallel"],
    ]
    for command in commands:
        subprocess.run(command, cwd=source, env=env, check=True, timeout=7200)
    built = next((path for path in (cmake / executable.name, cmake / "Release" / executable.name)
                  if path.is_file()), None)
    if built is None:
        raise ValueError("CMake did not produce the configured executable")
    shutil.copyfile(built, executable)
    executable.chmod(0o755)
    # Native unit tests cover the mel frontend, tokenizer, protocol and the
    # segmenter/voice-activity state machine.
    ctest = shutil.which("ctest")
    if ctest and (cmake / "CTestTestfile.cmake").is_file():
        subprocess.run([ctest, "--test-dir", str(cmake), "-C", "Release",
                        "--output-on-failure", "--no-tests=error"], env=env, check=True, timeout=1800)
    else:
        print("CTest is unavailable; native unit tests were not executed", flush=True)
    dependencies = verify_linkage.verify(executable, target)
    print("static linkage verified against {} system dependencies".format(len(dependencies)))
    if source_digest(root) != original_digest:
        raise ValueError("CLI inputs changed during build")
    contract = root / "tests/cli-contract.json"
    if not contract.is_file():
        raise ValueError("tests/cli-contract.json is required; define feature smoke vectors")
    smoke_test(executable, config["version"], contract)
    toolchain = subprocess.run(["cmake", "--version"], check=True, capture_output=True, text=True).stdout.splitlines()[0]
    record(root, target, executable, True, toolchain)
    return executable


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--target", required=True, choices=TARGETS)
    parser.add_argument("--language", choices=("cpp",))
    parser.add_argument("--root", type=Path, default=ROOT)
    parser.add_argument("--cross", action="store_true",
                        help="unsupported: every target builds on its own native runner")
    args = parser.parse_args()
    try:
        print(build(args.root, args.target, args.language, args.cross))
    except (ValueError, OSError, KeyError, TypeError, subprocess.SubprocessError) as error:
        parser.exit(2, f"CLI build failed: {error}\n")


if __name__ == "__main__":
    main()
