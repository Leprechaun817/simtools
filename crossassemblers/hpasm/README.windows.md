# hpasm on Windows

`hpasm [-n] [-z] source [source ...]` assembles HP 2100 source in two passes.
The first filename supplies the stem for the absolute binary paper tape
(`.bin`) and listing (`.lst`). Put labels in column one and indent opcodes
on unlabeled lines. Append `B` to an octal operand. `-n` includes IFN blocks
and `-z` includes IFZ blocks. The source card limit is 79 characters.

A failed assembly returns nonzero, retains the diagnostic listing and preserves
the previous binary. The tests check two-file forward references, record checksums,
27-word record splitting, gaps, directives, output aliases, and a six-word
tape loaded by the HP 2100 paper-tape bootstrap. Its three arithmetic/memory
instructions store decimal 16 before the halt.

From this utility directory, use PowerShell 7 and the serial WinLibs preset.

```powershell
$cm = 'C:\Program Files\CMake\bin\cmake.exe'
& $cm --preset winlibs-x64
& $cm --build --preset winlibs-x64
& 'C:\Program Files\CMake\bin\ctest.exe' --preset winlibs-x64
& $cm --install '../../bld/winlibs-x64/hpasm'
```

The build copies the executable beside its source. The installed command is in
`bld/install/winlibs-x64/bin`. The full three-copy verification procedure is in
[the Windows build workflow](../../WINDOWS-BUILD-WORKFLOW.md).
The local qualification record is `bld/winlibs-x64/hpasm/qualification.json`.
