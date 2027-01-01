"""Black box contract checks for the bundled kotoba-cli executable.

The executable is produced by `scripts/build_cli.py`, which also replays
`tests/cli-contract.json`. This suite adds argument and framing checks that are
cheaper to express in Python than in the native test binary.
"""

import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
CONFIG = json.loads((ROOT / "template.json").read_text(encoding="utf-8"))


def native_target():
    import platform

    machine = platform.machine().lower()
    architecture = {"x86_64": "x64", "amd64": "x64", "arm64": "arm64", "aarch64": "arm64"}.get(
        machine
    )
    system = platform.system()
    if system == "Darwin" and architecture:
        return "macos-" + architecture
    if system == "Windows" and architecture == "x64":
        return "windows-x64"
    if system == "Windows" and architecture == "arm64":
        return "windows-arm64"
    raise unittest.SkipTest("no CLI contract checks for this host: %s/%s" % (system, machine))


def executable_path():
    override = os.environ.get("KOTOBA_CLI_EXECUTABLE")
    if override:
        path = Path(override)
        if not path.is_file():
            raise RuntimeError("KOTOBA_CLI_EXECUTABLE does not exist: " + override)
        return path
    target = native_target()
    suffix = ".exe" if target.startswith("windows") else ""
    path = ROOT / "build" / target / (CONFIG["cli"] + suffix)
    if not path.is_file():
        raise unittest.SkipTest(
            "build the CLI first: python3 scripts/build_cli.py --target " + target
        )
    return path


class KotobaCLI(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.language = CONFIG.get("language")
        if cls.language != "cpp":
            raise unittest.SkipTest("the CLI contract requires the cpp implementation")
        cls.executable = str(executable_path())
        # The executable must work from a path containing spaces, which a host
        # application folder commonly does.
        cls.scratch = tempfile.TemporaryDirectory(prefix="kotoba cli path ")
        cls.addClassCleanup(cls.scratch.cleanup)
        directory = Path(cls.scratch.name) / "bin with spaces"
        directory.mkdir()
        cls.copy = directory / Path(cls.executable).name
        shutil.copy2(cls.executable, cls.copy)
        cls.copy.chmod(0o755)

    def run_cli(self, arguments, timeout=120):
        return subprocess.run(
            [os.fspath(self.copy), *arguments], capture_output=True, timeout=timeout
        )

    def run_json(self, arguments, status=0):
        result = self.run_cli(arguments)
        self.assertEqual(result.returncode, status, result.stderr.decode("utf-8", "replace"))
        return json.loads(result.stdout.decode("utf-8"))

    def test_version_contract(self):
        result = self.run_cli(["--version"])
        self.assertEqual(result.returncode, 0)
        self.assertEqual(result.stderr, b"")
        self.assertEqual(
            json.loads(result.stdout),
            {"version": CONFIG["version"], "protocol": 1, "engine": "ctranslate2"},
        )
        # Explicit literal payload: the release version contract rewrites this
        # surface on every bump, so it must not be derived at runtime.
        self.assertEqual(
            json.loads(result.stdout),
            {"protocol": 1, "version": "21.0.0", "engine": "ctranslate2"},
        )
        # Exactly one compact JSON line and a single trailing newline.
        self.assertEqual(result.stdout.count(b"\n"), 1)
        self.assertNotIn(b": ", result.stdout)

    def test_help_lists_commands(self):
        result = self.run_cli(["--help"])
        self.assertEqual(result.returncode, 0)
        text = result.stdout.decode("utf-8")
        for command in ("transcribe", "serve", "models", "check", "doctor"):
            self.assertIn(command, text)
        self.assertIn(CONFIG["cli"], text)

    def test_backends_reports_ctranslate2(self):
        payload = self.run_json(["backends"])
        self.assertEqual(payload["protocol"], 1)
        self.assertEqual(payload["engine"], "ctranslate2")
        self.assertEqual(payload["backends"][0]["name"], "cpu")

    def test_models_list_without_models(self):
        payload = self.run_json(["models", "list"])
        self.assertEqual(payload["protocol"], 1)
        self.assertIsInstance(payload["models"], list)

    def test_unknown_command_is_invalid_arguments(self):
        result = self.run_cli(["unknown-command"])
        self.assertEqual(result.returncode, 2)
        payload = json.loads(result.stdout.decode("utf-8"))
        self.assertFalse(payload["ok"])
        self.assertEqual(payload["error"]["code"], "invalid_arguments")
        self.assertIn("Unknown command", payload["error"]["message"])
        self.assertIn(b"invalid_arguments", result.stderr)

    def test_missing_input_is_rejected(self):
        result = self.run_cli(["transcribe"])
        self.assertEqual(result.returncode, 2)
        self.assertEqual(result.stdout, b"")
        self.assertIn(b"--input", result.stderr)

    def test_unknown_option_is_rejected(self):
        result = self.run_cli(["transcribe", "--input", "a.wav", "--not-an-option", "1"])
        self.assertEqual(result.returncode, 2)
        self.assertIn(b"--not-an-option", result.stderr)

    def test_out_of_range_option_is_rejected(self):
        result = self.run_cli(["transcribe", "--input", "a.wav", "--beam-size", "0"])
        self.assertEqual(result.returncode, 2)
        self.assertIn(b"beam-size", result.stderr)

    def test_missing_audio_file_reports_audio_error(self):
        result = self.run_cli(["transcribe", "--input", str(ROOT / "tests" / "missing.wav")])
        self.assertEqual(result.returncode, 4)
        self.assertIn(b"audio_decode_failed", result.stderr)

    def test_non_wav_input_is_rejected(self):
        with tempfile.NamedTemporaryFile(suffix=".txt", delete=False) as handle:
            handle.write(b"not audio")
            path = handle.name
        self.addCleanup(os.unlink, path)
        result = self.run_cli(["transcribe", "--input", path])
        self.assertEqual(result.returncode, 4)
        self.assertIn(b"unsupported_format", result.stderr)

    def test_missing_model_is_reported(self):
        result = self.run_cli(["check", "--model", str(ROOT / "build" / "no-such-model")])
        self.assertEqual(result.returncode, 3)
        self.assertIn(b"model_missing", result.stderr)

    @unittest.skipUnless(os.name == "posix", "raw byte arguments require POSIX")
    def test_malformed_utf8_argument_is_rejected(self):
        result = subprocess.run(
            [os.fspath(self.copy), "--log-level", b"\xff\xfe"], capture_output=True, timeout=60
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn(b"invalid_arguments", result.stderr)

    def test_stdout_stays_protocol_only(self):
        """Diagnostics belong on stderr; stdout must remain machine readable."""
        result = self.run_cli(["--verbose", "models", "list"])
        self.assertEqual(result.returncode, 0)
        json.loads(result.stdout.decode("utf-8"))


if __name__ == "__main__":
    unittest.main()
