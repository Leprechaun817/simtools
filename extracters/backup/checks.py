import bz2
import hashlib
import os
from pathlib import Path
import struct
from unittest.mock import patch

REF = Path(__file__).resolve().parents[3] / "CS_Printf_Library/artifacts/SimtoolsArchiveReview/references/backup"
SOF, EOF = 0o40000, 0o400000

def textword(s):
    return sum(c << (29 - 7*i) for i, c in enumerate(s))

def field(tag, text):
    raw = text.encode()
    w = [textword(raw[i:i+5]) for i in range(0, len(raw), 5)]
    return [(tag << 18) | (1+len(w)), *w]

def rec(seq, payload=(), *, name="TEST", ext="DAT", flags=SOF | EOF, bits=7, length=0, dirs=()):
    meta = []
    if flags & SOF:
        fields = field(1, "DSK") + field(32, "1,2") + field(2, name) + field(3, ext)
        for tag, sub in enumerate(dirs, 33):
            fields += field(tag, sub)
        meta = [(1 << 18) | (1+len(fields)), *fields, (2 << 18) | 8, 7, 0, 0, 1, 0, length, bits]
    words = [4, seq, 1, flags << 18, 0, len(payload), len(meta)] + [0]*25 + meta + list(payload)
    return b"".join((w >> 4).to_bytes(4, "big") + bytes([w & 15]) for w in words + [0]*(544-len(words)))

def framed(raw):
    size = struct.pack("<I", len(raw))
    return size + raw + size

def published(name, sha):
    raw = (REF/name).read_bytes()
    assert hashlib.sha256(raw).hexdigest() == sha
    return raw

