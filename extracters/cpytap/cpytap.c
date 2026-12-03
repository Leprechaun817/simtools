/* cpytap.c: copy SIMH .tap container with file changes

   Copyright (c) 2015-2017, John Forecast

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
   JOHN FORECAST BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
   IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
   CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

   Except as contained in this notice, the name of John Forecast shall not
   be used in advertising or otherwise to promote the sale, use or other dealings
   in this Software without prior written authorization from John Forecast.

*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "tapeio.h"

#define MAXFILES 100
#define APPFILES 20

struct info {
    const char *filename;
    unsigned reclen;
};
struct fileop {
    int skipfile;
    struct info repfile;
    struct info insfiles[APPFILES];
    unsigned used;
};
static struct fileop fileops[MAXFILES + 1], appendops;

static int usage(void)
{
    fputs("Usage: cpytap src dst [-r len] [-I n,file] [-R n,file] [-S n] [-A file]\n"
          "File numbers 1..100; up to 20 inserts per position and 20 appends.\n", stderr);
    return 1;
}

static int parse_edits(int argc, char **argv)
{
    unsigned size = 10240;
    int ch;
    while ((ch = getopt(argc, argv, "r:A:I:R:S:")) != -1) {
        struct fileop *op;
        struct info addition;
        long n;
        char *end;
        if (ch == '?')
            return usage();
        if (ch == 'r') {
            n = strtol(optarg, &end, 0);
            if (end == optarg || *end)
                return usage();
            size = n < 1 ? 1 : n > MAXRCLNT ? MAXRCLNT : (unsigned)n;
            continue;
        }
        addition.reclen = size;
        if (ch == 'A') {
            op = &appendops;
            addition.filename = optarg;
        } else {
            n = strtol(optarg, &end, 0);
            if (n < 1 || n > MAXFILES ||
                (ch == 'S' ? *end != '\0' : *end != ',' || !end[1])) {
                fprintf(stderr, "Invalid -%c argument: %s\n", ch, optarg);
                return ch == 'S' ? 6 : 7;
            }
            op = &fileops[n];
            if (ch == 'S') {
                op->skipfile = 1;
                continue;
            }
            addition.filename = end + 1;
            if (ch == 'R') {
                if (op->repfile.filename) {
                    fprintf(stderr, "File %ld is already being replaced\n", n);
                    return 8;
                }
                op->repfile = addition;
                continue;
            }
        }
        if (op->used == APPFILES) {
            fprintf(stderr, "Too many -%c requests for this position\n", ch);
            return 5;
        }
        op->insfiles[op->used++] = addition;
    }
    return optind == argc ? 0 : usage();
}

static int write_file(FILE *dst, const struct info *file)
{
    unsigned char data[MAXRCLNT];
    size_t n;
    int status = 0;
    FILE *input = fopen(file->filename, "rb");
    if (!input) {
        perror(file->filename);
        return 3;
    }
    if (TapeSameFile(input, dst) != 0) {
        fprintf(stderr, "%s: edit input must be distinct from destination\n", file->filename);
        status = 3;
    }
    while (!status && (n = fread(data, 1, file->reclen, input)) != 0)
        if (WriteTapeRecord(dst, data, (uint32)n))
            status = 5;
    if (ferror(input))
        status = 4;
    if (fclose(input))
        status = 4;
    if (!status && WriteTapeMark(dst, 0))
        status = 5;
    return status;
}

/* A leading single mark can represent an empty first file. Two marks terminate
   the source. Never process an edit for the terminal mark as if it were a file. */
static int copy_tape(FILE *src, FILE *dst)
{
    unsigned char data[MAXRCLNT];
    unsigned number = 1;
    int wrote_file = 0;
    uint32 type = ReadTapeRecord(src, data, sizeof data);
    int leading_mark = type == ST_TM;
    if (leading_mark) {
        type = ReadTapeRecord(src, data, sizeof data);
        if (type == ST_TM || type == ST_EOM)
            leading_mark = 0;
    }
    while (type != ST_TM && type != ST_EOM) {
        const struct fileop *op = number <= MAXFILES ? &fileops[number] : NULL;
        int copy = !op || (!op->skipfile && !op->repfile.filename);
        int status;
        if (type == ST_IOERR)
            return 4;
        if (op) {
            if (op->repfile.filename) {
                if ((status = write_file(dst, &op->repfile)) != 0)
                    return status;
                wrote_file = 1;
            }
            for (unsigned i = 0; i < op->used; i++) {
                if ((status = write_file(dst, &op->insfiles[i])) != 0)
                    return status;
                wrote_file = 1;
            }
        }
        if (!leading_mark) {
            while (type != ST_TM && type != ST_EOM) {
                if (type == ST_IOERR)
                    return 4;
                if (copy && WriteTapeRecord(dst, data, type))
                    return 6;
                type = ReadTapeRecord(src, data, sizeof data);
            }
            if (type == ST_TM)
                type = ReadTapeRecord(src, data, sizeof data);
        }
        leading_mark = 0;
        if (copy) {
            if (WriteTapeMark(dst, 0))
                return 6;
            wrote_file = 1;
        }
        if (number <= MAXFILES)
            number++;
    }
    for (unsigned i = 0; i < appendops.used; i++) {
        int status = write_file(dst, &appendops.insfiles[i]);
        if (status)
            return status;
        wrote_file = 1;
    }
    if ((!wrote_file && WriteTapeMark(dst, 0)) || WriteTapeMark(dst, 0))
        return 6;
    return 0;
}

int main(int argc, char **argv)
{
    FILE *src, *dst;
    int status;
    if (argc < 3)
        return usage();
    status = parse_edits(argc - 2, argv + 2);
    if (status)
        return status;
    status = OpenTapeForRead(&src, argv[1]);
    if (status == TIO_ERROR)
        fprintf(stderr, "%s: input contains error-flagged records\n", argv[1]);
    else if (status != TIO_SUCCESS) {
        fprintf(stderr, "%s: cannot open or validate source tape\n", argv[1]);
        return status == TIO_CORRUPT ? 2 : status == TIO_OPENFAIL ? 3 : 4;
    }
    status = OpenTapeForWrite(&dst, argv[2]);
    if (status != TIO_SUCCESS) {
        fprintf(stderr, "%s: cannot create destination tape\n", argv[2]);
        fclose(src);
        return status == TIO_CREATEFAIL ? 3 : 5;
    }
    status = copy_tape(src, dst);
    if (fclose(src))
        status = 4;
    if (fclose(dst))
        status = 5;
    if (status) {
        fprintf(stderr, "Copy failed (status %d)\n", status);
        if (remove(argv[2]))
            perror(argv[2]);
    }
    return status;
}
