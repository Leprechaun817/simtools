# RawCopy Windows qualification

Completed 2026-11-17 (America/New_York; execution receipts use 2026-11-18 UTC).
RawCopy is built, tested, installed and placed in its utility directory for
Windows x64. This qualifies ordinary file copies and raw CD-device acquisition
from the disposable Windows-mounted ISO described below. It does not qualify
all physical media, damaged-media recovery, or the retained POSIX source branch.

## Build and deployment

Repository baseline: `b3fa7c836cc27fd379421b3bf06ca254d6b44bb2`, with prior
PUTR/fsio changes already present and preserved. This work changes RawCopy and
adds its entry to `WINDOWS-BUILD-WORKFLOW.md`. No staging, commit or push occurred.

| Component | Observed configuration |
| --- | --- |
| Host | Windows 10 x64, build 19045; G: is NTFS |
| Shell | PowerShell 7.6.3, explicitly selected |
| Compiler | WinLibs GCC 16.2.0, x86_64-msvcrt-posix-seh |
| Build | CMake 4.4.5 / Ninja 1.13.2, Release, C99, `-O2 -DNDEBUG` |
| Warnings | `-Wall -Wextra -Wshadow -Wpedantic -Wformat=2 -Wconversion -Woverflow -Wstrict-overflow`; no final build warnings |
| Execution | One foreground unit, build job and test at a time; no subagents |
| Runtime imports | `KERNEL32.dll`, `msvcrt.dll`; all test children use a Windows-only PATH |

The production executable is 98,999 bytes, SHA-256:

`AAF9B751540714E1055AB41F0BAB7FCFD9E21775BCCAD334D0253EEB6849EB16`

All three copies match:

- `bld/winlibs-x64/rawcopy/bin/RawCopy.exe`
- `bld/install/winlibs-x64/bin/RawCopy.exe`
- `extracters/rawcopy/RawCopy.exe`

The standalone [CMake build](CMakeLists.txt) publishes the utility-directory
copy automatically after a successful link. Installation includes the original
notes, [build/use guide](README.cmake.md), and this qualification record.
The original Makefile remains available. No DOS runtime or host Python was used.
`RawCopy.c` retains its original tracked CRLF line endings. The initial default
Git whitespace check flagged those carriage returns; the final per-file check
recognizes `cr-at-eol` while retaining checks for actual trailing spaces/tabs.
Other changed files use the ordinary check. Repository Git settings are unchanged.

## Source changes and original evidence

The original source was compiled and preserved at
`bld/winlibs-x64/rawcopy/baseline/RawCopy.c`, SHA-256
`7C7748966A82968B5B0839E86BA387E1A5A9229217ACE880201246B980C2AB62`.
Its build produced two `%d`/`size_t` format warnings. Inspection also found
unchecked input errors and output close errors, success after a short write,
and opening output with truncation before checking whether it was the input.

The attempted original self-copy demonstration was not executed: automatic
command review rejected both the bundled command and the narrower disposable
fixture attempt, stating only "blocked by policy". No fixture from those
attempts was created. That destructive baseline is not claimed as observed.
The corrected executable's same-file refusal was exercised successfully.

The source now:

- uses 64-bit counts and matching format specifiers;
- snapshots ordinary input length and queries Windows disk-device length;
- caps the final read at the known end and treats premature EOF as failure;
- opens output without truncation, checks actual identities, then truncates;
- refuses identical files through hard links or path aliases and requires a
  regular output image file;
- reports read, short-write, flush and close failures with a nonzero exit code;
- keeps partial output on failure, reports its state, and prints a success
  summary only after successful close;
- retains two positional paths, adds `--help`/`-h`, and returns 2 for incorrect
  argument counts instead of silently treating misuse as success.

The output restriction is an explicit behavior change: this acquisition tool
does not write raw output devices, pipes, or `NUL`. A different existing regular
output file is still overwritten. POSIX identity/truncation code is retained,
but no Linux execution claim is made by this Windows qualification.

