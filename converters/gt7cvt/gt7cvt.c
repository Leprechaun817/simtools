/* This program converts a gt7 magtape dump to a SIMH magtape

   Copyright (c) 2002, Robert M. Supnik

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

static int write_gt7_record(FILE *out, const unsigned char *data, size_t size,
                            unsigned long long *file, unsigned long long *record)
{
    if ((size == 1 || (size == 2 && data[1] == 0x0f)) && data[0] == 0x0f) {
        if (!tape_put_word(out, 0, 4))
            return 0;
        printf("End of file %llu\n", ++*file);
    } else {
        if (!tape_put_record(out, data, (uint32_t)size, 0))
            return 0;
        printf("Record %llu size %zu\n", ++*record, size);
    }
    return 1;
}

static int convert_gt7(const char *name, FILE *in, FILE *out, size_t unused)
{
    unsigned char data[65536];
    size_t size = 0;
    unsigned long long file = 0, record = 0;
    int ch;
    (void)unused;
    printf("Processing file %s\n", name);
    while ((ch = fgetc(in)) != EOF) {
        if ((ch & 0x80) && size) {
            if (!write_gt7_record(out, data, size, &file, &record))
                return 0;
            size = 0;
        }
        if (size == sizeof(data)) {
            fprintf(stderr, "%s: seven-track record exceeds %zu characters\n", name, sizeof(data));
            return 0;
        }
        data[size++] = (unsigned char)(ch & 0x3f);
    }
    if (ferror(in) || (size && !write_gt7_record(out, data, size, &file, &record)))
        return 0;
    if (!tape_put_word(out, 0, 4))
        return 0;
    printf("End of file %llu\n", file + 1);
    return 1;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "Usage: gt7cvt file [file ...]\n");
        return EXIT_FAILURE;
    }
    return convert_tape_files(argc - 1, argv + 1, ".tap", 0, 0, convert_gt7);
}
