# strrem on Windows

Run `strrem file [file ...]`. The built-in search text is the eight-byte, case-sensitive literal `e-drive\`. The first occurrence anywhere on each logical line is removed. Later occurrences on the same line survive. For example, `src=e-drive\a dst=e-drive\b` becomes `src=a dst=e-drive\b`. Each result is written to a sibling `.new` file.

The Windows executable retains native text-mode line endings and DOS Ctrl-Z at end of input. A standalone CR stays in the same line, and the visible portion of a line ends at its first NUL. The program checks the entire logical line, including a prefix that crosses the old 254-byte input chunk boundary. Each following line starts a fresh search.

The tests compare a five-entry source-path listing with the original program and check adjacent occurrences, case, path separators, long lines and unterminated input. Invalid invocations and file errors return a failing exit status.

Use the `winlibs-x64` CMake configure, build and CTest presets from this folder. The build copies `strrem.exe` beside the source. Install with `cmake --install ../../bld/winlibs-x64/strrem`. The three-copy qualification record is `bld/winlibs-x64/strrem/qualification.json`. [Windows build workflow](../../WINDOWS-BUILD-WORKFLOW.md)
