/* cosy.c: compress/decompress CDC1700 COSY format files

   Copyright (c) 2015-2017, John Forecast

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

#include "cosy_output.h"
#include <stdbool.h>
#include <unistd.h>

enum { WIDTH = 80, BLOCK = 384, PREFIX = 0x5f, MAX_RUN = 62 };
enum token { CARD, DECK_END, INPUT_END, INVALID, IO_ERROR };

static bool encodable(int c)
{
    return c >= ' ' && c <= '^' && c != '&';
}

static bool host_name(const char *s, size_t len)
{
    if (!len || len > 6 || s[len - 1] == '.' || s[len - 1] == ' ')
        return false;
    for (size_t i = 0; i < len; i++)
        if (!encodable((unsigned char)s[i]) || strchr("/\\:*?\"<>|", s[i]))
            return false;
    return true;
}

static bool control(const char *s, size_t len, const char *word)
{
    return len >= 11 && s[6] == ' ' && !memcmp(s + 7, word, 4);
}

static bool end_control(const char *s, size_t len)
{
    return control(s, len, "END/") && !memcmp(s, "      ", 6);
}

/* Emit full runs of 62 immediately, as in the original encoder. The remaining
   blanks at the right of a card are implicit. */
static int pack_card(FILE *out, const char *s, size_t len, unsigned *offset)
{
    unsigned char bytes[WIDTH + 2];
    size_t used = 0;
    unsigned blanks = 0;
    for (size_t i = 0; i < len; i++) {
        int c = (unsigned char)s[i];
        if (c == ' ' && ++blanks < MAX_RUN)
            continue;
        if (blanks >= 3) {
            bytes[used++] = PREFIX;
            bytes[used++] = (unsigned char)(blanks + (blanks < 8 ? 30 : 31));
        } else {
            for (unsigned j = 0; j < blanks; j++)
                bytes[used++] = ' ';
        }
        blanks = 0;
        if (c != ' ')
            bytes[used++] = (unsigned char)c;
    }
    bytes[used++] = PREFIX;
    bytes[used++] = '^';
    if (fwrite(bytes, 1, used, out) != used)
        return 3;
    *offset = (*offset + (unsigned)used) % BLOCK;
    return 0;
}

static int pack_source(FILE *in, FILE *out, const char *path, unsigned *offset)
{
    char header[] = "       CSY/";
    const char *leaf = leaf_name(path);
    if (!strncmp(leaf, "deck_", 5)) {
        size_t len = strlen(leaf + 5);
        if (host_name(leaf + 5, len))
            memcpy(header, leaf + 5, len);
        else if (len)
            fprintf(stderr, "%s: using an unnamed deck\n", path);
    }
    int status = pack_card(out, header, 11, offset);
    char line[WIDTH];
    size_t len = 0;
    unsigned long number = 1;
    while (!status) {
        int c = fgetc(in);
        if (c == EOF && ferror(in)) { perror(path); return 3; }
        if (c == '\r') {
            c = fgetc(in);
            if (c != '\n') {
                fprintf(stderr, "%s: expected LF after CR on card %lu\n", path, number);
                return ferror(in) ? 3 : 4;
            }
        }
        if (c == '\n' || c == EOF) {
            if (c == '\n' || len) {
                if (end_control(line, len)) {
                    fprintf(stderr, "%s: card %lu is a reserved END/ control\n", path, number);
                    return 4;
                }
                status = pack_card(out, line, len, offset);
            }
            if (c == EOF) break;
            len = 0;
            number++;
        } else {
            if (!encodable(c) || len == WIDTH) {
                fprintf(stderr, "%s: invalid character or column on card %lu, column %zu\n",
                        path, number, len + 1);
                return 4;
            }
            line[len++] = (char)c;
        }
    }
    return status ? status : pack_card(out, "       END/", 11, offset);
}

