#include "asm_io.h"
#include "../converters/cosy/cosy_output.h"

const char *asm_leaf(const char *path)
{
    return leaf_name(path);
}

size_t asm_stem_length(const char *path)
{
    const char *dot = strrchr(leaf_name(path), '.');
    return dot ? (size_t)(dot - path) : strlen(path);
}

FILE *asm_open(const char *path, const char *mode)
{
    FILE *stream = fopen(path, mode);
    if (!stream) { perror(path); exit(1); }
    return stream;
}

void asm_close(FILE *stream, const char *path)
{
    int bad = ferror(stream);
    if (fclose(stream) != 0 || bad) {
        fprintf(stderr, "%s: stream I/O failed\n", path);
        exit(1);
    }
}

/* Check every source before the assembler opens its first writable file. */
void asm_check_input(const char *path, const char *const outputs[], size_t count)
{
    FILE *source = asm_open(path, "rb");
    if (!regular_input(source)) {
        fprintf(stderr, "%s: expected a regular input file\n", path);
        exit(1);
    }
    for (size_t i = 0; i < count; ++i)
        if (outputs[i] && !separate_output(source, outputs[i])) exit(1);
    asm_close(source, path);
}

static struct output object;
static const char *destination;

static void discard_object(void)
{
    finish_output(&object, destination, 1);
}

FILE *asm_begin_object(const char *path)
{
    static int registered;
    if (!registered) {
        if (atexit(discard_object)) exit(1);
        registered = 1;
    }
    destination = path;
    if (start_output(&object, path)) exit(1);
    return object.stream;
}

int asm_end_object(int failed)
{
    return finish_output(&object, destination, failed) != 0;
}
