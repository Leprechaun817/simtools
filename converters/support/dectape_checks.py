"""Run a local Open SIMH DECtape consumer and retain its complete console evidence."""
import hashlib
import os
from pathlib import Path
import subprocess


def run_simulator(case, name, commands):
    exe = Path(r"D:\GitHub\simh\BIN\Win32") / (name + ".exe")
    script = case.make(name + ".ini", commands.encode("ascii"))
    win = Path(os.environ["SystemRoot"])
    env = dict(os.environ, PATH=os.pathsep.join(map(str, (win / "System32", win))))
    with exe.open("rb") as f:
        sha = hashlib.file_digest(f, "sha256").hexdigest()
    row = dict(path=str(exe), sha256=sha, commands=commands, timedOut=False)
    case.record.setdefault("simulators", []).append(row)
    try:
        result = subprocess.run([exe, script], cwd=case.work, input=b"", env=env, capture_output=True,
                                creationflags=subprocess.CREATE_NO_WINDOW, timeout=65)
    except subprocess.TimeoutExpired as err:
        row.update(timedOut=True, transcript=((err.stdout or b"") + (err.stderr or b"")).decode(errors="replace"))
        case.fail(f"{name} timed out\n{row['transcript']}")
    log = (result.stdout + result.stderr).decode(errors="replace")
    row.update(exitCode=result.returncode, transcript=log)
    case.assertEqual(result.returncode, 0, log)
    return log
