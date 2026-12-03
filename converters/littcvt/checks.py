from pathlib import Path
import runpy

support = Path(__file__).resolve().parents[1] / "support"
tape = runpy.run_path(str(support / "tape_checks.py"))
files = runpy.run_path(str(support / "tape_convert_checks.py"))
formats = runpy.run_path(str(support / "tpc_checks.py"))


class Checks(ConverterTest):
    def test_wrapped_dos11_tape_and_simh(self):
        original, _ = formats["dos_distribution"](self)
        wrapped = bytes.fromhex("40 06 00 00") + original
        source = self.make("dos11.litt", wrapped)
        self.run_tool(source)
        out = source.with_suffix(".new")
        self.verify(out, original)
        self.verify(source, wrapped)
        tape["scan_simh"](self, out, 1752026, 3526, 109)

    def test_opaque_header_and_arbitrary_body(self):
        payload = bytes(range(256)) + bytes.fromhex("ff ff ff ff 00 00 00 00 00 06 40 1a 0d 0a")
        for header in [bytes(4), bytes.fromhex("00 00 06 40"), bytes.fromhex("40 06 00 00"),
                       b"\xff\x00\x1a\n", b"abcd"]:
            source = self.make("opaque.bin", header + payload)
            self.run_tool(source)
            self.verify(source.with_suffix(".new"), payload)

    def test_copy_boundaries(self):
        data = bytes(range(256)) * 769
        for size in (0, 1, 3, 4, 65535, 65536, 65537, 131072, len(data)):
            payload = data[:size]
            source = self.make("blocks.litt", b"LITT" + payload)
            self.run_tool(source)
            self.verify(source.with_suffix(".new"), payload)

    def test_short_prefix_preserves_output(self):
        for length in range(4):
            formats["reject"](self, b"abc"[:length], "short.litt", ".new")

    def test_paths_and_batch(self):
        files["paths"](self, b"hdr!" + bytes(range(66)), bytes(range(66)), ".new")

    def test_input_and_output_failures(self):
        files["failures"](self, b"hdr!payload", ".new")
