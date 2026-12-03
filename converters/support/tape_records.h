/* Shared API for the SIMH standard-tape utilities. Include local tap.h and defs.h first. */
#ifndef SIMTOOLS_TAPE_RECORDS_H
#define SIMTOOLS_TAPE_RECORDS_H

#include <stdio.h>

#define TIO_SUCCESS     0
#define TIO_ERROR      -1  /* structurally valid, media error flag present */
#define TIO_CORRUPT    -2
#define TIO_OPENFAIL   -3
#define TIO_CREATEFAIL -4
#define TIO_IOERROR    -5
#define ST_IOERR 0xfffffffdU  /* internal read failure, never returned as media data */

int OpenTapeForRead(FILE **handle, const char *name);
int OpenTapeForWrite(FILE **handle, const char *name);
int OpenTapeForAppend(FILE **handle, const char *name, int *separator);
uint32 ReadTapeRecord(FILE *handle, void *buffer, size_t capacity);
uint32 ReadTapeRecordLength(FILE *handle);
int WriteTapeRecord(FILE *handle, const void *buffer, uint32 length);
int WriteTapeMark(FILE *handle, int backspace);
int TapeSameFile(FILE *first, FILE *second);
#endif
