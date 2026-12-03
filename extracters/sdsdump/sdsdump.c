/* This program dumps the format of an SDS paper tape

   Copyright (c) 2002, Robert M. Supnik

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

#include <inttypes.h>
#include <stdio.h>

static const char *const opstr[] = {
	"HLT", "BRU", "EOM", NULL,  NULL,  NULL,  "EOD", NULL,
	"MIY", "BRI", "MIW", "POT", "ETR", NULL,  "MRG", "EOR",
	"NOP", NULL,  "OVF", "EXU", NULL,  NULL,  NULL,  NULL,
	"YIM", NULL,  "WIM", "PIN", NULL,  "STA", "STB", "STX",
	"SKS", "BRX", NULL,  "BRM", NULL,  NULL,  "CPY", NULL,
	"SKE", "BRR", "SKB", "SKN", "SUB", "ADD", "SUC", "ADC",
	"SKR", "MIN", "XMA", "ADM", "MUL", "DIV", "RSH", "LSH",
	"SKM", "LDX", "SKA", "SKG", "SKD", "LDB", "LDA", "EAX" };

static void print_word(uint64_t position, uint64_t count, unsigned word)
{
    unsigned tag = (word >> 21) & 7, op = (word >> 15) & 077;
    printf("Pos = %" PRIu64 ", cnt = %" PRIu64 ": %08o", position, count, word);
    if (opstr[op] && (op || !word)) {
        printf(" [%s%s %o", opstr[op], word & 040000 ? "*" : "", word & 037777);
        if (tag) printf(",%o", tag);
        putchar(']');
    }
    putchar('\n');
}

static int listing(FILE *in)
{
    uint64_t position = 0, count = 1;
    unsigned word = 0, frames = 0;
    int c;
    while ((c = fgetc(in)) != EOF) {
        if (c) {
            word = (word << 6) | ((unsigned)c & 077);
            if (++frames == 4) {
                print_word(position, count++, word);
                frames = word = 0;
            }
        } else if (frames) {
            fprintf(stderr, "sdsdump: incomplete word at paper-tape gap, position %" PRIu64 "\n", position);
            return 1;
        }
        ++position;
    }
    if (ferror(in)) { perror("sdsdump: input"); return 1; }
    if (frames) {
        fprintf(stderr, "sdsdump: incomplete final word at position %" PRIu64 "\n", position);
        return 1;
    }
    puts("End of physical tape");
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 2) { fputs("usage: sdsdump file [file ...]\n", stderr); return 1; }
    int status = 0;
    for (int i = 1; i < argc; ++i) {
        FILE *in = fopen(argv[i], "rb");
        if (!in) { perror(argv[i]); status = 1; continue; }
        printf("Processing input file %s\n", argv[i]);
        status |= listing(in);
        if (fclose(in)) status = 1;
    }
    return fflush(stdout) || ferror(stdout) ? 1 : status;
}
