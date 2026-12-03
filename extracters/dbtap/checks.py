from datetime import date
import hashlib
import os
from pathlib import Path
import runpy
import struct
import subprocess

tape = runpy.run_path(str(Path(__file__).resolve().parents[2] / "converters/support/tape_checks.py"))
record, mark, eom = tape["record"], tape["MARK"], tape["EOM"]
alphabet = " ABCDEFGHIJKLMNOPQRSTUVWXYZ$.%0123456789"


def rad(text):
    value = 0
    for char in text.ljust(3):
        value = 40 * value + alphabet.index(char)
    return value


def label(name, ext, *, short=False, project=1, programmer=1, protection=0o233, stamp=1):
    stem = name.ljust(9)
    base = struct.pack("<3HBB2H", rad(stem[:3]), rad(stem[3:6]), rad(ext),
                       programmer, project, protection, stamp)
    return base if short else base + struct.pack("<H", rad(stem[6:9]))


def written_date(case, path, before):
    after = date.today()
    word = struct.unpack_from("<H", path.read_bytes(), 4 + 10)[0]
    possible = [(d.year-1970)*1000 + d.timetuple().tm_yday for d in (before, after)]
    case.assertIn(word, possible)
    return word


def run_fsio(case, lines, expected_error=None):
    exe = Path(__file__).resolve().parents[2] / "converters/fsio/fsio.exe"
    control = case.make("commands.txt", ("\n".join(lines) + "\n").encode("ascii"))
    windows = Path(os.environ["SystemRoot"])
    env = dict(os.environ, PATH=os.pathsep.join(map(str, [windows/"System32", windows])))
    env.pop("FSioForceLocal", None)
    env.pop("FSioDebugLog", None)
    run = subprocess.run([str(exe), "-q", str(control)], cwd=case.work, env=env, input=b"",
                         capture_output=True, timeout=30)
    with exe.open("rb") as stream:
        sha = hashlib.file_digest(stream, "sha256").hexdigest()
    case.record.setdefault("fsio", []).append(dict(exe=str(exe), sha256=sha, input=lines,
        exitCode=run.returncode, stdout=run.stdout.decode(errors="replace"),
        stderr=run.stderr.decode(errors="replace")))
    case.assertEqual(run.returncode, 0, run.stderr)
    if expected_error is None:
        case.assertEqual(run.stderr, b"")
    else:
        case.assertIn(expected_error, run.stderr)
    return run.stdout


