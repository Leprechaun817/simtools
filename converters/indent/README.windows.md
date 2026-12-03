# indent on Windows

Run `indent file [file ...]` to reformat sources written in the older SIMH indentation style. Output goes to a sibling `.new` file. This formatter uses spaces. The first leading tab normally becomes four spaces and further leading tabs add eight each. A line starting with four spaces selects eight-column leading indentation for following lines. An unindented statement resets it. Preprocessor lines and block-comment openers preserve that setting.

Interior tabs advance to the next eight-column stop. An inline `/*` before column 57 moves to that column. Block-comment state spans lines and resets between files. The historical `else {` and `do {` forms followed by a tab and a non-whitespace byte split before the statement. Comment markers are recognized literally, including inside quotes.

The Windows executable uses native C text streams. It writes CRLF for a logical newline, drops standalone CR during formatting, and treats the first DOS Ctrl-Z as end of input. Each line is processed up to its first NUL. A final unterminated line stays unterminated, subject to the formatter's brace-splitting rule. Lines can exceed the original fixed buffers.

The checks reproduce all 8,473 bytes of the original formatter's output for the 2.11BSD macro cross-reference source `macxrf.c`, including expansion of its 425 tabs. Other cases cover column boundaries, multiline comments, long lines and per-file state. Invalid invocations and file errors return a failing exit status.

Use the `winlibs-x64` CMake configure, build and CTest presets from this folder. The build copies `indent.exe` beside the source. Install with `cmake --install ../../bld/winlibs-x64/indent`. The three-copy qualification record is `bld/winlibs-x64/indent/qualification.json`. [Windows build workflow](../../WINDOWS-BUILD-WORKFLOW.md)
