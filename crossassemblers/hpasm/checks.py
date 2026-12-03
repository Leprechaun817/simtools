from pathlib import Path
import re
import runpy

external = runpy.run_path(str(Path(__file__).resolve().parents[2] /
                              "converters/support/prom_checks.py"))["external"]
SIMH = Path(__file__).resolve().parents[3] / "simh/BIN/Win32"

import os
import struct


def block(address, words):
    return bytes((len(words), 0)) + struct.pack(">" + "H" * (len(words) + 2), address,
                                                *words, (address + sum(words)) & 0xffff)


class Checks(ConverterTest):
    def test_program_and_processor(self):
        self.make("add.asm", b"      ORG 100B\nSTART LDA FIRST\n      ADA NEXT\n      STA SUM\n"
                             b"      HLT 0\nFIRST DEC 7\nNEXT  OCT 11\nSUM   BSS 1\n      END\n")
        self.run_tool("add.asm")
        words = [0o60104, 0o40105, 0o70106, 0o102000, 7, 9]
        self.verify(self.work / "add.bin", block(0o100, words) + bytes(20))
        self.assertIn("0 ERRORS", (self.work / "add.lst").read_text())
        script = self.make("check.ini", b"set cpu 2100\nattach -r ptr add.bin\nboot ptr\n"
                                        b"ex 100-105\ngo 100\nex 106\nquit\n")
        out = external(self, SIMH / "hp2100.exe", script)
        for address, word in enumerate(words + [16], 0o100):
            self.assertRegex(out, rf"(?m)^0*{address:o}:\s+0*{word:o}\b")

    def test_blocks_and_origins(self):
        self.make("block.a", b"      ORG 1234B\n      REP 28\n      OCT 177777\n"
                             b"      ORG 2000B\n      ASC 2,ABC\n      DEF 7,I\n")
        self.run_tool("block.a")
        expected = block(0o1234, [65535]*27) + block(0o1267, [65535])
        expected += block(0o2000, [0x4142, 0x4320, 0x8007])
        self.verify(self.work / "block.bin", expected + bytes(20))

    def test_flags_multiple_files_and_forward_label(self):
        self.make("first part", b"      ABS HERE\n      IFN\n      DEC 2\n      XIF\n"
                                b"      IFZ\n      DEC 3\n      XIF\n")
        self.make("last.a", b"HERE  DEC -1\n")
        for opts, data in [((), []), (("-n",), [2]), (("-z",), [3]), (("-z","-n"), [2,3])]:
            self.run_tool(*opts, "first part", "last.a")
            self.verify(self.work / "first part.bin", block(0,[len(data)+1,*data,65535]) + bytes(20))

    def test_errors_and_old_binary(self):
        self.make("bad.asm", b"      JUNK\n      LDA NOSYM\n")
        self.make("bad.bin", b"previous")
        self.run_tool("bad.asm", code=1)
        listing = (self.work / "bad.lst").read_text()
        for msg in ["Unknown instruction", "Undefined symbol"]:
            self.assertIn(msg, listing)
        self.verify(self.work / "bad.bin", b"previous")
        self.run_tool("bad.asm", "missing", code=1)
        self.run_tool(code=1)

    def test_filename_collision_and_long_line(self):
        original = b"      OCT 123\n"
        self.make("same.bin", original)
        self.run_tool("same.bin", code=1)
        self.verify(self.work / "same.bin", original)
        src = self.make("alias.asm", original)
        os.link(src, self.work / "alias.lst")
        self.run_tool("alias.asm", code=1)
        self.verify(src, original)
        self.make("wide.asm", b"*" + b"x"*79 + b"\n")
        self.run_tool("wide.asm", code=1)
        self.assertIn("79 columns", (self.work / "wide.lst").read_text())
