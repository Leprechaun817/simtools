from pathlib import Path
import re
import runpy

external = runpy.run_path(str(Path(__file__).resolve().parents[2] /
                              "converters/support/prom_checks.py"))["external"]
SIMH = Path(__file__).resolve().parents[3] / "simh/BIN/Win32"

import hashlib
import json
import struct

def bin_memory(data):
    """Decode checksummed field-zero MAINDEC tapes, retaining every deposit."""
    payload = data.lstrip(b"\x80\x00").split(b"\x80", 1)[0]
    if any(byte >= 128 for byte in payload) or len(payload) < 4 or len(payload) % 2:
        raise ValueError("expected one field-zero BIN section")
    words = [(hi << 6) | lo for hi, lo in zip(payload[::2], payload[1::2])]
    if sum(payload[:-2]) & 0xfff != words[-1]:
        raise ValueError("invalid BIN checksum")
    addr = 0
    memory = {}
    for value in words[:-1]:
        if value & 0x1000:
            addr = value & 0xfff
        else:
            memory[addr] = value
            addr = (addr + 1) & 0xfff
    return memory


def pair(word, origin=False):
    return bytes(((word >> 6 & 63) | (64 if origin else 0), word & 63))


def section(address, data, rim=False):
    if rim:
        return b"".join(pair(i, True) + pair(w) for i,w in enumerate(data,address))
    body = pair(address, True) + b"".join(map(pair, data))
    return body + pair(sum(body))


# D8TAPE printed mnemonics omit encoding bits or an entire word at these
# octal locations. Substitute the literal printed in the annotated source.
LITERALS = {
    "d0ab": "0511 4076 4104 4113 4120 4126 4135 4707 4747 4754 5005 5027 5052 5070",
    "d0bb": "0126 4350",
    "d0fc": "0034",
}


class Checks(ConverterTest):
    def test_maindec_memory_images(self):
        kits = SIMH.parents[1] / "PDP8/tests/diags"
        refs = json.loads(Path(__file__).with_name("maindec.json").read_text())
        for name, digests in refs.items():
            stem = "maindec-8e-" + name + "-pb"
            source = (kits / (stem + ".pal")).read_bytes()
            ref = (kits / (stem + ".bin")).read_bytes()
            self.assertEqual([hashlib.sha256(x).hexdigest() for x in (source,ref)],digests)
            text = source.decode("ascii").replace("\r\n","\n")
            if name in ("d0ab","d0cc"):
                text = {"d0ab":"CAM=7621\n","d0cc":"CDF0=6201\n"}[name] + text
            for addr in LITERALS.get(name, "").split():
                text, n = re.subn(r"(?m)^[ \t]*[^/\n]*?([ \t]*/[^\n]*@@"+addr+r"=([0-7]{4})[^\n]*)$",
                                  r"    \2 \1", text)
                self.assertEqual(n, 1, addr)
            if name == "d0cc":
                old = "S0002,\n    0                       / return area"
                self.assertEqual(text.count(old),1)
                text = text.replace(old, old.replace("    0 ", "    2 "))
            self.make("candidate.pal", text.encode("ascii"))
            self.run_tool("candidate.pal")
            candidate = bin_memory((self.work / "candidate.bin").read_bytes())
            expected = bin_memory(ref)
            def image(memory):
                return b"".join(struct.pack(">HH", a, v) for a,v in sorted(memory.items()))
            self.verify(self.make(name+".map", image(candidate)), image(expected))
            if name == "d0db":
                script = self.make("and.ini", b"load candidate.bin\ndep sr 2400\nrunlimit 100M instructions\ngo 200\nex pc\nquit\n")
                out = external(self, SIMH / "pdp8.exe", script)
                self.assertRegex(out, r"(?im)^PC:\s+0*355\b")

    def test_bin_rim_and_processor(self):
        self.make("prog", b"*200\nBEG, CLA\nTAD A\nTAD B\nDCA C\nHLT\nA, 7\nB, 11\nC, 0\n$\n")
        words = [0o7200,0o1205,0o1206,0o3207,0o7402,7,9,0]
        for is_rim, flags, ext in [(False,["-dpx"],"bin"), (True,["-r"],"rim")]:
            self.run_tool(*flags, "prog")
            self.verify(self.work / ("prog."+ext), bytes([128])*240 + section(0o200,words,is_rim) + b"\x80")
            script = self.make("load.ini", f"load prog.{ext}\ndep pc 200\nstep 5\nex 207\nquit\n".encode())
            self.assertRegex(external(self, SIMH/"pdp8.exe", script), r"(?m)^0*207:\s+0*20\b")

    def test_fields_and_macros(self):
        self.make("a.pal", b"FIELD 2\n*200\nDEFINE PAIR X <TAD X>\nPAIR NUM\n")
        self.make("b.pal", b"NUM, VFD 6:3,6:5\n$\n")
        self.run_tool("-m", "a.pal", "b.pal")
        script = self.make("fields.ini", b"set cpu 32k\nload a.bin\nex 20200-20201\nquit\n")
        text = external(self,SIMH/"pdp8.exe",script)
        self.assertRegex(text,r"(?m)^20200:\s+1201\b")
        self.assertRegex(text,r"(?m)^20201:\s+0305\b")
        self.run_tool("-r", "a.pal", "b.pal", code=1)
        self.assertIn("FIELD pseudo-op not valid in RIM mode", (self.work/"a.err").read_text())

    def test_mixed_mode_tape(self):
        self.make("both.pal", b"*200\n7\nRIMPUNCH\n*300\n11\n$\n")
        self.run_tool("both.pal")
        expected = section(0o200,[7]) + bytes([128])*8 + section(0o300,[9],True)
        self.verify(self.work/"both.bin", bytes([128])*240 + expected + b"\x80")

    def test_errors_and_prior_object(self):
        self.make("bad.pal", b"*200\nTAD NOSUCH\n$\n")
        self.make("bad.bin", b"old")
        self.run_tool("bad.pal", code=1)
        self.assertIn("undefined", (self.work/"bad.err").read_text().lower())
        self.verify(self.work/"bad.bin",b"old")
        self.run_tool("bad.pal", "missing", code=1)
        self.run_tool("bad.bin", code=1)
        self.run_tool("-?", code=1)
        self.run_tool(code=1)
