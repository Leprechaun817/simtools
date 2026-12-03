/* Protect every named input container when an extraction replaces host files. */
#ifndef SIMTOOLS_TAPE_EXTRACT_H
#define SIMTOOLS_TAPE_EXTRACT_H
#include "image_output.h"

static FILE *open_extracted(FILE *current, const char *name, int count, char **inputs)
{
    FILE *existing = count > 1 ? fopen(name, "rb") : NULL;
    if (existing) {
        for (int i = 0; i < count; i++) {
            FILE *candidate = fopen(inputs[i], "rb");
            if (candidate) {
                int same = TapeSameFile(existing, candidate);
                fclose(candidate);
                if (same) {
                    fclose(existing);
                    errno = EINVAL;
                    fprintf(stderr, "%s is an input tape\n", name);
                    return NULL;
                }
            }
        }
        fclose(existing);
    }
    return image_open_output(current, name);
}
#endif
