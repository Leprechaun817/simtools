import hashlib
import os
from pathlib import Path
import runpy
import struct
import subprocess

support = Path(__file__).resolve().parents[1] / "support"
tape = runpy.run_path(str(support / "tape_checks.py"))
files = runpy.run_path(str(support / "tape_convert_checks.py"))
formats = runpy.run_path(str(support / "tpc_checks.py"))
record, mark, eom = tape["record"], tape["MARK"], tape["EOM"]


def word(value):
    return struct.pack("<I", value)


def e11(data, error=False):
    count = word(len(data) | (0x80000000 if error else 0))
    return count + data + count


class Checks(ConverterTest):
    def test_open_simh_e11_and_standard(self):
        parts = [b"\0", b"\x1a\xff\x80", b"\r\n", bytes(range(7))]
        raw = b"".join(map(e11, parts[:2])) + mark + b"".join(map(e11, parts[2:])) + 2 * mark
        source = self.make("sample.e11", raw)
        command = self.make("e11.ini", b"set tm enabled\nattach -vrf tm0 E11 sample.e11\ndetach tm0\nexit\n")
        exe = Path(r"D:\GitHub\simh\PDP11\pdp11.exe")
        win = Path(os.environ["SystemRoot"])
        env = dict(os.environ, PATH=os.pathsep.join(map(str, (win / "System32", win))))
        scan = subprocess.run([exe, command], cwd=self.work, capture_output=True, env=env, timeout=60)
        log = (scan.stdout + scan.stderr).decode(errors="replace")
        self.record["simhE11"] = dict(path=str(exe), sha256=hashlib.sha256(exe.read_bytes()).hexdigest(),
                                      input=command.read_text(), exitCode=scan.returncode, transcript=log)
        self.assertEqual(scan.returncode, 0, log)
        self.assertIn("scanned as E11 format", log)
        self.assertIn("contains 13 bytes of tape data (4 records, 3 tapemarks)", log)
        self.assertNotIn("unexamined data", log)
        self.assertNotIn("Unexpected Status", log)
        result = self.run_tool(source)
        self.assertIn(b"End of file 2, record count = 2", result.stdout)
        out = self.work / "sample.new"
        self.verify(out, b"".join(map(record, parts[:2])) + mark + b"".join(map(record, parts[2:])) + 2 * mark)
        self.verify(source, raw)
        tape["scan_simh"](self, out, 13, 4, 3)

    def test_limits_errors_and_markers(self):
        data = bytes(range(256)) * 256
        gap = word(0xfffffffe)
        half_gap = b"\xff\xff" + gap
        for raw, wanted in [(b"", b""), (4 * mark, 4 * mark), (eom + b"stale bytes", eom),
                            (e11(data), record(data)), (e11(data[:-1]), record(data[:-1])),
                            (e11(b"bad", True), record(b"bad", error=True)),
                            (e11(b"", True), record(b"", error=True)),
                            (2 * mark + gap + half_gap + e11(b"X"), 2 * mark + gap + half_gap + record(b"X"))]:
            src = self.make("limits.e11", raw)
            self.run_tool(src)
            self.verify(self.work / "limits.new", wanted)

    def test_even_record_dos11_tape(self):
        raw, _ = formats["dos_distribution"](self)
        source = self.make("dos11.e11", raw)
        self.run_tool(source)
        self.verify(self.work / "dos11.new", raw)
        self.verify(source, raw)

    def test_invalid_framing_preserves_output(self):
        for bad in (b"\0", b"\0\0", b"\0\0\0", word(4) + b"AB", e11(b"abc")[:-1],
                    word(3) + b"ABC" + word(2), record(b"padded!"), word(65537),
                    word(0xfffeffff) + b"\xff", word(0xfffeffff) + b"\0\0",
                    word(0x01000002), e11(b"ok") + b"\0"):
            formats["reject"](self, bad, "bad.e11", ".new")

    def test_paths_and_batch(self):
        files["paths"](self, e11(b"odd"), record(b"odd"), ".new")

    def test_input_and_output_failures(self):
        files["failures"](self, e11(b"safe"), ".new")
