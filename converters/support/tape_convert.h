/* File-to-file converters for SIMH and TPC tape images. */
#ifndef SIMTOOLS_TAPE_CONVERT_H
#define SIMTOOLS_TAPE_CONVERT_H
#include <stdint.h>
#include <stdio.h>

typedef int (*tape_conversion)(const char *name, FILE *input, FILE *output, size_t setting);

/* Call the stream converter for each input. Commit each output on success. */
int convert_tape_files(int count, char **paths, const char *extension, int append_extension,
                       size_t setting, tape_conversion convert);
int tape_put_word(FILE *output, uint32_t value, unsigned width);
int tape_put_record(FILE *output, const unsigned char *data, uint32_t count, int pad);
#endif
