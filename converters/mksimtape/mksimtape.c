/*
 * File: mksimtape.c
 * Make a SIMH tape image
 * Bob Eager   March 2016
 */

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#define DEFBLKSIZE 10240
#define MAXBLKSIZE 0x00ffffff  /* SIMH standard record length */

static int block_size(char *name, size_t *size)
{
    char *suffix = strrchr(name, ':');
    char *end;
    long value;

    *size = DEFBLKSIZE;
#ifdef _WIN32
    if (suffix == name + 1 && isalpha((unsigned char)name[0])) {
        const char *tail = suffix + 1;
        size_t digits = strspn(tail, "0123456789");
        /* x:3 names file x with block size 3. G:.\3 selects a numeric
           drive-relative filename; G:dir and G:\dir remain ordinary paths. */
        if (digits == 0 || tail[digits] != '\0')
            return 1;
    }
#endif
    if (!suffix)
        return 1;
    errno = 0;
    value = strtol(suffix + 1, &end, 10);
    if (suffix == name || !isdigit((unsigned char)suffix[1]) || *end ||
        errno || value < 1 || value > MAXBLKSIZE) {
        fprintf(stderr, "mksimtape: invalid block size in '%s' (1..%d)\n", name, MAXBLKSIZE);
        return 0;
    }
    *suffix = '\0';
    *size = (size_t)value;
    return 1;
}

static int write_count(size_t count)
{
    unsigned char bytes[4];
    for (size_t i = 0; i < sizeof bytes; i++) {
        bytes[i] = (unsigned char)(count & 0xff);
        count >>= 8;
    }
    return fwrite(bytes, 1, sizeof bytes, stdout) == sizeof bytes;
}

static int write_file(const char *path, size_t size)
{
    int ok = 1;
    size_t n;
    size_t physical = size + (size & 1);
    FILE *input = fopen(path, "rb");
    unsigned char *data;
    if (!input) {
        perror(path);
        return 0;
    }
    data = malloc(physical);
    if (!data) {
        perror("mksimtape: record buffer");
        fclose(input);
        return 0;
    }

    fprintf(stderr, "Writing file %s with block size %u%s\n", path, (unsigned)physical,
            physical == size ? "" : " (rounded up)");
    while ((n = fread(data, 1, size, input)) != 0) {
        if (ferror(input))
            break;
        /* Fixed logical records. The optional alignment byte is outside the count. */
        memset(data + n, 0, physical - n);
        if (!write_count(size) || fwrite(data, 1, physical, stdout) != physical ||
            !write_count(size)) {
            perror("mksimtape: tape output");
            ok = 0;
            break;
        }
    }
    if (ferror(input)) {
        perror(path);
        ok = 0;
    }
    free(data);
    if (fclose(input) != 0) {
        perror(path);
        ok = 0;
    }
    return ok;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "mksimtape: at least one file must be specified\n"
                "Usage: mksimtape file[:blocksize] ... > tape.out\n"
                "Default block size: %d. This is version 1.0\n", DEFBLKSIZE);
        return EXIT_FAILURE;
    }
#ifdef _WIN32
    if (_setmode(_fileno(stdout), _O_BINARY) == -1) {
        perror("mksimtape: stdout");
        return EXIT_FAILURE;
    }
#endif
    for (int i = 1; i < argc; i++) {
        size_t size;
        if (!block_size(argv[i], &size) || !write_file(argv[i], size))
            return EXIT_FAILURE;
        if (!write_count(0)) {
            perror("mksimtape: tape mark");
            return EXIT_FAILURE;
        }
    }
    if (!write_count(0) || fflush(stdout) == EOF) {
        perror("mksimtape: tape output");
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
