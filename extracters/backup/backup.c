/* Dump contents of TOPS-10 BACKUP tapes. See backup.txt and backup.h.
   Core-dump tape words use five frames, with four bits in the last frame. */
#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif
#include "backup.h"

enum { HEADER = 32, DATA = 512, RAW = (HEADER + DATA) * 5, FIELD = 256 };
static unsigned char raw[RAW];
static uint64_t words[HEADER + DATA];
static uint64_t *const data = words + HEADER;
static unsigned right(uint64_t w) { return (unsigned)(w & 0777777); }
static unsigned left(uint64_t w) { return (unsigned)(w >> 18); }

typedef struct {
    char device[FIELD], dir[FIELD], sub[5][FIELD], name[FIELD], ext[FIELD];
    char canonical[9 * FIELD + 16], leaf[2 * FIELD + 2];
    uint64_t length;
    unsigned bits, allocation, mode;
} member;

static bool framed, detected, lastmark, binary, eightbit, flat, tree;
static int verbose;
static FILE *source, *out;
static char output[9 * FIELD + 16];
#ifdef _WIN32
static char staging[MAX_PATH];
#else
static char staging[64];
#endif

static int fail(const char *message)
{
    fprintf(stderr, "backup: %s\n", message);
    return -1;
}

static uint32_t le32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* A raw record starts with a 36-bit record type (1..8). A framed record
   starts with a little-endian length, or a standalone tape mark. */
static int readblock(void)
{
    unsigned char marker[4], trailer[4];
    for (;;) {
        size_t n = fread(marker, 1, 4, source);
        if (!n && feof(source) && !ferror(source)) return 0;
        if (n != 4) return fail("incomplete record header");
        uint32_t length = le32(marker);
        if (!detected) {
            int next = fgetc(source);
            if (next != EOF && ungetc(next, source) == EOF) return fail("cannot read prefix");
            framed = length != 0 || next < T_LABEL || next > T_CONT;
            detected = true;
        }
        if (!framed) {
            memcpy(raw, marker, 4);
            if (fread(raw + 4, 1, RAW - 4, source) != RAW - 4) return fail("short raw record");
        } else {
            if (length == UINT32_MAX || (length == 0 && lastmark)) return 0;
            lastmark = length == 0;
            if (lastmark) continue;
            if (length != RAW) return fail("expected a 2720-byte BACKUP record");
            if (fread(raw, 1, RAW, source) != RAW || fread(trailer, 1, 4, source) != 4 ||
                le32(trailer) != length) return fail("incomplete record or unequal trailer");
        }
        break;
    }
    for (size_t i = 0; i < HEADER + DATA; ++i) {
        const unsigned char *p = raw + 5 * i;
        words[i] = ((uint64_t)p[0] << 28) | ((uint64_t)p[1] << 20) |
                   ((uint64_t)p[2] << 12) | ((uint64_t)p[3] << 4) | (p[4] & 15);
        if (verbose > 1 && i < HEADER)
            printf("\n%zu l=%u, r=%u", i, left(words[i]), right(words[i]));
    }
    if (words[G_TYPE] < T_LABEL || words[G_TYPE] > T_CONT ||
        words[G_LND] > DATA || words[G_SIZE] > DATA - words[G_LND])
        return fail("invalid BACKUP record fields");
    return 1;
}

static int asciz(size_t at, size_t end, char *dest, size_t capacity)
{
    size_t used = 0;
    for (; at < end; ++at)
        for (int shift = 29; shift >= 1; shift -= 7) {
            char c = (char)((data[at] >> shift) & 0177);
            if (!c) goto done;
            if (used + 1 >= capacity) return fail("name or description too long");
            dest[used++] = c;
        }
done:
    dest[used] = 0;
    return 0;
}

