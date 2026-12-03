/* Length words and file-mark reports for the TPC interchange utilities. */
#ifndef SIMTOOLS_TPC_IO_H
#define SIMTOOLS_TPC_IO_H
#include "tape_convert.h"

enum word_status { WORD_INVALID = -1, WORD_EOF, WORD_OK };

static inline enum word_status tape_get_word(FILE *in, unsigned width, uint32_t *value)
{
    unsigned char data[4] = {0};
    size_t n = fread(data, 1, width, in);
    if (n != width)
        return !n && feof(in) && !ferror(in) ? WORD_EOF : WORD_INVALID;
    *value = (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
             ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
    return WORD_OK;
}

struct tape_counts {
    unsigned long long file;
    unsigned long long records;
};

static inline void report_mark(struct tape_counts *counts)
{
    if (counts->records)
        printf("End of file %llu, record count = %llu\n", counts->file, counts->records);
    else
        puts("End of tape");
    counts->file++;
    counts->records = 0;
}
#endif
