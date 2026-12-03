from pathlib import Path
import runpy

shared = runpy.run_path(str(Path(__file__).resolve().parents[1] / "support/text_checks.py"),
                        init_globals={"ConverterTest": ConverterTest})
TextChecks, REPO = shared["TextChecks"], shared["REPO"]

import hashlib


class Checks(TextChecks):
    file_args = ("a", "X")
    sample = b"aa\na"
    converted = b"Xa\r\nX"

    def test_cdc1700_cosy_source(self):
        source = (REPO / "converters/support/fixtures/cosy-2017.c.txt").read_bytes()
        self.assertEqual(hashlib.sha256(source).hexdigest(),
                         "f65f44fe454d520ae88012caaca001db0ffc9f374450f5bb1d8b91514ec35bc7")
        lines = source.split(b"\n")
        expected = b"\r\n".join(line.replace(b"card", b"deck", 1) for line in lines)
        self.assertEqual((source.count(b"card"), expected.count(b"card")), (47, 3))
        self.assertEqual(hashlib.sha256(expected).hexdigest(),
                         "8083e72ace65d7b0faa1f16cc0e0e311fb95c13ca1182fc87e1327417f74e316")
        self.convert(source, expected, "card", "deck")

    def test_literal_case_overlap_and_no_rescan(self):
        self.convert(b"aaa aaa\naa", b"aaaa aaa\r\naaa", "aa", "aaa")
        self.convert(b"AaA aa\nAaa", b"AaA X\r\nAX", "aa", "X")
        self.convert(b"[$*] and [$*]\n", b"new value and [$*]\r\n", "[$*]", "new value")
        self.convert(b"e-drive\\A e-drive\\B\n", b"A e-drive\\B\r\n", "e-drive\\", "")
        self.convert(b"aa\naa", b"aa\r\naa", "aa", "aa")
        self.convert(b"whole", b"-new", "whole", "-new")

    def test_empty_operands(self):
        self.convert(b"alpha\n\nbeta", b"<R><R><R>", "", "<R>")
        self.convert(b"alpha\n", b"X", "", "X")
        self.convert(b"aab\nAaa\na", b"ab\r\nAa\r\n", "a", "")
        self.convert(b"a\nb\n", b"", "", "")
        self.convert(b"", b"", "", "<R>")

    def test_newline_and_control_characters(self):
        self.convert(b"abc\r\ndef\n", b"abXdef\r\n", "c\n", "X")
        self.convert(b"a\nb\n", b"a\r\nb\r\n", "a\nb", "X")
        self.convert(b"a a", b"x\r\ny a", "a", "x\ny")
        self.convert(b"A\r\na\ra\n\0a\nza\x1aignored", b"A\r\nY\ra\r\nzY", "a", "Y")
        self.convert(b"\x82a\0suffix\na", b"\x82!!", "a", "!")

    def test_long_lines_patterns_and_replacements(self):
        for n in (250, 251, 252, 253, 254, 255, 256, 507, 508, 65500):
            prefix = b"A" * n
            self.convert(prefix + b"match match\nmatch", prefix + b"R match\r\nR", "match", "R")
        key, insert = "p" * 550, "q" * 2700
        raw = (key + key + "\n" + key).encode()
        expected = (insert + key + "\r\n" + insert).encode()
        self.convert(raw, expected, key, insert)
        self.convert(b"a" * 100000, b"a" * 100000, "xy", "z")

    def test_missing_operands(self):
        for flags in [(), ("search",), ("search", "replacement")]:
            self.assertIn(b"strsub", self.run_tool(*flags, code=1).stderr)
