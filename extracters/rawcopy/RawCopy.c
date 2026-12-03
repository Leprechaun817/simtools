#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#endif

#include <stdio.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <inttypes.h>
#include <fcntl.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <io.h>
#include <windows.h>
#include <winioctl.h>
#else
#include <unistd.h>
#endif

static unsigned char buf[1024 * 1024];

static void io_error(const char *operation, const char *path)
{
    fprintf(stderr, "Error %s '%s': %s\n", operation, path,
            strerror(errno ? errno : EIO));
}

/* Raw devices can reject a read extending past their last sector. Regular
   files get a length snapshot too, so premature EOF is an error. POSIX
   devices and other streams retain the original read-until-EOF behavior. */
static int input_length(FILE *in, uint64_t *length, int *known)
{
    *known = 0;
#ifdef _WIN32
    HANDLE handle = (HANDLE)_get_osfhandle(_fileno(in));
    BY_HANDLE_FILE_INFORMATION info;
    GET_LENGTH_INFORMATION disk_length;
    DWORD returned;
    if (GetFileInformationByHandle(handle, &info)) {
        if (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            errno = EISDIR;
            return -1;
        }
        *length = ((uint64_t)info.nFileSizeHigh << 32) | info.nFileSizeLow;
        *known = 1;
    } else if (GetFileType(handle) == FILE_TYPE_DISK) {
        if (!DeviceIoControl(handle, IOCTL_DISK_GET_LENGTH_INFO, NULL, 0,
                             &disk_length, sizeof(disk_length), &returned, NULL)
                || returned < sizeof(disk_length) || disk_length.Length.QuadPart < 0) {
            fprintf(stderr, "Cannot determine input device length (Windows error %lu).\n",
                    (unsigned long)GetLastError());
            errno = EIO;
            return -1;
        }
        *length = (uint64_t)disk_length.Length.QuadPart;
        *known = 1;
    }
#else
    struct stat info;
    if (fstat(fileno(in), &info) != 0)
        return -1;
    if (S_ISDIR(info.st_mode)) {
        errno = EISDIR;
        return -1;
    }
    if (S_ISREG(info.st_mode)) {
        if (info.st_size < 0) {
            errno = EOVERFLOW;
            return -1;
        }
        *length = (uint64_t)info.st_size;
        *known = 1;
    }
#endif
    return 0;
}

/* Open without truncation, then compare actual open file identities, including
   hard links and aliases. The output is an image file, not a restore device. */
static FILE *open_output(FILE *in, const char *path)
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

int main(int argc, char **argv)
{
    FILE *fin, *fout;
    uint64_t totalbytes = 0, length = 0;
    int known = 0, result = EXIT_SUCCESS;

    if (argc != 3) {
        int help = argc == 2
            && (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0);
        fprintf(stderr, "Usage: RawCopy <infile> <outfile>\n");
        fprintf(stderr, "Copy a file or readable raw device to a regular image file.\n");
        fprintf(stderr, "On Windows, RAW device names include:\n");
        fprintf(stderr, "      CD Drives    \\\\.\\CdRom0\n");
        fprintf(stderr, "      Hard Drives  \\\\.\\PhysicalDrive0\n");
        return help ? EXIT_SUCCESS : 2;
    }
    fin = fopen(argv[1], "rb");
    if (fin == NULL) {
        io_error("opening input", argv[1]);
        return EXIT_FAILURE;
    }
    if (input_length(fin, &length, &known) != 0) {
        io_error("querying input", argv[1]);
        fclose(fin);
        return EXIT_FAILURE;
    }
    fout = open_output(fin, argv[2]);
    if (fout == NULL) {
        io_error("opening output", argv[2]);
        fclose(fin);
        return EXIT_FAILURE;
    }
    fprintf(stderr, "Copying '%s' to '%s'\n", argv[1], argv[2]);
    for (;;) {
        size_t want = sizeof(buf), got, written;
        if (known) {
            uint64_t remaining = length - totalbytes;
            if (remaining == 0)
                break;
            if (remaining < want)
                want = (size_t)remaining;
        }
        errno = 0;
        got = fread(buf, 1, want, fin);
        if (got != 0) {
            int read_errno = errno;
            errno = 0;
            written = fwrite(buf, 1, got, fout);
            if (UINT64_MAX - totalbytes < written) {
                fprintf(stderr, "Byte count overflow.\n");
                result = EXIT_FAILURE;
                break;
            }
            totalbytes += written;
            if (written != got) {
                io_error("writing output", argv[2]);
                result = EXIT_FAILURE;
                break;
            }
            errno = read_errno;
            if (totalbytes % sizeof(buf) == 0)
                fprintf(stderr, "%6" PRIu64 "MB Copied...\r", totalbytes / sizeof(buf));
        }
        if (ferror(fin)) {
            io_error("reading input", argv[1]);
            result = EXIT_FAILURE;
            break;
        }
        if (feof(fin) || got == 0) {
            if ((known && totalbytes != length) || !feof(fin)) {
                fprintf(stderr, "Unexpected end of input '%s'.\n", argv[1]);
                result = EXIT_FAILURE;
            }
            break;
        }
    }
    errno = 0;
    if (fflush(fout) != 0) {
        io_error("flushing output", argv[2]);
        result = EXIT_FAILURE;
    }
    errno = 0;
    if (fclose(fout) != 0) {
        io_error("closing output", argv[2]);
        result = EXIT_FAILURE;
    }
    errno = 0;
    if (fclose(fin) != 0) {
        io_error("closing input", argv[1]);
        result = EXIT_FAILURE;
    }
    if (result == EXIT_SUCCESS)
        fprintf(stderr, "\nTotal Data: %6.2f MBytes (%" PRIu64 " bytes)\n",
                (double)totalbytes / (1024.0 * 1024.0), totalbytes);
    else
        fprintf(stderr, "\nCopy incomplete: %" PRIu64
                " bytes accepted by output; destination may be partial.\n", totalbytes);
    return result;
}