class Checks(ConverterTest):
    def test_extended_and_short_headers_with_append(self):
        path = self.work / "mixed.tap"
        payload = bytes(range(256)) * 2 + b"\r\n\x1a"
        src = self.make("abcdefghi.bin", payload)
        before = date.today()
        self.run_tool("-c", "-P", "12,34", path, src)
        stamp = written_date(self, path, before)
        first = record(label("ABCDEFGHI", "BIN", project=0o12, programmer=0o34, stamp=stamp))
        first += record(payload[:512]) + record(payload[512:]) + mark
        self.verify(path, first + mark)
        empty = self.make("longempty.txt", b"")
        self.run_tool("-a", "-S", path, empty.as_posix())
        second_date = struct.unpack_from("<H", path.read_bytes(), len(first)+14)[0]
        self.assertIn(second_date, [stamp, (date.today().year-1970)*1000 + date.today().timetuple().tm_yday])
        self.verify(path, first + record(label("LONGEM","TXT",short=True,stamp=second_date)) + 2*mark)
        listing = self.run_tool("-l", path).stdout
        self.assertIn(b"ABCDEFGHI.BIN", listing)
        self.assertIn(b"<233> [ 12, 34] 515 bytes", listing)
        self.assertIn(b"LONGEM   .TXT", listing)
        self.run_tool("-e", "-E", path)
        self.verify(self.work / "ABCDEFGHI_12_34.BIN", payload)
        self.verify(self.work / "LONGEM_1_1.TXT", b"")
        tape["scan_simh"](self, path, 14 + 12 + 515, 4, 3)

    def test_text_crosses_records_no_double_cr_or_control_z_loss(self):
        payload = b"A"*511 + b"\nB\r\nC\r\rD\n\x1a\r"
        encoded = b"A"*511 + b"\r\nB\r\nC\r\rD\r\n\x1a\r"
        self.make("text.mac", payload)
        self.make("binary.ma", b"\n\x1a")
        self.make("plain", b"\n\x1a\n")
        path = self.work / "text.tap"
        before = date.today()
        self.run_tool("-c", "-A", ".bat:.MAC", "-r", "1", path, "text.mac", "binary.ma", "plain")
        stamp = written_date(self, path, before)
        expected = (record(label("TEXT","MAC",stamp=stamp)) + record(encoded[:512]) + record(encoded[512:])
                    + mark + record(label("BINARY","MA",stamp=stamp)) + record(b"\n\x1a") + mark
                    + record(label("PLAIN","",stamp=stamp)) + record(b"\n\x1a\n") + 2*mark)
        self.verify(path, expected)
        self.run_tool("-e", "-E", "-A", ".mac,.bat", path)
        self.verify(self.work / "TEXT_1_1.MAC", b"A"*511 + b"\nB\nC\r\rD\n\x1a\r")
        self.verify(self.work / "BINARY_1_1.MA", b"\n\x1a")
        self.verify(self.work / "PLAIN_1_1", b"\n\x1a\n")

    def test_fsio_interchange_both_directions(self):
        payload = bytes(range(256))*2
        path = self.work / "db.tap"
        self.make("CHECKLONG.BIN", payload)
        self.run_tool("-c", "-P", "12,34", path, "CHECKLONG.BIN")
        orig = path.read_bytes()
        out = run_fsio(self, ["mount -rx mt db.tap dosmt", "dir -f mt:*.*[*,*]", "rewind mt:",
                              "copy mt:CHECKLONG.BIN[12,34] recovered.bin", "umount mt"])
        self.assertIn(b"CHECKLONG.BIN", out)
        self.assertRegex(out, rb"\[\s*12,\s*34\]")
        self.verify(path, orig)
        self.verify(self.work / "recovered.bin", payload)
        run_fsio(self, ["newfs fs.tap dosmt", "mount -x mt fs.tap dosmt",
                        "copy recovered.bin mt:RETURN123.BIN[56,7]", "umount mt"])
        listing = self.run_tool("-l", "fs.tap").stdout
        self.assertIn(b"RETURN123.BIN", listing)
        self.assertIn(b"[ 56,  7] 512 bytes", listing)
        self.run_tool("-e", "-E", "fs.tap")
        self.verify(self.work / "RETURN123_56_7.BIN", payload)

    def test_fsio_header_and_data_record_limits(self):
        self.make("FULL.BIN", b"F"*512)
        self.make("ODD.BIN", b"X"*511)
        for path, args in [("short-label.tap", ["-S", "short-label.tap", "FULL.BIN"]),
                           ("short-data.tap", ["short-data.tap", "ODD.BIN"])]:
            self.run_tool("-c", *args)
            image = self.work / path
            original = image.read_bytes()
            run_fsio(self, [f"mount -rx mt {path} dosmt"], b"does not contain a valid file system")
            self.verify(image, original)

    def test_dates_and_record_flags(self):
        for stamp, expected in [(1,"1-Jan-1970"), (365,"31-Dec-1970"), (30060,"29-Feb-2000"),
                                (30366,"31-Dec-2000"), (31060,"1-Mar-2001"), (65365,"31-Dec-2035"),
                                (0,"xx-yyy-xxxx"), (366,"xx-yyy-xxxx")]:
            path = self.make("dated.tap", record(label("DATE", "BIN", stamp=stamp))
                             + record(b"\x1a", error=True) + mark + eom)
            listing = self.run_tool("-l", path, code=4).stdout
            self.assertIn(expected.encode(), listing)
            self.assertIn(b"1 bytes(E)", listing)
        self.run_tool("-e", path, code=4)
        self.verify(self.work / "DATE.BIN", b"\x1a")

    def test_unknown_label_skips_to_next_file(self):
        good = record(label("GOOD", "BIN", short=True)) + record(b"ABC") + 2*mark
        for invalid in [record(b"wrong size"), record(b"\xff\xff" + bytes(10)),
                        record(label("BAD", "BIN"), error=True)]:
            path = self.make("test.tap", invalid + record(b"ignored") + mark + good)
            self.assertIn(b"GOOD     .BIN", self.run_tool("-l", path, code=4).stdout)
            self.run_tool("-e", path, code=4)
            self.verify(self.work / "GOOD.BIN", b"ABC")
        self.run_tool("-l", self.make("bad.tap", good[:-2] + b"\x01"), code=2)

    def test_multi_tape_inputs_and_output_collisions(self):
        body = record(label("TARGET", "TAP")) + record(b"X") + 2*mark
        first = self.make("first.tap", body)
        second = self.make("TARGET.TAP", record(label("OTHER", "")) + record(b"Y") + 2*mark)
        second_body = second.read_bytes()
        self.run_tool("-e", first, second, code=4)
        self.verify(second, second_body)
        self.verify(self.work / "OTHER", b"Y")
        alias = self.work / "alias.tap"
        os.link(first, alias)
        self.run_tool("-a", first, alias, code=3)
        self.verify(first, body)

    def test_record_limit_and_refused_operands(self):
        before = date.today()
        payload = bytes(range(256))*256 + b"!"
        source = self.make("lim.dat", payload)
        path = self.work / "big.tap"
        self.run_tool("-c", "-r", 99000, path, source)
        stamp = written_date(self, path, before)
        expected = record(label("LIM","DAT",stamp=stamp)) + record(payload[:-1]) + record(b"!") + 2*mark
        self.verify(path, expected)
        self.run_tool("-c", path, source, code=3)
        self.run_tool("-a", path, "missing", code=3)
        self.run_tool("-e", "absent", code=3)
        for value in ["400,1", "1,400", "-1,2", "1,8", "1,2bad", "3,"]:
            self.run_tool("-a", "-P", value, path, source, code=1)
        for args in [[], ["-cl", path, source], ["-c", path], ["-a", "-r", "2x", path, source]]:
            self.run_tool(*args, code=1)
        self.verify(path, expected)
