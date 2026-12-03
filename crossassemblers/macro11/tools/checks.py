"""Windows qualification for the varrec standard-stream filter."""
from pathlib import Path
import runpy

TOOLS = Path(__file__).resolve().parent
external = runpy.run_path(str(TOOLS.parents[2] / "converters/support/prom_checks.py"))["external"]


def record(payload, pad=0):
    padding = bytes([pad]) if len(payload) % 2 else b""
    return len(payload).to_bytes(2, "little") + payload + padding


class Checks(ConverterTest):
    def check_stream(self, data, expected, diagnostic=None):
        result = self.run_tool(stdin=data, code=0 if diagnostic is None else 1)
        self.verify(self.make("stdout.bin", result.stdout), expected)
        if diagnostic is None:
            self.assertEqual(result.stderr, b"")
        else:
            self.assertIn(diagnostic, result.stderr)

    def test_empty_stream_and_zero_length_records(self):
        self.check_stream(b"", b"")
        self.check_stream(b"\x02\x00OK", b"OK")
        self.check_stream(b"\0\0", b"")
        self.check_stream(bytes.fromhex("00 00 02 00 4f 4b 00 00 00 00"), b"OK")

    def test_binary_payloads_and_all_odd_padding_values(self):
        # One literal one-byte record for every possible payload and pad byte.
        stream = b"".join(bytes([1, 0, i, 255 - i]) for i in range(256))
        tail = b"\r\n\n\r\x1a\0\x80\xff"
        self.check_stream(stream + record(tail), bytes(range(256)) + tail)

    def test_lengths_and_redirected_binary_files(self):
        sizes = (1, 2, 0x1a, 255, 256, 257, 0x0a0d, 32767, 32768, 65534, 65535)
        pattern = bytes(range(256))
        payloads = [(pattern * ((size + 255) // 256))[:size] for size in sizes]
        payloads.append(b"after maximum")
        stream = b"".join(record(data, 0x1a) for data in payloads)
        source = self.make("variable records.bin", stream)
        output = self.work / "flat bytes.bin"
        with source.open("rb") as reader, output.open("wb") as writer:
            result = self.run_tool(stdin=reader, stdout=writer)
        self.assertEqual(result.stderr, b"")
        self.verify(source, stream)
        self.verify(output, b"".join(payloads))

    def test_incomplete_length(self):
        self.check_stream(b"\0", b"", b"incomplete record length")
        self.check_stream(record(b"OK") + b"\xff", b"OK", b"incomplete record length")

    def test_incomplete_payload(self):
        self.check_stream(b"\x01\0", b"", b"incomplete record payload")
        self.check_stream(record(b"OK") + b"\x04\0abc", b"OK", b"incomplete record payload")
        self.check_stream(b"\xff\xffshort", b"", b"incomplete record payload")

    def test_missing_odd_padding(self):
        self.check_stream(b"\x01\0\0", b"", b"missing record padding")
        self.check_stream(record(b"OK") + b"\x03\0abc", b"OK", b"missing record padding")

    def test_input_read_error(self):
        source = self.make("write-only.bin", b"original")
        with source.open("ab") as writer:
            self.check_stream(writer, b"", b"input error")
        self.verify(source, b"original")

    def test_output_write_error(self):
        output = self.make("read-only.bin", b"original")
        for payload in (b"OK", b"x" * 65535):
            with output.open("rb") as reader:
                result = self.run_tool(stdin=record(payload), stdout=reader, code=1)
            self.assertIn(b"output error", result.stderr)
            self.verify(output, b"original")

    def test_macro11_rsx_object(self):
        self.make("sample.mac", b"\t.title VARREC\n\t.asect\n\t.byte 0,12,15,32,200,377,1\n\t.end\n")
        assembler = TOOLS.parent / "macro11.exe"
        for fmt in ("rsx", "rt11"):
            external(self, assembler, "-" + fmt, "-o", fmt + ".obj", "sample.mac")

        # GSD, ENDGSD, location relocation, seven text bytes, and ENDMOD.
        contents = [
            bytes.fromhex("01 00 ba 89 4b 71 00 00 00 00 01 af 94 0f 44 05 07 00 "
                          "00 00 00 00 20 05 00 00 01 af 94 0f 08 03 01 00"),
            bytes.fromhex("02 00"),
            bytes.fromhex("04 00 07 00 01 af 94 0f 00 00"),
            bytes.fromhex("03 00 00 00 00 0a 0d 1a 80 ff 01"),
            bytes.fromhex("06 00"),
        ]
        # The independently framed RT-11 object checks the reference payloads
        # with a length (including its header) and an 8-bit checksum per record.
        rt11 = bytearray()
        for data in contents:
            framed = b"\x01\x00" + (len(data) + 4).to_bytes(2, "little") + data
            rt11.extend(framed)
            rt11.append(-sum(framed) & 255)
        self.verify(self.work / "rt11.obj", rt11)
        self.check_stream((self.work / "rsx.obj").read_bytes(), b"".join(contents))
