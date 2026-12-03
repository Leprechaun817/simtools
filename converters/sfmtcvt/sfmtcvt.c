/* This program converts a Motorola S format PROM dump to a binary file

   Copyright (c) 1993-2003, Robert M. Supnik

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

#include "../cosy/cosy_output.h"

#define ROM_SIZE 32768u
#define MAX_RECORD (4 + 2 * 255)

struct rom {
    unsigned char bytes[ROM_SIZE];
    size_t size;
    int saw_data_record;
};

static int hex_digit(unsigned char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static const char *record(struct rom *rom, const unsigned char *line, size_t length)
{
    unsigned char field[256];   /* byte count, address, data and checksum */
    unsigned sum = 0, width, address = 0;
    if (!length || line[0] != 'S') return NULL;
    if (length < 4 || length > MAX_RECORD || (length & 1)) return "invalid record length";

    switch (line[1]) {
    case '0': case '1': case '5': case '9': width = 2; break;
    case '2': case '6': case '8': width = 3; break;
    case '7': width = 4; break;
    case '3': return "S3 data records are unsupported";
    default: return "unknown S-record type";
    }
    for (size_t i = 2; i < length; i += 2) {
        int hi = hex_digit(line[i]), lo = hex_digit(line[i + 1]);
        if (hi < 0 || lo < 0) return "invalid hexadecimal digit";
        field[(i - 2) / 2] = (unsigned char)(hi * 16 + lo);
        sum += (unsigned)(hi * 16 + lo);
    }
    if (length != 4u + 2u * field[0] || field[0] < width + 1)
        return "record byte count does not match";
    if ((sum & 255) != 255) return "incorrect S-record checksum";

    size_t count = field[0] - width - 1;
    if (line[1] != '1' && line[1] != '2')
        return line[1] != '0' && count ? "unexpected data in control record" : NULL;
    for (unsigned i = 1; i <= width; ++i)
        address = (address << 8) | field[i];
    if (address >= ROM_SIZE || count > ROM_SIZE - address)
        return "data outside the 32 KiB PROM address range";
    memcpy(rom->bytes + address, field + 1 + width, count);
    if (count && address + count > rom->size) rom->size = address + count;
    rom->saw_data_record = 1;
    return NULL;
}

static int read_rom(const char *path, struct rom *rom)
{
    FILE *in = fopen(path, "rb");
    if (!in) { perror(path); return 0; }
    unsigned char line[MAX_RECORD + 1];
    size_t used = 0, number = 1;
    int last_cr = 0, ok = 1;
    for (;;) {
        int c = fgetc(in);
        if (c == '\n' && last_cr) { last_cr = 0; continue; }
        last_cr = c == '\r';
        if (c != EOF && c != '\r' && c != '\n' && c != 0) {
            if (used < sizeof line) line[used++] = (unsigned char)c;
            continue;
        }
        const char *error = record(rom, line, used);
        if (error) {
            fprintf(stderr, "%s:%zu: %s\n", path, number, error);
            ok = 0;
            break;
        }
        if (c == EOF) break;
        used = 0;
        number++;
    }
    if (ferror(in)) { perror(path); ok = 0; }
    if (fclose(in) != 0) { perror(path); ok = 0; }
    if (ok && !rom->saw_data_record) {
        fprintf(stderr, "%s: no S1 or S2 data records\n", path);
        ok = 0;
    }
    return ok;
}

static char *binary_name(const char *path)
{
    const char *dot = strrchr(leaf_name(path), '.');
    size_t prefix = dot ? (size_t)(dot - path) : strlen(path);
    char *name = malloc(prefix + sizeof ".bin");
    if (name) {
        memcpy(name, path, prefix);
        memcpy(name + prefix, ".bin", sizeof ".bin");
    }
    return name;
}

/* Check all input names before a group can replace a later input. Only
   existing destinations require comparisons with the open file identities. */
static int check_inputs(int count, char **paths, const char *dest)
{
    if (dest) {
        FILE *existing = fopen(dest, "rb");
        if (!existing && errno == ENOENT) return 1;
        if (!existing) { perror(dest); return 0; }
        fclose(existing);
    }
    for (int i = 0; i < count; ++i) {
        FILE *in = fopen(paths[i], "rb");
        if (!in) { perror(paths[i]); return 0; }
        int ok = regular_input(in);
        if (!ok) fprintf(stderr, "%s: expected a regular PROM dump\n", paths[i]);
        if (ok && dest) ok = separate_output(in, dest);
        fclose(in);
        if (!ok) return 0;
    }
    return 1;
}

static int convert_group(int lanes, char **paths, int total, char **all)
{
    struct rom *roms = calloc((size_t)lanes, sizeof *roms);
    if (!roms) { perror("ROM buffers"); return 0; }
    int ok = 1;
    for (int i = 0; ok && i < lanes; ++i) {
        printf("Processing file %s\n", paths[i]);
        ok = read_rom(paths[i], &roms[i]);
        if (ok && roms[i].size != roms[0].size) {
            fprintf(stderr, "%s: ROM lengths differ (%zu and %zu bytes)\n",
                    paths[i], roms[0].size, roms[i].size);
            ok = 0;
        }
    }
    char *name = binary_name(paths[lanes - 1]);
    if (!name) { perror("output name"); ok = 0; }
    if (ok) ok = check_inputs(total, all, name);
    struct output out = {0};
    if (ok) ok = start_output(&out, name) == 0;
    if (ok) {
        for (size_t address = 0; ok && address < roms[0].size; ++address) {
            for (int lane = lanes - 1; lane >= 0; --lane) {
                if (fputc(roms[lane].bytes[address], out.stream) == EOF) {
                    perror(name);
                    ok = 0;
                    break;
                }
            }
        }
        ok = finish_output(&out, name, ok ? 0 : 3) == 0;
        if (ok) printf("Output file: %s, ROM size is %zu\n", name, roms[0].size);
    }
    free(name);
    free(roms);
    return ok;
}

int main(int argc, char **argv)
{
    int lanes = 1;
    --argc;
    ++argv;
    if (argc && argv[0][0] == '-') {
        if (!strcmp(*argv, "-2")) lanes = 2;
        else if (!strcmp(*argv, "-4")) lanes = 4;
        else if (strcmp(*argv, "-1")) lanes = 0;
        --argc;
        ++argv;
    }
    if (!lanes || !argc || argc % lanes) {
        fprintf(stderr, "Usage: sfmtcvt [-1|-2|-4] file [file ...] (complete PROM groups)\n");
        return EXIT_FAILURE;
    }
    if (!check_inputs(argc, argv, NULL)) return EXIT_FAILURE;
    for (int i = 0; i < argc; i += lanes)
        if (!convert_group(lanes, argv + i, argc, argv)) return EXIT_FAILURE;
    return EXIT_SUCCESS;
}
