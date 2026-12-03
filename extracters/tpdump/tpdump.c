/* Dump tapes in the format of the simh 1401 simulator.
   See "usage" function below.
*/

#include <errno.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include "../../converters/support/tape_frame.h"

/* From i1401_dat.h: */

static const char bcd_to_ascii_old[64] = {
    ' ',   '1',   '2',   '3',   '4',   '5',   '6',   '7',
    '8',   '9',   '0',   '#',   '@',   ':',   '>',   '(',
    '^',   '/',   'S',   'T',   'U',   'V',   'W',   'X',
    'Y',   'Z',   '\'',  ',',   '%',   '=',   '\\',  '+',
    '-',   'J',   'K',   'L',   'M',   'N',   'O',   'P',
    'Q',   'R',   '!',   '$',   '*',   ']',   ';',   '_',
    '&',   'A',   'B',   'C',   'D',   'E',   'F',   'G',
    'H',   'I',   '?',   '.',   ')',   '[',   '<',   '"'
    };

static const char bcd_to_ascii_a[64] = {
    ' ',   '1',   '2',   '3',   '4',   '5',   '6',   '7',
    '8',   '9',   '0',   '#',   '@',   ':',   '>',   '{',
    '^',   '/',   'S',   'T',   'U',   'V',   'W',   'X',
    'Y',   'Z',   '|',   ',',   '%',   '~',   '\\',  '"',
    '-',   'J',   'K',   'L',   'M',   'N',   'O',   'P',
    'Q',   'R',   '!',   '$',   '*',   ']',   ';',   '_',
    '&',   'A',   'B',   'C',   'D',   'E',   'F',   'G',
    'H',   'I',   '?',   '.',   ')',   '[',   '<',   '}'
    };

static const char bcd_to_ascii_h[64] = {
    ' ',   '1',   '2',   '3',   '4',   '5',   '6',   '7',
    '8',   '9',   '0',   '=',   '\'',  ':',   '>',   '{',
    '^',   '/',   'S',   'T',   'U',   'V',   'W',   'X',
    'Y',   'Z',   '|',   ',',   '(',   '~',   '\\',  '"',
    '-',   'J',   'K',   'L',   'M',   'N',   'O',   'P',
    'Q',   'R',   '!',   '$',   '*',   ']',   ';',   '_',
    '+',   'A',   'B',   'C',   'D',   'E',   'F',   'G',
    'H',   'I',   '?',   '.',   ')',   '[',   '<',   '}'
    };

/* Interesting BCD characters, from i1401_defs.h */

#define BCD_BLANK       000
#define BCD_ALT         020
#define BCD_WM          035

struct options {
    int all, marks, padded;
    uint64_t files;
    const char *table;
};

static void heading(uint64_t file, uint64_t limit)
{
    char ruler[101];
    memset(ruler, '.', 100);
    ruler[100] = 0;
    for (int n = 5; n <= 100; n += 5) {
        int i = n, v = n;
        do { ruler[--i] = (char)('0' + v%10); v /= 10; } while (v);
    }
    if (limit > 1) printf("File %" PRIu64 "\n", file);
    printf("       %s\n", ruler);
}

static void print_row(const struct options *opt, unsigned start, uint64_t record,
                      char *text, char *marks, unsigned n, int last)
{
    text[n] = marks[n] = 0;
    if (start != 1 && !last && !opt->all && strspn(text,"^") == n && !strchr(marks,'1')) return;
    printf("%5u: %s",start,text);
    if (start == 1) printf("%*s   Record %" PRIu64,100-(int)n,"",record);
    putchar('\n');
    if (opt->marks) {
        while (n && marks[n-1] == ' ') --n;
        marks[n] = 0;
        printf("       %s\n", marks);
    }
}

static void show_record(const struct options *opt, const unsigned char *data,
                        uint32_t length, uint64_t record)
{
    char text[101], marks[101];
    unsigned start = 1, n = 0;
    int pending = 0;
    for (uint32_t i = 0; i < length; ++i) {
        unsigned code = data[i] & 077;
        /* IBM 1401 load mode uses one prefix for the next character. A second
           consecutive prefix is itself a literal, word-marked character. */
        if (opt->marks && code == BCD_WM && !pending) { pending = 1; continue; }
        if (n == 100) {
            print_row(opt, start, record, text, marks, n, 0);
            start += 100; n = 0;
        }
        text[n] = opt->table[code == BCD_BLANK ? BCD_ALT : code];
        marks[n++] = pending ? '1' : ' ';
        pending = 0;
    }
    print_row(opt, start, record, text, marks, n, 1);
}

static int dump(FILE *in, const struct options *opt)
{
    enum { MAX_LENGTH = 0xffffff }; /* standard SIMH record length field */
    unsigned char *data = malloc(MAX_LENGTH);
    if (!data) { perror("tpdump"); return 3; }
    uint64_t file = 1, record = 0;
    int marked = 0, status = 0;
    heading(file,opt->files);
    for (;;) {
        struct frame frame;
        enum frame_kind kind = frame_read(in,opt->padded,data,MAX_LENGTH,&frame);
        if (kind == FRAME_BAD) {
            fprintf(stderr,"tpdump: %s in tape file %" PRIu64 "\n",frame.error,file);
            status = strstr(frame.error,"trailer") ? 4 : 3;
            break;
        }
        if (kind == FRAME_EOM || kind == FRAME_EOF) break;
        if (kind == FRAME_GAP) continue;
        if (kind == FRAME_MARK) {
            if (marked || file == opt->files) break;
            marked = 1;
            continue;
        }
        if (marked) { heading(++file,opt->files); record = 0; marked = 0; }
        ++record;
        if (frame.flagged) {
            fprintf(stderr,"tpdump: error marker in file %" PRIu64 " record %" PRIu64 "\n",file,record);
            status = 3;
        }
        show_record(opt,data,frame.length,record);
    }
    free(data);
    return status;
}

static int usage(void)
{
    fputs("usage: tpdump [-w] [-a] [-e] [-h|-o] [-NUMBER] tape\n"
          "  -w  print word marks below characters\n"
          "  -a  print intermediate all-blank rows\n"
          "  -e  unpadded E11 records (default: SIMH)\n"
          "  -h  H/Fortran arrangement; -o  old SIMH arrangement\n"
          "  -NUMBER  maximum number of tape files (default: 1)\n",stderr);
    return 1;
}

int main(int argc, char **argv)
{
    struct options opt = {0,0,1,1,bcd_to_ascii_a};
    int i = 1;
    for (; i < argc && argv[i][0] == '-'; ++i) {
        const char *s = argv[i] + 1;
        if (!strcmp(s,"-")) { ++i; break; }
        if (*s >= '0' && *s <= '9') {
            char *end;
            errno = 0;
            opt.files = strtoull(s,&end,10);
            if (errno || *end) return usage();
        } else if (!strcmp(s,"a")) opt.all = 1;
        else if (!strcmp(s,"w")) opt.marks = 1;
        else if (!strcmp(s,"e")) opt.padded = 0;
        else if (!strcmp(s,"h")) opt.table = bcd_to_ascii_h;
        else if (!strcmp(s,"o")) opt.table = bcd_to_ascii_old;
        else return usage();
    }
    if (argc-i != 1) return usage();
    FILE *in = fopen(argv[i],"rb");
    if (!in) { perror(argv[i]); return 2; }
    int rc = opt.files ? dump(in,&opt) : 0;
    if (fclose(in) || fflush(stdout) || ferror(stdout)) return 3;
    return rc;
}
