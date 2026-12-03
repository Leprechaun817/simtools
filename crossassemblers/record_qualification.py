"""Combine the five Windows assembler qualifications and verify their deployed files."""
from collections import Counter
from datetime import datetime, timezone
from functools import cache
import hashlib
import json
from pathlib import Path
import platform
import re
import subprocess
import sys
from uuid import uuid4

SOURCE = Path(__file__).resolve().parent
REPO = SOURCE.parent
BUILD = REPO / "bld/winlibs-x64"
INSTALL = REPO / "bld/install/winlibs-x64"
SIMH = REPO.parent / "simh"
ARCHIVE = REPO.parent / "CS_Printf_Library/artifacts/SimtoolsArchiveReview/references/crossassemblers"
MEDIA = Path(r"G:\SimtoolsConverterTests")
UTILITIES = ("hpasm", "macro1", "macro7", "macro8x", "macro11")


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


@cache
def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def identity(path):
    return {"path": str(path), "sha256": digest(path)}


def equal(actual, expected, subject):
    if actual != expected:
        raise ValueError(f"{subject}: expected {expected!r}, found {actual!r}")


def verify_file(record):
    path = Path(record["path"])
    equal(digest(path), record["sha256"].lower(), path)
    return path


def imports(exe):
    objdump = Path(r"C:\gcc-winlibs-x86_64\bin\objdump.exe")
    output = subprocess.check_output([objdump, "-p", exe], text=True)
    names = sorted(re.findall(r"DLL Name:\s*(\S+)", output))
    equal(names, ["KERNEL32.dll", "msvcrt.dll"], exe)
    return names


def verify_run(name, copy, case_names, media):
    role = copy["role"]
    exe = verify_file(copy["executable"])
    folders = {"build": BUILD / name / "bin", "installed": INSTALL / "bin", "utility": SOURCE / name}
    equal(exe, folders[role] / (name + ".exe"), role)
    run_path = verify_file(copy["receipt"])
    run = read(run_path)
    equal((run["status"], run["failures"]), ("passed", []), run_path)
    equal(verify_file(run["executable"]), exe, run_path)
    for field in ("runner", "tests"):
        verify_file(run[field])
    equal(sorted(case["case"] for case in run["cases"]), sorted(case_names), run_path)

    external = Counter()
    outputs = 0
    commands = 0
    tools = {}
    for case in run["cases"]:
        directory = Path(case["directory"])
        equal((directory.parent, case["mediaDeleted"], directory.exists()), (media, True, False), directory)
        for command in case["commands"]:
            equal(Path(command["argv"][0]), exe, case["case"])
        commands += len(case["commands"])
        for item in case["comparisons"]:
            equal(item["sha256"], item["expected"], item["file"])
            outputs += 1
        for item in case.get("external", []):
            tool = Path(item["argv"][0])
            equal(digest(tool), item["sha256"].lower(), tool)
            if tool.name == "dumpobj.exe":
                equal(tool, exe.with_name("dumpobj.exe"), role)
            elif tool.name == "perl.exe":
                script = Path(item["argv"][1])
                root = INSTALL / "share/macro11" if role == "installed" else SOURCE / "macro11"
                equal(script, root / "obj2bin/obj2bin.pl", role)
                tools[str(script)] = digest(script)
            tools[str(tool)] = digest(tool)
            external[tool.name] += 1
    equal((commands, len(case_names)), (copy["invocations"], copy["cases"]), role)
    return {"role": role, "executable": identity(exe), "receipt": identity(run_path),
            "testPython": run["python"], "cases": len(case_names), "assemblerCalls": commands,
            "fileComparisons": outputs, "externalCalls": dict(external), "externalFiles": tools}


