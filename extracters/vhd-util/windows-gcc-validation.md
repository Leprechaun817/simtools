# vhd-util Windows x64 qualification — 2026-11-17

Status: **passed for the bounded Windows scope below**. The clean build and
complete 26-group suite passed; both deployed copies each passed six further
groups. The final source/tool/receipt manifest is
`../../bld/winlibs-x64/vhd-util/qualification.json`.

## Identity and environment

- Repository baseline: `b3fa7c836cc27fd379421b3bf06ca254d6b44bb2`, with the
  authorized utility changes left in the working tree. No staging, commit or
  push is part of this work.
- PowerShell 7.6.3, WinLibs GCC 16.2.0 (x86_64, msvcrt, POSIX/SEH), CMake/CTest
  4.4.5 and Ninja 1.13.2, at the explicitly selected paths in the build guide.
- Independent format tool: installed QEMU `qemu-img` 10.2.0. No emulator or
  guest was started. The Windows VHD API was used only to open/query metadata.
- GNU C99, `-O2 -DNDEBUG -D_FILE_OFFSET_BITS=64`,
  `-Wall -Wextra -Wformat=2`; one compile/link job and one test at a time.
- Final clean build: zero compiler warnings/errors. Production executable:
  **216,728 bytes**, SHA-256
  `1047BCFFF1F95B3682532D58694EB33B8A7BCF770A4AB3FF957018892F9F234C`.
- Imports: `KERNEL32.dll`, `msvcrt.dll`, `RPCRT4.dll`. Test children use a PATH
  containing only Windows/System32 and Windows; no GCC runtime directory.

The evidence directory is `D:\GitHub\simtools\bld\winlibs-x64\vhd-util`.
It retains initial build/test failures, successor results, the pre-change
production sources, final source snapshot, tool hashes and complete command
transcripts. The baseline copy also contains the first newly added CMake files;
it is a pre-production-edit snapshot, not an untouched full checkout.

## Changes needed for this port

The Windows sources already existed, but needed both build and correctness
changes. No blanket compiler-warning suppression was added.

- Added serial standalone CMake/presets, static libvhd linkage, automatic
  utility-directory placement, local installation and regression tooling.
- Corrected the bundled getopt declaration's collision with MinGW macros,
  CRT read/write callback types, 64-bit seek/truncate handling, size formats,
  and pointer-alignment tests. Fixed allocator mismatches in reads, coalescing,
  metadata relocation and journal recovery.
- Kept binary stdout byte-exact on Windows, propagated output/BAT-map/journal
  write errors, corrected sector-bit inspection, and enabled fixed-image
  sector/header reads. Added checked decimal parsing and a terminating null
  argv entry. Invalid commands fail; creation refuses existing targets.
- Normalized Windows path separators when deriving parent names and enforced
  snapshot depth against the actual parent chain, including empty layers.
- Used the UTC VHD epoch and 64-bit Windows time formatting. Recognized the
  documented maximum-CHS marker used by QEMU's exact-capacity images.
- Corrected fixed growth/shrink footer placement and geometry. Fixed-image
  journaling no longer requests a nonexistent BAT; fixed shrink journals the
  removed data range before truncation, and metadata-only fixed recovery has a
  valid data-section offset. Hidden-byte queries no longer sign-extend 255.
- Replaced the Windows asprintf shim's fixed-size unbounded formatting with
  measured allocation and balanced variadic-list handling.

The helper's compile-time checks require 64-bit file offsets, a 512-byte footer
and a 1024-byte dynamic header. It is separate from the shipped executable.

## Final build-suite results

`ctest-final.log`: **26/26 groups passed**, **277 child invocations**, 96.15 s.
This is one complete final run, distinct from development retries.

| Coverage | Evidence established |
| --- | --- |
| CLI and invalid arguments | All 12 Windows commands expose help; unknown commands, malformed/overflowing sizes, invalid counts, depths and unaligned physical sizes fail. |
| Creation | Dynamic 1/2/3/8 MiB requests demonstrate 2 MiB rounding; fixed 8 MiB includes exactly one trailing footer. Existing output and same-parent snapshot destinations survive refusals unchanged. |
| Binary reads | LF, CR, Ctrl-Z and trailing zero bytes survive; sectors across 2 MiB boundaries, block dumps, sector bitmaps, BAT/BAT-map queries, and out-of-range refusals pass. |
| Fill/coalesce | Expected complete fixed/dynamic payloads match independent QEMU exports by full SHA-256; untouched parent sectors survive coalescing. |
| Snapshots and parents | Parent inheritance, child overrides, unchanged parent bytes, native metadata acceptance, chain depth including empty layers, checked relocation and UUID-mismatch refusal pass. |
| Resize | Dynamic 8→514 MiB crosses a BAT-sector transition and retains data. Fixed 8→12→4 MiB has correct footer, geometry, length and data. Dynamic shrink refuses and rolls back. |
| Recovery | Dynamic BEGIN/DATA_MOVED/METADATA_MOVED/END hooks and fixed grow/shrink END hooks recover. Fixed recovery restores discarded tail bytes and exact original container hashes. |
| Repair/corruption | Recoverable primary-footer damage restores the exact container; damaged headers and truncated input are rejected without mutation. |
| Large offsets | Dynamic capacity 8194 MiB with sectors above 4 GiB; fixed capacity 4098 MiB with real file reads/writes around 2 GiB, 4 GiB and the final sector. QEMU independently verifies the fixed sector beyond 4 GiB. |
| External images | QEMU-created fixed/dynamic VHDs pass checks and data reads; non-Xen resize is refused unchanged. Windows accepts byte-identical ordinary-file copies. |
| Library contracts | Correctly aligned block writes succeed, misaligned writes fail, and writing a BAT-map through a read-only handle returns an error without changing image bytes. |
| Physical footer placement | Explicit host-file extension/footer movement and footer movement/host-file reduction retain virtual capacity and payload. |
| I/O permissions | Exclusive-lock and read-only update failures preserve images. |

