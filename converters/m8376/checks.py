import hashlib
import json
import os
from pathlib import Path
import re
import runpy
import stat
import struct
import tempfile

support = Path(__file__).resolve().parents[1] / "support"
external = runpy.run_path(str(support / "prom_checks.py"))["external"]
repo = support.parents[1]
sfmtcvt = repo / "converters/sfmtcvt/sfmtcvt.exe"
vax = Path(r"D:\GitHub\simh\BIN\Win32\vax780.exe")

# Each pair supplies the low and high nibbles of one byte on the original host.
pairs = [(60, 58), (74, 73), (90, 89), (106, 105)]


def name(socket):
    return f"m8376e{socket:03}.bin"


def reference_image():
    return struct.pack("<1024I", *(0x805a3c17 ^ (i*0x9e3779b1 & 0xffffffff) for i in range(1024)))


def chips(image):
    streams = {}
    for offset, (low, high) in enumerate(pairs):
        octets = image[offset::4]
        streams[low] = bytes(x & 15 for x in octets)
        streams[high] = bytes(x >> 4 for x in octets)
    return streams


def srecord_file(data, width):
    lines = []
    for i in range(0, len(data), 31):
        fields = i.to_bytes(width, "big") + data[i:i+31]
        fields = bytes([len(fields)+1]) + fields
        lines.append(b"S" + str(width-1).encode() + (fields + bytes([~sum(fields)&255])).hex().upper().encode())
    return b"\r\n".join(lines) + b"\r\n"


