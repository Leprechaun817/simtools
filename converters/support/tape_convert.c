#include "tape_convert.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <io.h>
#include <process.h>
#include <windows.h>
typedef BY_HANDLE_FILE_INFORMATION file_identity;
#else
#include <unistd.h>
typedef struct stat file_identity;
#endif

int tape_put_word(FILE *out, uint32_t value, unsigned width)
{
    unsigned char bytes[4] = {(unsigned char)value, (unsigned char)(value >> 8),
                              (unsigned char)(value >> 16), (unsigned char)(value >> 24)};
    return fwrite(bytes, 1, width, out) == width;
}

int tape_put_record(FILE *out, const unsigned char *data, uint32_t count, int pad)
{
    return tape_put_word(out, count, 4) && fwrite(data, 1, count, out) == count &&
           (!(count & 1) || fputc(pad, out) != EOF) && tape_put_word(out, count, 4);
}

static int regular_file(FILE *file, file_identity *id)
{
#ifdef _WIN32
    HANDLE handle = (HANDLE)_get_osfhandle(_fileno(file));
    return GetFileType(handle) == FILE_TYPE_DISK && GetFileInformationByHandle(handle, id) &&
           !(id->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
#else
    return fstat(fileno(file), id) == 0 && S_ISREG(id->st_mode);
#endif
}

static int same_file(const file_identity *a, const file_identity *b)
{
#ifdef _WIN32
    return a->dwVolumeSerialNumber == b->dwVolumeSerialNumber &&
           a->nFileIndexHigh == b->nFileIndexHigh && a->nFileIndexLow == b->nFileIndexLow;
#else
    return a->st_dev == b->st_dev && a->st_ino == b->st_ino;
#endif
}

static const char *base_name(const char *path)
{
    const char *base = path;
    for (const char *p = path; *p; ++p)
        if (*p == '/'
#ifdef _WIN32
            || *p == '\\' || (p == path + 1 && *p == ':')
#endif
        )
            base = p + 1;
    return base;
}

static char *output_name(const char *path, const char *extension, int append)
{
    const char *dot = append ? NULL : strrchr(base_name(path), '.');
    size_t prefix = dot ? (size_t)(dot - path) : strlen(path);
    char *result = malloc(prefix + strlen(extension) + 1);
    if (result) {
        memcpy(result, path, prefix);
        strcpy(result + prefix, extension);
    }
    return result;
}

static int output_allowed(const char *path, const file_identity *inputs, int count)
{
    FILE *file = fopen(path, "rb");
    if (!file) {
        if (errno == ENOENT)
            return 1;
        perror(path);
        return 0;
    }
    file_identity dest;
    int ok = regular_file(file, &dest);
    fclose(file);
    if (!ok) {
        fprintf(stderr, "%s: output must be a regular file\n", path);
        return 0;
    }
    for (int i = 0; i < count; i++)
        if (same_file(&dest, &inputs[i])) {
            fprintf(stderr, "%s: output refers to a named input file\n", path);
            return 0;
        }
    return 1;
}

/* Use an exclusive sibling so a bad record or a failed write leaves the
   previous output available. Windows and POSIX both publish on the same volume. */
static FILE *new_sibling(const char *dest, char **name)
{
    size_t length = (size_t)(base_name(dest) - dest);
    char *path = malloc(length + 44);
    if (!path)
        return NULL;
    memcpy(path, dest, length);
    int fd;
#ifdef _WIN32
    unsigned attempt = 0;
    do {
        snprintf(path + length, 44, ".simtools-cvt-%lu-%u.tmp", (unsigned long)_getpid(), attempt++);
        fd = _open(path, _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY, _S_IREAD | _S_IWRITE);
    } while (fd < 0 && errno == EEXIST && attempt != 0);
#else
    strcpy(path + length, ".simtools-cvt-XXXXXX");
    fd = mkstemp(path);
#endif
    if (fd < 0) {
        free(path);
        return NULL;
    }
#ifdef _WIN32
    FILE *file = _fdopen(fd, "wb");
#else
    FILE *file = fdopen(fd, "wb");
#endif
    if (!file) {
        int error = errno;
#ifdef _WIN32
        _close(fd);
#else
        close(fd);
#endif
        remove(path);
        free(path);
        errno = error;
        return NULL;
    }
    *name = path;
    return file;
}

static int convert_one(const char *src, const char *dest, size_t setting, tape_conversion convert)
{
    FILE *in = fopen(src, "rb");
    if (!in) {
        perror(src);
        return 0;
    }
    char *scratch = NULL;
    FILE *out = new_sibling(dest, &scratch);
    if (!out) {
        perror(dest);
        fclose(in);
        return 0;
    }
    int ok = convert(src, in, out, setting);
    if (ferror(in) || ferror(out)) {
        fprintf(stderr, "%s -> %s: stream I/O error\n", src, dest);
        ok = 0;
    }
    if (fclose(in) != 0) { perror(src); ok = 0; }
    if (fclose(out) != 0) { perror(dest); ok = 0; }
    if (ok) {
#ifdef _WIN32
        if (!MoveFileExA(scratch, dest, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            fprintf(stderr, "%s: cannot publish output (Windows error %lu)\n",
                    dest, (unsigned long)GetLastError());
            ok = 0;
        }
#else
        if (rename(scratch, dest) != 0) { perror(dest); ok = 0; }
#endif
    }
    if (!ok && remove(scratch) != 0)
        perror(scratch);
    free(scratch);
    return ok;
}

int convert_tape_files(int count, char **paths, const char *extension, int append_extension,
                       size_t setting, tape_conversion convert)
{
    file_identity *inputs = calloc((size_t)count, sizeof(*inputs));
    if (!inputs) {
        perror("input file list");
        return EXIT_FAILURE;
    }
    int ok = 1;
    for (int i = 0; ok && i < count; i++) {
        FILE *file = fopen(paths[i], "rb");
        if (!file) {
            perror(paths[i]);
            ok = 0;
        } else {
            ok = regular_file(file, &inputs[i]);
            if (!ok)
                fprintf(stderr, "%s: input must be a regular file\n", paths[i]);
            fclose(file);
        }
    }
    for (int i = 0; ok && i < count; i++) {
        char *dest = output_name(paths[i], extension, append_extension);
        if (!dest) {
            perror("output file name");
            ok = 0;
        } else if (output_allowed(dest, inputs, count)) {
            ok = convert_one(paths[i], dest, setting, convert);
            if (!ok)
                fprintf(stderr, "%s: conversion failed\n", paths[i]);
        } else {
            ok = 0;
        }
        free(dest);
    }
    free(inputs);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