static int compress_files(const char *path, int count, char **sources)
{
    struct output out = {0};
    unsigned offset = 0;
    int status = start_output(&out, path);
    for (int i = 0; !status && i < count; i++) {
        FILE *in = fopen(sources[i], "rb");
        if (!in) { perror(sources[i]); status = 2; break; }
        if (!regular_input(in)) {
            fprintf(stderr, "%s: expected a regular source file\n", sources[i]);
            status = 2;
        } else if (!separate_output(in, path)) {
            status = 2;
        } else {
            status = pack_source(in, out.stream, sources[i], &offset);
        }
        if (fclose(in) != 0 && !status) { perror(sources[i]); status = 3; }
    }
    if (!status && offset) {
        static const char zeros[BLOCK] = {0};
        size_t pad = BLOCK - offset;
        if (fwrite(zeros, 1, pad, out.stream) != pad)
            status = 3;
    }
    return finish_output(&out, path, status);
}

static enum token read_card(FILE *in, char *card, size_t *length, size_t capacity)
{
    size_t used = 0;
    for (;;) {
        int c = fgetc(in);
        if (c == EOF)
            return ferror(in) ? IO_ERROR : (used ? INVALID : INPUT_END);
        if (c == 0)
            continue;
        size_t n = 1;
        if (c == PREFIX) {
            c = fgetc(in);
            if (c == '^') { *length = used; return CARD; }
            if (c == '_') return used ? INVALID : DECK_END;
            if (c >= 0x21 && c <= 0x25)
                n = (size_t)c - 30;
            else if (c >= 0x27 && c <= 0x5d)
                n = (size_t)c - 31;
            else
                return ferror(in) ? IO_ERROR : INVALID;
            c = ' ';
        } else if (c < ' ' || c > '~') {
            return INVALID;
        }
        if (n > capacity - used)
            return INVALID;
        memset(card + used, c, n);
        used += n;
    }
}

static int write_line(FILE *out, const char *card, size_t len)
{
    while (len && card[len - 1] == ' ')
        --len;
    if (fwrite(card, 1, len, out) != len)
        return 3;
#ifdef _WIN32
    return fputs("\r\n", out) == EOF ? 3 : 0;
#else
    return fputc('\n', out) == EOF ? 3 : 0;
#endif
}

/* Rawtap removes the outer record lengths. These two native identifier
   records remain distinguishable from a compressed, end-of-card header. */
static int native_header(FILE *in, char name[6])
{
    unsigned char buf[BLOCK];
    fpos_t start;
    if (fgetpos(in, &start) != 0) return -1;
    size_t n = fread(buf, 1, sizeof buf, in);
    if (ferror(in) || fsetpos(in, &start) != 0) return -1;
    if (n < WIDTH || !control((const char *)buf, n, "CSY/")) return 0;
    size_t width = 0;
    if (n == BLOCK && (buf[11] == 0 || buf[11] == ' ')) {
        size_t i = 12;
        while (i < BLOCK && buf[i] == 0) i++;
        if (i == BLOCK) width = BLOCK;
    }
    if (!width) {
        size_t i = 11;
        while (i < WIDTH && buf[i] == ' ') i++;
        if (i != WIDTH || (n > WIDTH + 1 && buf[WIDTH] == PREFIX && buf[WIDTH + 1] == '^'))
            return 0;
        width = WIDTH;
    }
    memcpy(name, buf, 6);
    return fread(buf, 1, width, in) == width ? 1 : -1;
}

struct deck_name {
    char value[12];
    struct deck_name *next;
};

struct extraction {
    FILE *input;
    struct output out;
    char filename[32];
    size_t number;
    struct deck_name *names;
};

static int open_deck(struct extraction *job, const char *field)
{
    snprintf(job->filename, sizeof job->filename, "%05zu.deck", job->number++);
    if (field) {
        size_t n = 6;
        while (n && field[n - 1] == ' ') n--;
        if (n && host_name(field, n)) {
            char named[12] = "deck_";
            memcpy(named + 5, field, n);
            struct deck_name *seen = job->names;
            while (seen && strcmp(seen->value, named)) seen = seen->next;
            if (!seen) {
                seen = malloc(sizeof *seen);
                if (!seen) { perror("deck names"); return 2; }
                strcpy(seen->value, named);
                seen->next = job->names;
                job->names = seen;
                strcpy(job->filename, named);
            } else {
                fprintf(stderr, "%s repeated: using %s\n", named, job->filename);
            }
        } else if (n) {
            fprintf(stderr, "Unusable deck name: using %s\n", job->filename);
        }
    }
    if (!separate_output(job->input, job->filename))
        return 2;
    return start_output(&job->out, job->filename);
}

