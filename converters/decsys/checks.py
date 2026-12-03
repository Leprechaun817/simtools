import hashlib
from pathlib import Path
import runpy
import shutil
import struct
import zipfile

support = Path(__file__).resolve().parents[1] / "support"
files = runpy.run_path(str(support / "tape_convert_checks.py"))
reject = runpy.run_path(str(support / "tpc_checks.py"))["reject"]
run_simulator = runpy.run_path(str(support / "dectape_checks.py"))["run_simulator"]
leader = bytes(256 * 4)

boot = r"""set on
on error goto failed
set dt enabled
attach -e dt2 rebuilt.dtp
attach -n dt3 scratch.dtp
load decsys.rim 17640
set runlimit 40 seconds
send after=100000,delay=100000
expect "GA " goto contents
run
goto failed
:contents
send "CONTEN!"
expect ")" goto selectfiles
continue
goto failed
:selectfiles
send "S,L,W!"
expect "\nGA " goto complete
continue
goto failed
:complete
detach dt2
detach dt3
echo DECSYS_DIRECTORY_COMPLETE
exit
:failed
set noon
detach dt2
detach dt3
exit 1
"""


class Checks(ConverterTest):
    def test_decsys7_kit_and_native_contents(self):
        kit = Path(r"D:\GitHub\CS_Printf_Library\artifacts\SimtoolsArchiveReview\references\decsys\decsys.zip")
        sha = hashlib.sha256(kit.read_bytes()).hexdigest()
        self.assertEqual(sha, "b701017e07b19abf673c0c2d88f3b88ee5a88f3a5be6158c78bc5bd61cff7fee")
        self.record["archive"] = dict(path=str(kit), sha256=sha)
        with zipfile.ZipFile(kit) as archive:
            distributed = archive.read("decsys.dtp")
            loader = archive.read("decsys.rim")
        self.assertEqual(hashlib.sha256(distributed).hexdigest(),
                         "5bad48493ab138f227cd56b8bdb54feda8bc862dc156ae819921c27956d70d49")
        self.assertEqual(hashlib.sha256(loader).hexdigest(),
                         "c3228a3e8bcc7a61875541d0600dcf564edb3aa98808054d324f49c5a3975ed9")
        self.assertEqual(distributed[:1024], bytes.fromhex("ff ff 03 00") * 256)
        body = distributed[1024:]
        self.assertEqual(len(body), 98049 * 4)
        listing = b"".join(b"%d\n" % v for v in struct.iter_unpack("<I", body))
        self.assertEqual(hashlib.sha256(listing).hexdigest(),
                         "4b2c42ea8cc88906b2733230e70749d3d6cc3554ca10b655a230c151de5f09c5")
        src = self.make("system.txt", listing)
        self.run_tool(src)
        out = src.with_suffix(".dtp")
        expected = leader + body
        self.assertEqual(hashlib.sha256(expected).hexdigest(),
                         "e3344eb1e218a58329572f28e4bda195cbd59bd9fdd8c76577afc112298a7c67")
        self.verify(out, expected)
        self.verify(src, listing)
        shutil.copyfile(out, self.work / "rebuilt.dtp")
        self.make("decsys.rim", loader)
        self.make("published.dtp", distributed)
        reference_boot = boot.replace("rebuilt.dtp", "published.dtp").replace("scratch.dtp", "reference-scratch.dtp")
        directories = []
        for script in (reference_boot, boot):
            log = run_simulator(self, "pdp7", script)
            self.assertIn("DT2: 18b/36b format", log)
            lines = log.splitlines()
            start = lines.index("S,L,W!") + 1
            end = lines.index("GA DECSYS_DIRECTORY_COMPLETE", start)
            directories.append(lines[start:end])
        reference_directory, rebuilt_directory = directories
        self.assertEqual(rebuilt_directory, reference_directory)
        for entry in ("CAB DECSYS7 COPY   15 JUNE 1966", "CONTEN S 0007", "FORTRN S 0047",
                      "EDIT S 0076", "SQRTF., L 0127"):
            self.assertIn(entry, rebuilt_directory)
        self.verify(out, expected)

    def test_decimal_grammar_and_signed_words(self):
        src = self.make("words", b"\t+00010 -0 \v-1\f+262143\r\n262144+2147483647-2147483648")
        self.run_tool(src)
        self.verify(src.with_suffix(".dtp"), leader + bytes.fromhex(
            "0a000000 00000000 ffffffff ffff0300 00000400 ffffff7f 00000080"))

    def test_empty_eof_and_windows_text(self):
        for text, tail in ((b"", b""), (b"\r\n \t\f\v", b""), (b"\x1a99", b""),
                           (b"42\x1a99", b"\x2a\0\0\0"), (b" \r\n9", b"\x09\0\0\0"),
                           (b"0" * 8000 + b"13", b"\x0d\0\0\0")):
            src = self.make("text.dat", text)
            self.run_tool(src)
            self.verify(src.with_suffix(".dtp"), leader + tail)

    def test_record_boundaries_and_last_word(self):
        for count in (1, 255, 256, 257, 513):
            values = [((i << 8) + i + 1) for i in range(count)]
            src = self.make("blocks.dec", b"\r\n".join(str(v).encode() for v in values))
            self.run_tool(src)
            self.verify(src.with_suffix(".dtp"), leader + struct.pack(f"<{count}I", *values))

    def test_invalid_text_and_overflow_preserve_output(self):
        for text in (b"x", b"+", b"1 -", b"10,", b"5 0x20", b"1\x002",
                     b"2 3\n+2147483648", b"-2147483649", b"9" * 99,
                     b"1\n" * 257 + b"unexpected"):
            reject(self, text, "bad.txt", ".dtp")

    def test_paths_and_batch(self):
        files["paths"](self, b"1193046", leader + bytes.fromhex("56 34 12 00"), ".dtp")

    def test_input_and_output_failures(self):
        files["failures"](self, b"17", ".dtp")
