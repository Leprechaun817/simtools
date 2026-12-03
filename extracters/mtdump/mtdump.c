/* This program dumps the format of a simulated magtape

   Copyright (c) 1993-2007, Robert M. Supnik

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

   07-Mar-07    JDB     Fixed precedence error in gap marker test
   30-Aug-06    JDB     Added erase gap support
*/

#include <ctype.h>
#include <inttypes.h>
#include <string.h>
#include "../../converters/support/tape_frame.h"
#include "../../converters/support/tpc_io.h"

enum format { SIMH, E11, TPC, P7B, P7B_LEGACY };
enum { MAX_RECORD = 65536 };

static enum frame_kind tpc_record(FILE *in, unsigned char *data, struct frame *f)
{
    *f = (struct frame){0};
    enum word_status rc = tape_get_word(in, 2, &f->length);
    if (rc == WORD_EOF) return FRAME_EOF;
    if (rc != WORD_OK) return frame_bad(f, "short TPC header");
    f->bytes = 2;
    if (!f->length) return FRAME_MARK;
    unsigned size = (f->length + 1u) & ~1u;
    size_t n = fread(data, 1, size, in);
    if (!n && f->length == UINT16_MAX && feof(in) && !ferror(in)) return FRAME_EOM;
    if (n != size) return frame_bad(f, "short TPC record or alignment byte");
    f->bytes += size;
    return FRAME_DATA;
}

static enum frame_kind p7b_record(FILE *in, int legacy, struct frame *f)
{
    *f = (struct frame){0};
    int first = fgetc(in);
    if (first == EOF) return ferror(in) ? frame_bad(f, "input error") : FRAME_EOF;
    if (legacy && !(first & 0x80)) return frame_bad(f, "missing P7B start of record");
    int c = first, mark = 1;
    do {
        if ((c & 0x7f) != (legacy ? 0x4f : 0x0f)) mark = 0;
        if (++f->length > MAX_RECORD) return frame_bad(f, "P7B record too long");
        c = fgetc(in);
    } while (c != EOF && !(c & 0x80));
    if (c == EOF) {
        if (ferror(in)) return frame_bad(f, "input error");
        if (legacy)
            return f->length == 1 ? FRAME_EOF : frame_bad(f, "missing final P7B delimiter");
    } else if (ungetc(c, in) == EOF) return frame_bad(f, "cannot retain P7B delimiter");
    f->bytes = f->length;
    return mark && (!legacy || f->length == 1) ? FRAME_MARK : FRAME_DATA;
}

static int dump(FILE *in, enum format format)
{
    uint64_t obj = 1, file = 1, record = 1, pos = 0, gap = 0;
    unsigned char data[MAX_RECORD];
    int previous_mark = 0, status = 0;
    puts("Processing tape file 1");
    for (;;) {
        struct frame f;
        enum frame_kind kind;
        if (format == TPC) kind = tpc_record(in, data, &f);
        else if (format == P7B || format == P7B_LEGACY) kind = p7b_record(in, format == P7B_LEGACY, &f);
        else kind = frame_read(in, format == SIMH, data, sizeof data, &f);
        if (kind == FRAME_GAP) { gap += f.bytes; pos += f.bytes; continue; }
        if (gap) {
            printf("Obj %" PRIu64 ", position %" PRIu64 ", erase gap, length = %" PRIu64
                   " (0x%" PRIX64 ")\n", obj++, pos-gap, gap, gap);
            gap = 0;
        }
        if (kind == FRAME_BAD) {
            fprintf(stderr, "mtdump: %s at position %" PRIu64 "\n", f.error, pos);
            return 1;
        }
        if (kind == FRAME_EOF || kind == FRAME_EOM) { puts("End of physical tape"); return status; }
        if (f.flagged) { printf("Error marker at record %" PRIu64 "\n", record); status = 1; }
        if (kind == FRAME_MARK) {
            if (previous_mark) {
                printf("Obj %" PRIu64 ", position %" PRIu64 ", end of logical tape\n", obj, pos);
                return status;
            }
            printf("Obj %" PRIu64 ", position %" PRIu64 ", end of tape file %" PRIu64 "\n", obj, pos, file++);
            previous_mark = 1;
            record = 1;
        } else {
            if (previous_mark) printf("Processing tape file %" PRIu64 "\n", file);
            previous_mark = 0;
            printf("Obj %" PRIu64 ", position %" PRIu64 ", record %" PRIu64
                   ", length = %" PRIu32 " (0x%" PRIX32 ")\n", obj, pos, record++, f.length, f.length);
        }
        ++obj; pos += f.bytes;
    }
}

int main(int argc, char **argv)
{
    enum format format = SIMH;
    int first = 1, status = 0;
    if (argc > 1 && argv[1][0] == '-') {
        if (!strcmp(argv[1], "--p7b-legacy")) format = P7B_LEGACY;
        else {
            if (strlen(argv[1]) != 2) goto usage;
            switch (tolower((unsigned char)argv[1][1])) {
            case 's': break;
            case 'e': format = E11; break;
            case 'c': format = TPC; break;
            case 'p': format = P7B; break;
            default: goto usage;
            }
        }
        ++first;
    }
    if (argc <= first) goto usage;
    for (int i = first; i < argc; ++i) {
        FILE *in = fopen(argv[i],"rb");
        if (!in) { perror(argv[i]); status = 1; continue; }
        printf("Processing input file %s\n", argv[i]);
        status |= dump(in, format);
        if (fclose(in)) status = 1;
    }
    return fflush(stdout) || ferror(stdout) ? 1 : status;
usage:
    fputs("usage: mtdump [-s|-e|-c|-p|--p7b-legacy] file [file ...]\n", stderr);
    return 1;
}
