"""Windows qualification for ODS2's Perl message compiler and its catalog consumer."""
import ast
import hashlib
import os
from pathlib import Path
import re
import runpy
from unittest.mock import patch

ODS2 = Path(__file__).resolve().parents[1]
REPO = ODS2.parents[1]
BUILD = REPO / "bld/winlibs-x64"
INSTALL = REPO / "bld/install/winlibs-x64"
GCC = Path(r"C:\gcc-winlibs-x86_64\bin\gcc.exe")
external = runpy.run_path(str(REPO / "converters/support/prom_checks.py"))["external"]
EXAMPLE = b".FACILITY ODS2,^D84\n.SEVERITY SUCCESS\nONE <first entry>\n.END\n"


def definitions(text):
    return {k: int(v) for k, v in re.findall(rb"^#define[ \t]+([\w$]+)[ \t]+(\d+)\b", text, re.M)}


def table_sections(path):
    return path.read_bytes().split(b"#ifdef GENERATE_FACTAB", 1)[1]


def reference_catalog():
    """Read the shipped C initializers independently, including portable format codes."""
    source = (ODS2 / "default.md").read_text(encoding="ascii")
    facilities = [(int(n), name.encode()) for name, n in
                  re.findall(r'^\{ "(\w+)", UINT32_C\((\d+)\)\},', source, re.M)]
    pri = {f"PRI{kind}{bits}": bytes((1, 65 + i * 4 + j))
           for i, kind in enumerate("ouXd") for j, bits in enumerate((8, 16, 32, 64))}
    messages = {}
    for ident, text, code, nargs in re.findall(
            r'^\{ "(\w+)", (.*), UINT32_C\(0x([0-9A-F]+)\), UINT32_C\((\d+)\) \},', source, re.M):
        parts = re.findall(r'"(?:\\.|[^"\\])*"|PRI[ouXd](?:8|16|32|64)', text)
        if "".join(parts) != text:
            raise ValueError(text)
        portable = b"".join(ast.literal_eval(p).encode("latin1") if p.startswith('"') else pri[p] for p in parts)
        messages[int(code, 16)] = (ident.encode(), portable, int(nargs))
    return facilities, messages


def read_catalog(case, path):
    fields = iter(path.read_bytes().split(b"\0"))
    header = next(fields)
    case.assertRegex(header, rb"^MSGV003[0-9a-f]{16}$")
    facilities = []
    for _ in range(int(header[7:15], 16)):
        rec = next(fields)
        facilities.append((int(rec[:8], 16), rec[8:]))
    messages = {}
    for _ in range(int(header[15:], 16)):
        rec = next(fields)
        code = int(rec[:8], 16)
        case.assertNotIn(code, messages)
        messages[code] = (rec[16:], next(fields), int(rec[8:16], 16))
    case.assertEqual(list(fields), [b"VGSM003", b""])
    return facilities, messages


