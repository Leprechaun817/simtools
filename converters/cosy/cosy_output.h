/* File handling for the many-to-one and one-to-many COSY operations. */
#ifndef COSY_OUTPUT_H
#define COSY_OUTPUT_H
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <io.h>
#include <process.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

struct output {
    char *temporary;
    FILE *stream;
};

static const char *leaf_name(const char *path)
{
    const char *leaf = path;
    for (const char *p = path; *p; ++p)
        if (*p == '/'
#ifdef _WIN32
            || *p == '\\' || (p == path + 1 && *p == ':')
#endif
        )
            leaf = p + 1;
    return leaf;
}

static int regular_input(FILE *in)
{
#ifdef _WIN32
    return GetFileType((HANDLE)_get_osfhandle(_fileno(in))) == FILE_TYPE_DISK;
#else
    struct stat st;
    return fstat(fileno(in), &st) == 0 && S_ISREG(st.st_mode);
#endif
}

/* Compare open files so a different spelling or hard link cannot hide the input. */
static int separate_output(FILE *input, const char *path)
{
    FILE *existing = fopen(path, "rb");
    if (!existing) {
        if (errno == ENOENT)
            return 1;
        perror(path);
        return 0;
    }
#ifdef _WIN32
    BY_HANDLE_FILE_INFORMATION a, b;
    int distinct = regular_input(existing) &&
        GetFileInformationByHandle((HANDLE)_get_osfhandle(_fileno(input)), &a) &&
        GetFileInformationByHandle((HANDLE)_get_osfhandle(_fileno(existing)), &b) &&
        (a.dwVolumeSerialNumber != b.dwVolumeSerialNumber || a.nFileIndexHigh != b.nFileIndexHigh ||
         a.nFileIndexLow != b.nFileIndexLow);
#else
    struct stat a, b;
    int distinct = fstat(fileno(input), &a) == 0 && fstat(fileno(existing), &b) == 0 &&
        S_ISREG(b.st_mode) && (a.st_dev != b.st_dev || a.st_ino != b.st_ino);
#endif
    fclose(existing);
    if (!distinct)
        fprintf(stderr, "%s: destination must be a regular file distinct from the input\n", path);
    return distinct;
}

static int start_output(struct output *out, const char *path)
{
    size_t prefix = (size_t)(leaf_name(path) - path);
    char *name = malloc(prefix + 48);
    if (!name) { perror(path); return 2; }
    memcpy(name, path, prefix);
    int fd;
#ifdef _WIN32
    unsigned attempt = 0;
    do {
        snprintf(name + prefix, 48, ".cosy-%lu-%u.tmp", (unsigned long)_getpid(), attempt++);
        fd = _open(name, _O_CREAT | _O_EXCL | _O_WRONLY | _O_BINARY, _S_IREAD | _S_IWRITE);
    } while (fd < 0 && errno == EEXIST && attempt);
#else
    strcpy(name + prefix, ".cosy-XXXXXX");
    fd = mkstemp(name);
#endif
    if (fd < 0) { perror(path); free(name); return 2; }
#ifdef _WIN32
    out->stream = _fdopen(fd, "wb");
#else
    out->stream = fdopen(fd, "wb");
#endif
    if (!out->stream) {
        perror(path);
#ifdef _WIN32
        _close(fd);
#else
        close(fd);
#endif
        remove(name);
        free(name);
        return 2;
    }
    out->temporary = name;
    return 0;
}

static int finish_output(struct output *out, const char *path, int status)
{
    if (!out->stream)
        return status;
    int bad = ferror(out->stream);
    if (fclose(out->stream) != 0 || bad) {
        fprintf(stderr, "%s: write or close failed\n", path);
        if (!status) status = 3;
    }
    if (!status) {
#ifdef _WIN32
        if (!MoveFileExA(out->temporary, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            fprintf(stderr, "%s: cannot replace output (Windows error %lu)\n", path,
                    (unsigned long)GetLastError());
            status = 3;
        }
#else
        if (rename(out->temporary, path) != 0) { perror(path); status = 3; }
#endif
    }
    if (status && remove(out->temporary) != 0)
        perror(out->temporary);
    free(out->temporary);
    out->temporary = NULL;
    out->stream = NULL;
    return status;
}
#endif
