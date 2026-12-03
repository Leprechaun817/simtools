/* dbtap.c: process DOS/BATCH-11 tape files within a SIMH .tap container

   Copyright (c) 2015, John Forecast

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

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "dos11.h"
#include "tapeio.h"

static int usage(void)
{
    fputs("Usage: dbtap -l container ...\n"
          "       dbtap -c|-a [-r size] [-A .EXT,.EXT] [-S] [-P project,programmer] container file ...\n"
          "       dbtap -e [-A .EXT,.EXT] [-E] container ...\n"
          "Record sizes 512..65536 (default 512); account numbers in octal.\n", stderr);
    return 1;
}

static int parse_uic(const char *text, struct dos11_options *options)
{
    char *end;
    const char *second;
    unsigned long a = strtoul(text, &end, 8);
    if (!isdigit((unsigned char)*text) || *end != ',' || a > 0377)
        return 0;
    second = end + 1;
    unsigned long b = strtoul(second, &end, 8);
    if (!isdigit((unsigned char)*second) || *end || b > 0377)
        return 0;
    options->project = (unsigned)a;
    options->programmer = (unsigned)b;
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

int main(int argc, char **argv)
{
    struct dos11_options options = {"", 1, 1, 512, 0, 0};
    int mode = 0, ch, status, result = 0, separator = 0;
    FILE *tape;
    while ((ch = getopt(argc, argv, "lcaer:A:EP:S")) != -1) {
        switch (ch) {
        case 'l': case 'c': case 'a': case 'e':
            if (mode && mode != ch)
                return usage();
            mode = ch;
            break;
        case 'r': {
            char *end;
            long size = strtol(optarg, &end, 0);
            if (end == optarg || *end)
                return usage();
            options.reclen = size < 512 ? 512 : size > MAXRCLNT ? MAXRCLNT : (unsigned)size;
            break;
        }
        case 'A': options.ascii = optarg; break;
        case 'E': options.extra = 1; break;
        case 'S': options.short_label = 1; break;
        case 'P':
            if (!parse_uic(optarg, &options))
                return usage();
            break;
        default: return usage();
        }
    }
    argc -= optind;
    argv += optind;
    if (!mode || !argc)
        return usage();
    if (mode == 'e' || mode == 'l') {
        for (int i = 0; i < argc; i++) {
            status = open_status(OpenTapeForRead(&tape, argv[i]), argv[i]);
            if (status)
                return status;
            printf("%s:\n\n", argv[i]);
            status = readDirectory(tape, mode == 'e', &options, argc, argv);
            if (fclose(tape))
                status = 4;
            if (status)
                result = status;
            putchar('\n');
        }
        return fflush(stdout) == EOF ? 4 : result;
    }
    if (argc < 2)
        return usage();
    status = mode == 'a' ? OpenTapeForAppend(&tape, argv[0], &separator)
                         : OpenTapeForWrite(&tape, argv[0]);
    status = open_status(status, argv[0]);
    if (status)
        return status;
    for (int i = 1; i < argc; i++) {
        status = appendFile(tape, argv[i], &options, &separator);
        if (status) {
            fprintf(stderr, "%s: %s\n", argv[i], status == 6 ? "incomplete tape write" : "input skipped");
            result = status;
            if (status == 6)
                break;
        }
    }
    if (fclose(tape)) {
        perror(argv[0]);
        result = 6;
    }
    return result;
}
