"""Serial Windows command-line checks for zap.py. All disposable media live on G:."""

import argparse
import binascii
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import struct
import subprocess
import sys
import tempfile
import unittest
from datetime import datetime, timezone
from uuid import uuid4
import zlib


MEDIA_ROOT = Path(r"G:\SimtoolsZapTests")
RD54_SIZE = 615000 * 512
RD54_FOOTER_SHA = "5ac51c2db4626ce4d28e5f62a5d86965857b5cb6b080bc7d4ee0d6a7c0e4f036"
PAYLOAD = bytes(range(256)) * 30 + bytes(1024)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def file_sha(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def identity(path):
    return {"path": str(path), "sha256": file_sha(path)}


def synthetic_footer(signature=b"simh"):
    data = signature + bytes((29 * i + 11) % 256 for i in range(504))
    return data + struct.pack(">I", binascii.crc32(data))


def rd54_footer():
    # The nonzero fields and the stored CRC come from the 32-row dump in
    # https://github.com/simh/simh/issues/1059 (PDP-11 revision f1a2c81c).
    footer = bytearray(512)
    footer[:10] = b"simhPDP-11"
    footer[68:72] = b"RD54"
    struct.pack_into(">III", footer, 84, 512, 615000, 2)
    footer[96:121] = b"Mon Jul 26 14:02:06 2021\n"
    footer[125] = 1
    footer[508:] = bytes.fromhex("d79d988c")
    if sha(footer) != RD54_FOOTER_SHA:
        raise ValueError("RD54 footer differs from the published 512 bytes")
    return bytes(footer)


class ZapTests(unittest.TestCase):
    def setUp(self):
        self.work = Path(tempfile.mkdtemp(dir=MEDIA_ROOT, prefix=self._testMethodName + "-"))
        self.record = {"case": self._testMethodName, "directory": str(self.work),
                       "commands": [], "filesChecked": [], "mediaDeleted": False}
        records.append(self.record)
        self.addCleanup(self.clean_media)

    def clean_media(self):
        self.assertEqual(self.work.resolve().parent, MEDIA_ROOT.resolve())
        for item in self.work.iterdir():
            item.chmod(stat.S_IWRITE | stat.S_IREAD)
            item.unlink()
        self.work.rmdir()
        self.record["mediaDeleted"] = not self.work.exists()
        self.assertTrue(self.record["mediaDeleted"])

    def invoke(self, argv, stdin="", expected_exit=0):
        env = dict(os.environ, PATH=os.pathsep.join(map(str, [system32, system32.parent])))
        args = [str(arg) for arg in argv]
        row = {"argv": args, "stdin": stdin}
        self.record["commands"].append(row)
        result = subprocess.run(args, input=stdin, capture_output=True, text=True,
                                encoding="utf-8", errors="replace", cwd=self.work,
                                env=env, timeout=45)
        row.update(exitCode=result.returncode, stdout=result.stdout, stderr=result.stderr)
        self.assertEqual(result.returncode, expected_exit, row)
        return result

    def zap(self, *args, stdin="", expected_exit=0):
        result = self.invoke([sys.executable, "-I", "-B", "-S", config.script, *args],
                             stdin, expected_exit)
        if not expected_exit:
            self.assertEqual(result.stderr, "")
        return result

    def make(self, name, data):
        path = self.work / name
        path.write_bytes(data)
        return path

    def verify(self, path, expected):
        actual = path.read_bytes()
        self.record["filesChecked"].append({"file": path.name, "size": len(actual),
                                            "sha256": sha(actual), "expectedSha256": sha(expected)})
        self.assertEqual(len(actual), len(expected), path)
        self.assertTrue(actual == expected, f"Unexpected contents in {path.name}")

    def sparse_payload(self, name, length, offsets):
        path = self.make(name, b"")
        self.invoke([system32 / "fsutil.exe", "sparse", "setflag", name])
        with path.open("r+b") as stream:
            stream.truncate(length)
            for index, offset in enumerate(offsets):
                stream.seek(offset)
                stream.write(bytes([0xa0 + index]) * 8)
        return path

    def verify_large(self, path, size, expected_sha):
        self.assertEqual(path.stat().st_size, size)
        actual = file_sha(path)
        self.record["filesChecked"].append({"file": path.name, "size": size, "sha256": actual,
                                            "expectedSha256": expected_sha})
        self.assertEqual(actual, expected_sha)

    def test_usage(self):
        self.assertEqual(self.zap().stdout, "usage: zap.py [-q] [-f] container ...\n")
        self.assertEqual(self.zap("-q", "-f").stdout, "")

    def test_minimum_and_alignment(self):
        tail = synthetic_footer()
        for size in (0, 512, 7680, 8191, 8192, 8193):
            with self.subTest(size=size):
                data = (bytes(size - 512) + tail) if size else b""
                disk = self.make(f"size-{size}.dsk", data)
                output = self.zap("-f", disk.name).stdout
                if size < 8192:
                    self.assertIn("too small", output)
                elif size % 512:
                    self.assertIn("not a multiple of 512", output)
                else:
                    self.assertIn("trailer stripped", output)
                    data = data[:-512]
                self.verify(disk, data)

    def test_magic_and_final_block(self):
        good = synthetic_footer()
        for name, tail in [("plain", bytes(512)), ("upper", synthetic_footer(b"SIMH"))]:
            disk = self.make(name, PAYLOAD + good + tail)
            self.assertIn("does not start with 'simh'", self.zap("-f", name).stdout)
            self.verify(disk, PAYLOAD + good + tail)

    def test_crc_and_quiet_warning(self):
        good = rd54_footer()
        variants = [good[:-4] + good[-4:][::-1], good[:507] + b"\x01" + good[508:]]
        for index, footer in enumerate(variants):
            disk = self.make(f"bad-{index}.dsk", PAYLOAD + footer)
            stored = int.from_bytes(footer[508:], "big")
            calculated = binascii.crc32(footer[:508])
            self.assertNotEqual(stored, calculated)
            self.assertEqual(self.zap("-q", "-f", disk.name).stdout,
                             f"{disk.name} trailer CRC does not match, {stored:08x} vs. {calculated:08x}\n")
            self.verify(disk, PAYLOAD + footer)

    def test_one_trailer_per_argument(self):
        inner, outer = synthetic_footer(), rd54_footer()
        disk = self.make("two trailers.dsk", PAYLOAD + inner + outer)
        for remainder in (PAYLOAD + inner, PAYLOAD):
            self.assertEqual(self.zap("-f", disk.name).stdout, f"trailer stripped from {disk.name}\n")
            self.verify(disk, remainder)
        self.assertEqual(self.zap("-q", "-f", disk.name).stdout, "")
        self.verify(disk, PAYLOAD)

    def test_confirmation(self):
        data = PAYLOAD + rd54_footer()
        disks = [self.make(name, data) for name in ("enter.dsk", "no.dsk", "yes.dsk")]
        out = self.zap(*(disk.name for disk in disks), stdin="\nNo\nYeS\n").stdout
        self.assertEqual(out, "enter.dsk strip trailer? enter.dsk not changed\n"
                              "no.dsk strip trailer? no.dsk not changed\n"
                              "yes.dsk strip trailer? trailer stripped from yes.dsk\n")
        for disk, expected in zip(disks, (data, data, PAYLOAD), strict=True):
            self.verify(disk, expected)

    def test_positional_switches(self):
        data = PAYLOAD + synthetic_footer()
        first, second, third = [self.make(name, data) for name in
                                ("first.dsk", "quiet.dsk", "two words-\u03a9.dsk")]
        out = self.zap(first.name, "-q", second.name, "-f", third.name, stdin="n\nY\n").stdout
        self.assertEqual(out, "first.dsk strip trailer? first.dsk not changed\nquiet.dsk strip trailer? ")
        self.verify(first, data)
        self.verify(second, PAYLOAD)
        self.verify(third, PAYLOAD)

    def test_eof_stops_batch(self):
        data = PAYLOAD + synthetic_footer()
        first, later = [self.make(name, data) for name in ("first.dsk", "later.dsk")]
        result = self.zap(first.name, "-f", later.name, expected_exit=1)
        self.assertEqual(result.stdout, "first.dsk strip trailer? ")
        self.assertEqual(result.stderr, "zap.py: first.dsk: no answer received, trailer not stripped\n")
        self.verify(first, data)
        self.verify(later, data)

    def test_missing_stops_batch(self):
        data = PAYLOAD + synthetic_footer()
        first, later = [self.make(name, data) for name in ("first.dsk", "later.dsk")]
        result = self.zap("-f", first.name, "absent.dsk", later.name, expected_exit=1)
        self.assertEqual(result.stdout, "trailer stripped from first.dsk\n")
        self.assertRegex(result.stderr, r"^zap\.py: absent\.dsk: [^\n]+\n\Z")
        self.assertFalse((self.work / "absent.dsk").exists())
        self.verify(first, PAYLOAD)
        self.verify(later, data)

    def test_readonly(self):
        data = PAYLOAD + rd54_footer()
        disk = self.make("readonly.dsk", data)
        disk.chmod(stat.S_IREAD)
        result = self.zap("-q", "-f", disk.name, expected_exit=1)
        self.assertEqual(result.stdout, "")
        self.assertRegex(result.stderr, r"^zap\.py: readonly\.dsk: [^\n]+\n\Z")
        self.verify(disk, data)

    def test_published_rd54_diskinfo(self):
        disk = self.sparse_payload("rd54.dsk", RD54_SIZE, (0, 512, RD54_SIZE - 1024))
        expected = file_sha(disk)
        with disk.open("ab") as stream:
            stream.write(rd54_footer())
        commands = "diskinfo rd54.dsk\nexit\n"
        before = self.invoke([config.pdp11, "-q"], commands)
        for key, value in [("Simulator", "PDP-11"), ("DriveType", "RD54"),
                           ("SectorSize", "512"), ("SectorCount", "615000")]:
            self.assertRegex(before.stdout, rf"{key}:\s+{re.escape(value)}\b")
        self.assertIn("trailer stripped", self.zap("-f", disk.name).stdout)
        after = self.invoke([config.pdp11, "-q"], commands)
        self.assertRegex(after.stdout, r"Container Info for '[^']+' unavailable")
        self.assertNotIn("DriveType:", after.stdout)
        self.verify_large(disk, RD54_SIZE, expected)

    def test_beyond_four_gib(self):
        size = (1 << 32) + 4096
        disk = self.sparse_payload("large.dsk", size,
                                   (0, (1 << 31) - 4, (1 << 32) - 4, size - 8))
        expected = file_sha(disk)
        with disk.open("ab") as stream:
            stream.write(synthetic_footer())
        self.assertEqual(self.zap("-q", "-f", disk.name).stdout, "")
        self.verify_large(disk, size, expected)


def main():
    global config, records, system32
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--script", required=True, type=Path)
    parser.add_argument("--pdp11", required=True, type=Path)
    parser.add_argument("--receipts", required=True, type=Path)
    parser.add_argument("--case", choices=unittest.defaultTestLoader.getTestCaseNames(ZapTests))
    config = parser.parse_args()
    config.script = config.script.resolve(strict=True)
    config.pdp11 = config.pdp11.resolve(strict=True)
    system32 = Path(os.environ["SystemRoot"]) / "System32"
    if os.name != "nt" or MEDIA_ROOT.resolve() != MEDIA_ROOT:
        parser.error("The Windows test media directory must resolve to G:\\SimtoolsZapTests")
    MEDIA_ROOT.mkdir(exist_ok=True)
    stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    evidence = config.receipts.resolve() / f"{stamp}-{uuid4().hex}"
    evidence.mkdir(parents=True)
    records = []
    suite = (unittest.TestSuite([ZapTests(config.case)]) if config.case
             else unittest.defaultTestLoader.loadTestsFromTestCase(ZapTests))
    result = unittest.TextTestRunner(verbosity=2).run(suite)
    receipt = {
        "status": "passed" if result.wasSuccessful() else "failed",
        "utc": datetime.now(timezone.utc).isoformat(), "script": identity(config.script),
        "python": {**identity(Path(sys.executable)), "version": sys.version,
                   "zlibRuntime": zlib.ZLIB_RUNTIME_VERSION},
        "checker": identity(Path(__file__)), "simulator": identity(config.pdp11),
        "sparseTool": identity(system32 / "fsutil.exe"), "publishedFooterSha256": RD54_FOOTER_SHA,
        "testsRun": result.testsRun, "childInvocations": sum(len(r["commands"]) for r in records),
        "failures": [(str(test), why) for test, why in result.failures + result.errors],
        "cases": records,
    }
    dest = evidence / "result.json"
    dest.write_text(json.dumps(receipt, indent=2) + "\n", encoding="utf-8")
    print(f"{receipt['status']}: {result.testsRun} cases, {receipt['childInvocations']} child runs, {dest}")
    return 0 if result.wasSuccessful() else 1


if __name__ == "__main__":
    sys.exit(main())
