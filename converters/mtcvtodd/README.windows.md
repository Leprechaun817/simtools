# mtcvtodd on Windows

Run `mtcvtodd file [file ...]` to convert E11 tape images to standard SIMH. The program writes a sibling with the last extension replaced by `.new`. For example, `mtcvtodd release.e11` creates `release.new`.

E11 stores the trailer immediately after the payload. This converter inserts a zero alignment byte for each odd length and preserves both little-endian length words, including the error flag. It keeps the original 65,536-byte record limit. Tape marks, full or forward half erase gaps and an explicit end-of-medium marker are preserved. Physical EOF adds no marks. An explicit end of medium ends the conversion. The file and record totals printed at each tape mark refer to the current input. [Open SIMH tape formats](https://opensimh.org/simdocs/simh_doc.html)

A partial header, payload or trailer, a length mismatch or a record over the limit fails the conversion. The previous destination survives a failure. Inputs and outputs may occupy the same directory, but an output that refers to any named input is rejected.

From this directory use the `winlibs-x64` configure, build and CTest presets, then `cmake --install ../../bld/winlibs-x64/mtcvtodd`. The build also copies the executable beside its source. The checks cover packed odd records, error flags, record limits, an all-even DOS-11 distribution tape and a read-only Open SIMH PDP-11 TM scan in both E11 and standard formats. The [Windows workflow](../../WINDOWS-BUILD-WORKFLOW.md) describes the tools and three-copy verification. The receipt is `bld/winlibs-x64/mtcvtodd/qualification.json`.
