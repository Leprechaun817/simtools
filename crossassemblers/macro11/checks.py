from pathlib import Path
import re
import runpy

external = runpy.run_path(str(Path(__file__).resolve().parents[2] /
                              "converters/support/prom_checks.py"))["external"]
SIMH = Path(__file__).resolve().parents[3] / "simh/BIN/Win32"

import hashlib
import os
import subprocess
import struct
from unittest.mock import patch

SOURCE = Path(__file__).resolve().parent
UPSTREAM = SOURCE / "tests"
PERL = Path(r"C:\StrawberryPerl64\perl\bin\perl.exe")
NEGATIVE = set("asciz blkb bsl-mac-arg endm float gbl if impword include jmp operands prec rad50 radix reg rept syntax undef".split())


def object_records(data, rt11):
    records, cursor = [], 0
    while cursor < len(data):
        if rt11:
            assert data[cursor:cursor+2] == b"\x01\x00"
            length = int.from_bytes(data[cursor+2:cursor+4],"little")
            end = cursor + length
            assert length >= 6 and end < len(data) and sum(data[cursor:end+1]) % 256 == 0
            records.append(data[cursor+4:end])
            cursor = end + 1
        else:
            length = int.from_bytes(data[cursor:cursor+2],"little")
            end = cursor + 2 + length
            assert length >= 2 and end <= len(data)
            records.append(data[cursor+2:end])
            if length % 2:
                assert data[end:end+1] == b"\0"
            cursor = end + length % 2
    assert records and records[-1][:2] == b"\x06\x00"
    return records


def library(rt11, member, *, object_library=False):
    # A one-entry directory on block 1; module starts at physical block 2.
    name = "TWICE "
    def rad50(triple):
        n = 0
        for char in triple:
            n = n * 40 + " ABCDEFGHIJKLMNOPQRSTUVWXYZ".index(char)
        return n
    header = bytearray(1024)
    struct.pack_into("<HH",header,0,0o1000 if object_library else 0o1001,0o500 if rt11 else 0)
    struct.pack_into("<HHH",header,0o32,8,1 if rt11 else 2,1)
    struct.pack_into("<4H",header,512,rad50(name[:3]),rad50(name[3:]),2 if rt11 else 3,0)
    if rt11:
        return header + member
    if not object_library:
        member = b"".join(struct.pack("<H",len(line)) + line + bytes(len(line)%2) for line in member.splitlines())
    module = bytearray(0o22)
    module[0] = 0 if object_library else 0x10
    struct.pack_into("<H",module,6,len(module)+len(member))
    return header + module + member


