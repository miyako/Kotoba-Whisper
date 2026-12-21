"""Small, checked compatibility patches applied only to downloaded sources.

FetchContent runs this as a ``PATCH_COMMAND`` after checkout, so every edit must
be idempotent: an already patched tree must be accepted unchanged, and a tree in
which neither the old nor the new text exists fails loudly instead of building
something untested.

Only CTranslate2 needs patches here:

* its ``CMAKE_OSX_DEPLOYMENT_TARGET`` default of 10.13 predates arm64 macOS and
  is lower than the 13.0 baseline this project supports;
* its processor detection does not recognise MSVC's ``ARM64`` spelling, which
  would drop the Windows ARM64 build into the x86-only kernel selection;
* the bundled ruy dispatch guards treat Windows ARM64 like an x86 target.
"""

import pathlib
import sys

CT2_KIND = "ct2"


def patch_once(text: str, old: str, new: str, description: str) -> str:
    if old in text:
        return text.replace(old, new)
    if new in text:
        return text
    raise SystemExit(f"Upstream changed; review the patch for {description}")


def patch_cmake_lists(root: pathlib.Path) -> None:
    cmake = root / "CMakeLists.txt"
    text = cmake.read_text(encoding="utf-8")
    text = patch_once(
        text,
        "set(CMAKE_OSX_DEPLOYMENT_TARGET 10.13)",
        "set(CMAKE_OSX_DEPLOYMENT_TARGET 13.0)",
        "the macOS deployment target",
    )
    text = patch_once(
        text,
        'CMAKE_SYSTEM_PROCESSOR MATCHES "(arm64)|(aarch64)"',
        'CMAKE_SYSTEM_PROCESSOR MATCHES "(ARM64)|(arm64)|(aarch64)"',
        "the arm64 processor detection",
    )
    cmake.write_text(text, encoding="utf-8")


def patch_ruy(root: pathlib.Path) -> None:
    ruy = root / "third_party/ruy/ruy/CMakeLists.txt"
    if not ruy.is_file():
        # FetchContent may be configured without submodules (for example when
        # WITH_RUY is OFF); the caller decides whether ruy is required.
        return
    text = ruy.read_text(encoding="utf-8")
    old = "elseif(CMAKE_SYSTEM_NAME STREQUAL Fuchsia)"
    new = (
        "elseif(CMAKE_SYSTEM_NAME STREQUAL Fuchsia OR "
        '(MSVC AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(ARM64|arm64|aarch64)$"))'
    )
    if text.count(old) == 2:
        text = text.replace(old, new)
    elif text.count(new) != 2:
        raise SystemExit(
            "Ruy changed its cpuinfo feature guards; review Windows ARM64 compatibility"
        )
    ruy.write_text(text, encoding="utf-8")


def main(argv: list[str]) -> int:
    if len(argv) != 3:
        raise SystemExit("usage: prepare-dependency.py ct2 <source-dir>")
    kind, source = argv[1], argv[2]
    if kind != CT2_KIND:
        raise SystemExit(f"Unknown dependency: {kind}")
    root = pathlib.Path(source).resolve()
    if not (root / "CMakeLists.txt").is_file():
        raise SystemExit(f"Not a CTranslate2 checkout: {root}")
    patch_cmake_lists(root)
    patch_ruy(root)
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
