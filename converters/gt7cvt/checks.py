import hashlib
from pathlib import Path
import re
import runpy

support = Path(__file__).resolve().parents[1] / "support"
tape = runpy.run_path(str(support / "tape_checks.py"))
files = runpy.run_path(str(support / "tape_convert_checks.py"))
reject = runpy.run_path(str(support / "tpc_checks.py"))["reject"]
record, mark = tape["record"], tape["MARK"]


class Checks(ConverterTest):
    def test_connecticut_1401_sort7_and_simh(self):
        archive = (Path(r"D:\GitHub\CS_Printf_Library\artifacts\SimtoolsArchiveReview") /
                   "references/gt7cvt/adc00249.bcd.gz")
        data = files["archive"](self, archive, "d0a97d183e612dae16826d34359a479be72439558b25ba1527b8aed08cf9b4b9")
        self.assertEqual(hashlib.sha256(data).hexdigest(),
                         "de870455f9039812ce0fa433cd1d5b57516d7c5f046d19952aee4415ad30bbe3")
        chunks = re.findall(rb"[\x80-\xff][\x00-\x7f]*", data)
        self.assertEqual(b"".join(chunks), data)
        chars = bytes(i % 64 for i in range(256))
        payloads = [chunk.translate(chars) for chunk in chunks]
        wanted = b"".join(mark if p in (b"\x0f", b"\x0f\x0f") else record(p) for p in payloads) + mark
        self.assertEqual(hashlib.sha256(wanted).hexdigest(),
                         "19be42c690e0056a8f7cef5c26c14fa52865ec06d39565fd3ddd3231681f13d5")
        source = self.make("adc00249.bcd", data)
        self.run_tool(source)
        out = source.with_suffix(".tap")
        self.verify(out, wanted)
        self.verify(source, data)
        tape["scan_simh"](self, out, 153823, 1718, 3)

    def test_parity_and_all_six_bit_values(self):
        chars = bytes(range(64))
        even = bytes(v | ((v.bit_count() % 2) << 6) for v in chars)
        odd = bytes(v ^ 0x40 for v in even)
        data = b"\x80" + even[1:] + b"\xc0" + odd[1:] + b"\x41\x22"
        src = self.make("parity.gt7", data)
        self.run_tool(src)
        self.verify(src.with_suffix(".tap"), record(chars) + record(chars + b"\x01\x22") + mark)

    def test_marks_and_mark_lookalikes(self):
        for raw, wanted in [
            (b"", mark), (b"\x8f", 2 * mark), (b"\xcf\x4f", 2 * mark),
            (b"\x8f\x8f", 3 * mark), (b"\xcf\x0f\x4f", record(b"\x0f" * 3) + mark),
            (b"\x8f\x01", record(b"\x0f\x01") + mark), (b"\x81\x0f", record(b"\x01\x0f") + mark),
            (b"\x8f\x82\x8f\x4f\x83", mark + record(b"\x02") + mark + record(b"\x03") + mark),
        ]:
            src = self.make("marks.gt7", raw)
            self.run_tool(src)
            self.verify(src.with_suffix(".tap"), wanted)

    def test_first_final_and_odd_record_padding(self):
        for raw, wanted in [(b"\x01\x02\xc3", record(b"\x01\x02") + record(b"\x03")),
                            (b"\x81\x11\x22\x33\x84", record(b"\x01\x11\x22\x33") + record(b"\x04")),
                            (b"\x80", record(b"\x00")), (b"\xc1\x00\x7f", record(b"\x01\x00\x3f"))]:
            src = self.make("edges.gt7", raw)
            self.run_tool(src)
            self.verify(src.with_suffix(".tap"), wanted + mark)

    def test_record_capacity(self):
        full = bytes(range(64)) * 1024
        for payload in (full[:-1], full):
            source = self.make("large.gt7", b"\x80" + payload[1:] + b"\x8f")
            self.run_tool(source)
            self.verify(source.with_suffix(".tap"), record(payload) + 2 * mark)
        # Formatting limit is per record, independent of preceding records or physical EOF.
        for end in (b"", b"\x8f"):
            reject(self, b"\xc1\x80" + full + end, "over.gt7", ".tap")

    def test_paths_and_batch(self):
        files["paths"](self, b"\xc1\x02\x43", record(b"\x01\x02\x03") + mark, ".tap")

    def test_input_and_output_failures(self):
        files["failures"](self, b"\x81", ".tap")
