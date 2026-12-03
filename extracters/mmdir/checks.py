import gzip
import hashlib
from pathlib import Path
import re
import struct

REF = Path(__file__).resolve().parents[3]/"CS_Printf_Library/artifacts/SimtoolsArchiveReview/references/mmdir"
def rec(payload, *, pad=True, flag=False):
    n = struct.pack("<I", len(payload) | (0x80000000 if flag else 0))
    return n + payload + (b"\x99" if pad and len(payload)%2 else b"") + n

def header():
    return b"00712304" + b"PROCESSOR " + bytes.fromhex("123456fedcba") + b"X.2" + bytes([0xab]) + b"09" + b"ABCDEFGHIJKLMNOPQRSTUV"

class Checks(ConverterTest):
    def archive(self,name,archive_hash,text_hash,count,last,args):
        archived = (REF/(name+".tap.gz")).read_bytes()
        desc = (REF/(name+".txt")).read_bytes()
        self.assertEqual(hashlib.sha256(archived).hexdigest(), archive_hash)
        self.assertEqual(hashlib.sha256(desc).hexdigest(), text_hash)
        image = gzip.decompress(archived)
        path = self.make("diags.tap", image)
        out = self.run_tool(*args,path).stdout.decode("ascii").splitlines()
        rows = [line for line in out if re.match(r"^\s*\d+ \d{3} 06-",line)]
        self.assertEqual(len(rows),count)
        self.assertEqual([int(line.split()[0]) for line in rows],list(range(1,count+1)))
        self.assertIn(last,rows[-1])
        self.assertIn("REMOTE PRINTER TEST",desc.decode("ascii"))
        self.assertTrue(any("REMOTE PRINTER TEST" in row for row in rows))
        self.verify(path,image)
        return rows

    def test_october_1984(self):
        rows = self.archive("06-270M77R09_MMD10-84",
            "e551806b4f6d28a5849c2a7281ab8968213abe5a3e524631694349a092a7d02d",
            "f8108c235353de0f54203b86eb234c0c1ff28a569bfd45f64630146946a8fcb2",96,"8KB LSU IMAGE",[])
        self.assertIn("LOW LOADER/EXEC    06-270R04.7",rows[0])
        self.assertIn("3200 PROCESSOR TEST 1",rows[1])

    def test_unpadded_archival_capture(self):
        rows = self.archive("06-250M37R07_MMD_rdErrs",
            "55fc56923be18683d5fb541d0a410a58199da38dc1165477259323720ddeda7b",
            "b52748881537a70b1fe5d12abba3c6ee26b415530edb79e4ed3c5897d61fd422",133,"REMOTE PRINTER TEST",["-e11"])
        self.assertIn("16 BIT MMD LOADER  *06-250R07*",rows[0])
        out = self.run_tool(self.work/"diags.tap",code=1)
        self.assertIn(b"file 52 record 8",out.stderr)

    def test_headers_and_marks(self):
        for padded in [True,False]:
            gap = b"\xfe\xff\xff\xff"
            tape = rec(b"boot!",pad=padded)+bytes(4)+gap+rec(header())+rec(b"odd",pad=padded)+bytes(8)
            path = self.make("test.tap",tape)
            result = self.run_tool(*([] if padded else ["-e11"]),path)
            self.assertIn(b"007 06-123F0AR04.2 09  PROCESSOR ABCDEFGHIJKLMNOPQRSTUV  123456 FEDCBA B",result.stdout)
            self.assertIn(b"End of logical tape",result.stdout)

    def test_capacity_and_errors(self):
        for tape in [rec(b"x"*65536),b"\xff"*4,b""]:
            self.assertIn(b"End of physical tape",self.run_tool(self.make("a",tape)).stdout)
        for tape in [b"a",struct.pack("<I",65537),rec(b"ABC")[:-1],bytes(4)+rec(b"x")]:
            self.run_tool(self.make("a",tape),code=1)
        self.assertIn(b"Error marker at record 1",self.run_tool(self.make("a",rec(b"x",flag=True)),code=1).stdout)

    def test_multiple_and_usage(self):
        good = self.make("good",b"")
        out = self.run_tool(self.work/"missing",good,code=1)
        self.assertIn(b"End of physical tape",out.stdout)
        self.assertEqual(self.run_tool(good,good).stdout.count(b"End of physical tape"),2)
        self.run_tool(code=1)
        self.run_tool("-e11",code=1)
