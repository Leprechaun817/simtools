"""Byte, archive and deployment checks for the CDC 1700 COSY utility."""
from difflib import SequenceMatcher
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import struct
import subprocess
import tempfile

REPO = Path(__file__).resolve().parents[2]
REF = Path(r"D:\GitHub\CS_Printf_Library\artifacts\SimtoolsArchiveReview\references\cosy")
EOC = b"_^"
EOD = b"__"
CRLF = b"\r\n"
RUN = re.compile(rb"_[\x21-\x25\x27-\x5d]")


def pack_card(card):
    def pack_run(match):
        count, tail = divmod(len(match[0]), 62)
        # Residual trailing spaces are implicit in the compact interchange convention.
        if match.end() == len(card):
            tail = 0
        residual = b" " * tail if tail < 3 else bytes([95, tail + (30 if tail < 8 else 31)])
        return b"_]" * count + residual
    return re.sub(b" +", pack_run, card) + EOC


def compact(name, rows):
    return b"".join(pack_card(c) for c in [name.ljust(7) + b"CSY/", *rows, b"       END/"])


def padded(data):
    return data + bytes(-len(data) % 384)


def text_rows(rows):
    return b"".join(row.rstrip(b" ") + CRLF for row in rows)


def tape_files(image):
    files = [[]]
    pos = 0
    while pos < len(image):
        length, = struct.unpack_from("<I", image, pos)
        pos += 4
        if not length:
            files.append([])
            continue
        data = image[pos:pos + length]
        pos += length + length % 2
        trailer, = struct.unpack_from("<I", image, pos)
        if len(data) != length or trailer != length:
            raise ValueError("Archive record length mismatch")
        pos += 4
        files[-1].append(data)
    return files


def native(name, tag, lines, header_size):
    label = name.ljust(7) + b"CSY/ "
    label = label.ljust(header_size, b" " if header_size == 80 else b"\0")
    body = b"".join(pack_card(tag + line) for line in lines)
    return label + body + EOD + b"\0       END/ " + b"\0\x0f\0"


