/* This program converts <cr> delimited files to Windoze <cr><lf>

   Copyright (c) 1993-2001, Robert M. Supnik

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
#include <stdlib.h>

enum line_ending { WINDOWS, UNIX_LF, MAC_CR };

static void write_ending(FILE *output, size_t mode)
{
    if (mode != UNIX_LF)
        fputc('\r', output);
    if (mode != MAC_CR)
        fputc('\n', output);
}

static int convert(const char *name, FILE *input, FILE *output, size_t mode)
{
    int pending_cr = 0;
    int c;

    printf("Processing file %s\n", name);
    while ((c = fgetc(input)) != EOF) {
        c &= 0x7f;
        if (c == 0 || c == 0x7f)
            continue;
        if (pending_cr && c != '\n')
            write_ending(output, mode);
        if (c == '\n')
            write_ending(output, mode);
        else if (c != '\r')
            fputc(c, output);
        pending_cr = c == '\r';
    }
    if (pending_cr)
        write_ending(output, mode);
    return !ferror(input) && !ferror(output);
}

int main(int argc, char **argv)
{
    enum line_ending mode = WINDOWS;
    int first = 1;

    if (argc > 1 && argv[1][0] == '-') {
        switch (argv[1][1]) {
        case 'm': case 'M': mode = MAC_CR; break;
        case 'u': case 'U': mode = UNIX_LF; break;
        case 'w': case 'W': mode = WINDOWS; break;
        default:
            fprintf(stderr, "Bad option: %s\n", argv[1]);
            return EXIT_FAILURE;
        }
        first++;
    }
    if (first == argc) {
        fprintf(stderr, "Usage: asc [-m|-u|-w] file [file ...]\n");
        return EXIT_FAILURE;
    }
    return convert_tape_files(argc - first, argv + first, ".new", 0, mode, convert);
}
