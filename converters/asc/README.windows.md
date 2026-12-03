# asc on Windows

Run `asc [-m|-u|-w] file [file ...]` to convert classic Mac CR, Unix LF and Windows CRLF endings. Windows CRLF is the default. The original accepts either case and selects the mode from the first letter after the dash. Each converted file gets the sibling name `name.new`.

This is a seven-bit ASCII converter. It clears bit 7, discards NUL and DEL, preserves DOS Ctrl-Z as data, and emits a final line ending only when the input provides one. Ignored bytes between CR and LF still form one line ending. Use it on seven-bit source or listings, including parity-marked ASCII.

The checks compare all three formats of the original 14-line manual against the original program, exercise every byte value and cover consecutive and trailing delimiters. The batch checks cover dotted directories, long paths, existing outputs and aliases of named inputs. Invalid invocations and I/O errors return a failing exit status. The original `asc.txt` is also installed.

Use the `winlibs-x64` CMake configure, build and CTest presets from this folder. The build copies `asc.exe` beside the source. Install with `cmake --install ../../bld/winlibs-x64/asc`. The three-copy qualification record is `bld/winlibs-x64/asc/qualification.json`. [Windows build workflow](../../WINDOWS-BUILD-WORKFLOW.md)
