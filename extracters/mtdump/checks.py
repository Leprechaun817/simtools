import ctypes
from ctypes import wintypes
import gzip
import hashlib
import msvcrt
from pathlib import Path
import re
import runpy
import struct

ROOT = Path(__file__).resolve().parents[2]
SUP = ROOT/"converters/support"
sim = runpy.run_path(str(SUP/"dectape_checks.py"))["run_simulator"]
record = runpy.run_path(str(SUP/"tape_checks.py"))["record"]

class Checks(ConverterTest):
    def test_pierce_sort7(self):
        ref = ROOT.parent/"CS_Printf_Library/artifacts/SimtoolsArchiveReview/references/gt7cvt/adc00249.bcd.gz"
        raw = gzip.decompress(ref.read_bytes())
        self.assertEqual(hashlib.sha256(raw).hexdigest(),
            "de870455f9039812ce0fa433cd1d5b57516d7c5f046d19952aee4415ad30bbe3")
        tape = self.make("sort7.bcd",raw)
        result = self.run_tool("-p",tape).stdout.decode()
        sizes = re.findall(r"record \d+, length = (\d+)", result)
        self.assertEqual((len(sizes),sum(map(int,sizes))),(1718,153823))
        self.assertEqual(result.count("end of tape file"),2)
        self.assertIn("position 153824, end of tape file 2",result)
        console = sim(self,"pdp11","set on\non error exit 1\nset tm enabled\nattach -vrf tm0 P7B sort7.bcd\ndetach tm0\nexit 0\n")
        self.assertIn("1718 records", console)
        self.assertIn("2 tapemarks", console)
        self.verify(tape,raw)

    def test_padded_and_unpadded(self):
        for fmt,pad in [("-S",True),("-e",False)]:
            one = record(b"abc",pad=0x88) if pad else struct.pack("<I",3)+b"abc"+struct.pack("<I",3)
            tape = self.make("a", one+bytes(4)+record(b"xy")+bytes(8))
            out = self.run_tool(fmt,tape).stdout
            for label in [b"Obj 1, position 0, record 1, length = 3",
                          f"Obj 2, position {len(one)}, end of tape file 1".encode(),
                          b"Processing tape file 2", b"end of logical tape"]:
                self.assertIn(label,out)
            other = "-e" if pad else "-s"
            self.run_tool(other,tape,code=1)

    def test_gaps_and_flags(self):
        for opt in ["-s","-e"]:
            gap = b"\xff\xff" + b"\xfe\xff\xff\xff"*2
            tape = self.make("a", record(b"xx")+gap+record(b"ab",error=True)+b"\xff"*4)
            out = self.run_tool(opt,tape,code=1).stdout
            for label in [b"position 10, erase gap, length = 10",b"position 20, record 2",
                          b"Error marker at record 2",b"End of physical tape"]:
                self.assertIn(label,out)

    def test_tpc_lengths_and_eom(self):
        raw = b"\x03\x00abc\x99" + bytes(2) + b"\xff\xff"+b"x"*65535+b"\0"+b"\xff\xff"
        path = self.make("a",raw)
        out = self.run_tool("-C",path).stdout
        self.assertIn(b"position 8, record 1, length = 65535",out)
        self.assertIn(b"End of physical tape",out)
        for short in [b"x", b"\x03\x00abc", b"\xff\xffx"]:
            self.run_tool("-c",self.make("short",short),code=1)

    def test_p7b_conventions(self):
        p = self.make("p",bytes.fromhex("81 22 cf 8f 0f 80"))
        out = self.run_tool("-P",p).stdout
        self.assertIn(b"position 2, record 2, length = 1",out)
        self.assertIn(b"position 3, end of tape file 1",out)
        self.assertIn(b"position 5, record 1, length = 1",out)
        out = self.run_tool("--p7b-legacy",p).stdout
        self.assertIn(b"position 2, end of tape file 1",out)
        self.assertIn(b"position 3, record 1, length = 2",out)
        self.assertNotIn(b"position 5,",out)
        self.run_tool("--p7b-legacy",self.make("s",b"\x80xx"),code=1)
        self.run_tool("-p",self.make("s",b"\x80"+bytes(65536)),code=1)

    def test_four_gib_position(self):
        path = self.work/"sparse.tpc"
        with path.open("wb") as stream:
            returned = wintypes.DWORD()
            handle = wintypes.HANDLE(msvcrt.get_osfhandle(stream.fileno()))
            self.assertTrue(ctypes.windll.kernel32.DeviceIoControl(handle,0x900c4,None,0,None,0,
                            ctypes.byref(returned),None),"cannot mark qualification file sparse")
            for i in range(65536):
                stream.seek(i*65536)
                stream.write(b"\xfe\xff")
            stream.seek(1 << 32)
            stream.write(bytes(4))
        out = self.run_tool("-c",path).stdout
        self.assertIn(b"Obj 65537, position 4294967296, end of tape file 1",out)
        self.assertIn(b"Obj 65538, position 4294967298, end of logical tape",out)

    def test_failures_and_multi_input(self):
        for bad in [b"x",b"\x03\x00\x00\x00xx",record(b"x")[:-1],struct.pack("<I",65537)]:
            self.run_tool(self.make("bad",bad),code=1)
        path = self.make("ok",b"")
        self.assertEqual(self.run_tool(path,path).stdout.count(b"End of physical tape"),2)
        self.assertIn(b"End of physical tape",self.run_tool("missing",path,code=1).stdout)
        for args in [(),("-p",),("-q",path)]:
            self.run_tool(*args,code=1)
