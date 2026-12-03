from pathlib import Path
import runpy

shared = runpy.run_path(str(Path(__file__).resolve().parents[1] / "support/text_checks.py"),
                        init_globals={"ConverterTest": ConverterTest})
TextChecks, REPO = shared["TextChecks"], shared["REPO"]

import hashlib


class Checks(TextChecks):
    sample = b"A\fB\n"
    converted = b"AB\r\n"

    def check_count(self, data, expected, removed):
        report = self.convert(data, expected).stdout.splitlines()
        counts = [line for line in report if line.startswith(b"Form feeds removed:")]
        self.assertEqual(counts, [f"Form feeds removed: {removed}".encode()] if removed else [])

    def test_cdc1700_cosy_listing(self):
        listing = (REPO / "converters/support/fixtures/cosy-2017.c.txt").read_bytes()
        self.assertEqual(hashlib.sha256(listing).hexdigest(),
                         "f65f44fe454d520ae88012caaca001db0ffc9f374450f5bb1d8b91514ec35bc7")
        expected = listing.replace(b"\f", b"").replace(b"\n", b"\r\n")
        self.assertEqual(hashlib.sha256(expected).hexdigest(),
                         "27e45f8e86e26b91f96eaafcb8cd942dcdc850e7269c8f4accc9a6eb753a91bd")
        self.check_count(listing, expected, 7)

    def test_page_breaks_and_counts(self):
        for data, expected, count in [(b"", b"", 0), (b"page\n", b"page\r\n", 0),
                                      (b"\f\f\nA\fB\f", b"\r\nAB", 4),
                                      (b"\f" * 70000, b"", 70000),
                                      (b"A" * 32768 + b"\fZ", b"A" * 32768 + b"Z", 1)]:
            self.check_count(data, expected, count)

    def test_windows_text_and_nonprinting_bytes(self):
        self.check_count(b"A\r\n\fB\nC\rD\0E\xff\f\x1aignored\f\n", b"A\r\nB\r\nC\rD\0E\xff", 2)
        # All other byte values remain visible when DOS EOF is omitted.
        data = bytes(v for v in range(256) if v != 26)
        self.check_count(data, data.replace(b"\f", b"").replace(b"\n", b"\r\n"), 1)
        self.check_count(b"\x1a\f", b"", 0)
        self.check_count(b"\r\f\n", b"\r\r\n", 1)

    def test_per_file_counts(self):
        a = self.make("a.lst", b"A\f\f")
        b = self.make("b.lst", b"B\n")
        c = self.make("c.lst", b"\fC")
        actual = self.run_tool(a, b, c).stdout.splitlines()
        self.assertEqual(actual, [b"Processing file " + str(a).encode(), b"Form feeds removed: 2",
                                  b"Processing file " + str(b).encode(),
                                  b"Processing file " + str(c).encode(), b"Form feeds removed: 1"])
        for source, output in [(a, b"A"), (b, b"B\r\n"), (c, b"C")]:
            self.verify(source.with_suffix(".new"), output)
