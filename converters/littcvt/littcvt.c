/* This program removes the 4 header bytes from a Litt tape

   Copyright (c) 1993-1999, Robert M. Supnik, Compaq Computer Corporation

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
   ROBERT M SUPNIK, OR COMPAQ COMPUTER CORPORATION, BE LIABLE FOR ANY CLAIM,
   DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
   OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE
   USE OR OTHER DEALINGS IN THE SOFTWARE.

   Except as contained in this notice, the name of Robert M Supnik, or Compaq
   Computer Corporation, shall not be used in advertising or otherwise to
   promote the sale, use or other dealings in this Software without prior
   written authorization from both the author and Compaq Computer Corporation.
*/

#include "../support/tape_convert.h"
#include <stdlib.h>

static int strip_header(const char *name, FILE *in, FILE *out, size_t unused)
{
    unsigned char data[65536];
    (void)unused;
    printf("Processing file %s\n", name);
    if (fread(data, 1, 4, in) != 4) {
        fprintf(stderr, "%s: incomplete four-byte Litt header\n", name);
        return 0;
    }
    size_t n;
    while ((n = fread(data, 1, sizeof(data), in)) != 0)
        if (fwrite(data, 1, n, out) != n)
            return 0;
    return !ferror(in);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "Usage: littcvt file [file ...]\n");
        return EXIT_FAILURE;
    }
    return convert_tape_files(argc - 1, argv + 1, ".new", 0, 0, strip_header);
}
