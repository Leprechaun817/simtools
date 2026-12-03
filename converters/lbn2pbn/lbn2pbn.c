/*
 * Sector layout converter for single-sided floppy disk images
 * (Logical to Physical, and back)
 *
 * Copyright (c) 2024 Tony Lawrence
 *
 * Redistribution and use in source and binary forms, with or
 * without modification, are permitted provided that the
 * following conditions are met:
 *
 * 1.  Redistributions of source code must retain the above
 * copyright notice, this list of conditions and the following
 * disclaimer.
 *
 * 2.  Redistributions in binary form must reproduce the above
 * copyright notice, this list of conditions and the following
 * disclaimer in the documentation and/or other materials
 * provided with the distribution.
 *
 * 3.  Neither the name of the copyright holder nor the names
 * of its contributors may be used to endorse or promote
 * products derived from this software without specific prior
 * written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND
 * CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES,
 * INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED.  IN NO EVENT SHALL THE COPYRIGHT HOLDER OR
 * CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE
 * GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR
 * BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
 * LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT
 * OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 *
 */

#ifndef _WIN32
#define _FILE_OFFSET_BITS 64
#define _POSIX_C_SOURCE 200809L
#endif
#include <getopt.h>
#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../support/image_output.h"

#define SECTOR_MIN_SIZE 128
#define SECTOR_MAX_SIZE 512


#ifdef _WIN32
#define image_seek _fseeki64
#define image_tell _ftelli64
#else
#define image_seek fseeko
#define image_tell ftello
#endif


static int tracks = 0;
static int sectors = 0;
static int sector_size = 0;

static int interleave = 0;
static int track_skew = 0;
static int track0 = 0;

static int sectors_per_cycle;


static int gcd(int a, int b)
{
    while (a  &&  b) {
        if (a > b)
            a %= b;
        else
            b %= a;
    }
    return a + b;
}


static uint64_t lbn2pbn(uint64_t lbn)
{
    uint64_t track = lbn / sectors;
    uint64_t index = lbn % sectors;
    /* Advance one slot after a full interleave cycle, then apply track skew. */
    uint64_t sector = (index * interleave + index / sectors_per_cycle
                       + track * track_skew) % sectors;
    if (!track0)
        ++track;
    return (track % tracks) * sectors + sector;
}


#ifdef __GNUC__
__attribute__((noreturn))
#endif
static void usage(const char* prog)
{
    fprintf(stderr, "%s -T tracks -S sectors -B sector_size"
                    " -i interleave -k track_skew [-0] [-r] infile outfile\n",
                    prog);

    fprintf(stderr, "\nTypical parameters:\n"
                    "RX01:                   -T 77 -S 26 -B 128 -i 2 -k 6\n"
                    "RX02 (single density):  -T 77 -S 26 -B 128 -i 2 -k 6\n"
                    "RX02 (double density):  -T 77 -S 26 -B 256 -i 2 -k 6\n"
                    "RX50:                   -T 80 -S 10 -B 512 -i 2 -k 2\n"
                    "\nSupported sector sizes (in bytes): 128, 256, 512\n\n");

    fprintf(stderr, "-0 = To leave track 0 in place (else, wrapped around)\n"
                    "-r = To do an inverse (PBN to LBN) conversion\n");
    exit(2);
}


static int number(const char *text, const char *prog)
{
    char *end;
    errno = 0;
    long value = strtol(text, &end, 10);
    if (errno || end == text || *end || value < 0 || value > INT_MAX)
        usage(prog);
    return (int)value;
}


int main(int argc, char* argv[])
{
    int reverse = 0;
    const char* infile;
    const char* outfile;
    uint64_t blocks, max_size;
    int64_t size;
    FILE* in;
    FILE* out;
    int q;
    int status = EXIT_FAILURE;

    while ((q = getopt(argc, argv, "T:S:B:i:k:0r")) != EOF) {
        switch (q) {
        case 'T':
            tracks = number(optarg, argv[0]);
            break;
        case 'S':
            sectors = number(optarg, argv[0]);
            break;
        case 'B':
            sector_size = number(optarg, argv[0]);
            if (sector_size < SECTOR_MIN_SIZE  ||  sector_size > SECTOR_MAX_SIZE
                ||  (sector_size & (sector_size - 1))) {
                sector_size = 0;
            }
            break;
        case 'i':
            interleave = number(optarg, argv[0]);
            break;
        case 'k':
            track_skew = number(optarg, argv[0]);
            break;
        case '0':
            track0 = 1;
            break;
        case 'r':
            if (!reverse) {
                reverse = 1;
                break;
            }
            /*FALLTHRU*/
        default:
            usage(argv[0]);
        }
    }
    if (tracks <= 0  ||  sectors <= 0  ||  interleave <= 0  ||  track_skew < 0
        ||  interleave >= sectors  ||  sector_size <= 0  ||  argc - optind != 2) {
        usage(argv[0]);
    }
    infile = argv[optind];
    outfile = argv[optind + 1];
    blocks = (uint64_t)tracks * sectors;
    if (strcmp(infile, outfile) == 0 || blocks > (uint64_t)INT64_MAX / sector_size)
        usage(argv[0]);
    max_size = blocks * sector_size;

    if (!(in = fopen(infile, "rb"))) {
        perror(infile);
        return EXIT_FAILURE;
    }

    if (image_seek(in, 0, SEEK_END) != 0 || (size = image_tell(in)) < 0 ||
        image_seek(in, 0, SEEK_SET) != 0) {
        perror(infile);
        fclose(in);
        return EXIT_FAILURE;
    }
    if ((uint64_t)size > max_size) {
        fprintf(stderr, "%s: file size (%" PRId64 ") may not exceed %" PRIu64 "\n", infile, size, max_size);
        fclose(in);
        return EXIT_FAILURE;
    }

    if (!(out = image_open_output(in, outfile))) {
        perror(outfile);
        fclose(in);
        return EXIT_FAILURE;
    }

    sectors_per_cycle = sectors / gcd(sectors, interleave);
    for (uint64_t p = 0; p < blocks; ++p) {
        unsigned char sector[SECTOR_MAX_SIZE];
        uint64_t n = lbn2pbn(p);
#ifdef _DEBUG
        printf("LBN %4" PRIu64 " (%2" PRIu64 " / %2" PRIu64 ")   =   "
               "PBN %4" PRIu64 " (%2" PRIu64 " / %2" PRIu64 ")\n",
               p, p / sectors, p % sectors, n, n / sectors, n % sectors);
#endif
        uint64_t offset = (reverse ? n : p) * sector_size;
        size_t want = (size_t)sector_size;
        if (offset >= (uint64_t)size)
            want = 0;
        else if ((uint64_t)size - offset < want)
            want = (size_t)((uint64_t)size - offset);
        if (want && ((reverse && image_seek(in, (int64_t)offset, SEEK_SET) != 0)
                     || fread(sector, 1, want, in) != want)) {
            fprintf(stderr, "%s: Cannot read sector at byte %" PRIu64 "\n", infile, offset);
            goto done;
        }
        memset(sector + want, 0, (size_t)sector_size - want);
        if ((!reverse && image_seek(out, (int64_t)(n * sector_size), SEEK_SET) != 0)
            || fwrite(sector, 1, sector_size, out) != (size_t)sector_size) {
            perror(outfile);
            goto done;
        }
    }
    status = EXIT_SUCCESS;
done:
    if (fclose(out) != 0) { perror(outfile); status = EXIT_FAILURE; }
    if (fclose(in) != 0) { perror(infile); status = EXIT_FAILURE; }
    return status;
}
