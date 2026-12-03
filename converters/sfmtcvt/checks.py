import hashlib
import os
from pathlib import Path
import re
import runpy

support = Path(__file__).resolve().parents[1] / "support"
file_checks = runpy.run_path(str(support / "tape_convert_checks.py"))
external = runpy.run_path(str(support / "prom_checks.py"))["external"]
objcopy = Path(r"C:\gcc-winlibs-x86_64\bin\objcopy.exe")
sim = Path(r"D:\GitHub\simh\BIN\Win32\swtp6800mp-a.exe")
rom_ref = (Path(r"D:\GitHub\CS_Printf_Library\artifacts\SimtoolsArchiveReview") /
           "references/sfmtcvt/swtbugv10.bin")


def srec(kind, address, data=b""):
    width = {"0": 2, "1": 2, "2": 3, "3": 4, "5": 2, "6": 3, "7": 4, "8": 3, "9": 2}[kind]
    fields = bytes([width + len(data) + 1]) + address.to_bytes(width, "big") + data
    return b"S" + kind.encode() + (fields + bytes([~sum(fields) & 255])).hex().upper().encode()


class Checks(ConverterTest):
    def test_motorola_manual_and_gnu_reader(self):
        # M68332BCC/D A-3/A-4. The fourth record's length is misprinted as
        # 13 in the listing. The prose specifies 07, consistent with checksum 92.
        rows = (b"S00600004844521B", b"S1130000285F245F2212226A000424290008237C2A",
                b"S11300100002000800082629001853812341001813", b"S113002041E900084E42234300182342000824A952",
                b"S107003000144ED492", b"S9030000FC")
        expected = bytes.fromhex("285f245f2212226a000424290008237c 00020008000826290018538123410018 "
                                 "41e900084e42234300182342000824a9 00144ed4")
        src = self.make("motorola.s19", b"\r\n".join(rows) + b"\r\n")
        self.run_tool(src)
        external(self, objcopy, "-I", "srec", "-O", "binary", src.name, "gnu.bin")
        self.verify(self.work/"gnu.bin", expected)
        self.verify(src.with_suffix(".bin"), expected)
        src.write_bytes(src.read_bytes().replace(b"S1070030", b"S1130030"))
        self.assertIn(b"byte count", self.run_tool(src, code=1).stderr)
        self.verify(src.with_suffix(".bin"), expected)

    def test_gnu_writer_swtbug_and_simh_eprom(self):
        rom = rom_ref.read_bytes()
        sha = hashlib.sha256(rom).hexdigest()
        self.assertEqual(sha, "5075e27c9fc2c3ae18f7262d93b12286eaaa13a9d2323cc777f3fecb4ebe5a74")
        self.record["reference"] = dict(path=str(rom_ref), sha256=sha)
        src = self.make("swtbug.rom", rom)
        for limit in (13, 64):
            external(self, objcopy, "-I", "binary", "-O", "srec", "--srec-len", limit, src.name, "prom.s19")
            self.run_tool("prom.s19")
            self.verify(self.work/"prom.bin", rom)
        # Generate S2 at chip offsets for an independent GNU reader as well.
        s2 = b"\n".join(srec("2", i, rom[i:i+31]) for i in range(0, len(rom), 31))
        self.make("prom.s28", s2 + b"\n" + srec("8", 0) + b"\n")
        self.run_tool("prom.s28")
        self.verify(self.work/"prom.bin", rom)
        external(self, objcopy, "-I", "srec", "-O", "binary", "prom.s28", "s2-gnu.bin")
        self.verify(self.work/"s2-gnu.bin", rom)

        script = ("set cpu hex\nattach -r bootrom prom.bin\n" +
                  "".join(f"ex -h {addr:x}\n" for addr in range(0xe000, 0xe400)) +
                  "ex -h fffe-ffff\ndep pc e0d0\nstep 1\nex pc\nexit\n")
        self.make("read.ini", script.encode("ascii"))
        txt = external(self, sim, "-q", "read.ini")
        self.assertIn("1024 bytes of ROM image prom.bin loaded", txt)
        self.assertNotIn("%SIM-ERROR", txt)
        values = {int(a, 16): int(v, 16) for a,v in
                  re.findall(r"(?im)^([0-9a-f]{4}):[ \t]+([0-9a-f]{2})\b", txt)}
        self.assertEqual(dict(enumerate(rom, 0xe000)) | {0xfffe: 0xe0, 0xffff: 0xd0}, values)
        self.assertRegex(txt, r"(?m)^PC:\s+E0D3\b")
        self.record["simulatorCheck"] = dict(romBytes=len(rom), resetVector="E0D0", afterOneStep="E0D3")

    def test_original_sixteen_byte_record_and_short_tail(self):
        reference = rom_ref.read_bytes()
        for size in (16, 20):
            rows = [srec("1", i, reference[i:min(i+16,size)]) for i in range(0, size, 16)]
            src = self.make("dump.s19", b"\n".join(rows) + b"\n")
            self.run_tool(src)
            self.verify(src.with_suffix(".bin"), reference[:size])

    def test_lane_order_equal_lengths_and_batch_groups(self):
        for width in (1, 2, 4):
            files, chips = [], []
            for i in range(width * 2):
                data = bytes((17 * i + j) % 256 for j in range(35))
                image = srec("1", 0, data[:16]) + b"\n" + srec("2", 16, data[16:])
                files.append(self.make(f"rom {i}.mot", image))
                chips.append(data)
            self.run_tool(f"-{width}", *files)
            for start in (0, width):
                group = chips[start:start+width]
                expected = bytes(value for word in zip(*reversed(group)) for value in word)
                self.verify(files[start+width-1].with_suffix(".bin"), expected)

    def test_sparse_out_of_order_overlap_zero_length_and_reuse(self):
        records = [srec("0", 0, b"tag"), srec("2", 7, b"\xaf\xbe"), srec("1", 2, b"\x11\x22"),
                   srec("1", 3, b"\x33"), srec("1", 80), srec("5", 4), srec("8", 0x10203)]
        src = self.make("rom.s28", b"\r\n".join(records))
        empty = self.make("empty.s28", srec("1", 0) + b"\n" + srec("6", 1))
        self.run_tool(src, empty)
        self.verify(src.with_suffix(".bin"), b"\0\0\x11\x33\0\0\0\xaf\xbe")
        self.verify(empty.with_suffix(".bin"), b"")
        src.write_bytes(srec("2", 4, b"\x80"))
        self.run_tool(src)
        self.verify(src.with_suffix(".bin"), b"\0"*4 + b"\x80")

    def test_record_sizes_case_and_line_endings(self):
        for kind, limit in (("1", 252), ("2", 251)):
            data = bytes(range(256))
            rows = [srec(kind, 0, data[:limit]), srec(kind, limit, data[limit:])]
            rows = [r[:2] + r[2:].lower() for r in rows]
            for delimiter in (b"\n", b"\r", b"\r\n", b"\0"):
                src = self.make("dump.srec", delimiter.join([b"programmer log", *rows]))
                self.run_tool(src)
                self.verify(src.with_suffix(".bin"), data)

    def test_final_address_and_full_record_span(self):
        for kind in ("1", "2"):
            src = self.make("top.srec", srec(kind, 0x7ffe, b"\xc1\xfe"))
            dest = src.with_suffix(".bin")
            self.run_tool(src)
            expected = bytes(32766) + b"\xc1\xfe"
            self.verify(dest, expected)
            for address, data in ((0x7fff, b"xx"), (0x8000, b"x")):
                src.write_bytes(srec(kind, address, data))
                self.assertIn(b"32 KiB", self.run_tool(src, code=1).stderr)
                self.verify(dest, expected)
        src.write_bytes(srec("2", 0x010001, b"x"))
        self.run_tool(src, code=1)
        self.verify(dest, expected)

    def test_format_rejections_preserve_output(self):
        valid = srec("1", 0, b"\xaa\xbb")
        for bad in (b"", b"S9030000FC", valid[:-2], valid+b"FF", valid[:-2]+b"00",
                    valid[:8]+b"G0"+valid[10:], b"S10200FD", b"S", b"S4FF",
                    srec("3", 0x1234, b"x"), srec("9", 0, b"x"), b"S1"+b"0"*520):
            src = self.make("invalid.s19", bad)
            dest = self.make("invalid.bin", b"prior result")
            self.run_tool(src, code=1)
            self.verify(src, bad)
            self.verify(dest, b"prior result")
            self.assertFalse(any(self.work.glob("*.tmp")))

    def test_group_and_option_errors(self):
        a = self.make("a.srec", srec("1", 0, b"A"))
        b = self.make("b.srec", srec("2", 0, b"BB"))
        for args in ((), ("-1",), ("-3", a), ("-2more", a, b), ("-4", a, b), ("-2", a)):
            self.run_tool(*args, code=1)
        self.run_tool("-2", a, b, code=1)
        self.assertFalse(a.with_suffix(".bin").exists())
        self.assertFalse(b.with_suffix(".bin").exists())
        b.write_bytes(b"broken")
        self.run_tool(a, b, code=1)
        self.verify(a.with_suffix(".bin"), b"A")
        self.assertFalse(b.with_suffix(".bin").exists())

    def test_names_aliases_and_publication(self):
        data = srec("1", 0, b"\x00\x1a\xff")
        file_checks["paths"](self, data, b"\x00\x1a\xff", ".bin", False)
        file_checks["failures"](self, data, ".bin", False)
        first = self.make("first.s19", data)
        second = self.make("last.s19", data)
        dest = second.with_suffix(".bin")
        os.link(first, dest)
        self.run_tool("-2", first, second, code=1)
        self.verify(first, data)
        self.verify(dest, data)
        self.assertFalse(any(self.work.glob("*.tmp")))
