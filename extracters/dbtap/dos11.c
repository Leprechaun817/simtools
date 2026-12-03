/* dos11.c: Handle DOS/BATCH-11 tape file structure operations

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

#include <ctype.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "dos11.h"
#include "tapeio.h"
#include "../../converters/support/tape_extract.h"

static const char rad50[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ$.%0123456789";

static unsigned get_word(const unsigned char *p)
{
    return p[0] | ((unsigned)p[1] << 8);
}

static void put_word(unsigned char *p, unsigned value)
{
    p[0] = (unsigned char)value;
    p[1] = (unsigned char)(value >> 8);
}

static unsigned encode_three(const char chars[3])
{
    unsigned value = 0;
    for (int i = 0; i < 3; i++) {
        const char *digit = strchr(rad50, toupper((unsigned char)chars[i]));
        value = value * 40 + (digit ? (unsigned)(digit - rad50) : 29);
    }
    return value;
}

static int decode_three(const unsigned char *bytes, char *out)
{
    unsigned word = get_word(bytes);
    if (word >= 40 * 40 * 40)
        return 0;
    for (int i = 2; i >= 0; i--) {
        out[i] = rad50[word % 40];
        word /= 40;
    }
    return 1;
}

static int ascii_extension(const char *list, const char *ext)
{
    size_t length = strlen(ext);
    while (*list && length) {
        list += strspn(list, ".,:");
        size_t n = strcspn(list, ".,:");
        if (length == n) {
            size_t i = 0;
            while (i < n && toupper((unsigned char)list[i]) == toupper((unsigned char)ext[i]))
                i++;
            if (i == n)
                return 1;
        }
        list += n;
    }
    return 0;
}

static void format_date(uint16 value, char *out, size_t size)
{
    static const char *const names[] = {"Jan","Feb","Mar","Apr","May","Jun",
                                       "Jul","Aug","Sep","Oct","Nov","Dec"};
    unsigned days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    unsigned year = 1970 + value / 1000, day = value % 1000;
    if (year % 4 == 0 && (year % 100 != 0 || year % 400 == 0))
        days[1]++;
    for (unsigned month = 0; day && month < 12; month++) {
        if (day <= days[month]) {
            snprintf(out, size, "%2u-%.3s-%4u", day, names[month], year);
            return;
        }
        day -= days[month];
    }
    snprintf(out, size, "xx-yyy-xxxx");
}

/* Preserve lone CR; accept both LF and CRLF host text and write CRLF once. */
static int write_data(FILE *tape, FILE *input, unsigned size, int ascii)
{
    unsigned char data[MAXRCLNT];
    size_t used = 0, n;
    int previous = 0, ch;
    if (!ascii) {
        while ((n = fread(data, 1, size, input)) != 0)
            if (WriteTapeRecord(tape, data, (uint32)n))
                return 0;
    } else {
        while ((ch = fgetc(input)) != EOF) {
            if (ch == '\n' && previous != '\r') {
                data[used++] = '\r';
                if (used == size) {
                    if (WriteTapeRecord(tape, data, (uint32)used))
                        return 0;
                    used = 0;
                }
            }
            data[used++] = (unsigned char)ch;
            if (used == size) {
                if (WriteTapeRecord(tape, data, (uint32)used))
                    return 0;
                used = 0;
            }
            previous = ch;
        }
        if (used && WriteTapeRecord(tape, data, (uint32)used))
            return 0;
    }
    return !ferror(input);
}

int appendFile(FILE *tape, const char *name, const struct dos11_options *options, int *separator)
{
    unsigned char header[DOS11_LONG_LABEL] = {0};
    char stem[9], extension[4] = {0};
    const char *base = name, *dot;
    unsigned hdr_len = options->short_label ? DOS11_SHORT_LABEL : DOS11_LONG_LABEL;
    time_t now = time(NULL);
    struct tm *today = localtime(&now);
    if (!today || today->tm_year < 70 || today->tm_year > 135) {
        fputs("Host date outside DOS/BATCH-11 label range\n", stderr);
        return 3;
    }
    for (const char *p = name; *p; p++) {
        if (*p == '/'
#ifdef _WIN32
            || *p == '\\' || (p == name + 1 && *p == ':')
#endif
            )
            base = p + 1;
    }
    dot = strrchr(base, '.');
    size_t length = dot ? (size_t)(dot - base) : strlen(base);
    if (!length)
        return 3;
    memset(stem, ' ', sizeof stem);
    memcpy(stem, base, length < sizeof stem ? length : sizeof stem);
    put_word(header, encode_three(stem));
    put_word(header + 2, encode_three(stem + 3));
    if (!options->short_label)
        put_word(header + 12, encode_three(stem + 6));
    if (dot) {
        size_t ext_len = strlen(++dot);
        if (ext_len > 3)
            ext_len = 3;
        char padded[3] = {' ', ' ', ' '};
        memcpy(padded, dot, ext_len);
        memcpy(extension, dot, ext_len);
        put_word(header + 4, encode_three(padded));
    }
    header[6] = (unsigned char)options->programmer;
    header[7] = (unsigned char)options->project;
    put_word(header + 8, 0233);
    put_word(header + 10, (unsigned)((today->tm_year - 70) * 1000 + today->tm_yday + 1));

    FILE *input = fopen(name, "rb");
    if (!input) {
        perror(name);
        return 3;
    }
    if (TapeSameFile(input, tape) != 0) {
        fprintf(stderr, "%s: input must be distinct from tape\n", name);
        fclose(input);
        return 3;
    }
    int ok = (!*separator || !WriteTapeMark(tape, 0)) && !WriteTapeRecord(tape, header, hdr_len) &&
             write_data(tape, input, options->reclen, ascii_extension(options->ascii, extension));
    *separator = 0;
    if (fclose(input))
        ok = 0;
    if (!ok || WriteTapeMark(tape, 0) || WriteTapeMark(tape, 1))
        return 6;
    return 0;
}

