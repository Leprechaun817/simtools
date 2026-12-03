# mtcvtfix on Windows

Run `mtcvtfix file [file ...]` on a tape known to contain spurious one-byte records from a misread EOF. For each input it writes a sibling with the final extension replaced by `.new`.

The historical repair discards **every unflagged one-byte data record**, regardless of payload or position. A legitimate one-byte data record is indistinguishable from the defect. The utility preserves actual tape marks, including consecutive marks, and leaves all other supported records in their original order. It prints each removal. It preserves error-flagged records, alignment bytes, full and forward half erase gaps, and any bytes following explicit end of medium.

The original utility read and wrote packed records. This build also handles standard padded SIMH records. Repeated length words identify the layout at the first odd record and the converter requires consistent framing thereafter. Retained odd records keep the input layout, including a nonzero pad. To normalize a repaired packed stream with retained odd records, use `mtcvtodd` on a separately named copy of the result. Both commands normally use the `.new` extension. The original per-record limit is 65,536 bytes. Malformed framing fails before replacing an existing output.

Qualification includes independent padded and packed examples, a clean DOS-11 9-20C distribution copied byte-for-byte, controlled one-byte insertions into that distribution and a read-only Open SIMH PDP-11 TM scan of a repaired standard tape. The archive supplied the clean reference.

Use the `winlibs-x64` CMake configure, build and CTest presets in this directory, followed by `cmake --install ../../bld/winlibs-x64/mtcvtfix`. The executable is also copied beside its source. The [Windows workflow](../../WINDOWS-BUILD-WORKFLOW.md) describes verification of all three copies. The receipt is `bld/winlibs-x64/mtcvtfix/qualification.json`.
