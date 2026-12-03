# zap.py Windows qualification, 2026-11-18

The host script at `extracters/zap.py` strips a recognized 512-byte SIMH disk
trailer from a writable image. The checks cover Windows x64, the host Python
interpreter, and offline image files.

## Runtime and source

| Item | Identity |
| --- | --- |
| simtools base revision | `b3fa7c836cc27fd379421b3bf06ca254d6b44bb2` with local changes |
| Original zap.py SHA-256 | `EE0B88AE66EF1B1FB800375E021773B4EFDC54247F3BE322DFFDAA6248D2696C` |
| Qualified zap.py SHA-256 | `EA6B9EE4BA0A419DA9E441F47EDC8A39F4C27956504208A2B523734C203AB000` |
| Interpreter | CPython 3.15.1 x64, `C:\Program Files\Python315\python.exe` |
| Interpreter SHA-256 | `EA34F2B17BAFAE58479D70D99D55CB01DF65400DED3A9465BA7F1C6637ADF8BC` |
| Compression module | Built-in `zlib`, runtime `1.3.1.zlib-ng` |
| Staging tools | PowerShell 7.6.3, CMake/CTest 4.4.5, WinLibs Ninja 1.13.2 |
| Independent reader | Open SIMH PDP-11 V4.1-0, `BDAB804D97AAC76E369A813EE0406FB353EF208B750B300A0D59E65FBD1253D1` |

The original script printed Python tracebacks on a missing file and on EOF
while waiting for confirmation. The baseline receipts reproduce both. The
updated CLI issues a one-line stderr diagnostic, retains exit code 1 and
stops the batch at that file. The trailer recognition, truncation, prompts,
switch order and checksum-warning behavior retain their original logic.

## Evidence

The reference footer came from a 32-row hex dump of a PDP-11 RD54 trailer
reported for SIMH revision `f1a2c81c`. Its 512 bytes hash to
`5AC51C2DB4626CE4D28E5F62A5D86965857B5CB6B080BC7D4EE0D6A7C0E4F036`.
The stored CRC is `D79D988C`. The test reconstructs those exact bytes
and appends them to a generated 314,880,000-byte payload at the reported
offset. [Published RD54 trailer](https://github.com/simh/simh/issues/1059).

Before removal, the local `DISKINFO` command identified a PDP-11 RD54 with
615,000 sectors of 512 bytes. After removal, it reported that container
information was unavailable and showed the same data size. The entire
remaining payload matched its SHA-256 from before the footer was added.
This uses Open SIMH as the reader. Its local `store_disk_footer` returns
before writing a footer.

The large-file case checks a separate 4 GiB + 4 KiB payload with markers
across the 2 GiB and 4 GiB offsets and at the final eight bytes. After
stripping, all 4,294,971,392 bytes hashed to their original SHA-256,
`1024D9F4D38A866B2B28330B7D26D110175D7363C696DB4F4056A9A9C9E8A253`.
Both large fixtures used sparse files on the G: NTFS volume.

The remaining checks cover the inclusive 8,192-byte cutoff, 512-byte
alignment, case-sensitive magic in the final block, damaged data and reversed
CRC bytes, one footer per argument, duplicate passes, preservation of zero
sectors, default/no/yes/EOF answers, quiet diagnostics, positional flags,
paths with spaces and Unicode, missing files, and Windows read-only files.
The utility ran with Python's isolated and no-site options and a Windows-only
PATH. The simulator and sparse-file helper were used only by the tests.

| Script exercised | Cases passed | Child process invocations |
| --- | ---: | ---: |
| Staged build copy | 12 of 12 | 26 |
| Installed copy | 12 of 12 | 26 |
| Original utility location | 12 of 12 | 26 |
| Total | 36 of 36 | 78 |

Each suite ran zap.py 22 times, PDP-11 twice and `fsutil` twice.
The three script files have identical SHA-256 values. All 36 case directories
and both original-behavior baseline directories were removed. Qualification
covers offline Windows files. Running guests, physical media, concurrent
writers and other host operating systems were outside this run.

The build log and machine-readable receipts are under
`bld/winlibs-x64/zap`, indexed by `qualification.json`.
Each receipt includes command arguments, exit codes,
output, file checks and per-case deletion. Only runtime paths, versions and
digests are retained for Python. See the [build and use guide](README.md).
