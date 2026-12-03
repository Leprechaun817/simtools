"""Check both orders of E11 alignment and one-byte repair using the IBM 1401 capture."""
from datetime import datetime, timezone
import gzip
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
from uuid import uuid4

REPO = Path(__file__).resolve().parents[2]
BUILD = REPO / "bld/winlibs-x64"
MEDIA = Path(r"G:\SimtoolsConverterTests\tape-repairs")
ARCHIVE = (Path(r"D:\GitHub\CS_Printf_Library\artifacts\SimtoolsArchiveReview") /
           "references/gt7cvt/adc00249.bcd.gz")
EXPECTED_TAPE = "19be42c690e0056a8f7cef5c26c14fa52865ec06d39565fd3ddd3231681f13d5"


def digest(data):
    return hashlib.sha256(data).hexdigest()


def identity(path):
    return dict(path=str(path), sha256=digest(path.read_bytes()))


def e11_image(standard):
    """Remove precisely the standard image's one alignment byte per odd record."""
    packed = bytearray()
    pos = 0
    while pos < len(standard):
        length, = struct.unpack_from("<I", standard, pos)
        head = standard[pos:pos + 4]
        packed.extend(head)
        pos += 4
        if length:
            packed.extend(standard[pos:pos + length])
            pos += length + length % 2
            if standard[pos:pos + 4] != head:
                raise ValueError("Unexpected trailer in reference tape")
            packed.extend(head)
            pos += 4
    return bytes(packed)


def check(work, proof):
    programs = {}
    for name in ("mtcvtodd", "mtcvtfix", "gt7cvt", "littcvt"):
        exe = REPO / "converters" / name / (name + ".exe")
        receipt = BUILD / name / "qualification.json"
        q = json.loads(receipt.read_bytes())
        deployed, = [r["executable"] for r in q["copies"] if r["role"] == "utility"]
        tool = identity(exe)
        if q["status"] != "passed" or Path(deployed["path"]) != exe or deployed["sha256"].lower() != tool["sha256"]:
            raise ValueError(f"Unqualified source-directory copy of {name}")
        proof["tools"][name] = dict(executable=tool, qualification=identity(receipt))
        programs[name] = exe

    def verify(path, expected):
        actual = identity(path)
        proof["comparisons"].append({**actual, "bytes": path.stat().st_size, "expected": expected})
        if actual["sha256"] != expected:
            raise ValueError(f"SHA-256 mismatch for {path}")

    def convert(name, source):
        win = Path(os.environ["SystemRoot"])
        env = dict(os.environ, PATH=os.pathsep.join(map(str, (win / "System32", win))))
        run = subprocess.run([programs[name], source], cwd=work, env=env, capture_output=True, timeout=90)
        proof["commands"].append(dict(tool=name, source=str(source), exitCode=run.returncode,
                                      stdout=run.stdout.decode(errors="replace"), stderr=run.stderr.decode(errors="replace")))
        run.check_returncode()
        return source.with_suffix(".tap" if name == "gt7cvt" else ".new")

    verify(ARCHIVE, "d0a97d183e612dae16826d34359a479be72439558b25ba1527b8aed08cf9b4b9")
    source = work / "sort7.bcd"
    source.write_bytes(gzip.decompress(ARCHIVE.read_bytes()))
    verify(source, "de870455f9039812ce0fa433cd1d5b57516d7c5f046d19952aee4415ad30bbe3")
    original = convert("gt7cvt", source)
    verify(original, EXPECTED_TAPE)
    standard = original.read_bytes()
    packed = e11_image(standard)
    count = b"\x01\x00\x00\x00"
    bad_packed = count + b"\x1a" + count + packed
    bad_standard = count + b"\x1a\x00" + count + standard
    wrapped = work / "wrapped.litt"
    wrapped.write_bytes(b"\x40\x06\x00\x00" + bad_packed)
    unwrapped = convert("littcvt", wrapped)
    verify(unwrapped, digest(bad_packed))

    # Both repairs use .new, so give each intermediate its own input basename.
    for first, second, intermediate in (("mtcvtfix", "mtcvtodd", packed),
                                        ("mtcvtodd", "mtcvtfix", bad_standard)):
        input_path = work / (first + ".in")
        shutil.copyfile(unwrapped, input_path)
        step = convert(first, input_path)
        verify(step, digest(intermediate))
        for_second = work / (first + "-then-" + second + ".in")
        shutil.copyfile(step, for_second)
        recovered = convert(second, for_second)
        verify(recovered, EXPECTED_TAPE)
    verify(original, EXPECTED_TAPE)


def main():
    if os.name != "nt" or MEDIA.resolve() != MEDIA:
        raise RuntimeError("Requires the Windows G: media root")
    MEDIA.mkdir(parents=True, exist_ok=True)
    directory = BUILD / "tape-repairs"
    history = directory / "qualifications"
    history.mkdir(parents=True, exist_ok=True)
    proof = dict(status="failed", utc=datetime.now(timezone.utc).isoformat(), script=identity(Path(__file__).resolve()),
                 python={**identity(Path(sys.executable)), "version": sys.version}, tools={}, comparisons=[],
                 commands=[], mediaDeleted=False)
    try:
        with tempfile.TemporaryDirectory(dir=MEDIA, prefix="sort7-") as name:
            work = Path(name)
            proof["directory"] = str(work)
            check(work, proof)
        proof["status"] = "passed"
    except Exception as err:
        proof["error"] = str(err)
        raise
    finally:
        proof["mediaDeleted"] = "directory" in proof and not Path(proof["directory"]).exists()
        if not proof["mediaDeleted"]:
            proof["status"] = "failed"
        saved = history / (uuid4().hex + ".json")
        saved.write_text(json.dumps(proof, indent=2) + "\n", encoding="utf-8")
        shutil.copyfile(saved, directory / "qualification.json")
    if proof["status"] != "passed":
        raise RuntimeError("Interchange or media cleanup failed")
    print(f"Both repair orders reproduced the SORT 7 reference, {len(proof['commands'])} calls, "
          f"{len(proof['comparisons'])} comparisons, G: media removed. {saved}")


if __name__ == "__main__":
    main()
