"""Independent fixtures for standard SIMH tape records, marks and PDP-11 scans."""
import hashlib
import os
from pathlib import Path
import struct
import subprocess

MARK = bytes(4)
EOM = b"\xff" * 4


def record(data, *, error=False, pad=0):
    count = struct.pack("<I", len(data) | (0x80000000 if error else 0))
    return count + data + (bytes([pad]) if len(data) % 2 else b"") + count


def scan_simh(case, tape, byte_count, records, marks):
    """Run the local TM reader, read-only, with no OS boot or network adapter attached."""
    exe = Path(r"D:\GitHub\simh\PDP11\pdp11.exe")
    control = case.make("scan.ini", (
        f'set tm enabled\nattach -vr tm0 "{tape.name}"\ndetach tm0\nexit\n'
    ).encode("ascii"))
    windows = Path(os.environ["SystemRoot"])
    env = dict(os.environ, PATH=os.pathsep.join(map(str, [windows / "System32", windows])))
    result = subprocess.run([str(exe), str(control)], cwd=case.work, env=env,
                            capture_output=True, timeout=60)
    transcript = (result.stdout + result.stderr).decode(errors="replace")
    with exe.open("rb") as source:
        sha = hashlib.file_digest(source, "sha256").hexdigest()
    case.record["simh"] = dict(path=str(exe), sha256=sha, exitCode=result.returncode,
                                input=control.read_text(), transcript=transcript)
    case.assertEqual(result.returncode, 0, transcript)
    case.assertIn("scanned as SIMH format", transcript)
    sizes = rf"contains {byte_count} bytes of tape data \({records} records?, {marks} tapemarks?\)"
    case.assertRegex(transcript, sizes)
    case.assertNotIn("unexamined data", transcript)
    case.assertNotIn("Unexpected Status", transcript)