class Checks(ConverterTest):
    def setUp(self):
        super().setUp()
        context = patch.dict(os.environ, {"INCLUDE":".","MCALL":".","LC_ALL":"C","LANG":"C"})
        context.start()
        self.addCleanup(context.stop)

    def companion(self):
        return Path(self.record["commands"][-1]["argv"][0]).with_name("dumpobj.exe")

    def upstream(self, source):
        bsd = source.suffix == ".m11"
        if bsd:
            rel = source.relative_to(UPSTREAM).as_posix()
            name = "2.11BSD-m11-" + source.stem
            folder = (self.work / rel).parent
            folder.mkdir(parents=True)
            self.assertEqual(folder.resolve().parent.parent,self.work)
            self.addCleanup(folder.parent.rmdir)
            self.addCleanup(folder.rmdir)
            for f in (source,source.with_name("at.sml")):
                copy = folder / f.name
                copy.write_bytes(f.read_bytes())
                self.addCleanup(copy.unlink)
            wrapper = (';;;; Wrapper for '+rel+'\n\t.list\n\t.list\n\t.list\ndebug\t=\t1\n'
                       '\t.include "2.11BSD/m11/at.sml"\n\t.include "'+rel+'"\n')
            self.make(name+".mac",wrapper.encode())
            expected_code = int(source.stem != "syscalls")
        else:
            name = source.stem
            for f in (source, UPSTREAM/"mafile.mac", UPSTREAM/"incl.mac"):
                self.make(f.name, f.read_bytes())
            expected_code = int(name.removeprefix("test-") in NEGATIVE)
        payloads = []
        for fmt in ("rsx","rt11"):
            result = self.run_tool("-"+fmt,"-l",name+".lst","-o","module.obj",name+".mac",code=expected_code)
            listing = (self.work/(name+".lst")).read_bytes().replace(b"\r\n", b"\n")
            golden = UPSTREAM/(name+".lst.ok")
            if golden.exists():
                self.verify(self.make("normalized.lst", listing),golden.read_bytes().replace(b"\r\n",b"\n"))
            else:
                self.assertEqual(name,"test-reg")
                self.assertIn(b"Register expression out of range",result.stderr)
                self.assertRegex(listing,rb"012702\s+000002\s+mov\s+#%2,%2")
            payloads.append(object_records((self.work/"module.obj").read_bytes(), fmt=="rt11"))
            objd = UPSTREAM/(name+".objd.ok")
            if objd.exists():
                out = external(self,self.companion(),"-"+fmt,"module.obj")
                self.verify(self.make("normalized.dump",out.replace("\r\n","\n").encode()),objd.read_bytes().replace(b"\r\n",b"\n"))
        self.assertEqual(payloads[0],payloads[1],name)

    def test_switches_and_files(self):
        self.assertIn(b"Version 0.8",self.run_tool("-v").stderr)
        self.assertIn(b"Usage",self.run_tool("-h").stdout)
        self.run_tool(code=1)
        for flag in ("-m","-l","-o","-p","-I","-e","-d","-ysl"):
            self.run_tool("foo.mac",flag,code=1)
            self.run_tool("foo.mac",flag,"-v",code=1)
        self.run_tool("foo.mac","-x","-v",code=1)
        src = b"\t.word external\n"
        self.make("name.mac",src)
        self.run_tool("-l","name.mac","name.mac",code=1)
        self.run_tool("-o","name.mac","name.mac",code=1)
        self.verify(self.work/"name.mac",src)
        self.run_tool("-o","same","-l","same","name.mac",code=1)
        self.run_tool("-d","GBL","name.mac",code=1)
        self.run_tool("-e","GBL","name.mac")
        self.make("single.mac",b"\t.word 7\n")
        self.run_tool("-o","many.obj",*["single.mac"]*40)
        self.assertIn(b"000007",self.run_tool("-l","-","single.mac").stdout)

    def test_load_and_execute(self):
        program = b"\t.asect\n\t.=1000\nstart:\tmov #7,r0\n\tadd #11,r0\n\tmov r0,@#result\n\thalt\nresult:\t.word 0\n\t.end start\n"
        self.make("add.mac", program)
        for fmt in ("rsx","rt11"):
            self.run_tool("-"+fmt,"-o","add.obj","add.mac")
            dump = external(self,self.companion(),"-"+fmt,"add.obj","dump.bin")
            self.assertIn("ENDMOD",dump)
            exe_dir = self.companion().parent
            installed_script = exe_dir.parent/"share/macro11/obj2bin/obj2bin.pl"
            translator = installed_script if installed_script.is_file() else SOURCE/"obj2bin/obj2bin.pl"
            external(self,PERL,translator,"--"+("rt11" if fmt=="rt11" else "rsx11"),
                     "--binary","--outfile=linked.bin","add.obj")
            for tape in ("dump.bin","linked.bin"):
                script=self.make("run.ini",f"load {tape}\nex pc\nstep 4\nex 1016\nquit\n".encode())
                out=external(self,SIMH/"pdp11.exe",script)
                self.assertRegex(out,r"(?im)^PC:\s+0*1000\b")
                self.assertRegex(out,r"(?m)^0*1016:\s+0*20\b")

    def test_dumpobj_refuses_invalid_load_output(self):
        self.make("tiny.mac", b"\t.asect\n\t.word 1\n\t.end\n")
        self.run_tool("-rt11","-o","tiny.obj","tiny.mac")
        src = self.work/"tiny.obj"
        damaged = bytearray(src.read_bytes())
        damaged[-1] ^= 1
        self.make("bad.obj",damaged)
        self.make("old.bin",b"prior load tape")
        exe = self.companion()
        win = Path(os.environ["SystemRoot"])
        cmd = [str(exe),"-rt11","bad.obj","old.bin"]
        r = subprocess.run(cmd, cwd=self.work, capture_output=True, timeout=30,
                           env=dict(os.environ,PATH=str(win/"System32")+";"+str(win)))
        text = (r.stdout+r.stderr).decode()
        self.record.setdefault("external",[]).append(dict(argv=cmd, exitCode=r.returncode,
            sha256=hashlib.sha256(exe.read_bytes()).hexdigest(), transcript=text))
        self.assertEqual(r.returncode,1)
        self.assertIn("Bad record checksum",text)
        self.verify(self.work/"old.bin",b"prior load tape")

    def test_macro_and_object_libraries(self):
        macro=b"\t.macro TWICE r\n\tinc r\n\tinc r\n\t.endm\n"
        self.make("use.mac",b"\t.mcall TWICE\n\tTWICE R1\n\t.end\n")
        for fmt,other in (("rt11","rsx"),("rsx","rt11")):
            self.make("table.mlb",library(fmt=="rt11",macro))
            result = self.run_tool("-"+other,"-m","table.mlb","-l","-","use.mac")
            self.assertIn(b"005201",result.stdout)
            self.run_tool("-"+fmt,"-m","table.mlb","-x")
            self.verify(self.work/"TWICE.MAC",macro.replace(b"\n",b"\r\n"))
            (self.work/"TWICE.MAC").unlink()
        self.run_tool("-rsx",*(["-m","table.mlb"]*33),"-x",code=1)
        self.make("directive.mac",b'\t.library "table.mlb"\n\t.mcall TWICE\n\tTWICE R1\n\t.end\n')
        self.run_tool("-rsx","-l","-","directive.mac")
        self.make("bytes.mac",b"\t.byte 10.,13.,0,255.\n\t.end\n")
        self.run_tool("-rsx","-o","data.obj","bytes.mac")
        data=(self.work/"data.obj").read_bytes()
        self.assertIn(b"\x0a\x0d\x00\xff",data)
        self.make("objects.olb",library(False,data,object_library=True))
        self.run_tool("-rsx","-m","objects.olb","-x")
        self.verify(self.work/"TWICE.OBJ",data)


# Use the same input inventory as the upstream RunTests shell driver.
for path in [*sorted(UPSTREAM.glob("test-*.mac")), *sorted((UPSTREAM/"2.11BSD/m11").glob("*.m11"))]:
    setattr(Checks,"test_upstream_"+path.stem.replace("-","_"),lambda self,src=path:self.upstream(src))
