/* This program converts a tp data file to a simulated 512B blocked magtape

   Copyright (c) 1993-2003, Robert M. Supnik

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
#include <string.h>

static int write_blocks(const char *name, FILE *in, FILE *out, size_t unused)
{
    unsigned char buffer[512];
    size_t count;
    (void)unused;
    printf("Processing file %s\n", name);
    while ((count = fread(buffer, 1, sizeof buffer, in)) != 0) {
        if (count < sizeof buffer) {
            if (ferror(in))
                return 0;
            printf("Short block, size = %u\n", (unsigned)count);
            memset(buffer + count, 0, sizeof buffer - count);
        }
        if (!tape_put_record(out, buffer, sizeof buffer, 0))
            return 0;
    }
    return !ferror(in) && tape_put_word(out, 0, 4) && tape_put_word(out, 0, 4);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "Usage: tp512cvt file [file ...]\n");
        return EXIT_FAILURE;
    }
    return convert_tape_files(argc - 1, argv + 1, ".tap", 0, 0, write_blocks);
}
