# vhd-util: native Windows GCC build

The Windows x64 executable is `vhd-util.exe` beside this file. It manages classic
VHD containers (fixed, dynamic and differencing); it does not format the guest
filesystem. DOSBox and a running guest are not needed. The adjacent
`../libvhd` library is linked statically. The separate library copy inside
`../ods2/vhd` is not changed by this build.

The [qualification record](windows-gcc-validation.md) defines the tested scope.
The original [README](README), [INSTALL](INSTALL), Unix Makefile, and Visual
Studio projects remain available as historical/platform-specific references.
This CMake workflow targets Windows; Linux has not been compiled or qualified
in this work.

## Build and install

Use PowerShell 7 and execute each foreground unit serially:

```powershell
Set-Location 'D:\GitHub\simtools\extracters\vhd-util'
& 'C:\Program Files\CMake\bin\cmake.exe' --preset winlibs-x64
& 'C:\Program Files\CMake\bin\cmake.exe' --build --preset winlibs-x64 --verbose
& 'C:\Program Files\CMake\bin\ctest.exe' --preset winlibs-x64
& 'C:\Program Files\CMake\bin\cmake.exe' --install '..\..\bld\winlibs-x64\vhd-util'
```

The preset explicitly selects `C:\gcc-winlibs-x86_64\bin\gcc.exe`, its Ninja,
Release `-O2 -DNDEBUG`, GNU C99, 64-bit file offsets, and
`-Wall -Wextra -Wformat=2`. Compile/link pools, build jobs and tests are serial.
After linking, CMake copies the executable into this directory. The build copy
is `../../bld/winlibs-x64/vhd-util/bin/vhd-util.exe`; the local installation is
`../../bld/install/winlibs-x64/bin/vhd-util.exe`.

The qualified executable imports only Windows `KERNEL32.dll`, `msvcrt.dll` and
`RPCRT4.dll`. No WinLibs runtime DLL or separate libvhd DLL is required.

## Commands

Run `vhd-util --help` for the Windows command inventory and
`vhd-util COMMAND -h` for the command's options. Legacy per-command help can
return a nonzero usage status; top-level `--help` succeeds. Actual operation
failures return nonzero. Invalid commands also return nonzero.

| Command | Main arguments | Behavior and qualified limits |
| --- | --- | --- |
| `create` | `-n file -s MiB [-r]` | New dynamic image, or fixed with `-r`. Existing destinations are refused. Capacity rounds up to a 2 MiB block boundary. |
| `snapshot` | `-n child -p parent [-l depth]` | Differencing child; the limit counts the actual chain, including empty intermediate images. Existing output is refused. |
| `query` | `-n file [-v] [-s] [-p] [-d] [-f]` | Virtual MiB, physical bytes, parent, chain depth, Xen hidden byte. |
| `read` | `-n file -p` or `-P` | Header/footer or parent-chain summary. |
| `read` | `-n file -r sector [-c count]` | Binary logical sector data, including inherited parent data. Fixed and dynamic/differencing images are supported. |
| `read` | `-b block`, `-t sector`, `-i sector`, `-m block`, `-d block`, `-a`, `-j block` | BAT/translation/bitmap/block inspection. `-m`, `-d`, and `-a` produce binary output; `-a` is the Xen BAT-map. These require dynamic metadata. `-x` changes textual number formatting. |
| `set` | `-n file -f hidden -v value` | Xen extension. Byte values 0..255 round-trip; the consistency checker regards only 0/1 as ordinary hidden states. |
| `fill` | `-n file` | Allocates dynamic blocks by reading and rewriting their logical contents. |
| `coalesce` | `-n child` | Merges child sectors into its parent. Parent data changes. |
| `modify` | `-n child -P new-parent` | Relocates a parent after verifying its UUID. |
| `modify` | `-n file -s bytes` | Positions the footer for a separately performed host-file resize; does not change virtual capacity. The test covers both extension and reduction. |
| `resize` | `-n file -j journal -s MiB` | Xen-created images only. Dynamic growth and fixed growth/shrink are qualified. Dynamic shrink remains unimplemented and returns failure with rollback. |
| `repair` | `-n file` | Rewrites a damaged primary footer using recoverable metadata. The test covers one intact backup footer; this is not general data recovery. |
| `check` | `-n file [-p] [-i]` | Metadata consistency; `-p` includes parents. `-i` is the legacy missing/open primary-footer allowance. |
| `revert` | `-n file -j journal` | Applies an interrupted-operation journal. The qualified cases are recorded in the validation document. |

Creation and resize sizes, read indexes/counts, snapshot depth, hidden values,
and physical-size arguments are checked as decimal numbers. Creation/resize
reject zero, malformed text, negatives and values beyond the library's bounded
sector-address range. That input bound is not a qualification claim for every
capacity. The largest virtual capacity exercised here is 8194 MiB; the physical
offset test uses a 4098 MiB fixed image.

The original dangerous `modify -p parent -p parent` bypasses the UUID check and
remains an advanced operation; only the refusal of a single `-p` and the checked
`-P` path are qualified. Raw-device/raw-parent workflows and `snapshot -m` are
not qualified. The Linux LVM `scan` command remains unavailable on Windows.
VHDX is not supported by this utility.

`resize` changes container capacity, not filesystem structures. It does not
establish that an existing guest filesystem can use a larger disk or survive
being shortened. The retained application-interruption tests do not establish
power-loss atomicity or recovery from arbitrary corruption.

## Verification and temporary media

`tests/Check-VhdUtil.ps1` registers 26 CTest groups. It exercises all 12 Windows
commands, independently constructs expected payloads/checksums, compares fixed
and dynamic data with QEMU 10.2.0, and calls the Windows VHD API for read-only
metadata inspection without attaching or mounting a disk. Its small
`vhd-fixture.exe` is a test-only sector writer/API probe and is not installed.

The harness defaults to `G:\SimtoolsVhdUtilTests`, rejects another drive, owns
unique case directories, closes its processes/streams, deletes the images and
journals after each case, and records deletion. Logs and receipts remain under
`../../bld/winlibs-x64/vhd-util`. No guest is launched. QEMU's executable path
can be supplied to the harness through `-QemuImg`; it is not a runtime dependency
of vhd-util.

Two interoperability details are recorded explicitly:

- QEMU-created NTFS sparse host containers cannot be opened by this host's
  Windows VHD provider. The native probe uses a byte-identical ordinary-file
  copy; original QEMU containers are still read by vhd-util itself.
- Recovery after the final dynamic-resize interruption can leave an obsolete
  BAT-map header in unreferenced alignment padding. The exercised case changes
  16 padding bytes; active metadata, capacity and the full logical payload are
  restored. Exact whole-container equality is established for the other named
  interruption points and the fixed grow/shrink cases.

Local paths with spaces are tested. Non-ASCII names, UNC paths, long-path
behavior, physical media, arbitrary deep or corrupt parent chains, other hosts,
and Linux execution remain outside this qualification.
