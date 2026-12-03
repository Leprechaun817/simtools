import hashlib
from pathlib import Path
import re
import runpy
import zipfile

ROOT = Path(__file__).resolve().parents[2]
REF = ROOT.parent/"CS_Printf_Library/artifacts/SimtoolsArchiveReview/references/ckabstape/focal15.zip"
sim = runpy.run_path(str(ROOT/"converters/support/dectape_checks.py"))["run_simulator"]
MASK = 0o777777

def word(w, end=False):
    return bytes([128 | ((w >> 12)&63), 128 | ((w >> 6)&63), (192 if end else 128) | (w&63)])

def block(address, words, delta=0):
    count = -len(words)
    checksum = -(address+count+sum(words)) + delta
    return b"".join(word(v) for v in (address,count,checksum,*words))

class Checks(ConverterTest):
    def test_focal15(self):
        self.assertEqual(hashlib.sha256(REF.read_bytes()).hexdigest(),
                         "02f0980ddddf76d509f67f89473fee6fac3fbf8e1ba5beff7228b34099777418")
        with zipfile.ZipFile(REF) as archive:
            tape = archive.read("focal15.bin")
        self.assertEqual(hashlib.sha256(tape).hexdigest(),
                         "a8429698d17935d9b756a2fc3095e54c2e079a1048955c3890a9e3ab48133c2b")
        image = self.make("focal15.bin", tape)
        listing = self.run_tool(stdin=tape).stdout.decode()
        self.assertIn("TOTAL BLKS 255 TOTAL ERRS 0", listing)
        self.assertIn("START ADR == 600553", listing)
        self.assertEqual(len(re.findall(r"(?m)^[0-7]{5}: [0-7]{6} ",listing)), 6598)
        console = sim(self, "pdp15", "set on\non error exit 1\nload -b focal15.bin\nex pc\nex 0\nex 32\nex 64\nexit 0\n")
        for address, val in [("0","003523"), ("32","040246"), ("64","601600")]:
            self.assertRegex(console, rf"(?m)^0*{address}:\s+0*{int(val,8):o}\b")
            self.assertIn(f"{int(address,8):05o}: {val}", listing)
        self.assertRegex(console,r"PC:\s+0*553\b")
        self.verify(image,tape)

    def test_blocks_and_decode(self):
        data = [0o000001,0o072345,0o700406,0o740040,0o777775]
        out = self.run_tool(stdin=b"\x1a"+word(0,end=True)+block(0o100,data)+
                            block(0o150,[])+word(0o600100)).stdout
        for label in [b"{nul}", b"CAL  0001", b"DAC* 2345,X", b"TLS (ttyout)", b"HLT", b"???",
                      b"CNT: 0000000000 (0)", b"TOTAL BLKS 2 TOTAL ERRS 0"]:
            self.assertIn(label,out)

    def test_checksum_status(self):
        tape = word(1,True)+block(0o100,[0o123456],1)+block(0o200,[7])+word(MASK)
        out = self.run_tool(stdin=tape, code=1).stdout
        self.assertIn(b"BAD CKSUM**** 000001",out)
        self.assertIn(b"TOTAL BLKS 2 TOTAL ERRS 1",out)

    def test_short_input(self):
        w = word(0,True)
        for t in [b"\x80",b"\x80\x1a\xff",w+word(8), w+word(8)+word(-1),
                  w+word(8)+word(-1)+word(0), w+block(8,[3])]:
            self.run_tool(stdin=t,code=1)

    def test_loader_only(self):
        for tape in [b"",b"\x00\x1a",word(0o010203),word(0o740040,True)]:
            self.run_tool(stdin=tape)
        self.run_tool("extra",code=1)
