#ifndef SIMTOOLS_TEXT_REPLACE_H
#define SIMTOOLS_TEXT_REPLACE_H

#include "text_line.h"
#include <string.h>

struct replacement {
    const char *search;
    size_t length;
    const char *insert;
};

static void replace_first(FILE *out, const char *line, void *context)
{
    const struct replacement *rule = context;
    if (!rule->length) {
        /* The original strsub writes only the replacement for an empty search. */
        fputs(rule->insert, out);
        return;
    }
    const char *match = strstr(line, rule->search);
    if (match) {
        fwrite(line, 1, (size_t)(match - line), out);
        fputs(rule->insert, out);
        line = match + rule->length;
    }
    fputs(line, out);
}

#endif
