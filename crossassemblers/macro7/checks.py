from pathlib import Path
import re
import runpy

external = runpy.run_path(str(Path(__file__).resolve().parents[2] /
                              "converters/support/prom_checks.py"))["external"]
SIMH = Path(__file__).resolve().parents[3] / "simh/BIN/Win32"


def word(value):
    return bytes(0x80 | ((value >> n) & 63) for n in (12, 6, 0))


def tape(origin, words, start):
    return (bytes(240) + b"".join(word(0o40000 + a) + word(v)
            for a,v in enumerate(words, origin)) + word(0o600000 + start) + word(0) + bytes(1))


class Checks(ConverterTest):
    def test_tape_reader_boot_and_execute(self):
        self.make("add", b"100/\nBEG, LAC A\nADD B\nDAC C\nHLT\nA, 7\nB, 11\nC, 0\nSTART BEG\n")
        self.run_tool("-dxp", "add")
        words = [0o200104, 0o300105, 0o040106, 0o740040, 7, 9, 0]
        self.verify(self.work / "add.rim", tape(0o100, words, 0o100))
        self.assertIn("FIXMRI", (self.work / "add.prm").read_text())
        self.assertFalse((self.work / "add.err").exists())
        script = self.make("reader.ini", b"attach -r ptr add.rim\nboot ptr\nex 106\nquit\n")
        out = external(self, SIMH / "pdp7.exe", script)
        self.assertRegex(out, r"(?m)^0*106:\s+0*20\b")
        self.assertIn("HALT", out.upper())

    def test_rim_bootstrap_listing(self):
        # Open SIMH PDP18B/pdp18b_stddev.c, R1B and GO through JMP G.
        src = b"17762/\nR1B, 0\nLOOP, RSF\nJMP LOOP\nRRB\nRSB\nJMP I R1B\n"
        src += b"GO, RSB\nG, JMS R1B\nDAC CKS\nXCT CKS\nJMS R1B\nCKS, 0\nJMP G\nSTART GO\n"
        words = [0,0o700101,0o617763,0o700112,0o700144,0o637762,0o700144,0o117762,
                 0o057775,0o417775,0o117762,0,0o617771]
        self.make("reader.7", src)
        self.run_tool("reader.7")
        self.verify(self.work / "reader.rim", tape(0o17762, words, 0o17770))
        out = external(self, SIMH / "pdp7.exe", self.make("load.ini", b"load -s reader.rim\nex 17762-17776\nquit\n"))
        for i, value in enumerate(words, 0o17762):
            self.assertRegex(out, rf"(?m)^0*{i:o}:\s+0*{value:o}\b")

    def test_macros_radix_vfd_and_multifile(self):
        self.make("first.7", b"200/\nDEFINE COPY X <LAC X>\nCOPY NUM\nIFZERO 0 <7>\nVFD 6:1,6:2,6:3\n")
        self.make("second.7", b"DECIMAL\nNUM, 15\nOCTAL\nSTART 200\n")
        self.run_tool("-m", "first.7", "second.7")
        self.verify(self.work / "first.rim", tape(0o200,[0o200203,7,0o010203,15],0o200))

    def test_diagnostics_and_preservation(self):
        self.make("bad.7", b"100/\nLAC ABSENT\n")
        self.make("bad.rim", b"prior")
        self.run_tool("bad.7", code=1)
        self.assertIn("undefined", (self.work / "bad.err").read_text().lower())
        self.verify(self.work / "bad.rim", b"prior")
        self.run_tool("bad.7", "missing", code=1)
        self.run_tool("bad.rim", code=1)
        self.run_tool("-r", "bad.7", code=1)
        self.run_tool(code=1)
