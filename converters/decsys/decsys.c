/* This program converts a decimal listing to a DECtape file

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
#include <ctype.h>
#include <stdlib.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static int convert_listing(const char *name, FILE *in, FILE *out, size_t unused)
{
    const unsigned char block_zero[256 * 4] = {0};
    unsigned long long index = 1;
    (void)unused;
#ifdef _WIN32
    /* The original listing was opened in text mode (including DOS control-Z). */
    if (_setmode(_fileno(in), _O_TEXT) == -1) {
        perror(name);
        return 0;
    }
#endif
    printf("Processing file %s\n", name);
    if (fwrite(block_zero, 1, sizeof(block_zero), out) != sizeof(block_zero))
        return 0;

    int ch = fgetc(in);
    for (;;) {
        while (isspace(ch))
            ch = fgetc(in);
        if (ch == EOF)
            return !ferror(in);
        int negative = ch == '-';
        if (negative || ch == '+')
            ch = fgetc(in);
        if (!isdigit(ch)) {
            fprintf(stderr, "%s: expected a decimal integer at word %llu\n", name, index);
            return 0;
        }
        uint32_t magnitude = 0;
        uint32_t limit = (uint32_t)INT32_MAX + (unsigned)negative;
        do {
            unsigned digit = (unsigned)(ch - '0');
            if (magnitude > (limit - digit) / 10) {
                fprintf(stderr, "%s: word %llu is outside the signed 32-bit range\n", name, index);
                return 0;
            }
            magnitude = magnitude * 10 + digit;
            ch = fgetc(in);
        } while (isdigit(ch));
        if (!tape_put_word(out, negative ? 0u - magnitude : magnitude, 4))
            return 0;
        index++;
    }
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "Usage: decsys file [file ...]\n");
        return EXIT_FAILURE;
    }
    return convert_tape_files(argc - 1, argv + 1, ".dtp", 0, 0, convert_listing);
}
