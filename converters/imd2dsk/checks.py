"""ImageDisk conversion checks, loaded by the serial converter runner."""
import hashlib
import os
from pathlib import Path
import struct


HEADER = b"IMD 1.18: 29/02/2024 12:34:56\r\nImageDisk sample\r\n\x1a"


def track(ids, records, cyl=0, head=0, mode=3, size=0, cmap=b"", hmap=b"", sizes=()):
    flags = head | (128 if cmap else 0) | (64 if hmap else 0)
    return (bytes((mode, cyl, flags, len(ids), size)) + bytes(ids) + cmap + hmap
            + b"".join(struct.pack("<H", s) for s in sizes) + b"".join(records))


def fill(value):
    return bytes((2, value))


class Checks(ConverterTest):
    def test_archived_sage(self):
        original = Path(r"D:\GitHub\simh\SAGE\FILES\cpm68k.imd").read_bytes()
        self.assertEqual(hashlib.sha256(original).hexdigest(),
                         "d42d08341daecbf7476c9b7333039911d269cdee499f5b236cfa11a5c554c1ea")
        # This archive is exactly 160 interleaved 8 x 512-byte uncompressed tracks.
        # Sort its tagged sectors independently of the converter's CHS offset calculation.
        body = original.split(b"\x1a", 1)[1]
        tracks = [body[i:i+4117] for i in range(0, len(body), 4117)]
        self.assertEqual(len(tracks), 160)
        sectors = {}
        for record in tracks:
            mode, cyl, side, count, size = record[:5]
            self.assertEqual((mode, count, size), (4, 8, 2))
            for index, sector_id in enumerate(record[5:13]):
                offset = 13 + 513 * index
                self.assertEqual(record[offset], 1)
                sectors[cyl, side, sector_id] = record[offset+1:offset+513]
        expected = b"".join(sectors[key] for key in sorted(sectors))
        self.assertEqual(hashlib.sha256(expected).hexdigest(),
                         "5738c7722a0dfa95e6438c3df89d20534459d10b1e4983f94d4ac454246bf89e")
        src = self.make("CPM 68K.imd", original)
        out = self.make("converted.dsk", b"previous")
        self.run_tool("-v", src.name, out.name)
        self.verify(out, expected)
        self.verify(src, original)

    def test_sector_records(self):
        raw = bytes(range(128))
        ids = [8, 6, 4, 2, 0, 7, 5, 3, 1]
        records = [bytes([i]) + (raw if i & 1 else bytes([i]) if i else b"") for i in range(9)]
        src = self.make("types.imd", HEADER + track(ids, records))
        out = self.work / "out"
        r = self.run_tool("-v", "-v", "-v", "-v", "-c", "0xE5", src.name, out.name)
        for text in (b"Sector data unavailable", b"Deleted data", b"Sector data with error",
                     b"Deleted data with error", b"0-based", b"Extracting:"):
            self.assertIn(text, r.stderr)
        self.assertIn(b"29/02/2024 12:34:56", r.stdout)
        expected = {sid: raw if kind%2 else bytes([kind or 0xe5])*128
                    for kind, sid in enumerate(ids)}
        self.verify(out, b"".join(expected[i] for i in range(9)))

    def test_maps(self):
        # Physical heads are deliberately presented in descending order.
        raw = (HEADER + track([2,1],[fill(1),fill(2)],head=1,cmap=b"\x01\x00",hmap=b"\x00\x01")
               + track([1,2],[fill(3),fill(4)],cyl=1,head=0,cmap=b"\x00\x01",hmap=b"\x00\x01"))
        src = self.make("map", raw)
        for flags, labels in [((), [3,0,2,0,0,1,0,4]),
                              (("-i",), [0,0,2,1,3,4,0,0]),
                              (("-i","-i"), [0,0,1,2,3,4,0,0])]:
            self.run_tool(*flags, src.name, "out")
            self.verify(self.work/"out", b"".join(bytes([v])*128 for v in labels))

    def test_missing_and_duplicate(self):
        raw = HEADER + track([1,2], [fill(1),fill(2)]) + track([1,1], [fill(3),fill(4)], cyl=1)
        self.make("in", raw)
        for options, filler in [((),0), (("-c","0"),0), (("-c","0377"),255)]:
            r = self.run_tool(*options, "in", "out")
            self.assertIn(b"Duplicate sector", r.stderr)
            self.assertIn(b"Sector not stored", r.stderr)
            self.verify(self.work/"out", b"".join(bytes([v])*128 for v in (1,2,4,filler)))

    def test_head_one_and_sparse_zero_ids(self):
        self.make("head", HEADER + track([1],[fill(33)],head=1))
        self.run_tool("head", "out")
        self.verify(self.work/"out", bytes(128) + bytes([33])*128)
        # One observed zero ID among four tracks still determines an unambiguous base.
        self.make("zero", HEADER + track([0,1],[fill(4),fill(5)])
                  + b"".join(track([1],[fill(c)],cyl=c) for c in (1,2,3)))
        self.run_tool("zero", "out")
        self.verify(self.work/"out", b"".join(bytes([v])*128 for v in (4,5,0,1,0,2,0,3)))

    def test_modes_and_sizes(self):
        for code in range(7):
            size = 128 << code
            self.make("in", HEADER + track([2,1],[fill(4),fill(9)], mode=code%6, size=code)
                      + track([1,2],[fill(6),fill(3)],cyl=1,size=255,sizes=[size,size]))
            self.run_tool("in", "out")
            self.verify(self.work/"out", b"".join(bytes([v])*size for v in (9,4,6,3)))

    def test_invalid_input_preserves_destination(self):
        good = track([1],[fill(42)])
        bad = [b"", b"IMD invalid", HEADER, HEADER + good + b"\0",
               HEADER + good[:-1], HEADER + track([1],[b"\1abc"]),
               HEADER + track([1],[b"\x09"]), HEADER + track([1],[fill(0)],mode=6),
               HEADER + track([1],[fill(0)],head=2), HEADER + track([2],[fill(0)]),
               HEADER + track([1],[fill(0)],cmap=b"\x01"),
               HEADER + track([1],[fill(0)],hmap=b"\x01"),
               HEADER + track([1],[fill(0)],size=7),
               HEADER + track([1,2],[fill(1),fill(2)],size=255,sizes=[128,256]),
               HEADER + bytes([3,0,0,1,255,1,128])]
        out = self.make("existing", b"keep this output")
        for data in bad:
            self.make("in", data)
            self.run_tool("in", out.name, code=1)
            self.verify(out, b"keep this output")

    def test_arguments_and_file_identity(self):
        data = HEADER + track([1],[fill(5)])
        src = self.make("input", data)
        for opts in [[], ["-i","-i","-i"], ["-c","0","-c","2"], ["-c","-1"], ["-c","256"],
                     ["-c",""], ["-c","2x"], ["-c","0x10000000000000000"]]:
            self.run_tool(*opts, *(["input","out"] if opts else []), code=2)
        os.link(src, self.work/"link")
        self.run_tool("input", "input", code=2)
        self.run_tool("input", "link", code=1)
        self.run_tool("input", ".\\INPUT", code=1)
        self.run_tool("absent", "out", code=1)
        self.run_tool("input", "missing/out", code=1)
        self.verify(src, data)
        self.assertFalse((self.work/"out").exists())
        self.make("-i", data)
        self.run_tool("--", "-i", "out")
        self.verify(self.work/"out", bytes([5])*128)
