/* This program converts a simh simulated magtape to TPC format

   Copyright (c) 1993-1999, Robert M. Supnik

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

static int to_tpc(const char *name, FILE *in, FILE *out, size_t unused)
{
    unsigned char data[65536];
    struct tape_counts counts = {1, 0};
    int reported_gap = 0;
    (void)unused;
    printf("Processing file %s\n", name);
    for (;;) {
        uint32_t head, tail;
        enum word_status status = tape_get_word(in, 4, &head);
        if (status == WORD_EOF)
            return 1;
        if (status != WORD_OK) {
            fprintf(stderr, "%s: incomplete SIMH length word\n", name);
            return 0;
        }
        if (head == UINT32_MAX)
            return tape_put_word(out, UINT16_MAX, 2);
        if (head == 0) {
            if (!tape_put_word(out, 0, 2))
                return 0;
            report_mark(&counts);
            continue;
        }
        if (head == 0xfffffffe || head == 0xfffeffff) {
            /* A forward half-gap overlaps the first two bytes of a full gap. */
            if (head == 0xfffeffff && (tape_get_word(in, 2, &tail) != WORD_OK || tail != 0xffff)) {
                fprintf(stderr, "%s: incomplete erase gap\n", name);
                return 0;
            }
            if (!reported_gap)
                fprintf(stderr, "%s: omitting erase gaps in TPC output\n", name);
            reported_gap = 1;
            continue;
        }
        if (head > UINT16_MAX) {
            fprintf(stderr, "%s: SIMH word 0x%08" PRIx32 " cannot be represented as a TPC record\n",
                    name, head);
            return 0;
        }
        size_t bytes = head + (head & 1);
        if (fread(data, 1, bytes, in) != bytes ||
            tape_get_word(in, 4, &tail) != WORD_OK || tail != head) {
            fprintf(stderr, "%s: incomplete record or mismatched trailer in file %llu, record %llu\n",
                    name, counts.file, counts.records + 1);
            return 0;
        }
        if (!tape_put_word(out, head, 2) || fwrite(data, 1, bytes, out) != bytes)
            return 0;
        counts.records++;
    }
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "Usage: mt2tpc file [file ...]\n");
        return EXIT_FAILURE;
    }
    return convert_tape_files(argc - 1, argv + 1, ".tpc", 0, 0, to_tpc);
}
