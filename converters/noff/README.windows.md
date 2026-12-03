# noff on Windows

Run `noff file [file ...]` to remove form feeds (ASCII 0x0C) from a source listing. Each result is a sibling `.new` file. The program reports the number removed for each file that contained a form feed. A file with zero removals gets only the processing message.

The original Windows text-stream behavior is preserved. CRLF and LF input produce CRLF output, standalone CR is retained, and DOS Ctrl-Z ends the input. NUL and high-bit bytes before Ctrl-Z pass through. A final line ending is written only when present in the input. These properties matter when using `noff` on a file containing control characters.

The tests strip seven page breaks from the repository's 590-line CDC 1700 COSY source listing. The entire 14,127-byte result matches the original executable. Other cases cover mixed endings, repeated form feeds, counts across multiple files and 70,000 consecutive removals. Counts use a 64-bit integer. Invalid invocations and file errors return a failing exit status.

Use the `winlibs-x64` CMake configure, build and CTest presets from this folder. The build copies `noff.exe` beside the source. Install with `cmake --install ../../bld/winlibs-x64/noff`. The three-copy qualification record is `bld/winlibs-x64/noff/qualification.json`. [Windows build workflow](../../WINDOWS-BUILD-WORKFLOW.md)
