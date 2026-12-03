import hashlib
from pathlib import Path
import re
import runpy

ROOT = Path(__file__).resolve().parents[2]
REF = ROOT.parent/"CS_Printf_Library/artifacts/SimtoolsArchiveReview/references/sdsdump"
sim = runpy.run_path(str(ROOT/"converters/support/dectape_checks.py"))["run_simulator"]
ARCHIVE = [
    ("bootstrap_00001.ptp","81e25be13332a77fd67644c01275bbc40900c526cfbbb6733c65b426104e6792",39),
    ("sds_000003.ptp","dafcea2b7dbc5fa0659435097f11cc4aa0eb2a17a9b885c06c28def1e39d7ba0",22),
    ("sds_000015b.ptp","b2b48aa8fbe02998cc823bf41ff59b55c5de12011e4b84d7bc99a2fa2f34d01c",211),
]
def encode(w):
    return bytes(0x40 | ((w >> shift) & 63) for shift in (18,12,6,0))

def archived(i):
    name,sha,_ = ARCHIVE[i]
    b = (REF/name).read_bytes()
    assert hashlib.sha256(b).hexdigest() == sha
    return b

class Checks(ConverterTest):
    def test_three_published_tapes(self):
        for i,(name,_,count) in enumerate(ARCHIVE):
            raw = archived(i)
            path = self.make(name,raw)
            listing = self.run_tool(path).stdout.decode()
            got = re.findall(r"(?m)^Pos = (\d+), cnt = (\d+): ([0-7]{8})",listing)
            expected = []
            for rec in re.finditer(b"[^\0]+",raw):
                self.assertEqual(len(rec.group())%4,0)
                for pos in range(rec.start(),rec.end(),4):
                    digits = "".join(f"{c&63:02o}" for c in raw[pos:pos+4])
                    expected.append((str(pos+3),str(len(expected)+1),digits))
            self.assertEqual(len(got),count)
            self.assertEqual(got,expected)
            self.verify(path,raw)

    def test_native_bootstrap_loader(self):
        path = self.make("boot.ptp",archived(0))
        listing = self.run_tool(path).stdout
        for v in [b"[WIM 12,2]",b"[BRX 2]",b"[LDX 11]",b"[BRU 14]"]:
            self.assertIn(v,listing)
        console = sim(self,"sds","set on\non error exit 1\nload boot.ptp\nex 2-11\nex p\nexit 0\n")
        for a,w in [(2,0o23200012),(3,0o04100002),(4,0o07100011),(8,0o00100014)]:
            self.assertRegex(console,rf"(?m)^0*{a:o}:\s+0*{w:o}\b")
        self.assertRegex(console,r"P:\s+0*14\b")

    def test_known_and_unknown_opcodes(self):
        words = [0,1,3<<15,(7<<21)|(0o76<<15)|0o40003,0o77777777]
        raw = b"\0\0" + b"".join(map(encode,words[:2])) + bytes(3) + b"".join(map(encode,words[2:]))
        result = self.run_tool(self.make("words",raw)).stdout.decode().splitlines()[1:-1]
        self.assertEqual(result,["Pos = 5, cnt = 1: 00000000 [HLT 0]",
            "Pos = 9, cnt = 2: 00000001","Pos = 16, cnt = 3: 00300000",
            "Pos = 20, cnt = 4: 77640003 [LDA* 3,7]",
            "Pos = 24, cnt = 5: 77777777 [EAX* 37777,7]"])

    def test_partial_word_boundaries(self):
        for n in (1,2,3):
            for end in (b"", b"\0"+encode(7)):
                p = self.make("broken",encode(0)+bytes([64])*n+end)
                out = self.run_tool(p,code=1)
                self.assertIn(b"incomplete",out.stderr)
                self.assertEqual(out.stdout.count(b"cnt = "),1)
        for content in [b"",bytes(9),encode(17)]:
            self.run_tool(self.make("valid",content))

    def test_multiple_and_usage(self):
        tape = self.make("ok", encode(0))
        self.assertEqual(self.run_tool(tape,tape).stdout.count(b"cnt = 1"),2)
        self.assertIn(b"[HLT 0]",self.run_tool("missing",tape,code=1).stdout)
        self.run_tool(code=1)
