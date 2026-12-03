from pathlib import Path
import runpy

shared = runpy.run_path(str(Path(__file__).resolve().parents[1] / "support/text_checks.py"),
                        init_globals={"ConverterTest": ConverterTest})
TextChecks, REPO = shared["TextChecks"], shared["REPO"]

import hashlib


class Checks(TextChecks):
    sample = b"\tX\n"
    converted = b"    X\r\n"

    def test_211bsd_macro_cross_reference_source(self):
        source = REPO / "crossassemblers/macro11/tests/2.11BSD/m11/macxrf.c"
        data = source.read_bytes()
        self.assertEqual(hashlib.sha256(data).hexdigest(),
                         "3aadc1c9476fbc88b1a09aaa6b9d0e7cedf7d61d5e9ef77d46ba16c806451a12")
        self.assertEqual(data.count(b"\t"), 425)
        local = self.make("macxrf.c", data)
        self.run_tool(local)
        self.verify(local, data)
        out = local.with_suffix(".new").read_bytes()
        actual = hashlib.sha256(out).hexdigest()
        original = "5e8f43cf720cb59e62381992f5877e93ed49b94593f5055c4472f70201a5fe66"
        self.record["comparisons"].append(dict(file="macxrf.new", bytes=len(out), sha256=actual,
                                               expected=original))
        self.assertEqual((len(out), actual, out.count(b"\t")), (8473, original, 0))

    def test_leading_tabs_indent_state_and_file_reset(self):
        self.convert(b"\tX\n    Y\n\tX\n#define V 1\n\t\tZ\nlabel:\n\tZ\n",
                     b"    X\r\n    Y\r\n        X\r\n#define V 1\r\n                Z\r\nlabel:\r\n    Z\r\n")
        one = self.make("one.c", b"    x\n/* open\n")
        two = self.make("two.c", b"\tY")
        self.run_tool(one, two)
        self.verify(two.with_suffix(".new"), b"    Y")

    def test_comment_alignment_and_literal_markers(self):
        self.convert(b"x/* open\n\trow */x\n/*top*/\n",
                     b"x" + b" " * 55 + b"/* open\r\n        row */x\r\n/*top*/\r\n")
        for width in (55, 56, 57, 92):
            prefix = b"X" * width
            self.convert(prefix + b"/*comment*/", prefix.ljust(56) + b"/*comment*/")
        self.convert(b'X="/*";\n\tcomment */\n', b'X="'.ljust(56) + b'/*";\r\n        comment */\r\n')

    def test_tab_stops_and_special_brace_lines(self):
        self.convert(b"a\tB\tC\nelse {\tX\ndo {\tY\nelse {\t X\n",
                     b"a       B       C\r\nelse {\r\n    X\r\ndo {\r\n    Y\r\nelse {   X\r\n")
        self.convert(b"else {\t", b"else {\r\n")
        self.convert(b"\t\t", b"")
        self.convert(b"\t\t\n", b" " * 12 + b"\r\n")

    def test_long_source_lines(self):
        # A single long source line with tabs, then a split marker beyond column 255.
        head = b"\t" * 1500
        middle = b"x" * 65000
        self.convert(head + middle + b"/* note\n\tcontinuation */\n",
                     b" " * (8 * 1500 - 4) + middle + b"/* note\r\n        continuation */\r\n")
        for n in (253, 254, 255, 256, 511, 512):
            self.convert(b"x" * n + b"\tZ", b"x" * n + b" " * (8 - n % 8) + b"Z")

    def test_windows_text_controls(self):
        self.convert(b"A\r\nB\nC\rD\nE\0tail\nF\x1aignored\n", b"A\r\nB\r\nCD\r\nEF")
        self.convert(b"\x82\tZ\n", b"\x82       Z\r\n")
        self.convert(b"", b"")
