/* This program assembles 8 PROM files into a 32bit binary file

   Copyright (c) 1993-2001, Robert M. Supnik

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

#define DEPTH 1024
#define LANES 8

/* Least significant to most significant nibble in the original dump set. */
static const unsigned socket_number[LANES] = {60, 58, 74, 73, 90, 89, 106, 105};

static char *in_directory(const char *directory, const char *name)
{
    size_t length = strlen(directory);
    int needs_separator = length && directory[length - 1] != '/';
#ifdef _WIN32
    if (length && (directory[length - 1] == '\\' || directory[length - 1] == ':'))
        needs_separator = 0;
    const char separator = '\\';
#else
    const char separator = '/';
#endif
    char *path = malloc(length + (size_t)needs_separator + strlen(name) + 1);
    if (path) {
        memcpy(path, directory, length);
        if (needs_separator) path[length++] = separator;
        strcpy(path + length, name);
    }
    return path;
}

static int read_chip(const char *path, const char *destination, unsigned lane,
                     unsigned char image[DEPTH * 4])
{
    FILE *in = fopen(path, "rb");
    if (!in) { perror(path); return 0; }
    int ok = regular_input(in);
    if (!ok) fprintf(stderr, "%s: expected a regular PROM dump\n", path);
    if (ok) ok = separate_output(in, destination);
    unsigned char chip[DEPTH];
    if (ok) {
        size_t n = fread(chip, 1, sizeof chip, in);
        if (ferror(in)) { perror(path); ok = 0; }
        else if (n != sizeof chip) {
            fprintf(stderr, "%s: expected at least %u bytes, read %zu\n", path, (unsigned)DEPTH, n);
            ok = 0;
        }
    }
    if (fclose(in) != 0) { perror(path); ok = 0; }
    if (ok) {
        unsigned offset = lane / 2, shift = (lane % 2) * 4;
        for (size_t addr = 0; addr < DEPTH; ++addr)
            image[4 * addr + offset] |= (unsigned char)((chip[addr] & 15u) << shift);
    }
    return ok;
}

static int assemble(const char *directory, const char *destination)
{
    unsigned char image[DEPTH * 4] = {0};
    for (unsigned lane = 0; lane < LANES; ++lane) {
        char name[20];
        snprintf(name, sizeof name, "m8376e%03u.bin", socket_number[lane]);
        char *path = in_directory(directory, name);
        if (!path) { perror("PROM filename"); return 0; }
        int ok = read_chip(path, destination, lane, image);
        free(path);
        if (!ok) return 0;
    }
    struct output out = {0};
    if (start_output(&out, destination) != 0) return 0;
    int ok = fwrite(image, 1, sizeof image, out.stream) == sizeof image;
    if (!ok) perror(destination);
    return finish_output(&out, destination, ok ? 0 : 3) == 0;
}

static void usage(FILE *stream)
{
    fputs("Usage: m8376 [input-directory [output-file]]\n"
          "With a directory, the default output is prom.bin beside the input dumps.\n", stream);
#ifdef _WIN32
    fputs("Without arguments: C:\\temp\\m8376 -> C:\\prom.bin\n", stream);
#endif
}

int main(int argc, char **argv)
{
    if (argc == 2 && (!strcmp(argv[1], "--help") || !strcmp(argv[1], "-h"))) {
        usage(stdout);
        return EXIT_SUCCESS;
    }
    if (argc > 3 || (argc > 1 && (!*argv[1] || *argv[1] == '-')) ||
            (argc > 2 && !*argv[2])) {
        usage(stderr);
        return EXIT_FAILURE;
    }
#ifdef _WIN32
    if (argc == 1)
        return assemble("C:\\temp\\m8376", "C:\\prom.bin") ? EXIT_SUCCESS : EXIT_FAILURE;
#endif
    const char *directory = argc > 1 ? argv[1] : ".";
    if (argc == 3)
        return assemble(directory, argv[2]) ? EXIT_SUCCESS : EXIT_FAILURE;
    char *destination = in_directory(directory, "prom.bin");
    if (!destination) { perror("output filename"); return EXIT_FAILURE; }
    int ok = assemble(directory, destination);
    free(destination);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
