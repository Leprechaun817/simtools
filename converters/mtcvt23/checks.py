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
        expected, input_bytes = formats["dos_distribution"](self)
        source = self.make("dos11.tpc", input_bytes)
        self.run_tool(source)
        self.verify(self.work / "dos11.tap", expected)
        self.verify(source, input_bytes)

    def test_historical_alignment_and_simh(self):
        data = tpc(b"A", 0xd3) + tpc(b"BC") + tpc_mark + tpc(b"DEF", 0x81) + 2 * tpc_mark
        src = self.make("old.tpc", data)
        got = self.run_tool(src)
        self.assertIn(b"End of file 2, record count = 1", got.stdout)
        out = self.work / "old.tap"
        self.verify(out, record(b"A", pad=0xd3) + record(b"BC") + mark +
                    record(b"DEF", pad=0x81) + 2 * mark)
        tape["scan_simh"](self, out, 6, 3, 3)

    def test_ambiguous_bytes_have_padded_meaning(self):
        self.make("old", b"\x01\x00A\x01\x00\x00")
        self.run_tool("old")
        self.verify(self.work / "old.tap", record(b"A", pad=1) + mark)

    def test_eof_eom_and_max_record(self):
        data = bytes(range(256)) * 255 + bytes(range(255))
        for raw, expected in ((b"", b""), (tpc_mark, mark), (b"\xff\xff", tape["EOM"]),
                              (3 * tpc_mark + tpc(b"XY"), 3 * mark + record(b"XY")),
                              (tpc(data, 0xa5), record(data, pad=0xa5)),
                              (tpc(data, 0xa5) + b"\xff\xff", record(data, pad=0xa5) + tape["EOM"])):
            source = self.make("ends.old", raw)
            self.run_tool(source)
            self.verify(self.work / "ends.tap", expected)

    def test_incomplete_headers_records_and_missing_pad(self):
        for bad in (b"\0", b"\x04\0ABC", b"\x01\0A", b"\xff\xffA",
                    tpc(b"valid") + b"\x01", tpc(b"valid") + b"\x02\0X"):
            formats["reject"](self, bad, "damaged.tpc", ".tap")

    def test_paths_and_batch(self):
        files["paths"](self, tpc(b"A", 0xa7) + tpc_mark, record(b"A", pad=0xa7) + mark, ".tap")

    def test_input_and_output_failures(self):
        files["failures"](self, tpc(b"AB"), ".tap")
