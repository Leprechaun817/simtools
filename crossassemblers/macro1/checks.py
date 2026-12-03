from pathlib import Path
import re
import runpy

external = runpy.run_path(str(Path(__file__).resolve().parents[2] /
                              "converters/support/prom_checks.py"))["external"]
SIMH = Path(__file__).resolve().parents[3] / "simh/BIN/Win32"

import hashlib


def triplet(word):
    return bytes(0x80 | ((word >> shift) & 63) for shift in (12, 6, 0))


def rim(address, words):
    records = b"".join(triplet(0o320000 | i) + triplet(word)
                       for i, word in enumerate(words, address))
    return bytes(240) + records + triplet(0o600000 | address) + bytes(1)


class Checks(ConverterTest):
    def test_reference_tapes(self):
        kits = SIMH.parents[1] / "PDP1/spacewar1"
        for name, flags, srcsha, binsha in [
            ("munch", ["-r"], "110d92b05cd49baf7118dc2d31959c264be2d2ab5d472bb3c3768b920865f43e",
             "4de944ee9845c9cf049f359f212485e7e238b2ed42f4735c2286d1d03242bd58"),
            ("spacewar", [], "5c87aa6f900c962febc753744e78394ec5368cde22082f16cd08c8e2aba12981",
             "de2fe6680b40bb67b0c3408b734e5d2cdb13a41683fd851aa9d1bbd758261a14")]:
            source = (kits / (name + ".mac")).read_bytes()
            reference = (kits / (name + ".rim")).read_bytes()
            self.assertEqual(hashlib.sha256(source).hexdigest(), srcsha)
            self.assertEqual(hashlib.sha256(reference).hexdigest(), binsha)
            self.make(name + ".mac", source)
            self.run_tool(*flags, name + ".mac")
            self.verify(self.work / (name + ".rim"), reference)

    def test_both_loaders_and_execution(self):
        self.make("prog", b"PDP-1 arithmetic\n100/\nbeg, law 7\nadd num\ndac val\nhlt\nnum, 11\nval, 0\nstart beg\n")
        for opts, load in [(("-r",), "load"), ((), "load -b")]:
            self.run_tool(*opts, "prog")
            if opts:
                self.verify(self.work / "prog.rim", rim(0o100, [0o700007, 0o400104, 0o240105, 0o760400, 9, 0]))
            script = self.make("read.ini", f"{load} prog.rim\nex pc\nstep 4\nex 105\nquit\n".encode())
            out = external(self, SIMH / "pdp1.exe", script)
            self.assertRegex(out, r"(?im)^PC:\s+0*100\b")
            self.assertRegex(out, r"(?m)^0*105:\s+0*20\b")

    def test_symbols_and_listings(self):
        self.make("one.mac", b"Symbols\n100/\nabc, 42\nstart abc\n")
        self.make("two.mac", b"Consumer\n200/\nabc\nstart 200\n")
        self.run_tool("-rdxpsm", "one.mac")
        self.assertIn("abc", (self.work / "one.lst").read_text().lower())
        self.assertIn("expunge", (self.work / "one.prm").read_text())
        self.run_tool("-S", "one.sym", "-r", "two.mac")
        self.verify(self.work / "two.rim", rim(0o200, [0o100]))
        symbols = (self.work/"one.sym").read_bytes()
        self.make("alias.sym", symbols)
        self.make("alias.mac", b"Output aliases the second imported tape\nstart 100\n")
        self.run_tool("-SSs", "one.sym", "alias.sym", "alias.mac", code=1)
        self.verify(self.work/"alias.sym", symbols)
        self.make("corrupt.sym", b"bad")
        self.run_tool("-S", "corrupt.sym", "two.mac", code=1)

    def test_inputs_and_diagnostics(self):
        self.make("bad.mac", b"Errors\n100/\nnope\nstart 100\n")
        self.make("bad.rim", b"old")
        self.run_tool("bad.mac", code=1)
        self.verify(self.work / "bad.rim", b"old")
        self.assertIn("undefined", (self.work / "bad.lst").read_text().lower())
        self.run_tool("bad.mac", "absent", code=1)
        self.run_tool("-S", code=1)
        self.run_tool("-?", code=1)
        self.run_tool(code=1)
        self.run_tool("bad.rim", code=1)
        self.verify(self.work / "bad.rim", b"old")