static int info(member *m)
{
    size_t end = (size_t)words[G_LND];
    for (size_t i = 0; i < end;) {
        unsigned size = right(data[i]), type = left(data[i]);
        if (!size || size > end - i) return fail("invalid metadata length");
        size_t limit = i + size;
        if (type == O_NAME) {
            for (size_t j = i + 1; j < limit && left(data[j]);) {
                unsigned tag = left(data[j]), n = right(data[j]);
                if (!n || n > limit - j) return fail("invalid name field length");
                char *field = NULL;
                switch (tag) {
                case 1: field = m->device; break;
                case 2: field = m->name; break;
                case 3: field = m->ext; break;
                case 32: field = m->dir; break;
                default: if (tag >= 33 && tag <= 37) field = m->sub[tag - 33];
                }
                if (field && asciz(j + 1, j + n, field, FIELD)) return -1;
                j += n;
            }
        } else if (type == O_ATTR) {
            if (size < 2 + A_BSIZ) return fail("short attributes");
            m->bits = right(data[i + 1 + A_BSIZ]);
            m->allocation = right(data[i + 1 + A_ALLS]);
            m->mode = right(data[i + 1 + A_MODE]);
            m->length = data[i + 1 + A_LENG];
        } else if (verbose && (type == O_SYSNAME || type == O_SAVESET)) {
            char text[DATA * 5 + 1];
            if (asciz(i + 1, limit, text, sizeof text)) return -1;
            if (*text) printf("%s: %s\n", type == O_SYSNAME ? "Written on" : "Saveset name", text);
        }
        i = limit;
    }
    return 0;
}

static void lowercase(char *s)
{
    for (; *s; ++s) *s = (char)tolower((unsigned char)*s);
}

static void names(member *m)
{
    /* Each component has its own FIELD-byte bound. The composite buffers
       reserve space for every component and the separators. */
    snprintf(m->leaf, sizeof m->leaf, "%s.%s", m->name, m->ext);
    snprintf(m->canonical, sizeof m->canonical, "%s%s%s",
             m->device, *m->device ? ":" : "", m->dir);
    for (unsigned i = 0; i < 5; ++i) {
        if (*m->sub[i]) { strcat(m->canonical, "."); strcat(m->canonical, m->sub[i]); }
    }
    if (*m->canonical) strcat(m->canonical, "..");
    memmove(m->canonical + strlen(m->canonical), m->leaf, strlen(m->leaf) + 1);
    lowercase(m->canonical);
    lowercase(m->leaf);
}

/* Extract a single host filename. Directory separators, streams and device
   names on the tape must never become host paths. */
static bool safe_name(const char *name)
{
    size_t n = strlen(name);
    if (!n || n > 255 || name[n-1] == '.' || name[n-1] == ' ' ||
        strpbrk(name, "/\\:\"*?<>|")) return false;
    for (size_t i = 0; i < n; ++i) if ((unsigned char)name[i] < 32) return false;
    size_t stem = strcspn(name, ".");
    while (stem && name[stem-1] == ' ') --stem;
    const char *reserved[] = {"aux","prn","nul","con","clock$","conin$","conout$"};
    for (size_t i = 0; i < sizeof reserved / sizeof *reserved; ++i)
        if (strlen(reserved[i]) == stem && !strncmp(name, reserved[i], stem)) return false;
    return !(stem == 4 && (!strncmp(name,"com",3) || !strncmp(name,"lpt",3)) &&
             name[3] >= '0' && name[3] <= '9');
}

static bool same_input(FILE *other)
{
#ifdef _WIN32
    BY_HANDLE_FILE_INFORMATION a, b;
    HANDLE h = (HANDLE)_get_osfhandle(_fileno(source));
    if (GetFileType(h) == FILE_TYPE_PIPE) return false;
    return !GetFileInformationByHandle(h, &a) ||
        !GetFileInformationByHandle((HANDLE)_get_osfhandle(_fileno(other)), &b) ||
        (a.dwVolumeSerialNumber == b.dwVolumeSerialNumber &&
         a.nFileIndexHigh == b.nFileIndexHigh && a.nFileIndexLow == b.nFileIndexLow);
#else
    struct stat a, b;
    return fstat(fileno(source), &a) || fstat(fileno(other), &b) ||
           (a.st_dev == b.st_dev && a.st_ino == b.st_ino);
#endif
}

static int append_component(const char *part)
{
    size_t used = strlen(output), len = strlen(part);
    if (!safe_name(part) || used + (used != 0) + len >= sizeof output)
        return fail("invalid output path component");
    if (used) output[used++] = '/';
    memcpy(output + used, part, len + 1);
    return 0;
}