class Checks(ConverterTest):
    def test_decus_library(self):
        tape = self.make("lib5.tap", bz2.decompress(published("decuslib10-05.tap.bz2",
            "22d67d4fa1a9c2eb395888849674d7600b2a395a54ce19c9b58fa0746b327382")))
        result = self.run_tool("-tvf", tape).stdout.decode().splitlines()
        files = [line for line in result if line.lstrip()[:1].isdigit()]
        self.assertEqual(len(files), 703)
        self.assertIn("dcus:43_50337.01..223.inf", files[0])
        self.assertIn("dcus:43_50337.02..simimp.man", files[1])
        self.run_tool("-xif", tape, "#1", "#2")
        self.verify(self.work/"223.inf", published("223.inf",
            "201c23184514f3bda12f12dd75cbff53cd5573139f224146e595cac7a911ac38"))
        self.verify(self.work/"simimp.man", published("simimp.man",
            "39948ee1007211bb2d326cd328ad56e2be57479965aaed899258f6297a31ea03"))

    def test_restore_published_tree(self):
        tape = self.make("lib5.tap", bz2.decompress(published("decuslib10-05.tap.bz2",
            "22d67d4fa1a9c2eb395888849674d7600b2a395a54ce19c9b58fa0746b327382")))
        root = self.work/"dcus.43_50337"
        def cleanup_tree():
            for sub, name in [("01","223.inf"), ("02","simimp.man")]:
                (root/sub/name).unlink(missing_ok=True)
                if (root/sub).exists(): (root/sub).rmdir()
            if root.exists(): root.rmdir()
        self.addCleanup(cleanup_tree)
        self.run_tool("-xdf",tape,"#2","#1")
        self.verify(root/"01/223.inf",(REF/"223.inf").read_bytes())
        self.verify(root/"02/simimp.man",(REF/"simimp.man").read_bytes())

    def test_tree_and_numbered_selection(self):
        import _winapi
        root = self.work/"dsk.1,2"
        target = self.work/"target"
        target.mkdir()
        self.addCleanup(target.rmdir)
        _winapi.CreateJunction(str(target),str(root))
        self.addCleanup(lambda: root.rmdir() if root.is_junction() else None)
        raw = rec(0,[textword(b"safe")])
        self.run_tool("-xdf","-","*",stdin=raw,code=1)
        self.assertEqual(list(target.iterdir()),[])
        root.rmdir()
        root.write_bytes(b"prior")
        self.run_tool("-xdf","-","*",stdin=raw,code=1)
        self.verify(root,b"prior")
        root.unlink()
        self.run_tool("-xdif","-","#1",stdin=raw+b"short")
        self.verify(self.work/"test.dat",b"safe")
        self.run_tool("-xif","-","*",stdin=raw+b"short",code=1)
        self.addCleanup(lambda: root.rmdir() if root.is_dir() else None)
        self.run_tool("-xdf","-","*",stdin=rec(0,dirs=("..",)),code=1)
        self.assertEqual(list(root.iterdir()),[])

    def test_metadata_lengths(self):
        raw = bytearray(rec(0,[0]))
        def put(offset,w):
            raw[5*offset:5*offset+5] = (w >> 4).to_bytes(4,"big") + bytes([w & 15])
        for at,value in [(6,513),(5,512),(32,1<<18),(33,(1<<18)|127)]:
            raw[:] = rec(0,[0])
            put(at,value)
            self.run_tool("-xif","-","*",stdin=bytes(raw),code=1)
            self.assertFalse((self.work/"test.dat").exists())

    def test_sources_and_selectors(self):
        a = rec(0, [textword(b"A\r\n")])
        b = rec(1, [textword(b"B")], name="OTHER", ext="")
        tape = self.make("raw", a+b)
        self.run_tool("-xf", tape, "test")
        self.verify(self.work/"dsk.1,2..test.dat", b"A\r\n")
        self.assertFalse((self.work/"dsk.1,2..other").exists())
        with patch.dict(os.environ, TAPE=str(tape)):
            self.run_tool("-xi", "*")
        self.verify(self.work/"other", b"B")
        for content in [a+b, framed(a)+framed(b), bytes(4)+framed(a)+framed(b)]:
            self.assertIn(b"other.", self.run_tool("-tmf", "-", stdin=b"1600"+content).stdout)
        self.run_tool("-tcf", tape, code=1)
        self.assertIn(b"l=0, r=4", self.run_tool("-tvvf", tape).stdout)

    def test_word_modes_and_repeated_record(self):
        a = rec(0, [0xFEDCBA987], flags=SOF)
        b = rec(1, [0x1A0D0A00F], flags=EOF)
        tape = self.make("two.tap", framed(a)*2 + framed(b) + bytes(8))
        self.run_tool("-xbif", tape, "*")
        self.verify(self.work/"test.dat", struct.pack("<QQ", 0xFEDCBA987, 0x1A0D0A00F))
        self.run_tool("-x8if", "-", "#1", stdin=rec(0, [0xFF0D0A1AF, 0x800000000], bits=8,length=6))
        self.verify(self.work/"test.dat", bytes.fromhex("ff 0d 0a 1a 80 00"))

    def test_incomplete_member_and_bad_record(self):
        dest = self.make("test.dat", b"prior member")
        incomplete = rec(0, [17], flags=SOF)
        for bad in [framed(incomplete), framed(incomplete) + b"\xa0", framed(incomplete)[:-1],
                    framed(incomplete)[:-4]+bytes(4), incomplete[:-1]]:
            self.run_tool("-xif", "-", "*", stdin=bad, code=1)
            self.verify(dest, b"prior member")
            self.assertEqual(list(self.work.iterdir()), [dest])
        self.run_tool("-tmf", "-", stdin=b"1", code=1)

    def test_output_names_and_input_identity(self):
        for name in ["NUL","BAD/NAME","A:B"]:
            self.run_tool("-xif", "-", "*", stdin=rec(0,name=name), code=1)
        raw = rec(0,[12])
        tape = self.make("test.dat", raw)
        self.run_tool("-xif", tape, "*", code=1)
        self.verify(tape, raw)

    def test_usage(self):
        for args in [(), ("-z",), ("-xf",), ("-xf","none"), ("-tf","missing"),
                     ("-xtf","-"), ("-xif","-","#x")]:
            self.run_tool(*args, code=1)