class Checks(ConverterTest):
    def ref(self, name, expected):
        path = REF / name
        data = path.read_bytes()
        sha = hashlib.sha256(data).hexdigest()
        self.assertEqual(sha, expected)
        self.record.setdefault("references", []).append(dict(path=str(path), sha256=sha))
        return data

    def peer(self, *args):
        receipt = REPO / "bld/winlibs-x64/rawtap/qualification.json"
        q = json.loads(receipt.read_text())
        exe = REPO / "extracters/rawtap/rawtap.exe"
        sha = hashlib.sha256(exe.read_bytes()).hexdigest()
        self.assertEqual(q["status"], "passed")
        ident = next(c["executable"] for c in q["copies"] if c["role"] == "utility")
        self.assertEqual(sha, ident["sha256"].lower())
        self.assertEqual(sha, "5c67b11d8b08f89715c7cfe110762cfc25fbf23443191335e7e91af1dac33788")
        argv = [str(exe), *map(str, args)]
        windows = Path(os.environ["SystemRoot"])
        env = dict(os.environ, PATH=os.pathsep.join(map(str, (windows / "System32", windows))))
        p = subprocess.run(argv, cwd=self.work, env=env, capture_output=True, timeout=45)
        self.record.setdefault("rawtap", []).append(dict(argv=argv, sha256=sha, exitCode=p.returncode,
                                                        stderr=p.stderr.decode(errors="replace")))
        self.assertEqual(p.returncode, 0, p.stderr)

    def historical(self, archive, sha, member, output_name, expected_count, output_hash):
        image = self.ref(archive, sha)
        card_files = tape_files(image)
        records = card_files[member - 1]
        # The outer SIMH record structure and the two native label records are
        # known independently of the converter. Decode the compressed body by tokens.
        body = b"".join(records[1:]).split(EOD, 1)[0]
        rows = body.split(EOC)
        self.assertEqual(rows.pop(), b"")
        def expand(m):
            code = m[0][1]
            return b" " * (code - (30 if code < 38 else 31))
        tag = b"0" if member == 6 else b"1"
        self.assertTrue(all(r.startswith(tag) for r in rows))
        rows = [RUN.sub(expand, r[1:]).rstrip(b" ") for r in rows]
        self.assertEqual(len(rows), expected_count)
        self.assertTrue(all(len(r) <= 80 for r in rows))
        expected = text_rows(rows)
        self.assertEqual(hashlib.sha256(expected).hexdigest(), output_hash)
        tape = self.make("capture.tap", image)
        self.peer("-e", tape)
        member_file = self.work / f"{member:05}.dat"
        self.verify(member_file, b"".join(records))
        self.run_tool("-d", member_file)
        restored = self.work / output_name
        self.verify(restored, expected)
        name = output_name.removeprefix("deck_").encode() if output_name.startswith("deck_") else b""
        self.run_tool("-c", "repacked.csy", restored)
        compact_bytes = padded(compact(name, rows))
        self.verify(self.work / "repacked.csy", compact_bytes)
        restored.write_bytes(b"previous extraction")
        self.run_tool("repacked.csy")
        self.verify(restored, expected)
        self.record["sourceCards"] = len(rows)
        return rows, card_files

    def test_msos5_sysdat(self):
        rows, _ = self.historical("MSOS5_SL136.tap",
            "bb086aac83ce679d50522c43b4cbdc6b20906ae44ca01d42525d7c7484b42042", 6,
            "00000.deck", 2923, "b457089643937680d11e21b209108c8c5852c320a44798b146d7a62748796e91")
        asm = self.ref("custom2-sysdat.asm", "e2d770b1822878c54c196a07e7ab4ab8078723a73e478dac14d0905d9fadef93")
        companion = [b"       OPT  LPC"] + [r.rstrip(b" ") for r in asm.splitlines()]
        self.assertEqual([i + 1 for i,(a,b) in enumerate(zip(companion, rows)) if a != b], [8,541])
        for i in (7,540):
            companion[i] = companion[i].replace(b"SIMH ", b"EXXON")
        self.assertEqual(rows, companion)

    def test_lpprep_fortran(self):
        rows, files = self.historical("LPPREP_COSY_SOURCE_11-27-78.tap",
            "4df0e8cb578645089fb92f815fd33c1c3bbb9455e1bb003e83a166d283649e4a", 1,
            "deck_LPPREP", 1002, "ade78a9968b604af541c070dc9639dacb9eae69ff29c1c8ff10c5c2c2dad2d0f")
        self.assertEqual(rows[0], b"      PROGRAM LPPREP")
        self.assertEqual(rows[-1], b"      END")
        plain = [r[:72].rstrip(b" ") for r in files[2]
                 if len(r) == 80 and r[75:].isdigit() and not r.startswith(b"\x13\0")]
        blocks = SequenceMatcher(None, rows, plain, autojunk=False).get_matching_blocks()
        self.assertEqual((len(plain), sum(m.size for m in blocks), max(m.size for m in blocks)),
                         (839, 805, 92))

    def test_every_space_code_and_literal(self):
        rows = [b" " * n + b"X" for n in range(80)]
        rows += [b"Z" + b" " * n for n in range(80)]
        rows += [bytes(c for c in range(32,95) if c != 38), b"", b"^", b"  A  B   C"]
        src = self.make("deck_MAX", text_rows(rows[:80]) + b"".join(r + b"\n" for r in rows[80:]))
        self.run_tool("-c", "runs.csy", src)
        self.verify(self.work / "runs.csy", padded(compact(b"MAX", rows)))
        self.run_tool("runs.csy")
        self.verify(src, text_rows(rows))

    def test_80_columns_and_input_endings(self):
        for n in (0, 1, 78, 79, 80):
            row = b"A" * n
            src = self.make("source", row + b"\r\n" + row + b"\n" + row)
            rows = [row, row] + ([row] if n else [])
            self.run_tool("-c", "cards", src)
            self.verify(self.work / "cards", padded(compact(b"", rows)))
            self.run_tool("-d", "cards")
            self.verify(self.work / "00000.deck", text_rows(rows))
        empty = self.make("empty", b"")
        self.run_tool("-c", "cards", empty)
        self.run_tool("cards")
        self.verify(self.work / "00000.deck", b"")

    def test_padding_and_block_splits(self):
        for target in (383,384,385,767,768,769):
            full, rem = divmod(target - len(compact(b"", [])), 82)
            rows = [b"X" * 80] * full + [b"Y" * (rem - 2)]
            self.assertEqual(len(compact(b"", rows)), target)
            self.make("cards.txt", text_rows(rows))
            self.run_tool("-c", "boundary", "cards.txt")
            self.verify(self.work / "boundary", padded(compact(b"", rows)))
            self.run_tool("boundary")
            self.verify(self.work / "00000.deck", text_rows(rows))
        # The EOC prefix sits at the last byte of a physical block.
        data = (b"A" * 74 + EOC) * 5 + b"XYZ" + EOC
        self.assertEqual(data[383:385], EOC)
        self.make("split", data)
        self.run_tool("split")
        self.verify(self.work / "00000.deck", text_rows([b"A" * 74] * 5 + [b"XYZ"]))

    def test_multiple_named_unnamed_and_prefixed_paths(self):
        with tempfile.TemporaryDirectory(dir=self.work, suffix=".dir") as sub:
            first = Path(sub) / "deck_SIXABC"
            first.write_bytes(b"A\n")
            paths = [first, self.make("unnamed", b"1\n"), self.make("deck_X", b"\n"),
                     self.make("deck_toolong", b"END")]
            res = self.run_tool("-c", "batch", *paths)
            self.assertIn(b"unnamed", res.stderr)
            self.verify(self.work / "batch", padded(compact(b"SIXABC",[b"A"]) + compact(b"",[b"1"]) +
                                                    compact(b"X",[b""]) + compact(b"",[b"END"])))
            self.run_tool("batch")
            for name,text in [("deck_SIXABC",b"A\r\n"),("00001.deck",b"1\r\n"),("deck_X",CRLF),
                              ("00003.deck",b"END\r\n")]:
                self.verify(self.work / name, text)

    def test_unwrapped_cards_controls_and_duplicate_names(self):
        self.make("members", b"0123_^AB\0C_^__" + compact(b"TWO",[b"123"]) +
                  compact(b"TWO",[b"SECOND"]) + compact(b"X:Y",[b"THIRD"]) +
                  pack_card(b"       CSY/") + b"_^" + EOD)
        self.run_tool("-d", "members")
        for name, rows in [("00000.deck",[b"0123",b"ABC"]),("deck_TWO",[b"123"]),
                           ("00002.deck",[b"SECOND"]),("00003.deck",[b"THIRD"]),("00004.deck",[b""])]:
            self.verify(self.work / name, text_rows(rows))
        for data in (b"", bytes(384), EOD, pack_card(b"       END/")):
            self.make("empty.csy", data)
            self.run_tool("empty.csy")

    def test_native_members_and_numeric_first_column(self):
        self.make("native.csy", native(b"FIRST", b"0", [b"0SOURCE", b"N" * 80], 384) +
                  native(b"", b"1", [b"1SOURCE", b""], 80))
        self.run_tool("native.csy")
        self.verify(self.work/"deck_FIRST", text_rows([b"0SOURCE", b"N" * 80]))
        self.verify(self.work/"00001.deck", text_rows([b"1SOURCE", b""]))
        self.make("compact.csy", b"       CSY/".ljust(80) + EOC + b"0123_^")
        self.run_tool("compact.csy")
        self.verify(self.work/"00000.deck", b"0123\r\n")

    def test_invalid_source_preserves_archive(self):
        for data in [b"x", b"X&Y", b"underscore_", b"_", b"X\0Y", b"A\x1aB", b"A\tB", b"\xff",
                     b"ABC\rDEF", b"A" * 81, b"X" + b" " * 80 + b"\n", b"       END/\n"]:
            self.make("archive", b"previous")
            self.make("bad", data)
            self.assertTrue(self.run_tool("-c", "archive", "bad", code=4).stderr)
            self.verify(self.work / "archive", b"previous")
        self.assertFalse(list(self.work.glob(".cosy-*.tmp")))

    def test_invalid_packed_input_preserves_current_deck(self):
        for bad in [b"_", b"_&", b"_ ", b"_\x80", b"unfinished", b"X__", b"X\x1aY_^",
                    b"A" * 81 + EOC, b"_]_]" + EOC]:
            self.make("deck_OK", b"previous")
            self.make("bad", pack_card(b"OK     CSY/") + b"GOOD_^" + bad)
            self.assertTrue(self.run_tool("bad", code=4).stderr)
            self.verify(self.work / "deck_OK", b"previous")
        for data in [native(b"OK", b"2", [b"X"], 80), native(b"OK", b"1", [b"X"], 384) + b"junk",
                     b"OK     CSY/".ljust(80) + b"1X_^"]:
            self.make("bad", data)
            self.run_tool("bad", code=4)
            self.verify(self.work / "deck_OK", b"previous")
        self.assertFalse(list(self.work.glob(".cosy-*.tmp")))

    def test_paths_aliases_and_io_errors(self):
        out = self.make("archive", b"old archive")
        src = self.make("deck_A", b"CARD\n")
        self.run_tool("-c", out, src, "missing", code=2)
        self.verify(out, b"old archive")
        alias = self.work / "other.name"
        os.link(src, alias)
        self.run_tool("-c", alias, src, code=2)
        self.verify(src, b"CARD\n")
        alias.unlink()
        self.make("deck_A", compact(b"A",[b"X"]))
        self.run_tool("deck_A", code=2)
        self.verify(src, compact(b"A",[b"X"]))
        os.link(src, alias)
        self.run_tool(alias, code=2)
        self.verify(alias, compact(b"A",[b"X"]))
        out.chmod(stat.S_IREAD)
        try:
            self.run_tool("-c", out, self.make("good", b"X"), code=3)
            self.verify(out, b"old archive")
        finally:
            out.chmod(stat.S_IREAD | stat.S_IWRITE)
        self.run_tool("missing", code=2)
        self.run_tool("NUL", code=2)
        self.assertFalse(list(self.work.glob(".cosy-*.tmp")))

    def test_cli_modes_and_long_paths(self):
        for args in [(), ("-c",), ("-c","out"), ("-d",), ("-x",), ("one","extra")]:
            self.assertTrue(self.run_tool(*args, code=1).stderr)
        path = Path("\\\\?\\" + str(self.work / ("L" * 233 + ".csy")))
        self.make("deck_A", b"X")
        self.run_tool("-dc", path, "deck_A")
        self.verify(path, padded(compact(b"A",[b"X"])))
        self.run_tool("-cd", path)
        self.verify(self.work / "deck_A", b"X\r\n")
        self.make("-named", padded(compact(b"A",[b"Y"])))
        self.run_tool("--", "-named")
        self.verify(self.work / "deck_A", b"Y\r\n")

    def test_cdc1700_tape_readback(self):
        # A second block ensures this is a record boundary, independent of EOF.
        row = b"0123456789ABCDEF" * 5
        self.make("deck_SAMPLE", text_rows([row] * 6))
        self.run_tool("-c", "packed.csy", "deck_SAMPLE")
        expected = padded(compact(b"SAMPLE", [row] * 6))
        self.verify(self.work / "packed.csy", expected)
        self.peer("-c", "readback.tap", "-r", "384", "packed.csy")
        tape = (self.work / "readback.tap").read_bytes()
        self.assertEqual(tape_files(tape)[0], [expected[:384], expected[384:]])
        self.peer("-e", "readback.tap")
        self.verify(self.work / "00001.dat", expected)
        self.run_tool("-d", "00001.dat")
        self.verify(self.work / "deck_SAMPLE", text_rows([row] * 6))

        sim = Path(r"D:\GitHub\simh\BIN\Win32\cdc1700.exe")
        script = self.make("read.ini", (
            "set on\non error exit 1\nset cpu 32k\nset mt enabled\nset mt type=1732-A\n"
            "attach -vr mt0 readback.tap\nbreak 16\nset noon\nboot mt0\n"
            "set on\non error exit 1\nex p\nex 1a\nex 5000-50bf\ndetach mt0\nexit\n"
        ).encode("ascii"))
        windows = Path(os.environ["SystemRoot"])
        env = dict(os.environ, PATH=os.pathsep.join(map(str, (windows / "System32", windows))))
        result = subprocess.run([str(sim), "-q", script.name], cwd=self.work, env=env,
                                stdin=subprocess.DEVNULL, capture_output=True, timeout=20)
        transcript = (result.stdout + result.stderr).decode(errors="replace")
        sha = hashlib.sha256(sim.read_bytes()).hexdigest()
        self.record["simh"] = dict(path=str(sim), sha256=sha, script=script.read_text(),
                                   exitCode=result.returncode, transcript=transcript)
        self.assertEqual(result.returncode, 0, transcript)
        self.assertIn("Breakpoint, P: 0016", transcript)
        self.assertNotIn("%SIM-ERROR", transcript)
        dumped = {int(addr,16): int(value,16) for addr,value in
                  re.findall(r"(?im)^([0-9a-f]{4}):[ \t]+([0-9a-f]{4})\b", transcript)}
        self.assertEqual(dumped.pop(0x1a), 0x50c0)
        self.assertEqual(dumped, dict(enumerate(struct.unpack(">192H", expected[:384]), 0x5000)))
