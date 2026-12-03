# Named DOS/XXDP file operations

The 2026-11-17 implementation uses explicit, case-insensitive mount profiles.
A selected profile asserts interpretation; it does not authenticate the origin
of a disk. Use native-initialized media for compatibility work.

| Profile | Named native implementation | Qualified medium and payload |
| --- | --- | --- |
| `dos-v004a` | MONITOR V004A / PIP V005A | RK05; full 510-byte linked or 512-byte contiguous allocation payload |
| `dos-v09-19` | DOS/BATCH V09-19 / PIP V08-09, original MONLIB.LCL | RK05; counted EOF, including full-final-block zero EBP |
| `dos-v10-01a` | DOS/BATCH V10-01A / PIP V10-03A | RK05; counted EOF, including supplied zero-EBP executables and empty/full ALLOC |
| `xxdp-rk05-1976` | RKDP DZQUD-E / UPD2 DZQUB-I, 21-Jul-1976 | RK05; full linked payload and rounded contiguous allocation |
| `xxdp-rl02-xm25` | XM V2.5/F0 / UPDAT G / XTECO F / DL.SYS D.0 | RL02 combined MFD; linked only; 20480 physical, 20460 supported blocks |

```
mount -p dos-v09-19 dd native-rk05.dsk dos11
copy input.bin dd:SAMPLE.BIN
copy -c 0 input.bin dd:CONTIG.BIN
copy dd:SAMPLE.BIN output.bin
copy -r dd:SAMPLE.BIN local:allocation.bin
info dd:
umount dd
```

`copy -r` exports validated allocation payload to a local binary file, excluding
linked block pointers. It ignores logical EOF only; it does not bypass allocation,
ownership, or metadata validation. Text/raw and raw/disk-destination combinations
are rejected. A native empty-CLOSE `last=first-1` entry diagnoses on normal export;
raw export remains available. New output never creates that anomaly.

Early DOS and XXDP do not provide a recoverable original byte count in the fifth
word. Padding and trailing zero bytes are preserved. Absolute binary records are
opaque bytes. Native PIP/paper/DUMP losses are neither repaired nor imitated.
Later DOS distinguishes empty ALLOC (`last=0, EBP=0`) from full-final-block zero
EBP with a valid last block. Linked EBP includes its two-byte block pointer.

New linked host imports allocate `floor(bytes/510)+1` blocks, including one block
for empty input. Contiguous imports round allocation to 512-byte blocks; `-c N`
may reserve a larger extent. Empty contiguous RK05 XXDP and all contiguous RL02
output are rejected. Same-profile binary disk copies preserve layout, allocation,
logical end, date and protection and clear transient locks. Explicit layout
conversion and cross-profile copies use the source logical stream and destination
rules. Padding does not accumulate on repeated same-profile copies.

Duplicate output names are refused; replacement remains explicit delete/create.
Directory growth is supported for DOS; both XXDP profiles keep their fixed UFD.
Allocation honors metadata reservations, bitmap boundaries, and the supported
device limit. Combined-MFD opaque words and per-image preallocation are preserved.
The old synthetic RK05 `newfs` and existing DOS UIC commands remain available;
no native formatter, append, rename, or repair command was added.

Omitting `-p` retains the legacy geometry selection and counted-EOF interpretation,
with bounded access and diagnostics for ambiguous zero EOF. No OS version is
inferred. RF/RP legacy handling has not received new native qualification.

Mount holds a validated in-memory view, so the image requires exclusive ownership
until unmount. Malformed metadata rejects mount; unsafe/cross-linked file allocation
rejects writable mount. Read-only mount can inspect individually valid files.
Writes are staged and capacity/directory checks finish before disk writes. An
actual write/flush failure reports a potentially partial update and makes the
mount read-only. This is not a power-loss transaction or recovery mechanism.
Command errors may leave process exit code zero; inspect diagnostics and outputs.

Evidence is retained in
`D:\GitHub\CS_Printf_Library\artifacts\SimtoolsArchiveReview\putr-fsio-implementation-20261117`.
The suite includes Windows guard pages around the production reader, malformed
structures, boundary lengths, directory/map/full-device transitions, native-capture
fixtures, and fresh native readback. Derived containers are labelled as such.
All disposable disks belong on G: and are deleted after each case, including
failure. Linux, other media/versions, full calendar/permission emulation, and the
unrelated BSD FFS/UFS implementation remain outside this qualification.
