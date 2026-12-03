# gt7cvt on Windows

Run `gt7cvt file [file ...]` to convert a seven-track character dump to a standard SIMH tape. For example, `gt7cvt adc00249.bcd` produces `adc00249.tap`. Each output replaces the last filename extension.

The high bit starts a record. The low six bits carry the data character. The converter discards parity (bit 6) and adds a zero alignment byte to odd-length SIMH records. A record containing exactly one or two octal 017 characters becomes a tape mark. Three such characters remain data. At physical EOF the converter flushes the last record and writes one additional tape mark, even for an empty input or after an explicit mark. The initial record may begin with an unflagged character. These are the converter's original conventions. [Paul Pierce’s format description](https://piercefuller.com/oldibm-shadow/tool.html)

A standalone final `80` hexadecimal has an established second use as a terminator in some Pierce files. This utility retains its historical interpretation as a one-character record containing zero. It accepts records through 65,536 characters. A longer record fails while leaving any previous output intact. Parity removal preserves the six-bit value of a damaged character as captured.

The historical test uses Paul Pierce’s 153,825-byte IBM 1401 SORT 7 capture. The suite independently constructs the expected image and checks its full digest. An Open SIMH PDP-11 TM scan of the result counts 153,823 data bytes, 1,718 records and three tape marks. The collector documents damage in the first record of the original tape. The test checks the conversion of the published bytes. The compressed reference for offline use is `SimtoolsArchiveReview/references/gt7cvt/adc00249.bcd.gz` under the CSPrintf artifacts folder. [IBM 1401 SORT 7 catalog record](https://piercefuller.com/library/connecticut-249.html)

Use the `winlibs-x64` CMake configure, build and CTest presets in this directory, followed by `cmake --install ../../bld/winlibs-x64/gt7cvt`. A build copy is placed beside the source. The [Windows workflow](../../WINDOWS-BUILD-WORKFLOW.md) describes all three executable checks. The receipt is `bld/winlibs-x64/gt7cvt/qualification.json`.