class Checks(ConverterTest):
    def populate(self, directory, image, upper=0, tail=b""):
        values = {}
        for socket, data in chips(image).items():
            path = directory / name(socket)
            values[path] = bytes(x | upper for x in data) + tail
            path.write_bytes(values[path])
        return values

    def test_original_packing_high_nibbles_and_surplus_bytes(self):
        want = reference_image()
        self.assertEqual(hashlib.sha256(want).hexdigest(),
                         "186a0602e29e15ceb3055176e511b003ff8f080b02d28a329e1bbd8c7901e287")
        for upper, extra in ((0, b""), (0xa0, b"surplus"), (0xf0, bytes(range(256))*4)):
            originals = self.populate(self.work, want, upper, extra)
            self.run_tool(".")
            self.verify(self.work/"prom.bin", want)
            for path, data in originals.items():
                self.verify(path, data)

    def test_socket_and_bit_order(self):
        # Drive one physical socket at a time, cycling through each of its four bits.
        for byte, (low, high) in enumerate(pairs):
            for socket, scale in ((low, 1), (high, 16)):
                originals = self.populate(self.work, bytes(4096))
                data = bytes(1 << (i % 4) for i in range(1024))
                (self.work/name(socket)).write_bytes(data)
                expected = bytearray(4096)
                expected[byte::4] = bytes(v*scale for v in data)
                self.run_tool(".", "socket.bin")
                self.verify(self.work/"socket.bin", expected)
                self.assertEqual(len(originals), 8)

    def test_zeros_ones_and_binary_control_bytes(self):
        for pattern in (b"\0", b"\xff", b"\x0a\x0d\x1a\x80", b"\x10\x32\x54\x76"):
            want = pattern*(4096//len(pattern))
            self.populate(self.work, want)
            self.run_tool(".", "packed.bin")
            self.verify(self.work/"packed.bin", want)

    def test_input_directory_and_output_names(self):
        want = reference_image()
        with tempfile.TemporaryDirectory(dir=self.work, prefix="kit with spaces.") as tmp:
            directory = Path(tmp)
            self.populate(directory, want)
            self.run_tool(directory)
            self.verify(directory/"prom.bin", want)
            self.run_tool(str(directory) + "\\", "file with spaces.rom")
            self.verify(self.work/"file with spaces.rom", want)
            self.assertFalse((self.work/"prom.bin").exists())
        long_name = Path("\\\\?\\" + str(self.work/("r"*229 + ".bin")))
        self.populate(self.work, want)
        self.run_tool(self.work, long_name)
        self.verify(long_name, want)

    def test_missing_and_short_dumps_each_socket(self):
        expected = reference_image()
        originals = self.populate(self.work, expected)
        dest = self.make("prom.bin", b"previous image")
        for i, (src, data) in enumerate(originals.items()):
            src.unlink()
            self.assertIn(src.name.encode(), self.run_tool(".", code=1).stderr)
            self.verify(dest, b"previous image")
            size = (0, 1, 513, 1023)[i % 4]
            src.write_bytes(data[:size])
            result = self.run_tool(".", code=1)
            self.assertIn(src.name.encode(), result.stderr)
            self.assertIn(f"read {size}".encode(), result.stderr)
            self.verify(dest, b"previous image")
            src.write_bytes(data)
        dest.unlink()
        src.unlink()
        self.run_tool(".", code=1)
        self.assertFalse(dest.exists())
        self.assertFalse(any(self.work.glob("*.tmp")))

    def test_paths_and_failed_replacement(self):
        originals = self.populate(self.work, reference_image())
        for src, data in originals.items():
            self.run_tool(".", src, code=1)
            self.verify(src, data)
        target = self.work/"alias.bin"
        last = self.work/name(105)
        os.link(last, target)
        self.run_tool(".", target, code=1)
        self.verify(last, originals[last])
        self.verify(target, originals[last])
        target.unlink()
        self.make("existing.bin", b"previous").chmod(stat.S_IREAD)
        self.run_tool(".", "existing.bin", code=1)
        self.verify(self.work/"existing.bin", b"previous")
        for target_name in ("NUL", r"missing\file.bin", str(self.work)):
            self.run_tool(".", target_name, code=1)
        self.assertFalse(any(self.work.glob("*.tmp")))

    def test_sfmtcvt_interchange_and_both_vax_roms(self):
        proof = json.loads((repo/"bld/winlibs-x64/sfmtcvt/qualification.json").read_text())
        self.assertEqual(proof["status"], "passed")
        current = hashlib.sha256(sfmtcvt.read_bytes()).hexdigest()
        qualified, = (entry for entry in proof["copies"] if entry["role"] == "utility")
        self.assertEqual(current, qualified["executable"]["sha256"].lower())
        image = reference_image()
        banks = [image, bytes(v ^ 255 for v in image)]
        for bank, data in enumerate(banks):
            sources = []
            for index, (socket, lane) in enumerate(chips(data).items()):
                source = self.make(Path(name(socket)).with_suffix(".srec").name, srecord_file(lane, 2+index%2))
                sources.append(source.name)
            external(self, sfmtcvt, "-1", *sources)
            for socket, lane in chips(data).items():
                self.verify(self.work/name(socket), lane)
            self.run_tool(".", f"bank{bank}.bin")
            self.verify(self.work/f"bank{bank}.bin", data)
        script = ("set on\non error exit 1\nset cpu 32m\nload -r bank0.bin\nload -s bank1.bin\n"
                  "echo bank-zero\nex mctl0 rom[0:1023]\necho bank-one\nex mctl1 rom[0:1023]\nexit\n")
        self.make("read.ini", script.encode("ascii"))
        txt = external(self, vax, "-q", "read.ini")
        self.assertNotIn("%SIM-ERROR", txt)
        before, after = txt.split("bank-one")
        for chunk, expected in zip((before.split("bank-zero")[1], after), banks):
            values = [(int(i), int(x, 16)) for i, x in
                      re.findall(r"(?im)^ROM\[(\d+)\]:[ \t]+([0-9a-f]+)\b", chunk)]
            self.assertEqual(values, list(enumerate(struct.unpack("<1024I", expected))))
        self.record["simulatorCheck"] = dict(script=script, wordsPerController=1024, controllers=["MCTL0","MCTL1"])

    def test_usage_and_help(self):
        for flag in ("-h", "--help"):
            help_result = self.run_tool(flag)
            self.assertIn(b"input-directory", help_result.stdout)
            self.assertIn(rb"C:\temp\m8376 -> C:\prom.bin", help_result.stdout)
        for args in (("-x",), ("",), (".", ""), (".", "a", "b"), ("missing inputs",)):
            self.run_tool(*args, code=1)
        self.assertFalse((self.work/"prom.bin").exists())
