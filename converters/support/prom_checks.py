"""Run independent PROM converters and simulators in the case's G: directory."""
import hashlib
import os
from pathlib import Path
import subprocess


def external(case, exe, *args):
    exe = Path(exe)
    windows = Path(os.environ["SystemRoot"])
    env = dict(os.environ, PATH=os.pathsep.join(map(str, (windows / "System32", windows))))
    command = [str(exe), *map(str, args)]
    result = subprocess.run(command, cwd=case.work, env=env, stdin=subprocess.DEVNULL,
                            capture_output=True, timeout=45)
    txt = (result.stdout + result.stderr).decode(errors="replace")
    with exe.open("rb") as stream:
        sha = hashlib.file_digest(stream, "sha256").hexdigest()
    case.record.setdefault("external", []).append(dict(argv=command, sha256=sha,
                                                       exitCode=result.returncode, transcript=txt))
    case.assertEqual(result.returncode, 0, txt)
    return txt
