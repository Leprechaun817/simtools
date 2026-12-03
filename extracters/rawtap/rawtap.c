/* rawtap.c: process tape files within a SIMH .tap container

   Copyright (c) 2017, John Forecast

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

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tapeio.h"
#include "../../converters/support/tape_extract.h"

static int usage(void)
{
    fputs("Usage: rawtap -c|-a container [-r len] file ...\n"
          "       rawtap -e container ...\n"
          "Record sizes are 1..65536 (default 10240). Extracts 00001.dat, 00002.dat, ...\n",
          stderr);
    return 1;
}

static int open_status(int status, const char *name)
{
    if (status == TIO_SUCCESS || status == TIO_ERROR)
        return 0;
    fprintf(stderr, "%s: %s\n", name, status == TIO_CORRUPT ? "invalid or unsupported SIMH tape"
            : status == TIO_IOERROR ? "tape I/O error" : "cannot open or create tape");
    return status == TIO_CORRUPT ? 2 : status == TIO_IOERROR ? 5 : 3;
}

static int write_inputs(FILE *tape, int argc, char **argv, int separator)
{
    unsigned char data[MAXRCLNT];
    unsigned size = 10240;
    int files = 0;
    for (int i = 0; i < argc; i++) {
        size_t n;
        FILE *input;
        if (!strcmp(argv[i], "-r")) {
            char *end;
            long value;
            if (++i == argc)
                return usage();
            value = strtol(argv[i], &end, 10);
            if (end == argv[i] || *end)
                return usage();
            /* Original rawtap clamps numeric requests to the supported range. */
            size = value < 1 ? 1 : value > MAXRCLNT ? MAXRCLNT : (unsigned)value;
            continue;
        }
        input = fopen(argv[i], "rb");
        if (!input) {
            perror(argv[i]);
            return 4;
        }
        files++;
        if (!tape) {
            fclose(input);
            continue;  /* preflight syntax and input accessibility */
        }
        if (TapeSameFile(input, tape) != 0) {
            fprintf(stderr, "%s: input must be distinct from the tape\n", argv[i]);
            fclose(input);
            return 4;
        }
        int failed = separator && WriteTapeMark(tape, 0);
        separator = 0;
        while (!failed && (n = fread(data, 1, size, input)) != 0)
            failed = WriteTapeRecord(tape, data, (uint32)n);
        if (ferror(input))
            failed = 1;
        if (fclose(input) || failed || WriteTapeMark(tape, 0) || WriteTapeMark(tape, 1)) {
            fprintf(stderr, "%s: tape transfer failed\n", argv[i]);
            return 4;
        }
    }
    return files ? 0 : usage();
}

static int extract_tape(const char *name, unsigned *sequence, int input_count, char **input_names)
{
    unsigned char data[MAXRCLNT];
    int status, flagged = 0, previous_mark = 0;
    FILE *tape, *output = NULL;
    status = open_status(OpenTapeForRead(&tape, name), name);
    if (status)
        return status;
    for (;;) {
        uint32 type = ReadTapeRecord(tape, data, sizeof data);
        if (type == ST_IOERR) {
            status = 4;
            break;
        }
        if (type == ST_EOM || (previous_mark && type == ST_TM))
            break;
        previous_mark = type == ST_TM;
        if (previous_mark) {
            if (output && fclose(output))
                status = 4;
            output = NULL;
            if (status)
                break;
            continue;
        }
        if (type & ST_ERROR)
            flagged = 1;
        if (!output) {
            char filename[32];
            snprintf(filename, sizeof filename, "%05u.dat", (*sequence)++);
            output = open_extracted(tape, filename, input_count, input_names);
            if (!output) {
                perror(filename);
                status = 4;
                break;
            }
        }
        if (fwrite(data, 1, type & ST_LENGTH, output) != (type & ST_LENGTH)) {
            status = 4;
            break;
        }
    }
    if (output && fclose(output))
        status = 4;
    if (fclose(tape))
        status = 4;
    if (flagged)
        fprintf(stderr, "%s: extracted data includes error-flagged tape records\n", name);
    if (status)
        fprintf(stderr, "%s: extraction failed\n", name);
    return flagged ? 4 : status;
}

int main(int argc, char **argv)
{
    FILE *tape;
    int status, separator = 0;
    if (argc >= 3 && !strcmp(argv[1], "-e")) {
        unsigned sequence = 1;
        int result = 0;
        for (int i = 2; i < argc; i++) {
            status = extract_tape(argv[i], &sequence, argc - 2, argv + 2);
            if (status == 4)
                result = 4;
            else if (status)
                return status;
        }
        return result;
    }
    if (argc < 4 || (strcmp(argv[1], "-a") && strcmp(argv[1], "-c")))
        return usage();
    status = write_inputs(NULL, argc - 3, argv + 3, 0);
    if (status)
        return status;
    status = !strcmp(argv[1], "-a") ? OpenTapeForAppend(&tape, argv[2], &separator)
                                     : OpenTapeForWrite(&tape, argv[2]);
    status = open_status(status, argv[2]);
    if (status)
        return status;
    status = write_inputs(tape, argc - 3, argv + 3, separator);
    if (fclose(tape)) {
        perror(argv[2]);
        return 4;
    }
    return status;
}
