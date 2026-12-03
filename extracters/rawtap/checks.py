import os
from pathlib import Path
import runpy

tape = runpy.run_path(str(Path(__file__).resolve().parents[2] / "converters/support/tape_checks.py"))
record, mark, eom = tape["record"], tape["MARK"], tape["EOM"]


class Checks(ConverterTest):
    def test_create_append_extract_simh(self):
        a, b, c = b"\0\n\x1a\r\n", b"B\xffB", b"C\x1a"
        for name, data in zip(["a", "b", "c"], [a, b, c]):
            self.make(name, data)
        path = self.work / "image.tap"
        self.run_tool("-c", path, "-r", 3, "a", "-r", 1, "b")
        first = record(a[:3]) + record(a[3:]) + mark + b"".join(record(bytes([x])) for x in b) + mark
        self.verify(path, first + mark)
        self.run_tool("-a", path, "c")
        self.verify(path, first + record(c) + 2 * mark)
        tape["scan_simh"](self, path, 10, 6, 4)
        self.run_tool("-e", path)
        for i, data in enumerate([a, b, c], 1):
            self.verify(self.work / f"{i:05}.dat", data)

    def test_binary_limits_and_default(self):
        data = bytes(range(256)) * 256 + b"\x1a"
        source = self.make("payload", data)
        for size, actual in [(None, 10240), (70000, 65536)]:
            dest = self.work / f"max-{actual}.tap"
            args = ["-r", size] if size else []
            self.run_tool("-c", dest, *args, source)
            expected = b"".join(record(data[i:i+actual]) for i in range(0, len(data), actual))
            self.verify(dest, expected + 2 * mark)
            self.run_tool("-e", dest)
            self.verify(self.work / "00001.dat", data)

    def test_gaps_explicit_and_implicit_ends(self):
        gap = bytes.fromhex("feffffff")
        leading = bytes.fromhex("ffff") + gap
        a = self.make("one.tap", mark + leading + record(b"A", pad=195) + gap + record(b"BC") + mark + eom)
        b = self.make("two.tap", record(b"D"))
        self.run_tool("-e", a, b)
        self.verify(self.work / "00001.dat", b"ABC")
        self.verify(self.work / "00002.dat", b"D")
        for ending in [b"", mark, eom, mark + eom, 2 * mark]:
            source = self.make("short.tap", record(b"D") + ending)
            payload = self.make("append.me", b"N")
            self.run_tool("-a", source, payload)
            self.verify(source, record(b"D") + mark + record(b"N") + 2 * mark)

    def test_flagged_records_and_blank(self):
        flagged = self.make("flag.tap", record(b"\x1a", error=True) + record(b"OK") + 2 * mark)
        self.assertIn(b"error-flagged", self.run_tool("-e", flagged, code=4).stderr)
        self.verify(self.work / "00001.dat", b"\x1aOK")
        empty = self.make("empty", b"")
        dest = self.work / "blank.tap"
        self.run_tool("-c", dest, empty)
        self.verify(dest, 2 * mark)
        self.run_tool("-a", dest, self.make("later", b"L"))
        self.verify(dest, record(b"L") + 2 * mark)

    def test_malformed_frames_refuse_before_extract_or_append(self):
        payload = self.make("payload", b"Q")
        for body in [b"\x01", b"\x01\0\0\0A", record(b"abc")[:-1] + b"\x01",
                     record(b"Z"*65537), bytes.fromhex("01000010")]:
            source = self.make("bad.tap", body)
            self.run_tool("-e", source, code=2)
            self.run_tool("-a", source, payload, code=2)
            self.verify(source, body)
            self.assertFalse((self.work / "00001.dat").exists())

    def test_numbered_output_cannot_replace_later_input_tape(self):
        first = self.make("first.tap", record(b"first") + 2 * mark)
        contents = record(b"second") + 2 * mark
        second = self.make("00001.dat", contents)
        self.run_tool("-e", first, second, code=4)
        self.verify(second, contents)
        self.verify(self.work / "00002.dat", b"second")

    def test_refusals_and_aliases(self):
        body = record(b"ok") + 2 * mark
        source = self.make("00001.dat", body)
        alias = self.work / "alias.tap"
        os.link(source, alias)
        self.run_tool("-a", source, alias, code=4)
        self.run_tool("-e", alias, code=4)
        self.run_tool("-c", source, alias, code=3)
        self.verify(source, body)
        for args in [[], ["-x", "t"], ["-c", "new.tap", "-r"], ["-a", source, "-r", "4x", alias]]:
            self.run_tool(*args, code=1)
        self.run_tool("-e", "absent", code=3)
        self.run_tool("-a", source, "absent", code=4)
        self.verify(source, body)
