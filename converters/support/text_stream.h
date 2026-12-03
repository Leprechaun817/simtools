#ifndef SIMTOOLS_TEXT_STREAM_H
#define SIMTOOLS_TEXT_STREAM_H

#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

/* The common file driver opens binary streams. Four legacy filters use the
   host's C text mode, including CRLF translation and DOS EOF on Windows. */
static int text_streams(FILE *input, FILE *output)
{
#ifdef _WIN32
    if (_setmode(_fileno(input), _O_TEXT) < 0 || _setmode(_fileno(output), _O_TEXT) < 0) {
        perror("text mode");
        return 0;
    }
#else
    (void)input;
    (void)output;
#endif
    return 1;
}

#endif
