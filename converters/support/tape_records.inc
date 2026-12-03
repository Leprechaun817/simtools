/* Common implementation compiled by the original per-utility tapeio.c files. */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <io.h>
#include <windows.h>
#define tape_seek _fseeki64
#define tape_tell _ftelli64
#else
#include <unistd.h>
#define tape_seek fseeko
#define tape_tell ftello
#endif

int TapeSameFile(FILE *first, FILE *second)
{
#ifdef _WIN32
    BY_HANDLE_FILE_INFORMATION a, b;
    if (!GetFileInformationByHandle((HANDLE)_get_osfhandle(_fileno(first)), &a) ||
        !GetFileInformationByHandle((HANDLE)_get_osfhandle(_fileno(second)), &b))
        return -1;
    return a.dwVolumeSerialNumber == b.dwVolumeSerialNumber &&
           a.nFileIndexHigh == b.nFileIndexHigh && a.nFileIndexLow == b.nFileIndexLow;
#else
    struct stat a, b;
    if (fstat(fileno(first), &a) || fstat(fileno(second), &b))
        return -1;
    return a.st_dev == b.st_dev && a.st_ino == b.st_ino;
#endif
}

static uint32 from_le(const unsigned char bytes[4])
{
    return (uint32)bytes[0] | ((uint32)bytes[1] << 8) |
           ((uint32)bytes[2] << 16) | ((uint32)bytes[3] << 24);
}

/* Position identifies the last object (or physical EOF), including after gaps. */
static uint32 next_record(FILE *file, void *data, size_t capacity, int64_t *position)
{
    unsigned char bytes[4];
    uint32 header, length;
    for (;;) {
        size_t n;
        if (position && (*position = tape_tell(file)) < 0)
            return ST_IOERR;
        n = fread(bytes, 1, sizeof bytes, file);
        if (n != sizeof bytes)
            return !n && feof(file) && !ferror(file) ? ST_EOM : ST_IOERR;
        header = from_le(bytes);
        if (header == ST_GAP)
            continue;
        if (header != 0xfffeffffU)
            break;
        if (tape_seek(file, -2, SEEK_CUR))  /* re-align at the full erase gap */
            return ST_IOERR;
    }
    if (header == ST_TM || header == ST_EOM)
        return header;
    length = header & ST_LENGTH;
    if ((header & ST_MBZ) || length > MAXRCLNT || (data && length > capacity))
        return ST_IOERR;
    if (data && fread(data, 1, length, file) != length)
        return ST_IOERR;
    if (tape_seek(file, data ? length % 2 : RECLEN(length), SEEK_CUR) ||
        fread(bytes, 1, sizeof bytes, file) != sizeof bytes || from_le(bytes) != header)
        return ST_IOERR;
    return header;
}

uint32 ReadTapeRecord(FILE *handle, void *data, size_t capacity)
{
    return next_record(handle, data, capacity, NULL);
}

uint32 ReadTapeRecordLength(FILE *handle)
{
    return next_record(handle, NULL, 0, NULL);
}

/* Validate framing before exposing a file to a caller or positioning for append. */
static int open_existing(FILE **handle, const char *name, int *separator)
{
    int previous_mark = 0, seen_record = 0, flagged = 0;
    int64_t position;
    FILE *file = fopen(name, separator ? "r+b" : "rb");
    *handle = NULL;
    if (!file)
        return TIO_OPENFAIL;
    for (;;) {
        uint32 type = next_record(file, NULL, 0, &position);
        if (type == ST_IOERR) {
            int status = ferror(file) ? TIO_IOERROR : TIO_CORRUPT;
            fclose(file);
            return status;
        }
        if (type == ST_EOM || (previous_mark && type == ST_TM))
            break;
        previous_mark = type == ST_TM;
        if (!previous_mark) {
            seen_record = 1;
            if (type & ST_ERROR)
                flagged = 1;
        }
    }
    if (separator)
        *separator = seen_record && !previous_mark;
    if (tape_seek(file, separator && seen_record ? position : 0, SEEK_SET)) {
        fclose(file);
        return TIO_IOERROR;
    }
    *handle = file;
    return flagged ? TIO_ERROR : TIO_SUCCESS;
}

int OpenTapeForRead(FILE **handle, const char *name)
{
    return open_existing(handle, name, NULL);
}

int OpenTapeForAppend(FILE **handle, const char *name, int *separator)
{
    return open_existing(handle, name, separator);
}

int OpenTapeForWrite(FILE **handle, const char *name)
{
    int fd;
    *handle = NULL;
#ifdef _WIN32
    fd = _open(name, _O_BINARY | _O_RDWR | _O_CREAT | _O_EXCL, _S_IREAD | _S_IWRITE);
    if (fd < 0)
        return TIO_CREATEFAIL;
    *handle = _fdopen(fd, "w+b");
    if (!*handle)
        _close(fd);
#else
    fd = open(name, O_RDWR | O_CREAT | O_EXCL, 0666);
    if (fd < 0)
        return TIO_CREATEFAIL;
    *handle = fdopen(fd, "w+b");
    if (!*handle)
        close(fd);
#endif
    if (!*handle || WriteTapeMark(*handle, 0) || WriteTapeMark(*handle, 0) ||
        tape_seek(*handle, 0, SEEK_SET)) {
        if (*handle)
            fclose(*handle);
        *handle = NULL;
        remove(name);
        return TIO_IOERROR;
    }
    return TIO_SUCCESS;
}

int WriteTapeRecord(FILE *file, const void *data, uint32 header)
{
    unsigned char bytes[4];
    uint32 length = header & ST_LENGTH;
    if ((header & ST_MBZ) || header == ST_TM || length > MAXRCLNT)
        return -1;
    for (unsigned i = 0; i < sizeof bytes; i++)
        bytes[i] = (unsigned char)(header >> (8 * i));
    if (fwrite(bytes, 1, sizeof bytes, file) != sizeof bytes ||
        fwrite(data, 1, length, file) != length ||
        ((length & 1) && fputc(0, file) == EOF) ||
        fwrite(bytes, 1, sizeof bytes, file) != sizeof bytes)
        return -1;
    return 0;
}

int WriteTapeMark(FILE *file, int backspace)
{
    static const unsigned char mark[4] = {0};
    if (fwrite(mark, 1, sizeof mark, file) != sizeof mark)
        return -1;
    return backspace ? tape_seek(file, -4, SEEK_CUR) : 0;
}