static int enter_directory(char *part)
{
    lowercase(part);
    if (append_component(part)) return -1;
#ifdef _WIN32
    if (!CreateDirectoryA(output, NULL) && GetLastError() != ERROR_ALREADY_EXISTS)
        return fail("cannot create output directory");
    DWORD attr = GetFileAttributesA(output);
    if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY) ||
        (attr & FILE_ATTRIBUTE_REPARSE_POINT)) return fail("invalid output directory");
#else
    struct stat st;
    if ((mkdir(output, 0777) && errno != EEXIST) || lstat(output, &st) || !S_ISDIR(st.st_mode))
        return fail("invalid output directory");
#endif
    return 0;
}

static int open_member(const member *m)
{
    if (!*m->name || strpbrk(m->name, "/\\:") || strpbrk(m->ext, "/\\:"))
        return fail("invalid output filename");
    char leaf[sizeof m->leaf];
    strcpy(leaf, m->leaf);
    if (!*m->ext) leaf[strlen(leaf)-1] = 0;
    if (tree && !flat) {
        if (!safe_name(leaf)) return fail("invalid output filename");
        output[0] = 0;
        char part[2 * FIELD + 2];
        snprintf(part, sizeof part, "%s%s%s", m->device,
                 *m->device && *m->dir ? "." : "", m->dir);
        if (*part && enter_directory(part)) return -1;
        for (unsigned i = 0; i < 5; ++i) {
            if (!*m->sub[i]) continue;
            strcpy(part,m->sub[i]);
            if (enter_directory(part)) return -1;
        }
        if (append_component(leaf)) return -1;
    } else {
        strcpy(output, flat ? leaf : m->canonical);
        if (!flat && *m->device) output[strlen(m->device)] = '.';
        if (!flat && !*m->ext) output[strlen(output)-1] = 0;
        if (!safe_name(output)) return fail("invalid output filename");
    }
    FILE *existing = fopen(output, "rb");
    if (existing) {
        bool same = same_input(existing);
        fclose(existing);
        if (same) return fail("output aliases input");
    } else if (errno != ENOENT) { perror(output); return -1; }
#ifdef _WIN32
    if (!GetTempFileNameA(".", "bkp", 0, staging)) return fail("cannot create output temporary file");
    out = fopen(staging, "wb");
#else
    strcpy(staging, ".backup-XXXXXX");
    int fd = mkstemp(staging);
    if (fd < 0) { staging[0] = 0; return fail("cannot create output temporary file"); }
    out = fdopen(fd, "wb");
    if (!out) close(fd);
#endif
    if (!out) return fail("cannot open output temporary file");
    return 0;
}

