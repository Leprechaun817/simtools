#include "tpc_read.h"
#include "tpc_io.h"

enum tpc_result { COMPLETE, SHORT_WORD, SHORT_RECORD, INPUT_ERROR, OUTPUT_ERROR };

/* With out == NULL, validate the complete candidate layout without writing. */
static enum tpc_result read_stream(FILE *in, FILE *out, enum tpc_layout layout, int *saw_odd)
{
    unsigned char data[65536];
    struct tape_counts counts = {1, 0};
    *saw_odd = 0;
    for (;;) {
        uint32_t length;
        enum word_status status = tape_get_word(in, 2, &length);
        if (status == WORD_EOF)
            return COMPLETE;
        if (status != WORD_OK)
            return ferror(in) ? INPUT_ERROR : SHORT_WORD;
        if (!length) {
            if (out) {
                if (!tape_put_word(out, 0, 4))
                    return OUTPUT_ERROR;
                report_mark(&counts);
            }
            continue;
        }
        unsigned align = layout == TPC_PADDED ? length & 1 : 0;
        size_t physical = length + align;
        size_t n = fread(data, 1, physical, in);
        if (!n && length == UINT16_MAX && feof(in) && !ferror(in))
            return !out || tape_put_word(out, UINT32_MAX, 4) ? COMPLETE : OUTPUT_ERROR;
        if (n != physical)
            return ferror(in) ? INPUT_ERROR : SHORT_RECORD;
        if (length & 1)
            *saw_odd = 1;
        if (out && !tape_put_record(out, data, length, align ? data[length] : 0))
            return OUTPUT_ERROR;
        counts.records++;
    }
}

static int restart(FILE *in, const char *name)
{
    if (fseek(in, 0, SEEK_SET) == 0)
        return 1;
    perror(name);
    return 0;
}

static int detect_layout(const char *name, FILE *in, enum tpc_layout *layout)
{
    int odd;
    enum tpc_result padded = read_stream(in, NULL, TPC_PADDED, &odd);
    if (padded == INPUT_ERROR || !restart(in, name))
        return 0;
    if (padded == COMPLETE && !odd) {
        *layout = TPC_PADDED;   /* Both encodings have exactly the same boundaries. */
        return 1;
    }
    enum tpc_result packed = read_stream(in, NULL, TPC_PACKED, &odd);
    if (packed == INPUT_ERROR || !restart(in, name))
        return 0;
    if (padded == COMPLETE && packed == COMPLETE) {
        fprintf(stderr, "%s: ambiguous odd-record layout; select --padded or --packed\n", name);
        return 0;
    }
    if (padded != COMPLETE && packed != COMPLETE) {
        fprintf(stderr, "%s: incomplete TPC length word or record in both layouts\n", name);
        return 0;
    }
    *layout = padded == COMPLETE ? TPC_PADDED : TPC_PACKED;
    return 1;
}

int tpc_to_simh(const char *name, FILE *in, FILE *out, size_t setting)
{
    enum tpc_layout layout = (enum tpc_layout)setting;
    int odd;
    printf("Processing file %s\n", name);
    if (layout == TPC_AUTO && !detect_layout(name, in, &layout))
        return 0;
    enum tpc_result result = read_stream(in, out, layout, &odd);
    if (result == SHORT_WORD || result == SHORT_RECORD)
        fprintf(stderr, "%s: incomplete TPC %s\n", name,
                result == SHORT_WORD ? "length word" : "record or alignment byte");
    return result == COMPLETE;
}
