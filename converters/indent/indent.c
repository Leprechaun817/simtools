/* This program converts a SIMH source to 4-tabbing

   Copyright (c) 2005, Robert M. Supnik

   Permission is hereby granted, free of charge, to any person obtaining a
   copy of this software and associated documentation files (the "Software"),
   to deal in the Software without restriction, including without limitation
   the rights to use, copy, modify, merge, publish, distribute, sublicense,
   and/or sell copies of the Software, and to permit persons to whom the
   Software is furnished to do so, subject to the following conditions:

   The above copyright notice and this permission notice shall be included in
   all copies or substantial portions of the Software.

   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
   IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
   FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL
   ROBERT M SUPNIK BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
   IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
   CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

   Except as contained in this notice, the name of Robert M Supnik shall not
   be used in advertising or otherwise to promote the sale, use or other dealings
   in this Software without prior written authorization from Robert M Supnik.
*/

#include "../support/tape_convert.h"
#include "../support/text_line.h"
#include <ctype.h>
#include <string.h>

enum { COMMENT_COLUMN = 56 };

struct layout {
    int in_comment;
    int eight_column_indent;
};

static void spaces(FILE *out, size_t count)
{
    while (count--)
        fputc(' ', out);
}

static void format_line(FILE *out, const char *line, void *context)
{
    struct layout *state = context;
    const char *p = line;
    size_t column = 0, leading_tabs = 0;

    if (!state->in_comment) {
        if (strncmp(line, "    ", 4) == 0)
            state->eight_column_indent = 1;
        else if (!isspace((unsigned char)*line) && *line != '#' && strncmp(line, "/*", 2) != 0)
            state->eight_column_indent = 0;

        if (strncmp(line, "else {\t", 7) == 0 && !isspace((unsigned char)line[7])) {
            fputs("else {\n", out);
            p += 6;
        } else if (strncmp(line, "do {\t", 5) == 0 && !isspace((unsigned char)line[5])) {
            fputs("do {\n", out);
            p += 4;
        }
    }

    for (; *p; p++) {
        if (!state->in_comment && column == 0) {
            if (*p == '\t') {
                leading_tabs++;
                continue;
            }
            if (leading_tabs) {
                column = leading_tabs * 8 - (state->eight_column_indent ? 0 : 4);
                spaces(out, column);
            }
        }
        if (*p == '/' && p[1] == '*' && !state->in_comment) {
            state->in_comment = 1;
            if (p != line && column < COMMENT_COLUMN) {
                spaces(out, COMMENT_COLUMN - column);
                column = COMMENT_COLUMN;
            }
        } else if (*p == '*' && p[1] == '/' && state->in_comment) {
            state->in_comment = 0;
        }

        if (*p == '\t') {
            size_t fill = 8 - column % 8;
            spaces(out, fill);
            column += fill;
        } else if (*p != '\r') {
            fputc((unsigned char)*p, out);
            column++;
        }
    }
}

static int convert(const char *name, FILE *input, FILE *output, size_t unused)
{
    struct layout state = {0, 0};
    (void)unused;
    return filter_text_lines(name, input, output, &state, format_line);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "Usage: indent file [file ...]\n");
        return EXIT_FAILURE;
    }
    return convert_tape_files(argc - 1, argv + 1, ".new", 0, 0, convert);
}
