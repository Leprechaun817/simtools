#ifndef SIMTOOLS_IMAGE_OUTPUT_H
#define SIMTOOLS_IMAGE_OUTPUT_H

#include <stdio.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

/* Open without truncation, then compare actual open file identities, including
   hard links and aliases. The output is an image file, not a restore device. */
static FILE *image_open_output(FILE *in, const char *path)
{
    int fd;
    FILE *out;
#ifdef _WIN32
    BY_HANDLE_FILE_INFORMATION source, target;
    HANDLE handle;
    fd = _open(path, _O_WRONLY | _O_CREAT | _O_BINARY, _S_IREAD | _S_IWRITE);
    if (fd < 0)
        return NULL;
    handle = (HANDLE)_get_osfhandle(fd);
    if (GetFileType(handle) != FILE_TYPE_DISK
            || !GetFileInformationByHandle(handle, &target)
            || (target.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
        fprintf(stderr, "Output must be a regular file.\n");
        _close(fd);
        errno = EINVAL;
        return NULL;
    }
    if (GetFileInformationByHandle((HANDLE)_get_osfhandle(_fileno(in)), &source)
            && source.dwVolumeSerialNumber == target.dwVolumeSerialNumber
            && source.nFileIndexHigh == target.nFileIndexHigh
            && source.nFileIndexLow == target.nFileIndexLow) {
        fprintf(stderr, "Input and output refer to the same file.\n");
        _close(fd);
        errno = EINVAL;
        return NULL;
    }
    {
        int error = _chsize_s(fd, 0);
        if (error != 0) {
            _close(fd);
            errno = error;
            return NULL;
        }
    }
    out = _fdopen(fd, "wb");
    if (out == NULL) {
        int error = errno;
        _close(fd);
        errno = error;
    }
#else
    struct stat source, target;
    fd = open(path, O_WRONLY | O_CREAT, 0666);
    if (fd < 0)
        return NULL;
    if (fstat(fileno(in), &source) != 0 || fstat(fd, &target) != 0) {
        int error = errno;
        close(fd);
        errno = error;
        return NULL;
    }
    if (!S_ISREG(target.st_mode)
            || (source.st_dev == target.st_dev && source.st_ino == target.st_ino)) {
        fprintf(stderr, "Output must be a regular file distinct from input.\n");
        close(fd);
        errno = EINVAL;
        return NULL;
    }
    if (ftruncate(fd, 0) != 0) {
        int error = errno;
        close(fd);
        errno = error;
        return NULL;
    }
    out = fdopen(fd, "wb");
    if (out == NULL) {
        int error = errno;
        close(fd);
        errno = error;
    }
#endif
    return out;
}

#endif
