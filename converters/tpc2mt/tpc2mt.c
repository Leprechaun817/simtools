/* This program converts a TPC simulated magtape to simh format

   Copyright (c) 2015, Robert M. Supnik, Mark Pizzolato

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
   ROBERT M SUPNIK BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
   IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
   CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

   Except as contained in this notice, the name of Robert M Supnik shall not
   be used in advertising or otherwise to promote the sale, use or other dealings
   in this Software without prior written authorization from Robert M Supnik.
*/

#include "../support/tpc_read.h"
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    int first = 1;
    enum tpc_layout layout = TPC_AUTO;
    if (first < argc && !strcmp(argv[first], "--padded")) {
        layout = TPC_PADDED;
        first++;
    } else if (first < argc && !strcmp(argv[first], "--packed")) {
        layout = TPC_PACKED;
        first++;
    }
    if (first < argc && !strcmp(argv[first], "--"))
        first++;
    if (first == argc) {
        fprintf(stderr, "Usage: tpc2mt [--padded | --packed] [--] file [file ...]\n");
        return EXIT_FAILURE;
    }
    return convert_tape_files(argc - first, argv + first, ".tap", 0, layout, tpc_to_simh);
}
