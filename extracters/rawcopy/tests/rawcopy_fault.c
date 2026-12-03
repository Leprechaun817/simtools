/* Test-only stdio fault injection into the actual production translation unit.
   RawCopy.exe has no fault modes or environment-variable test hooks. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

static const char *fault;
static FILE *input_stream;
static int fired, read_calls;

static int selected(const char *name) { return strcmp(fault, name) == 0; }

static size_t test_read(void *p, size_t size, size_t count, FILE *stream)
{
    input_stream = stream;
    ++read_calls;
    if (read_calls == 1 && selected("short-read")) {
        fired = 1;
        return fread(p, size, count > 17 ? 17 : count, stream);
    }
    if (read_calls == 2 && (selected("read-error") || selected("premature-eof")
                           || selected("zero-read"))) {
        fired = 1;
        errno = EIO;
        return 0;
    }
    return fread(p, size, count, stream);
}

static int test_error(FILE *stream)
{
    return (stream == input_stream && fired && selected("read-error")) || ferror(stream);
}

static int test_eof(FILE *stream)
{
    return (stream == input_stream && fired && selected("premature-eof")) || feof(stream);
}

static size_t test_write(const void *p, size_t size, size_t count, FILE *stream)
{
    if (!fired && selected("short-write")) {
        size_t result = fwrite(p, size, count > 17 ? 17 : count, stream);
        fired = 1;
        errno = ENOSPC;
        return result;
    }
    return fwrite(p, size, count, stream);
}

static int test_flush(FILE *stream)
{
    int result = fflush(stream);
    if (selected("flush-error")) {
        fired = 1;
        errno = ENOSPC;
        return EOF;
    }
    return result;
}

static int test_close(FILE *stream)
{
    int inject = (selected("close-input") && stream == input_stream)
        || (selected("close-output") && stream != input_stream);
    int result = fclose(stream);
    if (inject) {
        fired = 1;
        errno = EIO;
        return EOF;
    }
    return result;
}

#define main rawcopy_main
#define fread test_read
#define ferror test_error
#define feof test_eof
#define fwrite test_write
#define fflush test_flush
#define fclose test_close
#include "../RawCopy.c"
#undef main
#undef fread
#undef ferror
#undef feof
#undef fwrite
#undef fflush
#undef fclose

int main(int argc, char **argv)
{
    int result;
    fault = getenv("RAWCOPY_TEST_FAULT");
    if (!fault)
        return 99;
    result = rawcopy_main(argc, argv);
    fprintf(stderr, "TEST-FAULT %s fired=%d\n", fault, fired);
    return fired ? result : 98;
}