static int compact_decks(struct extraction *job)
{
    char card[WIDTH];
    size_t len = 0;
    for (;;) {
        enum token kind = read_card(job->input, card, &len, WIDTH);
        if (kind == INVALID || kind == IO_ERROR)
            return kind == INVALID ? 4 : 3;
        if (kind == DECK_END || kind == INPUT_END || end_control(card, len)) {
            int status = finish_output(&job->out, job->filename, 0);
            if (status || kind == INPUT_END) return status;
            continue;
        }
        if (!job->out.stream) {
            bool named = control(card, len, "CSY/");
            int status = open_deck(job, named ? card : NULL);
            if (status) return status;
            if (named) continue;
        }
        if (write_line(job->out.stream, card, len)) return 3;
    }
}

/* After the binary deck terminator the captures have alignment fill, a raw
   END/ label and optionally the MSOS logical EOF word 000F. Also accept the
   next native identifier when raw members have been concatenated. */
static int next_native_header(FILE *in, char field[6])
{
    bool ended = false, eof_word = false;
    for (;;) {
        int c = fgetc(in);
        if (c == EOF) return ferror(in) ? -1 : 0;
        if (c == 0) continue;
        if (ungetc(c, in) == EOF) return -1;
        int header = native_header(in, field);
        if (header) return header;
        c = fgetc(in);
        if (c == ' ') continue;
        if (!ended && c == 'E' && fgetc(in) == 'N' && fgetc(in) == 'D' && fgetc(in) == '/') {
            ended = true;
            continue;
        }
        if (ended && !eof_word && c == 0x0f) {
            eof_word = true;
            continue;
        }
        return ferror(in) ? -1 : -2;
    }
}

static int native_decks(struct extraction *job, char field[6])
{
    for (;;) {
        int status = open_deck(job, field);
        if (status) return status;
        char card[WIDTH + 1];
        size_t len = 0;
        enum token kind;
        while ((kind = read_card(job->input, card, &len, sizeof card)) == CARD) {
            if (!len || (card[0] != '0' && card[0] != '1'))
                return 4;
            if (write_line(job->out.stream, card + 1, len - 1))
                return 3;
        }
        if (kind != DECK_END) return kind == IO_ERROR ? 3 : 4;
        int next = next_native_header(job->input, field);
        if (next < 0) return next == -1 ? 3 : 4;
        status = finish_output(&job->out, job->filename, 0);
        if (status || !next) return status;
    }
}

static int decompress_file(const char *path)
{
    struct extraction job = {0};
    job.input = fopen(path, "rb");
    if (!job.input) { perror(path); return 2; }
    int status;
    if (!regular_input(job.input)) {
        fprintf(stderr, "%s: expected a regular COSY file\n", path);
        status = 2;
    } else {
        char field[6];
        int native = native_header(job.input, field);
        status = native < 0 ? 3 : native ? native_decks(&job, field) : compact_decks(&job);
    }
    if (status == 4)
        fprintf(stderr, "%s: invalid or incomplete COSY card or deck\n", path);
    if (fclose(job.input) != 0 && !status) { perror(path); status = 3; }
    status = finish_output(&job.out, job.filename, status);
    while (job.names) {
        struct deck_name *next = job.names->next;
        free(job.names);
        job.names = next;
    }
    return status;
}

int main(int argc, char **argv)
{
    int option;
    bool compress = false;
    while ((option = getopt(argc, argv, "cd")) != -1) {
        if (option == 'c') compress = true;
        else if (option == 'd') compress = false;
        else return 1;
    }
    argc -= optind;
    argv += optind;
    if ((compress && argc < 2) || (!compress && argc != 1)) {
        fprintf(stderr, "Usage: cosy -c archive source [source ...]\n"
                        "       cosy [-d] archive\n");
        return 1;
    }
    return compress ? compress_files(argv[0], argc - 1, argv + 1) : decompress_file(argv[0]);
}