The dynamic END recovery case differs only in 16 bytes in the original unused
alignment gap (3072..3583 in that fixture). The receipt independently bounds
every difference to that gap and verifies all active metadata and the complete
logical disk payload. It does **not** claim exact container equality for that
case. Other named dynamic interruption points do establish exact equality.

## Deployment verification

| Copy | Passing groups | Child invocations |
| --- | ---: | ---: |
| CMake build output, final complete suite | 26 | 277 |
| Local installed executable | 6 | 79 |
| Executable beside the utility sources | 6 | 79 |
| Total qualified checks | **38** | **435** |

Each deployed copy ran CLI checks, fixed creation with independent payload
comparison, block/bitmap reads, snapshots, dynamic growth, and interrupted
fixed grow/shrink recovery. All three executables match the SHA-256 above.
The local installation includes README, INSTALL, COPYING and both new guides.
`Record-Qualification.ps1` verifies executable/test-helper/QEMU identities,
receipt counts and deletion, dependencies, source snapshots and installed
documentation before writing its manifest. Development attempts remain
separately recorded and do not inflate the qualified totals.

## Development failures retained

Build logs 01/02 contain the original compiler failures/warnings; build 04
also records an unavailable symbolic constant in the test-only MinGW API
probe, replaced with the documented read-only depth of zero. The initial
PowerShell harness leaked a void-task completion object into its return value;
the corrected harness has passing successors. Initial runtime receipts expose
the allocator, timestamp, parent-name, footer and journal defects described
above. All those test cases deleted their owned media, including the crashes.

Two external-tool issues required test-environment corrections:

- Windows rejected QEMU's NTFS sparse host files with `0xC03A001A`.
  Byte-identical non-sparse copies pass the same native probe. This is a host
  container attribute distinction, not a vhd-util format failure.
- QEMU 10.2 `dd count` limits the input endpoint before applying `skip`.
  The >4 GiB comparison uses `skip=8388608,count=8388609,bs=512` to obtain one
  sector. The initial count=1 produced an empty file despite exit status zero;
  the harness caught the payload mismatch rather than accepting the exit code.

## Scope and limits

Dynamic-image shrink is still explicitly unimplemented. Linux/LVM scan,
VHDX, raw devices/raw parents, physical hardware, guest filesystem acceptance,
non-ASCII/UNC/long paths, arbitrary corrupt or cyclic chains, every geometry,
and machine/power-loss recovery are not qualified. The Windows API evidence is
metadata acceptance without attachment, not guest I/O or a Hyper-V guest test.
Advanced `modify -p` bypass behavior is not qualified; use the tested UUID-
checked `-P` relocation path. Numeric input limits do not qualify the maximum
representable VHD size. Fixed shrink changes container capacity without
interpreting its filesystem.

All disposable image/journal/payload files are created under
`G:\SimtoolsVhdUtilTests`, released and deleted after each case. Final receipts
and the manifest record cleanup independently of success/failure. Previously
authorized guest OS disks and other running work are untouched.

## Primary references

- [Microsoft VHD format specification download](https://www.microsoft.com/en-us/download/details.aspx?id=23850).
- [QEMU 10.2 VPC implementation](https://github.com/qemu/qemu/blob/v10.2.0/block/vpc.c)
  for the UTC epoch and creator/CHS capacity rules.
- [QEMU 10.2 qemu-img implementation](https://github.com/qemu/qemu/blob/v10.2.0/qemu-img.c)
  for the observed dd count/skip semantics.
- [Microsoft OpenVirtualDisk parameters](https://learn.microsoft.com/en-us/windows/win32/api/virtdisk/ns-virtdisk-open_virtual_disk_parameters)
  for read-only backing-chain depth zero.
- [Microsoft virtual-disk error codes](https://learn.microsoft.com/en-us/windows/win32/com/com-error-codes-8)
  for the host provider limitation code.
