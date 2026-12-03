/* This program fixes a SIMH magtape containing a misread EOF

   Copyright (c) 2003, Robert M. Supnik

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

#include "../support/tpc_io.h"
#include <inttypes.h>
#include <stdlib.h>

enum alignment { UNDETERMINED, PACKED, PADDED };

/* With a maximum length of 65536 the four bytes of an odd header cannot
   all be equal. Its repeated trailer uniquely identifies the pad position. */
static int read_trailer(FILE *in, uint32_t head, enum alignment *layout, int *pad)
{
    uint32_t tail;
    if (tape_get_word(in, 4, &tail) != WORD_OK)
        return 0;
    *pad = -1;
    if (!(head & 1))
        return tail == head;
    enum alignment actual = PACKED;
    if (tail != head) {
        int last = fgetc(in);
        if (last == EOF || ((tail >> 8) | ((uint32_t)last << 24)) != head)
            return 0;
        actual = PADDED;
        *pad = (int)(tail & 0xff);
    }
    if (*layout != UNDETERMINED && *layout != actual)
        return 0;
    *layout = actual;
    return 1;
}

static int fix_tape(const char *name, FILE *in, FILE *out, size_t unused)
{
    unsigned char data[65536];
    struct tape_counts counts = {1, 0};
    enum alignment layout = UNDETERMINED;
    (void)unused;
    printf("Processing file %s\n", name);
    for (;;) {
        uint32_t head;
        enum word_status status = tape_get_word(in, 4, &head);
        if (status == WORD_EOF)
            return 1;
        if (status != WORD_OK) {
            fprintf(stderr, "%s: incomplete tape length word\n", name);
            return 0;
        }
        if (head == UINT32_MAX) {
            /* Everything after logical EOM is outside the repair. Keep it verbatim. */
            size_t n;
            if (!tape_put_word(out, head, 4))
                return 0;
            while ((n = fread(data, 1, sizeof(data), in)) != 0)
                if (fwrite(data, 1, n, out) != n)
                    return 0;
            return !ferror(in);
        }
        if (head == 0 || head == 0xfffffffe) {
            if (!tape_put_word(out, head, 4))
                return 0;
            if (head == 0)
                report_mark(&counts);
            continue;
        }
        if (head == 0xfffeffff) {
            uint32_t tail;
            if (tape_get_word(in, 2, &tail) != WORD_OK || tail != 0xffff) {
                fprintf(stderr, "%s: incomplete forward erase gap\n", name);
                return 0;
            }
            if (!tape_put_word(out, head, 4) || !tape_put_word(out, tail, 2))
                return 0;
            continue;
        }
        uint32_t size = head & 0x7fffffff;
        if (size > sizeof(data)) {
            fprintf(stderr, "%s: unsupported tape length word 0x%08" PRIx32 "\n", name, head);
            return 0;
        }
        int pad;
        if (fread(data, 1, size, in) != size || !read_trailer(in, head, &layout, &pad)) {
            fprintf(stderr, "%s: incomplete record, mismatched trailer or inconsistent odd alignment\n", name);
            return 0;
        }
        printf("Record size = %" PRIu32 "\n", size);
        if (head == 1) {
            puts("Record length = 1, ignored");
            continue;
        }
        if (!tape_put_word(out, head, 4) || fwrite(data, 1, size, out) != size ||
            (pad >= 0 && fputc(pad, out) == EOF) || !tape_put_word(out, head, 4))
            return 0;
        counts.records++;
    }
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "Usage: mtcvtfix file [file ...]\n");
        return EXIT_FAILURE;
    }
    return convert_tape_files(argc - 1, argv + 1, ".new", 0, 0, fix_tape);
}
