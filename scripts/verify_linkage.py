#!/usr/bin/env python3
"""Reject non-static native linkage for the bundled `kotoba-cli` executable.

The CLI must run on a machine that has no CTranslate2, OpenMP or C++ runtime
installed by the user, so every non-system dependency has to be linked in
statically. This check inspects the produced executable and asserts:

* macOS: only Apple system libraries/frameworks appear in `otool -L`, no
  `@rpath`/`@loader_path` entries and no Homebrew/MacPorts prefix.
* Windows: only entry-point system DLLs (Kernel32, Ole32, ...) appear in the PE
  import table; the C/C++ runtime, OpenMP and CTranslate2 DLLs must be absent.

Linux is not a release target. `--json` prints the observed dependency list so
that CI logs keep the evidence even when the check fails.
"""

import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys


APPLE_ALLOWED = re.compile(
    r"^(?:"
    r"/usr/lib/[^\s]+\.dylib"
    r"|/System/Library/Frameworks/[^\s]+\.framework/Versions/[^/]+/[^\s]+"
    r"|/usr/lib/system/libsystem_[^\s]+\.dylib"
    r")$"
)
APPLE_FORBIDDEN_HINTS = ("@rpath", "@loader_path", "@executable_path", "/usr/local/", "/opt/homebrew/", "/opt/local/")

WINDOWS_ALLOWED = {
    "advapi32.dll", "bcrypt.dll", "combase.dll", "comctl32.dll", "comdlg32.dll",
    "crypt32.dll", "dbghelp.dll", "dnsapi.dll", "gdi32.dll", "gdiplus.dll",
    "iphlpapi.dll", "kernel32.dll", "mfplat.dll", "mfuuid.dll", "msvcrt.dll",
    "normaliz.dll", "ntdll.dll", "ole32.dll", "oleaut32.dll", "powrprof.dll",
    "psapi.dll", "rpcrt4.dll", "secur32.dll", "setupapi.dll", "shell32.dll",
    "shlwapi.dll", "user32.dll", "userenv.dll", "version.dll", "winhttp.dll",
    "wininet.dll", "winmm.dll", "winspool.drv", "ws2_32.dll", "wtsapi32.dll",
}
WINDOWS_FORBIDDEN = {
    "msvcp140.dll", "msvcp140_1.dll", "msvcp140_2.dll", "vcruntime140.dll",
    "vcruntime140_1.dll", "concrt140.dll", "vcomp140.dll", "vcomp140s.dll",
    "libiomp5md.dll", "mkl_rt.dll", "dnnl.dll", "ctranslate2.dll",
    "libgcc_s_seh-1.dll", "libstdc++-6.dll", "libwinpthread-1.dll",
}


class LinkageError(Exception):
    pass


def run(command):
    result = subprocess.run(command, capture_output=True, text=True)
    if result.returncode:
        raise LinkageError("command failed: {}: {}".format(" ".join(command), result.stderr.strip()))
    return result.stdout


def macos_dependencies(executable, otool="otool", arch=None):
    command = [otool]
    if arch is not None:
        command += ["-arch", arch]
    command += ["-L", str(executable)]
    return run(command)


def check_macos(executable, otool="otool", arch=None):
    output = macos_dependencies(executable, otool, arch)
    lines = [line.strip() for line in output.splitlines()[1:] if line.strip()]
    # A universal file reports one header line per slice; the caller selects the
    # slice through otool -arch so any remaining header is a parsing failure.
    lines = [line for line in lines if not line.endswith("):")]
    dependencies = []
    for line in lines:
        match = re.match(r"^(\S+)(?:\s+\(compatibility version.*)?$", line)
        if not match:
            raise LinkageError("unparsable otool line: " + line)
        dependencies.append(match.group(1))
    if not dependencies:
        raise LinkageError("no dynamic dependencies reported; refusal to guess")
    problems = [entry for entry in dependencies if not APPLE_ALLOWED.match(entry)]
    hints = [entry for entry in dependencies if any(hint in entry for hint in APPLE_FORBIDDEN_HINTS)]
    if problems or hints:
        raise LinkageError(
            "non-system dynamic dependencies (static linkage required): "
            + ", ".join(sorted(set(problems + hints)))
        )
    return dependencies


def windows_dependencies(executable, objdump="objdump"):
    output = run([objdump, "-p", str(executable)])
    dependencies = sorted({
        match.group(1).lower()
        for match in re.finditer(r"DLL Name:\s*(\S+)", output)
    })
    if not dependencies:
        raise LinkageError("no PE import table reported; refusal to guess")
    return dependencies


def check_windows(executable, objdump="objdump"):
    dependencies = windows_dependencies(executable, objdump)
    forbidden = [name for name in dependencies if name in WINDOWS_FORBIDDEN]
    unknown = [name for name in dependencies if name not in WINDOWS_ALLOWED and name not in WINDOWS_FORBIDDEN]
    if forbidden:
        raise LinkageError(
            "dynamic C/C++/OpenMP/CTranslate2 runtime imports (use static linkage): "
            + ", ".join(forbidden)
        )
    if unknown:
        raise LinkageError("unexpected dynamic imports: " + ", ".join(unknown))
    return dependencies


def verify(executable, target, tool=None):
    executable = Path(executable)
    if not executable.is_file() or executable.is_symlink():
        raise LinkageError("missing regular executable: " + str(executable))
    if target.startswith("macos"):
        otool = tool or shutil.which("otool")
        if not otool:
            raise LinkageError("otool is required to inspect macOS linkage")
        # A universal executable must be inspected slice by slice.
        arch = "x86_64" if target == "macos-x64" else "arm64"
        return check_macos(executable, otool, arch)
    if target.startswith("windows"):
        objdump = tool or shutil.which("llvm-objdump") or shutil.which("objdump")
        if not objdump:
            raise LinkageError("objdump is required to inspect PE linkage")
        return check_windows(executable, objdump)
    raise LinkageError("unsupported target for linkage verification: " + str(target))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--executable", required=True, type=Path)
    parser.add_argument("--target", required=True,
                        choices=("macos-x64", "macos-arm64", "windows-x64", "windows-arm64"))
    parser.add_argument("--tool", help="explicit otool/objdump path")
    parser.add_argument("--json", action="store_true", help="print the dependency list as JSON")
    args = parser.parse_args()
    try:
        dependencies = verify(args.executable, args.target, args.tool)
    except LinkageError as error:
        print("linkage verification failed: " + str(error), file=sys.stderr)
        return 2
    if args.json:
        print(json.dumps({"target": args.target, "executable": str(args.executable),
                          "dependencies": dependencies}, indent=2))
    else:
        print("{}: static linkage verified ({} system dependencies)".format(
            args.target, len(dependencies)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
