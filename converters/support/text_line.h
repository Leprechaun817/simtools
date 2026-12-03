#ifndef SIMTOOLS_TEXT_LINE_H
#define SIMTOOLS_TEXT_LINE_H

#include "text_stream.h"
#include <stdint.h>
#include <stdlib.h>

/* Pass each complete logical line to a legacy C-string filter, retaining the
   newline if present. Reuse the allocation for subsequent lines. */
static int filter_text_lines(const char *name, FILE *input, FILE *output, void *context,
                             void (*emit)(FILE *, const char *, void *))
{
    if (!text_streams(input, output))
        return 0;
    printf("Processing file %s\n", name);
    char *line = NULL;
    size_t used = 0, capacity = 0;
    int ok = 1, c;
    while ((c = fgetc(input)) != EOF) {
        if (used + 1 >= capacity) {
            if (capacity > SIZE_MAX / 2) {
                fprintf(stderr, "%s: line too long\n", name);
                ok = 0;
                break;
            }
            size_t next = capacity ? capacity * 2 : 256;
            char *larger = realloc(line, next);
            if (!larger) {
                perror(name);
                ok = 0;
                break;
            }
            line = larger;
            capacity = next;
        }
        line[used++] = (char)c;
        if (c == '\n') {
            line[used] = '\0';
            emit(output, line, context);
            used = 0;
            if (ferror(output))
                break;
        }
    }
    if (ok && used && !ferror(input)) {
        line[used] = '\0';
        emit(output, line, context);
    }
    free(line);
    return ok && !ferror(input) && !ferror(output);
}

#endif
