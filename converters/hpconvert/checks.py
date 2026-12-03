"""HP word order, two-platter track layout and in-place replacement checks."""
from pathlib import Path
import stat
import struct
import tempfile


TRACK = 48 * 256
CYLINDERS = 411
MPE = b"SYSTEM D"
RTE = bytes.fromhex("67 6d 06 c0 77 6b 0b 40")


def swap(data):
    result = bytearray(data)
    paired = len(data) - len(data) % 2
    result[0:paired:2], result[1:paired:2] = data[1:paired:2], data[0:paired:2]
    return bytes(result)


class Checks(ConverterTest):
    def compare_drive(self, heads, signature):
        # Name every track by cylinder and head and every sector by its number.
        # The independent model concatenates complete tracks in the target order.
        body = bytes(range(248))
        tracks = {}
        for cyl in range(CYLINDERS):
            for head in range(heads):
                sectors = [struct.pack(">4H", cyl, head, sector, 0x0d1a) + body for sector in range(48)]
                tracks[cyl,head] = b"".join(sectors)
        tracks[0,0] = signature + tracks[0,0][8:]
        by_cylinder = list(tracks)
        by_platter = [key for key in by_cylinder if key[1] < 2] + [key for key in by_cylinder if key[1] >= 2]
        hpdrive = b"".join(tracks[key] for key in by_cylinder)
        simh = swap(b"".join(tracks[key] for key in by_platter))
        disk = self.make("drive image.dsk", hpdrive)
        r = self.run_tool(disk.name)
        self.assertIn(b"HPDrive disc image to SIMH", r.stdout)
        self.verify(disk, simh)
        r = self.run_tool(disk.name)
        self.assertIn(b"SIMH disc image to HPDrive", r.stdout)
        self.verify(disk, hpdrive)
        self.assertEqual(list(self.work.iterdir()), [disk])

    def test_7905_mpe(self):
        self.compare_drive(3, MPE)

    def test_7905_rte_signature(self):
        self.compare_drive(3, RTE)

    def test_7906_mpe(self):
        self.compare_drive(4, MPE)

    def test_7906_rte(self):
        self.compare_drive(4, RTE)

    def test_generic_boundaries(self):
        unit = 2*TRACK
        for length in (0,1,2,3,unit-1,unit,unit+1,2*unit+1):
            data = (bytes(range(256))*((length+255)//256))[:length]
            disk = self.make("word pairs", data)
            self.assertIn(b"Converting disc image.", self.run_tool(disk.name).stdout)
            self.verify(disk, swap(data))
            self.run_tool(disk.name)
            self.verify(disk, data)
        disk = self.make("generic", MPE + b"\xff")
        self.run_tool(disk.name)
        self.verify(disk, swap(MPE+b"\xff"))

    def test_unknown_signatures(self):
        for heads, prefix in ((3, MPE[:4]+b"miss"), (4, swap(RTE[:6]+b"xx"))):
            data = prefix + bytes(CYLINDERS*heads*TRACK - 8)
            disk = self.make("unknown", data)
            r = self.run_tool(disk.name, code=1)
            self.assertIn(b"signature not recognized", r.stderr)
            self.verify(disk, data)
            self.assertEqual(list(self.work.iterdir()), [disk])

    def test_replacement_refused(self):
        with tempfile.TemporaryDirectory(dir=self.work) as subdir:
            folder = Path(subdir)
            self.assertEqual(folder.resolve().parent, self.work)
            disk = folder/"locked image.dsk"
            data = b"\x01\x02" * (TRACK+1)
            disk.write_bytes(data)
            # The other Windows read handle allows conversion, but denies delete sharing.
            with disk.open("rb"):
                r = self.run_tool(disk.relative_to(self.work), code=1)
                self.assertIn(b"Cannot replace original file", r.stderr)
            self.verify(disk, data)
            self.assertEqual(list(folder.iterdir()), [disk])
            self.run_tool(disk.relative_to(self.work))
            self.verify(disk, swap(data))
            self.assertEqual(list(folder.iterdir()), [disk])
            self.assertEqual(list(self.work.iterdir()), [folder])

    def test_arguments_and_readonly(self):
        self.assertIn(b"Usage:", self.run_tool(code=1).stdout)
        self.run_tool("one", "two", code=1)
        self.run_tool("absent", code=1)
        disk = self.make("readonly", b"\x12\x34")
        disk.chmod(stat.S_IREAD)
        self.run_tool(disk.name, code=1)
        self.verify(disk, b"\x12\x34")
        self.assertEqual(list(self.work.iterdir()), [disk])
