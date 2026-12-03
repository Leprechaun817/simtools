"""File handling shared by the five file-to-file tape converters."""
import gzip
import hashlib
import os
from pathlib import Path
import stat
import tempfile


def archive(case, path, sha256):
    contents = path.read_bytes()
    actual = hashlib.sha256(contents).hexdigest()
    case.assertEqual(actual, sha256)
    case.record["archive"] = dict(path=str(path), sha256=actual)
    return gzip.decompress(contents)


def paths(case, input_bytes, expected, suffix, append=False):
    def output(source):
        return source.with_name(source.name + suffix) if append else source.with_suffix(suffix)

    first = case.make("first.part.raw", input_bytes)
    second = case.make("second", input_bytes)
    case.run_tool(first, r".\second")
    for source in (first, second):
        case.verify(source, input_bytes)
        case.verify(output(source), expected)

    # A dot in the directory name must have no effect on extension replacement.
    with tempfile.TemporaryDirectory(dir=case.work, suffix=".dir") as directory:
        source = Path(directory) / "no extension"
        source.write_bytes(input_bytes)
        target = output(source)
        target.write_bytes(b"previous successful conversion")
        case.run_tool(source)
        case.verify(target, expected)

    # Force a path longer than the original utilities' 256-byte stack array.
    name = "L" * 235 + ".raw"
    long_input = Path("\\\\?\\" + str(case.work / name))
    long_input.write_bytes(input_bytes)
    case.run_tool(long_input)
    case.verify(output(long_input), expected)


def failures(case, input_bytes, suffix, append=False):
    src = case.make("safe.raw", input_bytes)
    dest = src.with_name(src.name + suffix) if append else src.with_suffix(suffix)
    case.run_tool(code=1)
    case.run_tool(src, case.work / "missing", code=1)
    case.assertFalse(dest.exists())
    case.run_tool("NUL", code=1)
    os.link(src, dest)
    case.run_tool(src, code=1)
    case.verify(src, input_bytes)
    dest.unlink()
    case.make(dest.name, b"keep existing file")
    later = case.work / "later.source"
    os.link(dest, later)
    case.run_tool(src, later, code=1)
    case.verify(later, b"keep existing file")
    later.unlink()
    dest.chmod(stat.S_IREAD)
    try:
        case.run_tool(src, code=1)
        case.verify(dest, b"keep existing file")
    finally:
        dest.chmod(stat.S_IWRITE | stat.S_IREAD)
    if not append:
        case.run_tool(dest, code=1)
        case.verify(dest, b"keep existing file")
    case.assertEqual(list(case.work.glob(".simtools-cvt-*")), [])
