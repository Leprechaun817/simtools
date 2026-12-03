import gzip
import hashlib
import json
import os
from pathlib import Path
import re
import runpy
import struct
import subprocess

ROOT = Path(__file__).resolve().parents[2]
SUP = ROOT/"converters/support"
sim = runpy.run_path(str(SUP/"dectape_checks.py"))["run_simulator"]
record = runpy.run_path(str(SUP/"tape_checks.py"))["record"]
A = "^1234567890#@:>{^/STUVWXYZ|,%~\\\"-JKLMNOPQR!$*];_&ABCDEFGHI?.)[<}"
H = A.replace("#","=").replace("@","'").replace("%","(").replace("&","+")
OLD = A.replace("{","(").replace("|","'").replace("~","=").replace('"',"+").replace("}",'"')
WM = 0o35
MARK = bytes(4)

def rows(out):
    return [line for line in out.decode("ascii").splitlines() if re.match(r"^\s*\d+: ",line)]

class Checks(ConverterTest):
    def test_full_sort7_listing(self):
        source = ROOT.parent/"CS_Printf_Library/artifacts/SimtoolsArchiveReview/references/gt7cvt/adc00249.bcd.gz"
        raw = gzip.decompress(source.read_bytes())
        self.assertEqual(hashlib.sha256(raw).hexdigest(),"de870455f9039812ce0fa433cd1d5b57516d7c5f046d19952aee4415ad30bbe3")
        peer = ROOT/"converters/gt7cvt/gt7cvt.exe"
        proof = json.loads((ROOT/"bld/winlibs-x64/gt7cvt/qualification.json").read_bytes())
        expected = next(c["executable"] for c in proof["copies"] if c["role"]=="utility")
        self.assertEqual(proof["status"],"passed")
        self.assertEqual(Path(expected["path"]),peer)
        self.assertEqual(hashlib.sha256(peer.read_bytes()).hexdigest(),expected["sha256"].lower())
        capture = self.make("sort7.bcd",raw)
        windows = Path(os.environ["SystemRoot"])
        env = dict(os.environ,PATH=os.pathsep.join(map(str,(windows/"System32",windows))))
        converted = subprocess.run([peer,capture],cwd=self.work,env=env,capture_output=True,timeout=90)
        self.record["peer"] = dict(path=str(peer),sha256=expected["sha256"],exitCode=converted.returncode)
        self.assertEqual(converted.returncode,0,converted.stderr)
        tape = capture.with_suffix(".tap")
        self.assertEqual(hashlib.sha256(tape.read_bytes()).hexdigest(),
                         "19be42c690e0056a8f7cef5c26c14fa52865ec06d39565fd3ddd3231681f13d5")
        out = self.run_tool("-a","-2",tape).stdout
        calculated = []
        n = 0
        totals = []
        for segment in re.findall(rb"[\x80-\xff][\x00-\x7f]*",raw):
            if segment == b"\x8f":
                totals.append(n)
                n = 0
                continue
            n += 1
            text = "".join(A[c&63] for c in segment)
            for i in range(0,len(text),100):
                part = text[i:i+100]
                calculated.append(f"{i+1:5d}: " + (f"{part:<100}   Record {n}" if not i else part))
        self.assertEqual(totals,[1714,4])
        self.assertEqual(rows(out),calculated)
        self.assertEqual(out.count(b"File "),2)

    def test_arrangements_and_parity(self):
        for mask in (0,64,128,192):
            path = self.make("codes",record(bytes(i | mask for i in range(64))))
            for switches,table in [([],A),(["-h"],H),(["-o"],OLD)]:
                self.assertEqual(rows(self.run_tool(*switches,path).stdout),[f"    1: {table:<100}   Record 1"])

    def test_word_marks_with_1401(self):
        raw = bytes([WM,0o61,WM,WM,0,0o62,WM])
        tape = self.make("wm.tap",record(raw)+2*MARK)
        out = self.run_tool("-w",tape).stdout
        self.assertIn(b"    1: A~^B",out)
        self.assertIn(b"       11\r\n",out)
        log = sim(self,"i1401","set on\non error exit 1\nattach -r mt1 wm.tap\nbreak 1\nset noon\nboot mt1\nset on\nex -o 1-4\ndetach mt1\nexit 0\n")
        self.assertIn("Breakpoint, IS: 1",log)
        for a,v in enumerate([0o161,0o135,0,0o62],1):
            self.assertRegex(log,rf"(?m)^0*{a}:\s+0*{v:o}\b")

    def test_rows_and_marks_across_columns(self):
        raw = bytes([0o61])*100+bytes(100)+bytes([WM,0o62])+bytes(99)+bytes([WM,0,WM,WM])
        path = self.make("a",record(raw))
        out = self.run_tool("-w",path).stdout
        self.assertEqual([int(x.split(":")[0]) for x in rows(out)],[1,201,301])
        self.assertIn(b"  301: ^~\r\n       11",out)
        self.assertIn(b"  101:",self.run_tool("-a","-w",path).stdout)
        path = self.make("b",record(bytes([0o61])*100+bytes([WM,0o62])))
        self.assertIn(b"  101: B\r\n       1",self.run_tool("-w",path).stdout)

    def test_tape_files_and_e11(self):
        first = record(b"\x31",pad=0x1a)
        path = self.make("two",first+MARK+record(b"\x32")+2*MARK+b"tail")
        self.assertEqual(len(rows(self.run_tool(path).stdout)),1)
        result = self.run_tool("-8",path).stdout
        self.assertEqual(len(rows(result)),2)
        self.assertNotIn(b"File 3",result)
        packed = struct.pack("<I",1)+b"\x31"+struct.pack("<I",1)
        self.assertEqual(rows(self.run_tool("-e",self.make("e",packed)).stdout),rows(self.run_tool(path).stdout))
        self.run_tool("-e",path,code=4)
        self.assertEqual(self.run_tool("-0",path).stdout,b"")

    def test_maximum_record(self):
        n = 0xffffff
        tape = self.make("max.tap",record(bytes(n)))
        out = rows(self.run_tool(tape).stdout)
        self.assertEqual(len(out),2)
        self.assertEqual(int(out[-1].split(":")[0]),((n-1)//100)*100+1)
        self.assertEqual(out[-1].split(": ")[1],"^"*(n%100))

    def test_usage_and_bad_framing(self):
        for argv in [(),("-w",),("-2x","dummy"),("-z","dummy"),("a","b")]:
            self.run_tool(*argv,code=1)
        self.run_tool("missing",code=2)
        for raw,rc in [(b"x",3),(b"\x04\0\0\0ABC",3),(record(b"x")[:-1],4),
                       (record(b"x",error=True),3)]:
            self.run_tool(self.make("bad",raw),code=rc)
