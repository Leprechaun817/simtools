# Named DOS/XXDP file operations

The 2026-11-17 implementation adds explicit, case-insensitive mount profiles.
Selecting a profile chooses an interpretation; it does not authenticate disk
provenance. Use native-initialized media for compatibility work.

| Profile | Named native target | Required switches and stream |
| --- | --- | --- |
| `dos-v004a` | MONITOR V004A / PIP V005A | `/RK05 /DOSBATCH`; full linked or contiguous allocation payload |
| `dos-v09-19` | DOS/BATCH V09-19 / PIP V08-09, original MONLIB.LCL | `/RK05 /DOSBATCH`; counted EOF |
| `dos-v10-01a` | DOS/BATCH V10-01A / PIP V10-03A | `/RK05 /DOSBATCH`; counted EOF, including verified zero-EBP executables |
| `xxdp-rk05-1976` | RKDP DZQUD-E / UPD2 DZQUB-I, 21-Jul-1976 | `/RK05 /DOSBATCH` for the separate MFD; full linked/rounded contiguous payload |
| `xxdp-rl02-xm25` | XM V2.5/F0 / UPDAT G / XTECO F / DL.SYS D.0 | `/RL02 /XXDP` for the combined MFD; linked only |

```
MOUNT X: DISK.DSK /RK05 /DOSBATCH /PROFILE:DOS-V09-19
COPY/B INPUT.BIN X:SAMPLE.BIN
COPY/B/CONTIGUOUS INPUT.BIN X:CONTIG.BIN
COPY/B X:SAMPLE.BIN OUTPUT.BIN
COPY/B/RAW X:SAMPLE.BIN RAW.BIN
SHOW X:
DELETE/NOQUERY X:SAMPLE.BIN
DISMOUNT X:
```

Use six-character DEC names and three-character extensions. `/PROFILE:` applies
only to MOUNT, is immutable for that mount, and rejects family, medium, container
size, partition and interleaving conflicts. `/RONLY` remains available.
SHOW identifies the profile and physical/supported block counts. RL02 has 20480
physical blocks and 20460 supported blocks. Its device tables, unsupported tail,
unknown header words 6/12 and per-image preallocation (202 or 203 in the evidence)
are preserved. RK05 XXDP reserves its final sixteen blocks.

`COPY/B/RAW` exports validated allocation payload to a host file, excluding linked
block pointers. It ignores logical EOF only. Text conversion, device copies and
foreign-disk destinations are rejected with RAW. Invalid/cyclic/cross-linked
allocation still diagnoses. Normal reading of the native empty-CLOSE anomaly
(`last=first-1`) diagnoses; raw payload can be exported. New writes never create it.

Early DOS and XXDP fifth words do not recover the original host byte count.
Padding and trailing zeroes remain data. Linked payload is 510 bytes per block;
contiguous payload is 512. Later DOS uses EBP with the recorded last block; linked
EBP includes the two-byte pointer. Contiguous `last=0, EBP=0` is empty ALLOC;
zero EBP with a valid last block denotes a full final block. The V10 interpretation
was enabled only after a focused native counted-read and cold-reboot follow-up.
Absolute binaries remain opaque. Historical PIP/paper/DUMP losses are neither
reconstructed nor imitated.

New named-profile linked imports allocate `floor(bytes/510)+1` blocks, including
one for empty input. Contiguous imports round to 512-byte allocation; empty DOS
contiguous imports use valid empty ALLOC metadata. Empty contiguous RK05 XXDP
and all contiguous RL02 output are rejected. New XXDP fifth/ninth words are zero.
The existing `/CONTIGUOUS` switch now implements the four applicable profiles.

Same-profile binary disk copies preserve layout, allocation, logical end and
representable date/protection, clearing transient locks. They do not accumulate
padding. Explicit layout conversion and cross-profile copies use the source's
logical stream and the destination's rules. Text conversion is separate: existing
NUL stripping is retained, and an overestimated output allocation is reduced
before publication. DOS directories can grow; XXDP UFDs retain fixed capacity.

PUTR retains replacement. It validates the volume, reserves the entire new data
allocation and any needed directory block in memory, writes new data, then
publishes metadata. Predictable capacity failures leave the image unchanged.
The old allocation is not counted as free during preflight: replacement therefore
requires enough free space for the complete new allocation. Actual write/flush
failure diagnoses a possibly partial update and disables further mutation on the
mount. This is not an atomic transaction or power-loss recovery guarantee.

Validation bounds MFD/UFD/bitmap/file walks and rejects duplicate UICs/names,
metadata overlap, cycles, unsupported geometry and short I/O. Unsafe file
allocation prevents mutation; individually valid files can still be read. For
512-byte clusters, the duplicate-name table has 5120 slots per UIC; larger
directories diagnose explicitly. There are at most 128 bitmap blocks, 4000 UIC
entries and 65535 addressable clusters. The named media fit these bounds.
The model reserves 256 KiB from PUTR's existing large buffer and requires at
least 288 KiB available before reservation, leaving at least 32 KiB for I/O.

Omitting PROFILE retains PUTR's legacy full-allocation interpretation and old
allocation conventions, with the shared safety checks. It does not infer an OS
version. fsio's legacy interpretation is different: ambiguous zero EOF diagnoses
there. Use matching explicit profiles for interchange. See
[fsio's contract](../../converters/fsio/dos11-profiles.md).

The image requires exclusive ownership during use. No native formatter, append,
rename or repair command was added. Existing raw device operations and other
formats are outside this new file-operation qualification. Full calendar and
permission emulation, other media/revisions, physical devices, Linux, real DOS
hardware and BSD FFS/UFS are not claimed. PUTR command errors can leave DOS exit
status zero; inspect diagnostics and actual output, as the tests do.

See [the qualification record](windows-dos-validation.md) and the consolidated
evidence in
`D:\GitHub\CS_Printf_Library\artifacts\SimtoolsArchiveReview\putr-fsio-implementation-20261117`.
Every disposable test disk is created on G: and deleted after its case, including
failure; archival source media and historical receipts remain preserved.
