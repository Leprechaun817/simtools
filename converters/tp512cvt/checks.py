from pathlib import Path
import runpy

support = Path(__file__).resolve().parents[1] / "support"
tape = runpy.run_path(str(support / "tape_checks.py"))
record, mark = tape["record"], tape["MARK"]
files = runpy.run_path(str(support / "tape_convert_checks.py"))

def blocked(data):
    return b"".join(record(data[i:i + 512].ljust(512, b"\0"))
                    for i in range(0, len(data), 512)) + 2 * mark


class Checks(ConverterTest):
    def test_43bsd_standalone_stream(self):
        original = Path(r"D:\GitHub\CS_Printf_Library\artifacts\4.3BSD Distribution\stand.gz")
        data = files["archive"](self, original, "8f5f38d1c141f598bf4fca16277960f463486f5d678e883a7de97af11ab148a2")
        self.assertEqual(len(data), 208 * 512)
        source = self.make("stand.tp", data)
        self.run_tool(source)
        output = self.work / "stand.tap"
        self.verify(output, blocked(data))
        self.verify(source, data)
        tape["scan_simh"](self, output, len(data), 208, 2)

    def test_one_below_at_and_above_block(self):
        pattern = bytes(range(256)) * 5
        for size in (0, 1, 511, 512, 513, 1024, 1025):
            data = pattern[:size]
            source = self.make("input.tp", data)
            got = self.run_tool(source)
            self.assertIn(b"Processing file", got.stdout)
            if size % 512:
                self.assertIn(f"Short block, size = {size % 512}".encode(), got.stdout)
            else:
                self.assertNotIn(b"Short block", got.stdout)
            self.verify(self.work / "input.tap", blocked(data))

    def test_batch_and_name_replacement(self):
        data = b"\0\r\n\x1a\xff"
        files["paths"](self, data, blocked(data), ".tap")

    def test_input_and_output_failures(self):
        files["failures"](self, b"raw data", ".tap")
