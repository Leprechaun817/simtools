/* This program converts an OS8 DECtape image to simulator format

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
#include <string.h>

enum { OS8_BLOCK_BYTES = 128 * 2, DT8_BLOCK_BYTES = 129 * 2 };

static int expand_blocks(const char *name, FILE *in, FILE *out, size_t unused)
{
    unsigned char block[DT8_BLOCK_BYTES];
    size_t count;
    (void)unused;
    printf("Processing file %s\n", name);
    while ((count = fread(block, 1, OS8_BLOCK_BYTES, in)) != 0) {
        if (count % 2) {
            fprintf(stderr, "%s: incomplete two-byte OS/8 word\n", name);
            return 0;
        }
        memset(block + count, 0, sizeof(block) - count);
        if (fwrite(block, 1, sizeof(block), out) != sizeof(block))
            return 0;
    }
    return !ferror(in);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "Usage: dtos8cvt file [file ...]\n");
        return EXIT_FAILURE;
    }
    return convert_tape_files(argc - 1, argv + 1, ".dt8", 0, 0, expand_blocks);
}
