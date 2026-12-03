/* dos11.h: DOS/BATCH-11 tape file format definitions

   Copyright (c) 2015, John Forecast

   Permission is hereby granted, free of charge, to any person obtaining a
   copy of this software and associated documentation files (the "Software"),
   to deal in the Software without restriction, including without limitation
   the rights to use, copy, modify, merge, publish, distribute, sublicense,
   and/or sell copies of the Software, and to permit persons to whom the
   Software is furnished to do so, subject to the following conditions:

   The above copyright notice and this permission notice shall be included in
   all copies or substantial portions of the Software.

   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
   IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
   FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL
   JOHN FORECAST BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
   IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
   CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

   Except as contained in this notice, the name of John Forecast shall not
   be used in advertising or otherwise to promote the sale, use or other dealings
   in this Software without prior written authorization from John Forecast.

*/

#ifndef SIMTOOLS_DBTAP_DOS11_H
#define SIMTOOLS_DBTAP_DOS11_H
#include <stdio.h>

/* Little-endian label words: name[0], name[1], extension, UIC, protection,
   creation date, and (in the 14-byte form) a reserved or third name word. */
#define DOS11_SHORT_LABEL 12
#define DOS11_LONG_LABEL  14

struct dos11_options {
    const char *ascii;
    unsigned project, programmer, reclen;
    int short_label, extra;
};

int appendFile(FILE *tape, const char *name, const struct dos11_options *options, int *separator);
int readDirectory(FILE *tape, int extract, const struct dos11_options *options,
                  int input_count, char **input_names);
#endif
