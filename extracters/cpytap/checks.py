import os
from pathlib import Path
import runpy

tape = runpy.run_path(str(Path(__file__).resolve().parents[2] / "converters/support/tape_checks.py"))
record, mark, eom = tape["record"], tape["MARK"], tape["EOM"]


class Checks(ConverterTest):
    def test_all_edits_with_actual_record_lengths(self):
        files = [record(b"Aa") + record(b"a"), record(b"B"), record(b"C"), record(b"d") + record(b"DDD")]
        src = self.make("src.tap", mark.join(files) + 2 * mark)
        for name, data in [("ins", b"12\x1a"), ("rep", b"x\r\n"), ("next", b"\0N"),
                           ("app", b"ACZ"), ("last", b"F")]:
            self.make(name, data)
        dst = self.work / "out.tap"
        self.run_tool(src, dst, "-r", 2, "-I", "1,ins", "-I", "2,next", "-R", "2,rep",
                      "-I", "2,last", "-S", 3, "-A", "app", "-r", 1, "-A", "next")
        want = [record(b"12") + record(b"\x1a"), files[0], record(b"x\r") + record(b"\n"),
                record(b"\0N"), record(b"F"), files[3], record(b"AC") + record(b"Z"),
                record(b"\0") + record(b"N")]
        self.verify(dst, mark.join(want) + 2 * mark)
        self.verify(src, mark.join(files) + 2 * mark)
        tape["scan_simh"](self, dst, 21, 14, 9)

    def test_identity_bounds_and_file_101(self):
        raw = bytes(range(256)) * 256
        files = [record(b"A") + record(raw), *[record(bytes([n])) for n in range(2, 103)]]
        original = mark.join(files) + 2 * mark
        src = self.make("src.tap", original)
        out = self.work / "copy.tap"
        self.run_tool(src, out)
        self.verify(out, original)
        self.make("new", b"N")
        out = self.work / "changed.tap"
        self.run_tool(src, out, "-S", 100, "-I", "100,new")
        files[99] = record(b"N")
        self.verify(out, mark.join(files) + 2 * mark)

    def test_errors_gaps_and_end_conventions(self):
        first = record(b"A", error=True, pad=173)
        gap = bytes.fromhex("feffffff")
        relative = record(b"A", error=True)
        for i, tail in enumerate([b"", mark, mark + eom, 2 * mark + record(b"hidden")]):
            src = self.make("flag.tap", gap + first + tail)
            dst = self.work / f"copy{i}.tap"
            result = self.run_tool(src, dst)
            self.assertIn(b"error-flagged", result.stderr)
            self.verify(dst, relative + 2 * mark)
        for i, (orig, expected) in enumerate([(b"", 2 * mark), (2 * mark, 2 * mark),
                                              (mark + record(b"x") + 2*mark, mark + record(b"x") + 2*mark)]):
            src = self.make("blank.tap", orig)
            dst = self.work / f"blank{i}.tap"
            self.run_tool(src, dst)
            self.verify(dst, expected)

    def test_twenty_appends_inserts_and_clamping(self):
        src = self.make("src.tap", record(b"O") + 2 * mark)
        data = self.make("ab", b"xy")
        ops = ["-r", "0"] + ["-I", "1,ab"] * 20 + ["-r", "99999"] + ["-A", str(data)] * 20
        dst = self.work / "all.tap"
        self.run_tool(src, dst, *ops)
        expected = (record(b"x") + record(b"y") + mark)*20 + record(b"O") + mark
        self.verify(dst, expected + (record(b"xy") + mark)*20 + mark)
        for option, arg in [("-I", "1,ab"), ("-A", data)]:
            self.run_tool(src, "excess.tap", *([option, arg]*21), code=5)
            self.assertFalse((self.work / "excess.tap").exists())
        dst = self.work / "none.tap"
        self.run_tool(src, dst, "-S", "1")
        self.verify(dst, 2 * mark)

    def test_refusals_preserve_source_and_destination(self):
        original = record(b"x") + 2 * mark
        src = self.make("src.tap", original)
        alias = self.work / "alias.tap"
        os.link(src, alias)
        self.run_tool(src, alias, code=3)
        self.verify(src, original)
        dest = self.work / "out.tap"
        for args, code in [(["-A", "missing"], 3), (["-A", dest], 3), (["-R","1,x","-R","1,y"], 8),
                           (["-I","-1,ab"], 7), (["-R","1file"], 7), (["-I","1,"], 7),
                           (["-S","101"], 6), (["-S", "2bad"], 6), (["-r","oops"], 1),
                           (["unexpected"], 1), (["-A"], 1)]:
            self.run_tool(src, dest, *args, code=code)
            self.assertFalse(dest.exists())
        self.run_tool(self.make("bad.tap", record(b"A")[:-1]), dest, code=2)
        self.run_tool("missing.tap", dest, code=3)
        self.assertFalse(dest.exists())
        self.verify(src, original)
