from pathlib import Path
import runpy
import struct

support = Path(__file__).resolve().parents[1] / "support"
tape = runpy.run_path(str(support / "tape_checks.py"))
files = runpy.run_path(str(support / "tape_convert_checks.py"))
formats = runpy.run_path(str(support / "tpc_checks.py"))
record, mark, eom = tape["record"], tape["MARK"], tape["EOM"]


def word(value):
    return struct.pack("<I", value)


def packed(data):
    return word(len(data)) + data + word(len(data))


class Checks(ConverterTest):
    def test_padded_repair_and_simh(self):
        a, b, c = record(b"A\r\n", pad=0x9a), record(bytes(range(5)), pad=1), record(b"\0\xff")
        false_eof = record(b"\x1a", pad=1)
        damaged = false_eof + a + false_eof + b + mark + c + false_eof + 2 * mark
        src = self.make("padded.tap", damaged)
        result = self.run_tool(src)
        self.assertEqual(result.stdout.count(b"Record length = 1, ignored"), 3)
        self.assertIn(b"End of file 1, record count = 2", result.stdout)
        out = self.work / "padded.new"
        self.verify(out, a + b + mark + c + 2 * mark)
        self.verify(src, damaged)
        tape["scan_simh"](self, out, 10, 3, 3)

    def test_original_packed_layout(self):
        a, b = packed(b"odd"), packed(b"\x1a\0\xffAB")
        for ignored in (b"\0", b"\x1a", b"\xff"):
            src = self.make("packed.tap", packed(ignored) + a + mark + b + packed(ignored))
            self.run_tool(src)
            self.verify(self.work / "packed.new", a + mark + b)
        src = self.make("only.tap", packed(b"!") * 2)
        self.run_tool(src)
        self.verify(self.work / "only.new", b"")

    def test_archive_recovery_and_healthy_copy(self):
        pristine, _ = formats["dos_distribution"](self)
        size, = struct.unpack_from("<I", pristine)
        end = size + 8
        for name, raw in [("clean", pristine),
                          ("padded", pristine[:end] + record(b"?", pad=0xde) + pristine[end:]),
                          ("packed", pristine[:end] + packed(b"?") + pristine[end:])]:
            source = self.make(name + ".tap", raw)
            self.run_tool(source)
            self.verify(source.with_suffix(".new"), pristine)
            self.verify(source, raw)

    def test_flags_limits_tape_marks_and_eom(self):
        many = bytes(range(256)) * 256
        gap = word(0xfffffffe)
        for raw in (b"", 3 * mark + record(b"after", pad=0x88), eom,
                    record(b"B", pad=0xc3, error=True) + record(b"", error=True),
                    gap + b"\xff\xff" + gap + record(many), record(many[:-1], pad=0xf7),
                    mark + eom + b"uninterpreted tail" + record(b"!"),
                    record(b"AB") + eom + many * 2):
            src = self.make("healthy.tap", raw)
            self.run_tool(src)
            self.verify(self.work / "healthy.new", raw)

    def test_malformed_or_inconsistent_framing(self):
        for raw in (b"\x01", b"\0\0\0", word(2) + b"A", word(3) + b"abc" + word(4),
                    record(b"A", pad=0xa5)[:-1], packed(b"a")[:-2], word(65537),
                    record(b"ABC") + packed(b"D"), packed(b"E") + record(b"ABC"),
                    word(0xfffeffff) + b"\x44", packed(b"A") + word(0x01000000)):
            formats["reject"](self, raw, "bad.tap", ".new")

    def test_paths_and_batch(self):
        files["paths"](self, packed(b"A") + mark, mark, ".new")

    def test_input_and_output_failures(self):
        files["failures"](self, record(b"safe"), ".new")