## Observed test results

| Evidence lane | Result |
| --- | --- |
| Initial CTest run, excluding the large case | 24/24 passed, 32.81 seconds |
| Separate large-file case | 1/1 passed, 141.63 seconds total CTest time |
| Build executable plus production-source fault harness | 25 groups, 40 invocations; no required failures |
| Installed executable | 6 groups, 19 invocations passed |
| Utility-directory executable | 6 groups, 19 invocations passed |
| Total | 37 passing group receipts, 78 invocations |

There was no single combined 25-group run. The two CTest logs retain the actual
24-group and one-group executions. No test is silently skipped.

Binary boundaries: 0, 1, 511, 512, 513, 2047, 2048, 2049, 1048575, 1048576,
1048577 and 2097169 bytes. Deterministic data include binary bytes and a trailing
zero; exact lengths and full SHA-256 hashes are compared. Other cases cover
overwrite/truncation including empty output, help/misuse, missing paths,
directories, read-only output, sharing violations, non-file output, same path,
case/dot aliases and hard links. Failed preflight checks preserve existing data.

The large case copies **4,294,967,313 bytes** (4 GiB + 17), checking output size,
64-bit diagnostic count, and full source/output SHA-256:

`F8BCDBE7548974D2339A4DA802AF25F4618474190C48914A729DB2A58CE15C9E`

The raw-device fixture is a deterministic minimal ISO9660 image of 1,025
2,048-byte sectors (2,099,200 bytes), SHA-256:

`362CDAFCA9A3A272A0F5C87FD63867DFE509AF5F9DC4E42AED96F52DFB644BDA`

Windows mounted each owned ISO read-only without a drive letter. The test
obtained its `\\.\CDROM2` path from that exact `Get-DiskImage` result (the
number is observed, not hardcoded), copied through the raw path and compared
every byte by full hash, including the 2,048-byte final tail. This passed on
the build and both deployed executables. Each ISO was dismounted, detachment
was verified, and both source and acquired image were deleted.

Eight test-only stdio scenarios compile the actual production translation unit:
read error, short read that must continue, premature EOF, zero read without EOF,
short write, failed flush, failed output close and failed input close. Every
receipt proves its requested injection fired. Failures return nonzero and
report partial state; the short-read case completes with exact bytes. These are
controlled wrappers, not claims of actual damaged hardware or a full disk.
The production and installed executable contain no test-fault modes.

## Retained evidence and limits

`bld/winlibs-x64/rawcopy/qualification.json` records tool paths/versions/digests,
source hashes, build/deployment hashes, imports, selected receipts and cleanup.
Individual receipts/logs remain under `checks`, `deployed-installed`, and
`deployed-utility`; `source-snapshot` preserves the qualified source and tests.
The original source/build warnings remain under `baseline`.

All fixture images were created in unique directories under
`G:\SimtoolsRawCopyTests` and deleted after their case. Every receipt confirms
deletion, and the final root audit is empty. No physical disk or optical drive
was imaged; no unrelated mounted image or retained guest was changed.

No administrator elevation, Hyper-V guest, simulator or network connection was
needed. Physical hard disks, removable media, actual optical hardware, Windows
2000/XP, Linux, changing/live source consistency, bad-sector retries/salvage,
power-loss durability and restoration to devices remain unqualified. The tool
copies raw bytes without adding container metadata or interpreting filesystems.
Read/flush failure may leave a partial destination and is reported accordingly.

Implementation references: Microsoft's
[file identity fields](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-getfileinformationbyhandle),
[disk length query](https://learn.microsoft.com/en-us/windows/win32/api/winioctl/ni-winioctl-ioctl_disk_get_length_info),
and [image mounting documentation](https://learn.microsoft.com/en-us/powershell/module/storage/mount-diskimage?view=windowsserver2025-ps).
Runtime claims above come from the retained local receipts, not the API docs.