/* Listing keeps the original fixed-width RAD50 name; extraction drops spaces. */
static int decode_name(const unsigned char *hdr, uint32 size, char display[14])
{
    memcpy(display, "         .   ", 14);
    return (size == DOS11_SHORT_LABEL || size == DOS11_LONG_LABEL) &&
           decode_three(hdr, display) && decode_three(hdr + 2, display + 3) &&
           decode_three(hdr + 4, display + 10) &&
           (size == DOS11_SHORT_LABEL || decode_three(hdr + 12, display + 6));
}

static void compact(const char *source, size_t n, char *dest)
{
    for (size_t i = 0; i < n; i++)
        if (source[i] != ' ')
            *dest++ = source[i];
    *dest = '\0';
}

/* Normalize CRLF to LF across record boundaries. Preserve an unmatched CR. */
static int extract_text(FILE *output, const unsigned char *data, size_t size, int *pending)
{
    for (size_t i = 0; i < size; i++) {
        int ch = data[i];
        if (*pending && ch != '\n' && fputc('\r', output) == EOF)
            return 0;
        *pending = ch == '\r';
        if (!*pending && fputc(ch, output) == EOF)
            return 0;
    }
    return 1;
}

int readDirectory(FILE *tape, int extract, const struct dos11_options *options,
                  int input_count, char **input_names)
{
    unsigned char data[MAXRCLNT];
    int result = 0;
    for (;;) {
        uint32 type = ReadTapeRecord(tape, data, sizeof data);
        char display[14], stem[10], ext[4], filename[32], date[24];
        FILE *output = NULL;
        uint64_t length = 0;
        int text = 0, pending = 0, error = 0;
        if (type == ST_TM || type == ST_EOM)
            break;
        if (type == ST_IOERR)
            return 4;
        int valid = decode_name(data, type, display);
        if (valid) {
            compact(display, 9, stem);
            compact(display + 10, 3, ext);
            valid = *stem && strcmp(stem, ".") && strcmp(stem, "..");
        }
        if (!valid) {
            fputs("Invalid DOS/BATCH-11 file label; skipping file\n", stderr);
            result = 4;
        } else if (extract) {
            if (options->extra)
                snprintf(filename, sizeof filename, "%s_%o_%o%s%s", stem,
                         (unsigned)data[7], (unsigned)data[6], *ext ? "." : "", ext);
            else
                snprintf(filename, sizeof filename, "%s%s%s", stem, *ext ? "." : "", ext);
            output = open_extracted(tape, filename, input_count, input_names);
            if (!output) {
                perror(filename);
                result = 4;
            } else {
                printf("   Extracting: %s ", filename);
                text = ascii_extension(options->ascii, ext);
            }
        } else {
            format_date(get_word(data + 10), date, sizeof date);
            printf("%s %s <%03o> [%3o,%3o] ", display, date, get_word(data + 8),
                   (unsigned)data[7], (unsigned)data[6]);
        }
        for (;;) {
            type = output ? ReadTapeRecord(tape, data, sizeof data) : ReadTapeRecordLength(tape);
            if (type == ST_TM || type == ST_EOM || type == ST_IOERR)
                break;
            uint32 n = type & ST_LENGTH;
            length += n;
            if (type & ST_ERROR)
                error = 1;
            if (output && (text ? !extract_text(output, data, n, &pending) : fwrite(data, 1, n, output) != n))
                error = 1;
        }
        if (output) {
            if (pending && fputc('\r', output) == EOF)
                error = 1;
            if (fclose(output))
                error = 1;
            puts(error ? "Errors detected" : "Done");
        } else if (valid && !extract)
            printf("%" PRIu64 " bytes%s\n", length, error ? "(E)" : "");
        if (type == ST_IOERR)
            return 4;
        if (error)
            result = 4;
        if (type == ST_EOM)
            break;
    }
    return result;
}
