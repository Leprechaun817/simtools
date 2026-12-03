"""Windows checks for the MACRO-11 global-symbol report."""
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import tempfile
from unittest.mock import patch

MACRO = Path(__file__).resolve().parents[2]
external = runpy.run_path(str(MACRO.parents[1] / "converters/support/prom_checks.py"))["external"]
HEADER = "Symbols with no definition:\n"


class Checks(ConverterTest):
    def setUp(self):
        super().setUp()
        locale = patch.dict(os.environ, {"LC_ALL": "C"})
        locale.start()
        self.addCleanup(locale.stop)

    def assemble(self, output, source, fmt="rsx"):
        self.make("sample.mac", source.encode("ascii"))
        # Write to a simple name: the checker is responsible for handling the
        # user's original operand, including a filename beginning with "-".
        external(self, MACRO / "macro11.exe", "-" + fmt, "-o", "sample.obj", "sample.mac")
        return (self.work / "sample.obj").replace(self.work / output)

    def report(self, result, *lines):
        expected = (HEADER + "\n".join(lines or ("(none)",)) + "\n").encode("ascii")
        self.assertEqual(result.stdout.replace(b"\r\n", b"\n"), expected)
        self.assertEqual(result.stderr, b"")

    def failure(self, result, *details):
        self.assertEqual(result.stdout, b"")
        for detail in details:
            self.assertIn(detail.encode("ascii"), result.stderr)

    def test_empty_and_no_externals(self):
        self.report(self.run_tool())
        self.make("empty.def", b"")
        self.report(self.run_tool("empty.def"))
        self.assemble("data.obj", "\t.asect\n\t.word 123\n\t.end\n")
        self.report(self.run_tool("data.obj"))

    def test_all_name_widths_and_literal_paths(self):
        symbols = "A,B2,F$1,X.Y4,SHORT,SIXCHR"
        obj = self.assemble("-O'Brien & Partners (10%).obj",
                            f"\t.globl {symbols}\n\t.word {symbols}\n\t.end\n")
        original = obj.read_bytes()
        for operand in (obj.name, str(obj)):
            expected = [f"{name}: {operand}" for name in sorted(symbols.split(","))]
            self.report(self.run_tool(operand), *expected)
        self.verify(obj, original)

    def test_definitions_across_modules_and_reference_order(self):
        self.assemble("first.obj", "\t.word ALPHA,LOST\n\t.end\n")
        self.assemble("second.obj", "\t.word LOST\n\t.end\n")
        self.assemble("alpha.obj", "ALPHA == 7\n\t.end\n")
        self.assemble("both.obj", "ALPHA == 7\nLOST == 12\n\t.end\n")
        self.report(self.run_tool("first.obj", "second.obj", "alpha.obj"),
                    "LOST: first.obj second.obj")
        self.report(self.run_tool("second.obj", "alpha.obj", "first.obj", "first.obj"),
                    "LOST: second.obj first.obj first.obj")
        self.report(self.run_tool("both.obj", "first.obj", "second.obj", "alpha.obj"))

    def test_definition_text_sections_and_flags(self):
        self.make("refs.DEF",
                  b"\tGLOBAL IGNORE=0 REF ABS\nGSD:\r\n\tGLOBAL Z$    =0 WEAK LIB REF ABS flags=105\r\n"
                  b"\tGLOBAL A.2=0 REF REL flags=140\r\nENDGSD\r\n\tGLOBAL IGNORE=0 REF ABS\n"
                  b"GSD:\n\tGLOBAL Z$=0 REF ABS flags=100\nENDGSD\n")
        self.make("provider.def", b"GSD:\n\tGLOBAL A.2   =12 WEAK DEF REL flags=51\nENDGSD\n")
        self.report(self.run_tool("refs.DEF"), "A.2: refs.DEF", "Z$: refs.DEF refs.DEF")
        self.report(self.run_tool("provider.def", "refs.DEF"), "Z$: refs.DEF refs.DEF")

    def test_upstream_rsx_and_rt11_dump(self):
        fixture = MACRO / "tests/test-complex-reloc.mac"
        source = fixture.read_text(encoding="ascii")
        golden = fixture.with_suffix(".objd.ok").read_bytes().replace(b"\r\n", b"\n")
        self.make("upstream.def", golden)
        for fmt in ("rsx", "rt11"):
            self.assemble(fmt + ".obj", source, fmt)
            dump = external(self, MACRO / "dumpobj.exe", "-" + fmt, fmt + ".obj")
            self.verify(self.make(fmt + ".def", dump.replace("\r\n", "\n").encode("ascii")), golden)
        self.report(self.run_tool("rsx.obj", "rt11.def", "upstream.def"),
                    "IE.ITS: rsx.obj rt11.def upstream.def", "IE.MON: rsx.obj rt11.def upstream.def")
        self.assemble("provider.obj", "IE.ITS == 1\nIE.MON == 2\n\t.end\n")
        self.report(self.run_tool("rt11.def", "provider.obj", "rsx.obj"))

    def test_input_and_child_failures_suppress_the_report(self):
        self.make("valid.def", b"GSD:\n\tGLOBAL FOUND=0 REF ABS\nENDGSD\n")
        self.failure(self.run_tool("valid.def", "absent.def", code=1), "cannot open absent.def")
        self.failure(self.run_tool("absent.obj", code=1), "Unable to open", "absent.obj (exit 1)")
        obj = self.assemble("complete.obj", "\t.word FOUND\n\t.end\n")
        # Drop the last byte after dumpobj has already processed the GSD.
        self.make("incomplete.obj", obj.read_bytes()[:-1])
        self.failure(self.run_tool("valid.def", "incomplete.obj", code=1),
                     "Improperly formatted OBJ file", "incomplete.obj (exit 1)")

    def test_unwritable_report(self):
        out = self.make("protected.txt", b"original")
        with out.open("rb") as stream:
            result = self.run_tool(stdout=stream, code=1)
        self.assertIn(b"cannot write report", result.stderr)
        self.verify(out, b"original")

    def test_standalone_helper_lookup(self):
        self.assemble("need.obj", "\t.word EXT\n\t.end\n")
        self.make("only.def", b"GSD:\n\tGLOBAL EXT=0 REF ABS\nENDGSD\n")
        windows = Path(os.environ["SystemRoot"])
        with tempfile.TemporaryDirectory(dir=self.work, prefix="Checker's tools ") as folder:
            script = Path(folder) / "checker.pl"
            self.verify(shutil.copyfile(self.executable, script), self.executable.read_bytes())

            def standalone(operand, code=0, extra_path=()):
                path = os.pathsep.join(map(str, [windows / "System32", windows, *extra_path]))
                argv = [str(self.interpreter), str(script), operand]
                result = subprocess.run(argv, cwd=self.work, env=dict(os.environ, PATH=path),
                                        stdin=subprocess.DEVNULL, capture_output=True, timeout=30)
                self.record.setdefault("standalone", []).append(dict(argv=argv, searchPath=path,
                    exitCode=result.returncode, stdout=result.stdout.decode(), stderr=result.stderr.decode()))
                self.assertEqual(result.returncode, code, result.stderr)
                return result

            self.report(standalone("only.def"), "EXT: only.def")
            self.failure(standalone("need.obj", code=1), "cannot find dumpobj.exe")
            self.report(standalone("need.obj", extra_path=[MACRO]), "EXT: need.obj")
            helper = shutil.copyfile(MACRO / "dumpobj.exe", script.with_name("dumpobj.exe"))
            self.verify(helper, (MACRO / "dumpobj.exe").read_bytes())
            self.report(standalone("need.obj"), "EXT: need.obj")