class Checks(ConverterTest):
    def setUp(self):
        super().setUp()
        self.patcher = patch.dict(os.environ, LC_ALL="C", ODS2INIT=str(self.work / "empty.ini"),
                                  HOMEDRIVE="G:", HOMEPATH=str(self.work)[2:])
        self.patcher.start()
        self.addCleanup(self.patcher.stop)
        self.make("empty.ini", b"; isolated ODS2 test\n")
        self.data = ODS2
        self.bin = ODS2
        if self.executable.parent == INSTALL / "bin":
            self.data = INSTALL / "share/ods2/message"
            self.bin = INSTALL / "bin"
        elif self.executable.parent != ODS2:
            self.bin = BUILD / "ods2/bin"

    def generate(self, output, *args):
        p = self.run_tool(*args, output)
        self.assertEqual((p.stdout, p.stderr), (b"", b""))
        return self.work / output

    def assemble_catalog(self, table, output):
        writer = self.work / "table-writer.exe"
        log = external(self, GCC, "-std=gnu11", "-O2", "-Wall", "-Wextra", '-DTABLEFILE="' + table.name + '"',
                       "-I", self.work, ODS2 / "genmsg.c", "-o", writer)
        self.assertEqual(log.strip(), "")
        self.assertEqual(external(self, writer, "-q", output), "")
        return self.work / output

    def show_messages(self, catalog, *codes):
        return external(self, self.bin / "ods2.exe", "set", "error_exit", "$", "set", "message", catalog,
                        "$", "show", "message", *codes, "$", "show", "message", "$", "exit")

    def test_cli_streams(self):
        help_text = self.run_tool("-h").stdout
        for option in (b"-b ", b"-h ", b"-m ", b"-q ", b"-t "):
            self.assertIn(option, help_text)
        for args in [(), ("-",)]:
            p = self.run_tool(*args, stdin=EXAMPLE)
            self.assertEqual(p.stderr, b"")
            self.assertEqual(definitions(p.stdout), {b"ODS2_FACILITY": 2132, b"ODS2_ONE": 0x08548009})
            self.assertNotIn(b"#ifdef GENERATE_MSGTAB", p.stdout)
        named = self.make("first & one's.msg", EXAMPLE)
        second = EXAMPLE.replace(b"ONE <first entry>", b".BASE 2\nTWO <second entry>")
        for inputs in [(named, "-"), ("-", named)]:
            p = self.run_tool("-qt", *inputs, "-", stdin=second)
            self.assertEqual(p.stderr, b"")
            self.assertEqual(definitions(p.stdout)[b"ODS2_TWO"], 0x08548011)
            self.assertIn(b"first entry", p.stdout)
            self.assertIn(b"second entry", p.stdout)

    def test_backups_and_failures(self):
        src = self.make("in.msg", EXAMPLE)
        out = self.make("with space.h", b"previous header")
        bak = self.make("with space.h.bak", b"older header")
        msg = self.run_tool("-b", src, out)
        self.assertIn(b"Saved ", msg.stderr)
        self.assertEqual(msg.stdout, b"")
        self.verify(bak, b"older header")
        self.verify(self.work / "with space.h.bak.1", b"previous header")
        old = out.read_bytes()
        for args in [("-q", "missing.msg", out), ("-qb", "missing.msg", out), ("-z", src, out),
                     ("-q", src, self.work), ("-q", src, self.work / "no-directory/out")]:
            p = self.run_tool(*args, code=1)
            self.assertTrue(p.stderr)
            self.assertEqual(p.stdout, b"")
            self.verify(out, old)
        self.assertFalse((self.work / "with space.h.bak.2").exists())
        before = set(self.work.iterdir())
        with out.open("rb") as locked:
            for options, diagnostic in [("-q", b"Can't publish"), ("-qb", b"Can't back up")]:
                p = self.run_tool(options, src, out, code=1)
                self.assertIn(diagnostic, p.stderr)
                self.verify(out, old)
            p = self.run_tool("-q", src, stdout=locked, code=1)
            self.assertIn(b"Error writing", p.stderr)
        self.assertEqual(set(self.work.iterdir()), before)
        self.run_tool("-qb", src, src)
        self.verify(self.work / "in.msg.bak", EXAMPLE)
        self.assertIn(b"ODS2_ONE", src.read_bytes())

    def test_language_and_limits(self):
        source = b""".FACILITY ODS2,^O124
.LITERAL ODS2_A = ODS2_B + 1
.LITERAL ODS2_B = ODS2_C + 1
.LITERAL ODS2_C = ((^X10 - ^D1)@3) / 2 + (2*^O3)
.SEVERITY INFORMATIONAL
.BASE ^XFFF
LAST <quote "x" 90% !UL!/!AZ !3*-!*=> /IDENT:ALIAS/FAO_COUNT=^D2/FATAL
.END
.FACILITY UNUSED,1
IGNORE <ignored> /SUCCESS
.END
"""
        p = self.run_tool("-qt", stdin=source)
        self.assertEqual(p.stderr, b"")
        defs = definitions(p.stdout)
        self.assertEqual([defs[k] for k in (b"ODS2_A", b"ODS2_B", b"ODS2_C", b"ODS2_LAST")],
                         [68, 67, 66, 0x0854fffc])
        self.assertNotIn(b"IGNORE", p.stdout)
        self.assertRegex(p.stdout, rb'MSG\(ODS2_LAST\s*, ALIAS\s*, "quote \\"x\\" 90%% %"PRIu32"\\n%s ---=", 2\)')
        for line, err in [(b".BASE 4096", b"too big"), (b".BASE 4095\nX <ok>\nY <too far>", b"4096"),
                          (b".BASE ^O89", b"Unrecognized value"), (b"BAD <text> /WRONG", b"/WRONG"),
                          (b".LITERAL ODS2_A = ODS2_B\n.LITERAL ODS2_B = ODS2_A", b"Unresolved literal"),
                          (b".LITERAL ODS2_X = (1 + 2", b"Missing ')'"), (b".SEVERITY BAD", b"Unknown severity")]:
            p = self.run_tool("-q", stdin=EXAMPLE.replace(b"ONE <first entry>", line), code=1)
            self.assertIn(err, p.stderr)
            self.assertEqual(p.stdout, b"")

    def test_header_preseeding(self):
        h = self.make("severity.h", b"#define SS$_NORMAL 0x1\n#define SS$_ONEMORE 011\n")
        data = self.make("unmessage.msg", b".FACILITY SYSTEM,0 /SHARED /SYSTEM\n.SEVERITY WARNING\n.BASE 0\n"
                         b"_00000000 <normal> /IDENT=NORMAL\n_00000008 <one more> /IDENT=ALTERNATE\n.END\n")
        msg = self.generate("rebuilt.msg", "-qm", h, data)
        table = self.generate("sample.mt", "-qt", msg)
        dd = definitions(table.read_bytes())
        self.assertEqual((dd[b"SS$_NORMAL"], dd[b"SS$_ONEMORE"]), (1, 9))
        self.assertRegex(table.read_bytes(), rb'MSG\(SS\$_ONEMORE\s*, ALTERNATE\s*, "one more", 0\)')

    def test_distribution_and_reconstruction(self):
        vms, english = self.data / "vms_messages_en_us.msg", self.data / "en_us.msg"
        defs = definitions((ODS2 / "ssdef.h").read_bytes())
        self.assertEqual(len(defs), 1464)
        self.assertEqual(definitions(self.generate("english.h", "-q", vms, english).read_bytes()), defs)
        direct = self.generate("direct.mt", "-qt", vms, english)
        raw = self.generate("vms.msg", "-qm", self.data / "vms_msgdefs.h", self.data / "vms_msgdump.en_us.msg")
        joined = self.generate("joined.msg", "-qm", vms, english)
        for i, inputs in enumerate([(raw, english), (joined,), (ODS2 / "ssdef.msg",)]):
            t = self.generate(f"back{i}.mt", "-qt", *inputs)
            self.assertEqual(definitions(t.read_bytes()), defs)
            self.assertEqual(table_sections(t), table_sections(direct))
        self.record["definitionCount"] = len(defs)
        self.record["tableSectionsSha256"] = hashlib.sha256(table_sections(direct)).hexdigest()

    def test_full_english_catalog(self):
        table = self.generate("english.mt", "-qt", self.data / "vms_messages_en_us.msg", self.data / "en_us.msg")
        product = self.assemble_catalog(table, "english.mdf")
        expected = reference_catalog()
        self.assertEqual(tuple(map(len, expected)), (22, 1378))
        self.assertEqual(read_catalog(self, product), expected)
        self.assertEqual(expected[1][0x08559f44], (b"NOMEM", b"out of memory expanding %s", 1))
        native = self.work / "default.mdf"
        external(self, self.bin / "genmsg.exe", "-q", native)
        self.verify(native, product.read_bytes())
        self.verify(self.bin / "ods2_en_us.mdf", product.read_bytes())
        built_in = self.work / "default-data.c"
        external(self, self.work / "table-writer.exe", "-dq", built_in)
        self.assertEqual(built_in.read_bytes().split(b"#ifdef GENERATE_FACTAB", 1)[1].splitlines(),
                         (ODS2 / "default.md").read_bytes().split(b"#ifdef GENERATE_FACTAB", 1)[1].splitlines())
        shown = self.show_messages(product, "1", "0x08621320")
        self.assertIn("%SYSTEM-S-NORMAL, normal successful completion", shown)
        self.assertIn("%TYPE-W-OPENIN, error opening %s as input", shown)
        self.assertIn(str(product), shown)
        self.record.update(facilities=len(expected[0]), messages=len(expected[1]))

    def test_translated_catalog_in_ods2(self):
        english = (self.data / "en_us.msg").read_bytes().replace(
            b"Message definition file: !AZ", b"Active test catalog: !AZ")
        english += b"\n.FACILITY TYPE,98\n.BASE 123\nNEWENTRY <Translated text from G drive> /SUCCESS\n.END\n"
        src = self.make("translated & extended.msg", english)
        table = self.generate("custom.mt", "-qt", self.data / "vms_messages_en_us.msg", src)
        self.assertNotIn(b"TYPE_NEWENTRY", definitions((ODS2 / "ssdef.h").read_bytes()))
        product = self.assemble_catalog(table, "translated.mdf")
        code = 0x086283d9
        self.assertEqual(definitions(table.read_bytes())[b"TYPE_NEWENTRY"], code)
        facilities, messages = read_catalog(self, product)
        self.assertEqual((len(facilities), len(messages)), (22, 1379))
        self.assertEqual(messages[code], (b"NEWENTRY", b"Translated text from G drive", 0))
        shown = self.show_messages(product, hex(code))
        self.assertIn("%TYPE-S-NEWENTRY, Translated text from G drive", shown)
        self.assertIn("%ODS2-I-MSGFILE, Active test catalog: " + str(product), shown)