def verify_utility(name):
    folder = BUILD / name
    current = folder / "qualification.json"
    proof = read(current)
    equal((proof["utility"], proof["status"]), (name, "passed"), current)
    historical = next(path for path in (folder / "qualifications").glob("*.json")
                      if digest(path) == digest(current))
    for group in ("sources", "sharedFiles", "installedDocs", "logs"):
        for record in proof[group]:
            verify_file(record)
    media = MEDIA / name
    equal(Path(proof["mediaRoot"]), media, current)
    equal(list(media.iterdir()), [], media)
    copies = [verify_run(name, copy, proof["cases"], media) for copy in proof["copies"]]
    equal([copy["role"] for copy in copies], ["build", "installed", "utility"], current)
    first = copies[0]
    for copy in copies[1:]:
        for key in ("assemblerCalls", "fileComparisons", "externalCalls"):
            equal(copy[key], first[key], f"{name} {copy['role']} {key}")
        equal(copy["executable"]["sha256"], first["executable"]["sha256"], name)
    dlls = imports(Path(first["executable"]["path"]))
    equal(dlls, sorted(proof["imports"]), name)
    return {"utility": name, "qualification": identity(historical), "gitRevision": proof["revision"],
            "imports": dlls, "copies": copies, "mediaRoot": str(media), "remainingMedia": 0}


def main():
    results = [verify_utility(name) for name in UTILITIES]
    dumps = [Path(copy["executable"]["path"]).with_name("dumpobj.exe") for copy in results[-1]["copies"]]
    equal(len({digest(exe) for exe in dumps}), 1, "dumpobj deployments")
    translator = SOURCE / "macro11/obj2bin"
    for name in ("obj2bin.pl", "README.md"):
        equal(digest(translator / name), digest(INSTALL / "share/macro11/obj2bin" / name), name)
    archive = ARCHIVE / "source.json"
    manifest = read(archive)
    for item in manifest["files"]:
        for root in (SIMH, ARCHIVE):
            path = root / item["file"]
            equal((path.stat().st_size, digest(path)), (item["bytes"], item["sha256"]), path)
    all_runs = [copy for result in results for copy in result["copies"]]
    calls = Counter()
    for copy in all_runs:
        calls.update(copy["externalCalls"])
    totals = {"distinctGroups": sum(r["copies"][0]["cases"] for r in results),
              "groupRuns": sum(c["cases"] for c in all_runs),
              "assemblerCalls": sum(c["assemblerCalls"] for c in all_runs),
              "fileComparisons": sum(c["fileComparisons"] for c in all_runs), "externalCalls": dict(calls)}
    extra = [Path(__file__).resolve(), SOURCE / "asm_io.c", SOURCE / "asm_io.h",
             REPO / "converters/cosy/cosy_output.h", BUILD / "macro11/git-info.h",
             SIMH / "PDP18B/pdp18b_stddev.c", translator / "obj2bin.pl", translator / "README.md"]
    fixtures = sorted(path for path in (SOURCE / "macro11/tests").rglob("*") if path.is_file())
    result = {"status": "passed", "utc": datetime.now(timezone.utc).isoformat(), "scope": "Windows x64",
              "recorderPython": {**identity(Path(sys.executable)), "version": platform.python_version()},
              "results": results, "totals": totals, "dumpobj": {"copies": [identity(p) for p in dumps],
              "imports": imports(dumps[0])}, "archive": identity(archive), "archiveFiles": len(manifest["files"]),
              "archiveRevision": manifest["revision"], "support": [identity(p) for p in extra],
              "macro11Fixtures": [identity(p) for p in fixtures], "remainingMedia": 0}
    folder = BUILD / "crossassemblers"
    history = folder / "qualifications"
    history.mkdir(parents=True, exist_ok=True)
    record = history / (uuid4().hex + ".json")
    data = json.dumps(result, indent=2) + "\n"
    record.write_text(data, encoding="utf-8")
    latest = folder / "qualification.json"
    pending = folder / (record.stem + ".tmp")
    pending.write_text(data, encoding="utf-8")
    pending.replace(latest)
    print(json.dumps(totals, indent=2))
    print(latest)


if __name__ == "__main__":
    main()
