"""Compare both converter directions against physically ordered sector tables."""
from collections import deque
import ctypes
from ctypes import wintypes
import msvcrt
import os
import stat


def options(t, s, b, i, k):
    return ["-T", str(t), "-S", str(s), "-B", str(b), "-i", str(i), "-k", str(k)]


RX26 = [0,13,1,14,2,15,3,16,4,17,5,18,6,19,7,20,8,21,9,22,10,23,11,24,12,25]
RX10 = [0,5,1,6,2,7,3,8,4,9]


class Checks(ConverterTest):
    def compare_layout(self, tracks, order, size, stride, skew, keep=False):
        sectors = len(order)
        logical_tracks, physical_tracks = [], deque()
        for t in range(tracks):
            blocks = []
            for s in range(sectors):
                tag = (t * sectors + s).to_bytes(4, "little")
                blocks.append(tag + bytes((x + 3*s + t) % 256 for x in range(size - 4)))
            logical_tracks.append(b"".join(blocks))
            physical = deque(blocks[s] for s in order)
            physical.rotate((t*skew) % sectors)
            physical_tracks.append(b"".join(physical))
        if not keep:
            physical_tracks.rotate(1)
        logical, physical = b"".join(logical_tracks), b"".join(physical_tracks)
        opts = options(tracks, sectors, size, stride, skew) + (["-0"] if keep else [])
        src = self.make("source disk", logical)
        out = self.make("dest", b"x"*(len(physical)+8))
        self.run_tool(*opts, src.name, out.name)
        self.verify(out, physical)
        self.verify(src, logical)
        # Supply the independently arranged physical image for the inverse check.
        self.make("physical", physical)
        self.run_tool(*opts, "-r", "physical", "restored")
        self.verify(self.work/"restored", logical)

    def test_rx01_and_rx02_single_density(self):
        self.compare_layout(77, RX26, 128, 2, 6)

    def test_rx02_double_density(self):
        self.compare_layout(77, RX26, 256, 2, 6)

    def test_rx50(self):
        self.compare_layout(80, RX10, 512, 2, 2)

    def test_custom_layouts(self):
        self.compare_layout(4, [0,3,2,5,1,4], 128, 4, 2147483647, keep=True)
        self.compare_layout(3, [0,2,4,1,3], 256, 3, 2, keep=True)
        self.compare_layout(1, [0,1,2], 512, 1, 0)

    def test_short_images(self):
        full = bytes(i % 251 for i in range(768))
        for length in (0, 1, 127, 128, 129, 385, 767):
            src = self.make("short", full[:length])
            padded = full[:length].ljust(768, b"\x00")
            for direction in ([], ["-r"]):
                self.run_tool(*options(2,3,128,1,0), *direction, src.name, "out")
                self.verify(self.work/"out", padded[384:] + padded[:384])

    def test_arguments(self):
        src = self.make("-disk", b"")
        opts = options(1, 3, 128, 1, 0)
        self.run_tool(*opts, code=2)
        for argv in ([], opts + ["-r","-r"],
                     options(1,3,64,1,0), options(1,3,129,1,0), options(1,3,1024,1,0),
                     options(1,3,128,3,0), options(0,3,128,1,0),
                     options("1x",3,128,1,0), options(1,3,128,1,"x"),
                     options(1,3,128,1,-1), options(2147483647,2147483647,512,1,0),
                     options("99999999999999999999",3,128,1,0)):
            self.run_tool(*argv, "--", src.name, "out", code=2)
        self.assertFalse((self.work/"out").exists())
        self.run_tool("-T1", "-S3", "-B128", "-i1", "--", src.name, "out")
        self.verify(self.work/"out", bytes(384))

    def test_oversized_and_file_errors(self):
        opts = options(1,3,128,1,0)
        out = self.make("out", b"keep")
        src = self.make("in", bytes(385))
        self.run_tool(*opts, "in", "out", code=1)
        self.verify(out, b"keep")
        # A sparse oversized input exercises Windows 64-bit file measurement.
        with src.open("r+b") as f:
            returned = wintypes.DWORD()
            handle = wintypes.HANDLE(msvcrt.get_osfhandle(f.fileno()))
            self.assertTrue(ctypes.windll.kernel32.DeviceIoControl(
                handle, 0x900c4, None, 0, None, 0, ctypes.byref(returned), None))
            f.truncate(2**32+1)
        self.assertIn(b"4294967297", self.run_tool(*opts,"in","out",code=1).stderr)
        self.verify(out, b"keep")
        self.make("in", b"123")
        os.link(src, self.work/"alias")
        self.run_tool(*opts, "in", "in", code=2)
        self.run_tool(*opts, "in", "alias", code=1)
        self.run_tool(*opts, "in", ".\\IN", code=1)
        self.verify(src, b"123")
        self.run_tool(*opts, "missing", "out", code=1)
        out.chmod(stat.S_IREAD)
        self.run_tool(*opts, "in", "out", code=1)
        self.verify(out, b"keep")
