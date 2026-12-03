/* Host file handling shared by the PAL-derived cross-assemblers. */
#ifndef SIMTOOLS_ASM_IO_H
#define SIMTOOLS_ASM_IO_H
#include <stdio.h>
const char *asm_leaf(const char *path);
size_t asm_stem_length(const char *path);
void asm_check_input(const char *path, const char *const outputs[], size_t count);
FILE *asm_open(const char *path, const char *mode);
void asm_close(FILE *stream, const char *path);
FILE *asm_begin_object(const char *path);
int asm_end_object(int failed);
#endif
