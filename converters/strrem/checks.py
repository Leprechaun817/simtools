from pathlib import Path
import runpy

shared = runpy.run_path(str(Path(__file__).resolve().parents[1] / "support/text_checks.py"),
                        init_globals={"ConverterTest": ConverterTest})
TextChecks, REPO = shared["TextChecks"], shared["REPO"]

import hashlib


class Checks(TextChecks):
    sample = b"e-drive\\A e-drive\\B\n"
    converted = b"A e-drive\\B\r\n"

    def test_five_converter_path_listing(self):
        names = ("asc", "indent", "noff", "strrem", "strsub")
        raw = b"".join(f"source=e-drive\\converters\\{n}\\{n}.c  copy=e-drive\\original\\{n}.c\r\n"
                       .encode("ascii") for n in names)
        expected = raw.replace(b"source=e-drive\\", b"source=")
        self.assertEqual(hashlib.sha256(expected).hexdigest(),
                         "dca1834962a8668ce13ba4bd71f9a5502e325540d895b6f703abf4f20b483838")
        self.convert(raw, expected)

    def test_literal_case_and_first_match(self):
        self.convert(b"a e-drive\\b e-drive\\c\nE-drive\\z\ne-drive\\",
                     b"a b e-drive\\c\r\nE-drive\\z\r\n")
        self.convert(b"e-drive\\e-drive\\\nE-DRIVE\\\ne-drive/\ne-drive\n\\tail\n",
                     b"e-drive\\\r\nE-DRIVE\\\r\ne-drive/\r\ne-drive\r\n\\tail\r\n")
        self.convert(b"beforee-drive\\after\n\ne-drive\\\n", b"beforeafter\r\n\r\n\r\n")
        self.convert(b"", b"")

    def test_long_lines_and_old_chunk_boundary(self):
        key = b"e-drive\\"
        for col in (247, 248, 249, 253, 254, 255, 256, 507, 508, 65000):
            before = b"x" * col
            self.convert(before + key + b"dir " + key + b"later\n" + key + b"last",
                         before + b"dir " + key + b"later\r\nlast")
        self.convert(key + b"x" * 50000 + key, b"x" * 50000 + key)

    def test_windows_text_and_partial_final_line(self):
        self.convert(b"A\r\nB\nC\rD\0tail\ne-drive\\X\x1aextra\n", b"A\r\nB\r\nC\rDX")
        self.convert(b"e-drive\\\xff\n\0e-drive\\X\nnext", b"\xff\r\nnext")
        self.convert(b"one\re-drive\\two\re-drive\\three", b"one\rtwo\re-drive\\three")
