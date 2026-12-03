/* This program converts a tar file to a simulated 8192B blocked magtape

   Copyright (c) 2015, Mark Pizzolato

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
   MARK PIZZOLATO BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
   IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
   CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

   Except as contained in this notice, the name of Mark Pizzolato shall not
   be used in advertising or otherwise to promote the sale, use or other dealings
   in this Software without prior written authorization from Mark Pizzolato.
*/

#include "../support/tape_convert.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>

static int write_archive(const char *name, FILE *in, FILE *out, size_t block_size)
{
    unsigned char *buf = malloc(block_size);
    if (!buf) {
        perror(name);
        return 0;
    }
    int ok = 1;
    size_t count;
    while ((count = fread(buf, 1, block_size, in)) != 0) {
        if (!tape_put_record(out, buf, (uint32_t)count, 0)) {
            ok = 0;
            break;
        }
    }
    free(buf);
    return ok && !ferror(in) && tape_put_word(out, 0, 4) && tape_put_word(out, 0, 4);
}

int main(int argc, char **argv)
{
    size_t size = 8192;
    int first = 1;
    if (argc > 1 && (!strcmp(argv[1], "-b") || !strcmp(argv[1], "--blocksize"))) {
        if (argc < 3) {
            fprintf(stderr, "tar2mt: missing block size\n");
            return EXIT_FAILURE;
        }
        const char *arg = argv[2];
        char *end;
        errno = 0;
        unsigned long number = strtoul(arg, &end, 10);
        if (*arg < '0' || *arg > '9' || *end || errno || !number || number > 0xffffff) {
            fprintf(stderr, "tar2mt: block size must be a decimal number from 1 to 16777215\n");
            return EXIT_FAILURE;
        }
        size = (size_t)number;
        first = 3;
    }
    if (first == argc) {
        fprintf(stderr, "Usage: tar2mt [-b blocksize | --blocksize blocksize] file [file ...]\n");
        return EXIT_FAILURE;
    }
    return convert_tape_files(argc - first, argv + first, ".tap", 1, size, write_archive);
}
