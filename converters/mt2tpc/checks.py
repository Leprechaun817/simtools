from pathlib import Path
import runpy

support = Path(__file__).resolve().parents[1] / "support"
tape = runpy.run_path(str(support / "tape_checks.py"))
record, mark = tape["record"], tape["MARK"]
files = runpy.run_path(str(support / "tape_convert_checks.py"))
import struct

formats = runpy.run_path(str(support / "tpc_checks.py"))
tpc = formats["tpc"]
tpc_mark = bytes(2)


class Checks(ConverterTest):
    def test_dos11_distribution(self):
        data, expected = formats["dos_distribution"](self)
        src = self.make("DOS-11.tap", data)
        self.run_tool(src)
        self.verify(self.work / "DOS-11.tpc", expected)
        self.verify(src, data)

    def test_padded_odd_even_files_and_simh_tpc(self):
        src = self.make("layout.tap", record(b"abc", pad=0xa5) + record(b"\x00\xff") +
                        mark + record(b"\x1a", pad=0x9c) + 2 * mark)
        got = self.run_tool(src)
        out = self.work / "layout.tpc"
        self.verify(out, tpc(b"abc", 0xa5) + tpc(b"\x00\xff") + tpc_mark +
                    tpc(b"\x1a", 0x9c) + 2 * tpc_mark)
        self.assertIn(b"End of file 1, record count = 2", got.stdout)
        formats["scan_tpc"](self, out, 6, 3, 3)

    def test_uint16_max_and_explicit_eom(self):
        data = bytes(range(256)) * 255 + bytes(range(255))
        self.assertEqual(len(data), 65535)
        src = self.make("large.tap", record(data, pad=0x7e) + tape["EOM"] + b"stale tail")
        self.run_tool(src)
        self.verify(self.work / "large.tpc", tpc(data, 0x7e) + b"\xff\xff")

    def test_eof_marks_and_erase_gaps(self):
        for data, expected in ((b"", b""), (mark, tpc_mark), (tape["EOM"], b"\xff\xff"),
                               (3 * mark + record(b"Q"), 3 * tpc_mark + tpc(b"Q"))):
            src = self.make("ends.tap", data)
            self.run_tool(src)
            self.verify(self.work / "ends.tpc", expected)
        gap = struct.pack("<I", 0xfffffffe)
        src = self.make("gaps.tap", gap + record(b"A") + b"\xff\xff" + gap + gap + mark)
        got = self.run_tool(src)
        self.assertIn(b"omitting erase gaps", got.stderr)
        self.verify(self.work / "gaps.tpc", tpc(b"A") + tpc_mark)

    def test_partial_and_unrepresentable_records(self):
        for defect in (b"\0", b"\1\0\0", record(b"BC")[:-1], record(b"D")[:5],
                       record(b"EF")[:-4] + mark, record(b"x", error=True),
                       struct.pack("<I", 65536), struct.pack("<I", 0x80000000),
                       struct.pack("<I", 0x10000002), struct.pack("<I", 0xfffeffff),
                       struct.pack("<I", 0xfffeffff) + b"\0\0"):
            formats["reject"](self, record(b"valid") + defect, "bad.tap", ".tpc")

    def test_paths_and_batch(self):
        files["paths"](self, record(b"abc") + mark, tpc(b"abc") + tpc_mark, ".tpc")

    def test_input_and_output_failures(self):
        files["failures"](self, record(b"abc"), ".tpc")
