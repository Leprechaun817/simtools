/* This program dumps the directory of a simulated Interdata MDM tape

   Copyright (c) 1993-2002, Robert M. Supnik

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
#include <inttypes.h>
#include <string.h>
#include "../../converters/support/tape_frame.h"

static unsigned be24(const unsigned char *p)
{
    return ((unsigned)p[0] << 16) | ((unsigned)p[1] << 8) | p[2];
}

static void entry(uint64_t file, const unsigned char *b)
{
    printf("%3" PRIu64 " %.3s 06-%.3s", file, b, b + 3);
    if (b[27] >> 4) printf("F0%X", b[27] >> 4);
    else printf("   ");
    printf("R%.2s%.2s %.2s  %.10s%.22s  %06X %06X %X\n", b+6, b+25, b+28,
           b+8, b+30, be24(b+18), be24(b+21), b[27] & 15);
}

static int directory(FILE *in, int padded)
{
    unsigned char b[65536];
    uint64_t file = 0, record = 1;
    int marked = 0, errors = 0;
    for (;;) {
        struct frame frame;
        switch (frame_read(in, padded, b, sizeof b, &frame)) {
        case FRAME_BAD:
            fprintf(stderr, "mmdir: %s at file %" PRIu64 " record %" PRIu64 "\n",
                    frame.error, file, record);
            return 1;
        case FRAME_EOF: case FRAME_EOM:
            puts("End of physical tape"); return errors;
        case FRAME_GAP: continue;
        case FRAME_MARK:
            if (marked) { puts("End of logical tape"); return errors; }
            marked = 1; ++file; record = 1; break;
        case FRAME_DATA:
            if (frame.flagged) {
                printf("Error marker at record %" PRIu64 "\n", record);
                errors = 1;
            }
            if (file && record == 1) {
                if (frame.length != 52) {
                    fprintf(stderr, "mmdir: expected a 52-byte directory header at file %" PRIu64 "\n", file);
                    return 1;
                }
                entry(file, b);
            }
            marked = 0; ++record; break;
        }
    }
}

int main(int argc, char **argv)
{
    int first = 1, padded = 1, status = 0;
    if (argc > 1 && !strcmp(argv[1], "-e11")) { ++first; padded = 0; }
    if (argc <= first) { fputs("usage: mmdir [-e11] file [file ...]\n", stderr); return 1; }
    for (int i = first; i < argc; ++i) {
        FILE *in = fopen(argv[i], "rb");
        if (!in) { perror(argv[i]); status = 1; continue; }
        printf("Processing input file %s\n", argv[i]);
        status |= directory(in, padded);
        if (fclose(in)) status = 1;
    }
    return fflush(stdout) || ferror(stdout) ? 1 : status;
}
