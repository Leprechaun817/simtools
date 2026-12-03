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
        expected, data = formats["dos_distribution"](self)
        src = self.make("distribution.tpc", data)
        self.run_tool(src)
        self.verify(self.work / "distribution.tap", expected)
        self.verify(src, data)

    def test_odd_layouts_auto_and_explicit(self):
        even = b"\x1a\xff"
        odd = b"abc"
        for flag, pad in (("--padded", 0xb4), ("--packed", 0)):
            source = self.make("in.tpc", tpc(odd, pad, packed=flag == "--packed") +
                               tpc_mark + tpc(even) + 2 * tpc_mark)
            expected = record(odd, pad=pad) + mark + record(even) + 2 * mark
            for args in ((source,), (flag, source)):
                self.run_tool(*args)
                self.verify(self.work / "in.tap", expected)
        tape["scan_simh"](self, self.work / "in.tap", 5, 2, 3)

    def test_ambiguous_layout_requires_choice(self):
        # Padded: A (pad 01) and a mark. Packed: A and a one-byte NUL record.
        data = b"\x01\0A\x01\0\0"
        formats["reject"](self, data, "ambiguous.tpc", ".tap")
        msg = self.run_tool("ambiguous.tpc", code=1).stderr
        self.assertIn(b"--padded or --packed", msg)
        self.run_tool("--padded", "ambiguous.tpc")
        self.verify(self.work / "ambiguous.tap", record(b"A", pad=1) + mark)
        self.run_tool("--packed", "ambiguous.tpc")
        self.verify(self.work / "ambiguous.tap", record(b"A") + record(b"\0"))

    def test_maximum_record_and_terminal_ffff(self):
        data = bytes(range(256)) * 255 + bytes(range(255))
        for flag, pad in (("--padded", 0x95), ("--packed", 0)):
            source = self.make("max.tpc", tpc(data, pad, packed=flag == "--packed") + b"\xff\xff")
            for args in ((source,), (flag, source)):
                self.run_tool(*args)
                self.verify(self.work / "max.tap", record(data, pad=pad) + tape["EOM"])
        source = self.make("max.tpc", tpc(data[:-1]))
        self.run_tool(source)
        self.verify(self.work / "max.tap", record(data[:-1]))

    def test_ends_and_batch_selection(self):
        for raw, expected in ((b"", b""), (tpc_mark, mark), (b"\xff\xff", tape["EOM"]),
                              (3 * tpc_mark + tpc(b"EF"), 3 * mark + record(b"EF"))):
            self.make("raw", raw)
            self.run_tool("raw")
            self.verify(self.work / "raw.tap", expected)
        a = self.make("--packed", tpc(b"A", 0x99))
        b = self.make("packed.tpc", tpc(b"B", packed=True))
        self.run_tool("--", a.name, b)
        self.verify(self.work / "--packed.tap", record(b"A", pad=0x99))
        self.verify(self.work / "packed.tap", record(b"B"))

    def test_truncated_input_and_strict_modes(self):
        for raw in (b"\x02", b"\x02\0X", b"\xff\xffX", tpc(b"XY") + b"\xff"):
            for options in ((), ("--packed",), ("--padded",)):
                formats["reject"](self, raw, "bad.tpc", ".tap", *options)
        formats["reject"](self, tpc(b"A", packed=True), "bad.tpc", ".tap", "--padded")
        self.run_tool("--padded", code=1)
        self.run_tool("--packed", code=1)

    def test_paths_and_batch(self):
        files["paths"](self, tpc(b"ABC") + 2 * tpc_mark, record(b"ABC") + 2 * mark, ".tap")

    def test_input_and_output_failures(self):
        files["failures"](self, tpc(b"AB"), ".tap")
