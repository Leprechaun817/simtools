import hashlib
import io
import tarfile
from pathlib import Path
import runpy

support = Path(__file__).resolve().parents[1] / "support"
tape = runpy.run_path(str(support / "tape_checks.py"))
record, mark = tape["record"], tape["MARK"]
files = runpy.run_path(str(support / "tape_convert_checks.py"))

class Checks(ConverterTest):
    def test_43bsd_vfont_archive(self):
        original = Path(r"D:\GitHub\CS_Printf_Library\artifacts\4.3BSD Distribution\vfont.tar.gz")
        data = files["archive"](self, original, "ae56bc515efcab409cf39d11ef84e270e5e6c3d701c2728172290d2d42c93745")
        source = self.make("vfont.tar", data)
        self.run_tool(source)
        output = self.work / "vfont.tar.tap"
        chunks = [data[i:i + 8192] for i in range(0, len(data), 8192)]
        self.verify(output, b"".join(map(record, chunks)) + 2 * mark)
        self.verify(source, data)
        raw = output.read_bytes()
        recovered = b"".join(raw[i + 4:i + 4 + len(chunk)]
                             for i, chunk in zip(range(0, len(raw), 8200), chunks))
        with tarfile.open(fileobj=io.BytesIO(recovered)) as archive:
            self.assertEqual(len(archive.getmembers()), 468)
            font = archive.extractfile("./B.10").read()
            self.assertEqual(len(font), 7385)
            self.assertEqual(hashlib.sha256(font).hexdigest(),
                             "47c4e7e5031702f88001114021c228c552d84e495e3b8e079ab0a02db92059ce")

    def test_odd_records_and_partial_last(self):
        data = bytes(range(12)) + b"\x1a"
        src = self.make("data", data)
        self.run_tool("--blocksize", "5", src)
        output = self.work / "data.tap"
        self.verify(output, record(data[:5]) + record(data[5:10]) + record(data[10:]) + 2 * mark)
        tape["scan_simh"](self, output, 13, 3, 2)

    def test_block_limits_and_empty(self):
        src = self.make("test", b"")
        self.run_tool("-b", 1, src)
        out = self.work / "test.tap"
        self.verify(out, 2 * mark)
        src.write_bytes(b"\x00\xff")
        self.run_tool("-b", 1, src)
        self.verify(out, record(b"\x00") + record(b"\xff") + 2 * mark)
        self.run_tool("-b", 16777215, src)
        self.verify(out, record(src.read_bytes()) + 2 * mark)

    def test_invalid_block_size(self):
        self.make("data", b"abc")
        for size in ["0", "-2", "", "3xx", "+3", " 2", "16777216", "999999999999999999999"]:
            self.run_tool("-b", size, "data", code=1)
        self.run_tool("-b", code=1)
        self.run_tool("--blocksize", "512", code=1)
        self.assertFalse((self.work / "data.tap").exists())

    def test_names_replacement_and_batch(self):
        files["paths"](self, b"A\r\n\x1a", record(b"A\r\n\x1a") + 2 * mark, ".tap", True)

    def test_io_failures(self):
        files["failures"](self, b"A", ".tap", True)
