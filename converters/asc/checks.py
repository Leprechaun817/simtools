from pathlib import Path
import runpy

shared = runpy.run_path(str(Path(__file__).resolve().parents[1] / "support/text_checks.py"),
                        init_globals={"ConverterTest": ConverterTest})
TextChecks, REPO = shared["TextChecks"], shared["REPO"]

import hashlib
import itertools


class Checks(TextChecks):
    sample = b"A\rB\xff"
    converted = b"A\r\nB"

    def test_original_manual_all_endings(self):
        manual = (REPO / "converters/asc/asc.txt").read_bytes()
        hashes = ["73c684898ad84678d135272446f5b0dea3596540df17ea500cec3f7cfa379777",
                  "324635214867e791e9562aaa33b72a5b2b3eb82e9bcd43f1058d84ce4a12a3bc",
                  "243e3e0e22ec10eb921b86e3d0a2c7939639793b15a1a500981b400224b300ba"]
        self.assertEqual(hashlib.sha256(manual).hexdigest(), hashes[0])
        for flag, sep, digest in zip(("-w", "-u", "-m"), (b"\r\n", b"\n", b"\r"), hashes):
            expected = manual.replace(b"\r\n", sep)
            self.assertEqual(hashlib.sha256(expected).hexdigest(), digest)
            self.convert(manual, expected, flag)
            self.convert(expected, manual)

    def test_all_byte_values_and_switch_case(self):
        data = bytes(range(256))
        seven_bit = bytes(i & 127 for i in data if (i & 127) not in (0, 127))
        for flag, ending in [("-M", b"\r"), ("-U", b"\n"), ("-W", b"\r\n")]:
            expected = seven_bit.replace(b"\r", b"\n").replace(b"\n", ending)
            self.convert(data, expected, flag)

    def test_cr_lf_transitions_and_filtered_padding(self):
        # Separators isolate every word of length 0..4 over CR, LF and ignored padding.
        words = [b"".join(p) for n in range(5)
                 for p in itertools.product((b"\r", b"\n", b"\x80", b"\xff"), repeat=n)]
        data = b"x".join(words) + b"x\r\xff"
        payload = data.replace(b"\x80", b"").replace(b"\xff", b"")
        logical = payload.replace(b"\r\n", b"\n").replace(b"\r", b"\n")
        self.convert(data, logical.replace(b"\n", b"\r\n"))
        self.convert(data, logical, "-unix")
        self.convert(data, logical.replace(b"\n", b"\r"), "-m")

    def test_empty_unterminated_and_dos_eof(self):
        for data, expected in [(b"", b""), (b"\0\x80\x7f\xff", b""),
                               (b"\xc1\x1aB", b"A\x1aB"), (b"X\n\r", b"X\r\n\r\n"),
                               (b"\r\x80\n", b"\r\n"), (b"A" * 80000, b"A" * 80000)]:
            self.convert(data, expected)

    def test_invalid_option_and_missing_operand(self):
        for flags in [("-",), ("-x",), ("-m",), ("-u",), ("-w",)]:
            self.assertTrue(self.run_tool(*flags, code=1).stderr)
