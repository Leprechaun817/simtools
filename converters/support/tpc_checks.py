"""Independent 16-bit TPC fixtures and a read-only Open SIMH TPC format check."""
import gzip
import hashlib
import os
from pathlib import Path
import struct
import subprocess


def tpc(data, pad=0, *, packed=False):
    return struct.pack("<H", len(data)) + data + (
        bytes([pad]) if len(data) % 2 and not packed else b"")


def dos_distribution(case):
    archive = (Path(r"D:\GitHub\CS_Printf_Library\artifacts\SimtoolsArchiveReview") /
               "native-kit-inventory-20261113/kits/dos-v09-20c" /
               "DEC-11-ODBFA-B-MC9_DOS11wFTN_9-20C.tap.gz")
    original = archive.read_bytes()
    sha = hashlib.sha256(original).hexdigest()
    case.assertEqual(sha, "9fc7555bdc7a4e43d14a07daf7cca846c5d5cd13beeb8fca9fb23d5ce0c9fc77")
    case.record["archive"] = dict(path=str(archive), sha256=sha)
    simh = gzip.decompress(original)
    case.assertEqual(hashlib.sha256(simh).hexdigest(),
                     "587a749bdac0977c570d626ee0eb8964a68c6f5a97d3b1d36a6ec2f8c9cc3759")
    pos = records = marks = 0
    result = bytearray()
    while pos < len(simh):
        size, = struct.unpack_from("<I", simh, pos)
        pos += 4
        if size:
            case.assertIn(size, (14, 512))
            result.extend(tpc(simh[pos:pos + size]))
            pos += size
            trailer, = struct.unpack_from("<I", simh, pos)
            case.assertEqual(size, trailer)
            pos += 4
            records += 1
        else:
            marks += 1
            result.extend(b"\0\0")
    case.assertEqual((pos, records, marks), (1780670, 3526, 109))
    case.assertEqual(hashlib.sha256(result).hexdigest(),
                     "bb81d056c44d05ff1fd6cc01e2e119c5cbf69e356e795520b77109358bdcd148")
    return simh, bytes(result)


def scan_tpc(case, path, data_bytes, records, marks):
    exe = Path(r"D:\GitHub\simh\PDP11\pdp11.exe")
    ctl = case.make("check-tpc.ini", (
        f'set tm enabled\nattach -vrf tm0 TPC "{path.name}"\ndetach tm0\nexit\n').encode("ascii"))
    win = Path(os.environ["SystemRoot"])
    env = dict(os.environ, PATH=os.pathsep.join(map(str, (win / "System32", win))))
    run = subprocess.run([exe, ctl], cwd=case.work, env=env, capture_output=True, timeout=60)
    log = (run.stdout + run.stderr).decode(errors="replace")
    with exe.open("rb") as stream:
        sha = hashlib.file_digest(stream, "sha256").hexdigest()
    case.record["simh"] = dict(path=str(exe), sha256=sha, exitCode=run.returncode,
                               input=ctl.read_text(), transcript=log)
    case.assertEqual(run.returncode, 0, log)
    case.assertIn("scanned as TPC format", log)
    case.assertRegex(log, rf"contains {data_bytes} bytes of tape data \({records} records?, {marks} tapemarks?\)")
    case.assertNotIn("unexamined data", log)
    case.assertNotIn("Unexpected Status", log)


def reject(case, data, name, suffix, *options):
    source = case.make(name, data)
    target = source.with_suffix(suffix)
    old = b"previous complete output"
    target.write_bytes(old)
    got = case.run_tool(*options, source, code=1)
    case.assertTrue(got.stderr.strip())
    case.verify(target, old)
    case.verify(source, data)
    target.unlink()
    case.run_tool(*options, source, code=1)
    case.assertFalse(target.exists())
    case.assertEqual(list(case.work.glob(".simtools-cvt-*")), [])
