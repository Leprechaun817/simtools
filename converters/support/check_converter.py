"""Run one converter's Windows qualification cases serially."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import runpy
import stat
import subprocess
import sys
import tempfile
import unittest
from uuid import uuid4


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def identity(path):
    return {"path": str(path), "sha256": digest(path)}


class ConverterTest(unittest.TestCase):
    def setUp(self):
        self.executable = config.exe
        self.interpreter = config.interpreter
        self.work = Path(tempfile.mkdtemp(dir=root, prefix=self._testMethodName + "-"))
        self.record = dict(case=self._testMethodName, directory=str(self.work), mediaDeleted=False,
                           commands=[], comparisons=[])
        records.append(self.record)
        self.addCleanup(self.cleanup)

    def cleanup(self):
        self.assertEqual(self.work.resolve().parent, root)
        for path in self.work.iterdir():
            if not path.is_symlink():
                path.chmod(stat.S_IWRITE | stat.S_IREAD)
            path.unlink()
        self.work.rmdir()
        self.record["mediaDeleted"] = not self.work.exists()
        self.assertTrue(self.record["mediaDeleted"])

    def make(self, name, data):
        path = self.work / name
        path.write_bytes(data)
        return path

    def run_tool(self, *args, code=0, stdin=b"", stdout=subprocess.PIPE):
        argv = [str(self.executable), *map(str, args)]
        if self.interpreter is not None:
            argv.insert(0, str(self.interpreter))
        windows = Path(os.environ["SystemRoot"])
        env = dict(os.environ, PATH=os.pathsep.join(map(str, [windows / "System32", windows])))
        input_stream = stdin if hasattr(stdin, "fileno") else None
        result = subprocess.run(argv, cwd=self.work, env=env, stdin=input_stream,
                                input=stdin if input_stream is None else None,
                                stdout=stdout, stderr=subprocess.PIPE, timeout=90)
        row = dict(argv=argv, exitCode=result.returncode, stdout=(result.stdout or b"").decode(errors="replace"),
                   stderr=result.stderr.decode(errors="replace"))
        if input_stream is not None:
            row["stdinFile"] = str(input_stream.name)
        if hasattr(stdout, "name"):
            row["stdoutFile"] = str(stdout.name)
        self.record["commands"].append(row)
        self.assertEqual(result.returncode, code, str(row)[:3000])
        return result

    def verify(self, path, expected):
        actual = digest(path)
        wanted = hashlib.sha256(expected).hexdigest()
        self.record["comparisons"].append(dict(file=path.name, bytes=path.stat().st_size,
                                               sha256=actual, expected=wanted))
        self.assertEqual(path.stat().st_size, len(expected), path)
        self.assertEqual(actual, wanted, path)


def main():
    global config, records, root
    ap = argparse.ArgumentParser(description=__doc__)
    for arg in ("exe", "tests", "receipts"):
        ap.add_argument("--" + arg, required=True, type=Path)
    ap.add_argument("--interpreter", type=Path, help="Installed interpreter for a script utility")
    config = ap.parse_args()
    config.exe = config.exe.resolve(strict=True)
    config.tests = config.tests.resolve(strict=True)
    if config.interpreter is not None:
        config.interpreter = config.interpreter.resolve(strict=True)
    if os.name != "nt":
        ap.error("The qualification runner requires Windows and G: test media")
    root = Path(r"G:\SimtoolsConverterTests") / config.exe.stem
    if root.resolve() != root:
        ap.error("Test media root must resolve under G:\\SimtoolsConverterTests")
    root.mkdir(parents=True, exist_ok=True)
    evidence = config.receipts.resolve() / uuid4().hex
    evidence.mkdir(parents=True)
    records = []
    tests = runpy.run_path(str(config.tests), init_globals={"ConverterTest": ConverterTest})
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(tests["Checks"])
    result = unittest.TextTestRunner(verbosity=2).run(suite)
    passed = result.wasSuccessful() and bool(records) and not result.skipped
    receipt = dict(status="passed" if passed else "failed", utc=datetime.now(timezone.utc).isoformat(),
                   executable=identity(config.exe), tests=identity(config.tests), runner=identity(Path(__file__)),
                   python={**identity(Path(sys.executable)), "version": sys.version}, cases=records,
                   failures=[(str(t), why) for t, why in result.failures + result.errors],
                   invocations=sum(len(r["commands"]) for r in records))
    if config.interpreter is not None:
        receipt["interpreter"] = identity(config.interpreter)
    dest = evidence / "result.json"
    dest.write_text(json.dumps(receipt, indent=2) + "\n", encoding="utf-8")
    print(f"{receipt['status']}: {result.testsRun} cases, {receipt['invocations']} invocations, {dest}")
    return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main())
