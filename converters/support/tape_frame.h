/* Sequential four-byte SIMH and E11 tape framing for host listing tools. */
#ifndef SIMTOOLS_EXTRACTERS_TAPE_FRAME_H
#define SIMTOOLS_EXTRACTERS_TAPE_FRAME_H
#include <stdint.h>
#include <stdio.h>

enum frame_kind { FRAME_DATA, FRAME_MARK, FRAME_EOM, FRAME_EOF, FRAME_GAP, FRAME_BAD };
struct frame {
    uint32_t length, bytes;
    int flagged;
    const char *error;
};

static uint32_t frame_le32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static enum frame_kind frame_bad(struct frame *f, const char *message)
{
    f->error = message;
    return FRAME_BAD;
}

static enum frame_kind frame_read(FILE *in, int padded, unsigned char *data,
                                  size_t capacity, struct frame *f)
{
    unsigned char head[4], tail[4];
    *f = (struct frame){0};
    size_t n = fread(head, 1, 4, in);
    if (!n && feof(in) && !ferror(in)) return FRAME_EOF;
    if (n != 4) return frame_bad(f, "incomplete record header");
    uint32_t h = frame_le32(head);
    f->bytes = 4;
    if (h == 0) return FRAME_MARK;
    if (h == UINT32_MAX) return FRAME_EOM;
    if (h == 0xfffffffeU) return FRAME_GAP;
    if (h == 0xfffeffffU) {
        if (fseek(in, -2, SEEK_CUR)) return frame_bad(f, "cannot align erase gap");
        f->bytes = 2;
        return FRAME_GAP;
    }
    f->flagged = (h >> 31) != 0;
    f->length = h & 0x7fffffff;
    if ((h & 0x7f000000U) || f->length > capacity)
        return frame_bad(f, "invalid record length");
    if (fread(data, 1, f->length, in) != f->length) return frame_bad(f, "short record data");
    unsigned pad = padded ? f->length % 2 : 0;
    if (pad && fgetc(in) == EOF) return frame_bad(f, "missing odd-record pad");
    if (fread(tail, 1, 4, in) != 4 || frame_le32(tail) != h)
        return frame_bad(f, "missing or unequal record trailer");
    f->bytes += f->length + pad + 4;
    return FRAME_DATA;
}
#endif
