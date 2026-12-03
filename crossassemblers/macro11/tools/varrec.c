/*
 * A little tool to convert files with variable records to byte streams.
 *
 * Each record consists of 2 bytes of length (little endian) followed by
 * that number of data bytes.
 *
 * If the length is odd, there is a padding byte. This byte does not have
 * to be 0.
 */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static int input_failure(const char *detail)
{
    if (ferror(stdin))
        perror("varrec: input error");
    else
        fprintf(stderr, "varrec: %s\n", detail);
    return EXIT_FAILURE;
}

int main(void)
{
    /* Keep the payload until the whole record, including any pad, has arrived. */
    static unsigned char payload[UINT16_MAX];
    int low;

#ifdef _WIN32
    if (_setmode(_fileno(stdin), _O_BINARY) == -1 ||
        _setmode(_fileno(stdout), _O_BINARY) == -1) {
        perror("varrec: binary mode");
        return EXIT_FAILURE;
    }
#endif

    while ((low = getchar()) != EOF) {
        int high = getchar();
        if (high == EOF)
            return input_failure("incomplete record length");
        size_t length = (unsigned)low | ((unsigned)high << 8);
        if (fread(payload, 1, length, stdin) != length)
            return input_failure("incomplete record payload");
        if ((length & 1) && getchar() == EOF)
            return input_failure("missing record padding");
        if (fwrite(payload, 1, length, stdout) != length || ferror(stdout)) {
            perror("varrec: output error");
            return EXIT_FAILURE;
        }
    }
    if (ferror(stdin)) {
        perror("varrec: input error");
        return EXIT_FAILURE;
    }
    if (fflush(stdout) == EOF || ferror(stdout)) {
        perror("varrec: output error");
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