static int finish_member(void)
{
    int err = fclose(out);
    out = NULL;
    if (err) return fail("cannot close extracted file");
#ifdef _WIN32
    if (!MoveFileExA(staging, output, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
#else
    if (rename(staging, output))
#endif
        return fail("cannot publish extracted file");
    staging[0] = 0;
    return 0;
}

static int write_data(const member *m, uint64_t *written)
{
    unsigned char buf[DATA * 8];
    unsigned n = 0, width = binary ? 8 : eightbit ? 4 : 5;
    for (unsigned i = 0; i < words[G_SIZE]; ++i) {
        uint64_t w = data[words[G_LND] + i];
        for (unsigned j = 0; j < width; ++j) {
            if (binary) buf[n++] = (unsigned char)(w >> (8*j));
            else if (eightbit) buf[n++] = (unsigned char)(w >> (28-8*j));
            else buf[n++] = (unsigned char)((w >> (29-7*j)) & 127);
        }
    }
    if (!binary && (left(words[G_FLAGS]) & GF_EOF)) {
        /* Recorded byte lengths can include zero fill on historical text
           tapes. Preserve the original ASCII final-word trimming. For -8,
           an explicit eight-bit length distinguishes data NULs from padding. */
        if (eightbit && m->bits == 8 && m->length >= *written && m->length - *written <= n)
            n = (unsigned)(m->length - *written);
        else
            for (unsigned j = 1; j < width && n && !buf[n-1]; ++j) --n;
    }
    *written += n;
    return fwrite(buf, 1, n, out) == n ? 0 : fail("output write failed");
}

static int process(bool extract, int count, char **args)
{
    unsigned number = 0;
    uint64_t previous = UINT64_MAX, written = 0;
    member m = {0};
    bool only_numbers = extract && count > 0;
    unsigned long last_requested = 0;
    for (int i = 0; only_numbers && i < count; ++i) {
        if (args[i][0] != '#') only_numbers = false;
        else {
            unsigned long n = strtoul(args[i] + 1, NULL, 10);
            if (n > last_requested) last_requested = n;
        }
    }
    int rc;
    while ((rc = readblock()) > 0) {
        if (words[G_SEQ] == previous) continue;
        previous = words[G_SEQ];
        if (words[G_TYPE] == T_BEGIN) {
            if (out) return fail("incomplete extracted member");
            if (info(&m)) return -1;
        }
        if (words[G_TYPE] != T_FILE) continue;
        unsigned flags = left(words[G_FLAGS]);
        if (flags & GF_SOF) {
            if (out) return fail("incomplete extracted member");
            memset(&m, 0, sizeof m);
            if (info(&m)) return -1;
            names(&m);
            ++number;
            if (!extract) {
                printf("%3u  %s", number, m.canonical);
                if (verbose) printf(" (%u) alloc:%u, mode:%o, len:%" PRIu64,
                                    m.bits, m.allocation, m.mode, m.length);
                putchar('\n');
            } else {
                for (int i = 0; i < count; ++i) {
                    bool match = args[i][0] == '#' ? strtoul(args[i]+1,NULL,10) == number :
                                 !strcmp(args[i],"*") || strstr(m.canonical,args[i]) != NULL;
                    if (!match) continue;
                    if (open_member(&m)) return -1;
                    if (verbose) printf("Extracting %s\n", m.canonical);
                    written = 0;
                    break;
                }
            }
        }
        if (out) {
            if (write_data(&m, &written)) return -1;
            if (flags & GF_EOF) {
                if (finish_member()) return -1;
                if (only_numbers && number == last_requested) return 0;
            }
        }
    }
    if (rc < 0) return rc;
    return out ? fail("incomplete extracted member") : 0;
}

int main(int argc, char **argv)
{
    char action = 0;
    bool density = false, named = false;
    if (argc < 2) { fail("usage: backup -t[vcmf] [tape] | -x[b8idcmvf] [tape] selector ..."); return 1; }
    for (const char *p = argv[1]; *p; ++p) {
        switch (*p) {
        case '-': break;
        case 't': case 'x':
            if (action && action != *p) { fail("select one action"); return 1; }
            action = *p; break;
        case 'c': framed = detected = true; break;
        case 'm': density = true; break;
        case 'b': binary = true; break;
        case '8': eightbit = true; break;
        case 'v': ++verbose; break;
        case 'f': named = true; break;
        case 'i': flat = true; break;
        case 'd': tree = true; break;
        default: fail("unknown option"); return 1;
        }
    }
    const char *path = named ? (argc > 2 ? argv[2] : NULL) : getenv("TAPE");
    int start = named ? 3 : 2;
    if (!path || !*path || !action || (action == 'x' && argc <= start)) {
        fail("missing action, input tape or extraction selector"); return 1;
    }
    for (int i = start; i < argc; ++i)
        if (argv[i][0] == '#' && (!argv[i][1] || argv[i][1+strspn(argv[i]+1,"0123456789")])) {
            fail("invalid numeric selector"); return 1;
        }
    source = !strcmp(path, "-") ? stdin : fopen(path, "rb");
    if (!source) { perror(path); return 1; }
#ifdef _WIN32
    if (source == stdin && _setmode(_fileno(stdin), _O_BINARY) == -1) { perror("stdin"); return 1; }
#endif
    unsigned char prefix[4];
    int rc = density && fread(prefix, 1, 4, source) != 4 ? fail("short density prefix") :
             process(action == 'x', argc-start, argv+start);
    if (out) fclose(out);
    if (*staging && remove(staging)) { perror(staging); rc = -1; }
    if (source != stdin && fclose(source)) rc = -1;
    if (fflush(stdout)) rc = -1;
    return rc ? 1 : 0;
}
