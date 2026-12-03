from pathlib import Path
import runpy

tape = runpy.run_path(str(Path(__file__).resolve().parents[1] / "support" / "tape_checks.py"))
record, mark = tape["record"], tape["MARK"]


class Checks(ConverterTest):
    def test_default_fixed_binary(self):
        payload = bytes(range(256)) * 41
        source = self.make("binary payload", payload)
        got = self.run_tool(source)
        expected = record(payload[:10240]) + record(payload[10240:].ljust(10240, b"\0")) + 2 * mark
        self.verify(self.make("default.tap", got.stdout), expected)
        self.verify(source, payload)

    def test_per_file_odd_even_and_simh(self):
        self.make("odd", b"A\r\n\x1aB")
        self.make("even", b"\0\xff")
        self.make("unit", b"\n")
        got = self.run_tool("odd:3", "even:2", "unit:1")
        path = self.make("layout.tap", got.stdout)
        self.verify(path, record(b"A\r\n") + record(b"\x1aB\0") + mark + record(b"\0\xff")
                    + mark + record(b"\n") + 2 * mark)
        tape["scan_simh"](self, path, 9, 4, 4)

    def test_reset_default_drive_path_and_empty(self):
        source = self.make("with space", b"X")
        empty = self.make("blank", b"")
        got = self.run_tool(str(source) + ":2", source, empty)
        expected = record(b"X\0") + mark + record(b"X".ljust(10240, b"\0")) + 3 * mark
        self.verify(self.make("absolute.tap", got.stdout), expected)
        self.assertEqual(self.run_tool(str(empty) + ":16777215").stdout, 2 * mark)

    def test_one_letter_file_and_drive_relative_paths(self):
        self.make("x", b"AB")
        self.make("123", b"Z")
        self.assertEqual(self.run_tool("x:2").stdout, record(b"AB") + 2 * mark)
        self.assertEqual(self.run_tool(r"G:.\123:1").stdout, record(b"Z") + 2 * mark)
        self.assertEqual(self.run_tool("G:x").stdout, record(b"AB".ljust(10240, b"\0")) + 2 * mark)

    def test_invalid_sizes_and_input_errors(self):
        self.make("payload", b"a")
        for invalid in ["", "0", "-1", "+3", "3x", "16777216", "99999999999999999999"]:
            result = self.run_tool("payload:" + invalid, code=1)
            self.assertIn(b"block size", result.stderr)
            self.assertEqual(result.stdout, b"")
        self.assertIn(b"10240", self.run_tool(code=1).stderr)
        self.assertEqual(self.run_tool("absent", code=1).stdout, b"")
        self.assertEqual(self.run_tool("payload:1", "absent", code=1).stdout, record(b"a") + mark)
