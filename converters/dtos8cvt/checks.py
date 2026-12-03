import gzip
import hashlib
from pathlib import Path
import runpy
import shutil
import struct

support = Path(__file__).resolve().parents[1] / "support"
files = runpy.run_path(str(support / "tape_convert_checks.py"))
reject = runpy.run_path(str(support / "tpc_checks.py"))["reject"]
run_simulator = runpy.run_path(str(support / "dectape_checks.py"))["run_simulator"]

refs = Path(r"D:\GitHub\CS_Printf_Library\artifacts\SimtoolsArchiveReview\references\dtos8cvt")
short_hash = "bc5290715c74cadaad1f7a6e18d62e9b4ff3595c0fa9d7e0e5ee5792eb74ed78"
full_hash = "2cc6963bbaf665379a74c3b498679049436473615c7b030ab43d9fdf47188fd5"

boot = r"""set on
on error goto failed
set cpu 32k
set tti 7b
set tto 7b
set dt disabled
set td enabled
attach -e td0 boot.dt8
set runlimit 35 seconds
send after=10000,delay=10000
expect "." goto directory
boot td0
goto failed
:directory
send "DIR\r"
expect "\n." goto complete
continue
goto failed
:complete
detach td0
echo OS8_DIRECTORY_COMPLETE
exit
:failed
set noon
detach td0
exit 1
"""


class Checks(ConverterTest):
    def test_published_fortran_tape_and_os8_directory(self):
        images = []
        self.record["archives"] = []
        for ext, expected in (("rktu", short_hash), ("tu56", full_hash)):
            path = refs / ("os8-boot-fort." + ext + ".gz")
            data = path.read_bytes()
            raw = gzip.decompress(data)
            self.assertEqual(hashlib.sha256(raw).hexdigest(), expected)
            self.record["archives"].append(dict(path=str(path), sha256=hashlib.sha256(data).hexdigest(),
                                                rawSHA256=expected, rawBytes=len(raw)))
            images.append(raw)
        compact, reference = images
        self.assertEqual((len(compact), len(reference)), (1474 * 256, 1474 * 258))
        source = self.make("fortran.os8", compact)
        self.run_tool(source)
        out = source.with_suffix(".dt8")
        self.verify(out, reference)
        self.verify(source, compact)
        # OS/8 can write its system device while executing DIR. Boot a private copy.
        shutil.copyfile(out, self.work / "boot.dt8")
        log = run_simulator(self, "pdp8", boot)
        self.assertIn("TD0: 12b format", log)
        self.assertIn("OS8_DIRECTORY_COMPLETE", log)
        for entry in ("DIRECT", "ABSLDR", "FOTP", "PAL8"):
            self.assertRegex(log, rf"{entry}\s*\.\s*SV")
        self.verify(out, reference)

    def test_full_blocks_keep_each_word(self):
        # Deliberately include upper container bits and values with unequal byte order.
        blocks = [struct.pack("<128H", *(i * 257 + k for i in range(128))) for k in (0, 0x1122, 0x4455)]
        src = self.make("several.bin", b"".join(blocks))
        self.run_tool(src)
        self.verify(src.with_suffix(".dt8"), b"".join(block + b"\0\0" for block in blocks))

    def test_empty_short_and_block_boundaries(self):
        for words in (0, 1, 2, 127, 128, 129, 255, 256, 257):
            values = [((i + 1) * 79) & 0xffff for i in range(words)]
            src = self.make("edge", struct.pack(f"<{words}H", *values))
            expected = []
            for start in range(0, words, 128):
                part = values[start:start + 128]
                expected.extend(part + [0] * (129 - len(part)))
            self.run_tool(src)
            self.verify(src.with_suffix(".dt8"), struct.pack(f"<{len(expected)}H", *expected))

    def test_incomplete_word_preserves_output(self):
        for length in (1, 3, 255, 257, 513):
            reject(self, b"\xaa" * length, "bad.os8", ".dt8")

    def test_paths_and_batch(self):
        files["paths"](self, b"\x34\x12", b"\x34\x12" + bytes(256), ".dt8")

    def test_input_and_output_failures(self):
        files["failures"](self, b"\x34\x12", ".dt8")
