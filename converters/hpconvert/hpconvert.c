/* Convert an HP disc image between SIMH and HPDrive formats.

   Copyright (c) 2012, J. David Bryan

   Permission is hereby granted, free of charge, to any person obtaining a copy
   of this software and associated documentation files (the "Software"), to deal
   in the Software without restriction, including without limitation the rights
   to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
   copies of the Software, and to permit persons to whom the Software is
   furnished to do so, subject to the following conditions:

   The above copyright notice and this permission notice shall be included in
   all copies or substantial portions of the Software.

   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
   IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
   FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL THE
   AUTHOR BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN
   ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
   WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

   Except as contained in this notice, the name of the author shall not be used
   in advertising or otherwise to promote the sale, use or other dealings in
   this Software without prior written authorization from the author.


   HPDrive is a free program written by Ansgar Kueckes that uses a PC and a GPIB
   card to emulate a variety of vintage Hewlett-Packard disc and tape drives
   that interface to computers via the HP-IB.  It is available from:

     http://www.hp9845.net/9845/projects/hpdrive/

   This program converts an HP disc image from SIMH to HPDrive format or
   vice-versa.  This permits interchanging images between the two programs.

     Usage: hpconvert <disc-image-file>

   SIMH writes and reads disc images in little-endian format, regardless of the
   byte order of the host.  In addition, SIMH accesses images for the the 7905
   and 7906 drives in platter order (i.e., all tracks on heads 0 and 1, followed
   by all tracks on heads 2 and 3) to improve locality of access.  It accesses
   images for the 7920, 7925, and all CS/80 drives in cylinder order.

   HPDrive writes and reads images in big-endian format, regardless of the byte
   order of the host, and accesses all images in cylinder order.

   This program swaps each pair of bytes in the disc image.  In addition, if the
   image is precisely the size of a 7905 or 7906 drive (15,151,104 or 20,201,472
   bytes, respectively), the access order is restructured from platter to
   cylinder, or vice-versa.

   Note that SIMH does not currently create full-size disc images unless the
   last sector on the drive is written.  Therefore, it is recommended that new
   images be initialized using the RTE FORMT or SWTCH programs to ensure that
   the image files are of the correct size for this program and HPDrive.

   This program creates a scratch file to store the converted image.  Only when
   conversion is complete is the original file replaced by the scratch file
   in the same directory.  Running the program twice on the same
   file will return the file to its original configuration.

   To decide the mode used in a 7905 or 7906 image, the program examines the OS
   signature at the start of the file and compares it against a list of known
   operating systems.  If the OS signature is not recognized, the program
   terminates without altering the file.  Signature checking is not performed on
   images other than those for the 7905 and 7906; those images are byte-swapped
   unconditionally.

   Signatures for these operating systems and compatible 7905/06 drives are
   recognized:

     - HP 1000 RTE-IVB:  7906H ICD
     - HP 1000 RTE-6/VM: 7906H ICD
     - HP 3000 MPE:      7905A/7906A MAC

   The signatures are contained in the first four words at the start of each
   disc image.  In hex representation, they are:

     - RTE-IVB  ICD: 676D 06C0 776B 0B40 (LDA HHIGH ; CMA,CCE ; STA HRCNT ; ERB)
     - RTE-6/VM ICD: 676D 06C0 776B 0B40 (LDA HHIGH ; CMA,CCE ; STA HRCNT ; ERB)
     - MPE MAC:      5359 5354 454D 2044 ("SYSTEM D")

   These represent the start of the boot extension for RTE and the start of the
   system disc label for MPE.  The boot extension machine instructions are:

     RTE-IVB ICD
     -----------

       62000         LDA   EQU 062000B
       72000         STA   EQU 072000B
       01200         O0    EQU HSTRT-1400B

       02600 063555  HSTRT ABS LDA+HHIGH-O0   (word 1)
       02601 003300            CMA,CCE        (word 2)
       02602 073553        ABS STA+HRCNT-O0   (word 3)
       02603 005500            ERB            (word 4)

       02753 000000  HRCNT NOP

       02755 077377  NW#DS OCT 77377
       02755         HHIGH EQU NW#DS

     RTE-6/VM ICD
     ------------

             062000  LDA   EQU 062000B
             072000  STA   EQU 072000B
             000000R O0    EQU HSTRT-1400B

       01400 063555  HSTRT ABS LDA+HHIGH-O0   (word 1)
       01401 003300            CMA,CCE        (word 2)
       01402 073553        ABS STA+HRCNT-O0   (word 3)
       01403 005500            ERB            (word 4)

       01553 000000  HRCNT NOP

       01555 077377  NW#DS OCT 77377
             001555R HHIGH EQU NW#DS

   And the disc label is:

     MPE MAC and CS/80
     -----------------

       00000 051531  LABEL ASC 6,SYSTEM DISC  (word 1)
       00001 051524                           (word 2)
       00002 042515                           (word 3)
       00003 020104                           (word 4)
       00004 044523
       00005 041440

*/


#ifndef _WIN32
#define _FILE_OFFSET_BITS 64
#define _POSIX_C_SOURCE 200809L
#endif
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <io.h>
#include <process.h>
#include <share.h>
#include <windows.h>
#define image_seek _fseeki64
#define image_tell _ftelli64
#define image_isatty _isatty
#define image_fileno _fileno
#define image_sync _commit
#else
#include <unistd.h>
#define image_seek fseeko
#define image_tell ftello
#define image_isatty isatty
#define image_fileno fileno
#define image_sync fsync
#endif

enum { TRACK_SIZE = 48 * 256, CYLINDER_SIZE = 2 * TRACK_SIZE, CYLINDERS = 411,
       HP7905_SIZE = CYLINDERS * 3 * TRACK_SIZE, HP7906_SIZE = CYLINDERS * 4 * TRACK_SIZE };

static const unsigned char signatures[][8] = {
    {0x67, 0x6d, 0x06, 0xc0, 0x77, 0x6b, 0x0b, 0x40}, /* RTE ICD */
    {'S', 'Y', 'S', 'T', 'E', 'M', ' ', 'D'}          /* MPE */
};

static void swap_words(unsigned char *data, size_t length)
{
    for (size_t i = 1; i < length; i += 2) {
        unsigned char first = data[i - 1];
        data[i - 1] = data[i];
        data[i] = first;
    }
}

/* Return 1 for SIMH platter order, 0 for HPDrive cylinder order. */
static int source_format(FILE *in)
{
    unsigned char label[sizeof(signatures[0])];
    if (fread(label, 1, sizeof(label), in) != sizeof(label))
        return -1;
    for (int order = 0; order < 2; ++order) {
        for (size_t i = 0; i < sizeof(signatures)/sizeof(signatures[0]); ++i)
            if (memcmp(label, signatures[i], sizeof(label)) == 0)
                return order;
        swap_words(label, sizeof(label));
    }
    return -1;
}

/* Create an exclusive scratch file in the input directory, on the same volume. */
static FILE *open_scratch(const char *input, char **name)
{
    const char *tail = strrchr(input, '/');
#ifdef _WIN32
    const char *backslash = strrchr(input, '\\');
    if (backslash && (!tail || backslash > tail))
        tail = backslash;
#endif
    size_t prefix = tail ? (size_t)(tail - input + 1) : 0;
#ifdef _WIN32
    if (!tail && input[0] && input[1] == ':')
        prefix = 2; /* drive-relative filename */
#endif
    char *path = malloc(prefix + 48);
    if (!path) {
        errno = ENOMEM;
        return NULL;
    }
    memcpy(path, input, prefix);
    int fd;
#ifdef _WIN32
    unsigned attempt = 0;
    do {
        snprintf(path + prefix, 48, ".hpconvert-%lu-%u.tmp", (unsigned long)_getpid(), attempt++);
        fd = _open(path, _O_CREAT | _O_EXCL | _O_RDWR | _O_BINARY, _S_IREAD | _S_IWRITE);
    } while (fd < 0 && errno == EEXIST && attempt != 0);
#else
    strcpy(path + prefix, ".hpconvert-XXXXXX");
    fd = mkstemp(path);
#endif
    if (fd < 0) {
        free(path);
        return NULL;
    }
#ifdef _WIN32
    FILE *out = _fdopen(fd, "wb");
#else
    FILE *out = fdopen(fd, "wb");
#endif
    if (!out) {
        int error = errno;
#ifdef _WIN32
        _close(fd);
#else
        close(fd);
#endif
        remove(path);
        free(path);
        errno = error;
        return NULL;
    }
    *name = path;
    return out;
}

static bool transfer(FILE *in, FILE *out, unsigned char *buffer, size_t bytes)
{
    if (fread(buffer, 1, bytes, in) != bytes) {
        fprintf(stderr, "Error reading source image.\n");
        return false;
    }
    swap_words(buffer, bytes);
    if (fwrite(buffer, 1, bytes, out) != bytes) {
        perror("Error writing scratch image");
        return false;
    }
    return true;
}

static bool convert(FILE *in, FILE *out, int64_t size, int fixed_heads, bool from_simh)
{
    unsigned char buffer[CYLINDER_SIZE];
    if (!fixed_heads) {
        puts("Converting disc image.");
        while (size > 0) {
            size_t bytes = size > (int64_t)sizeof(buffer) ? sizeof(buffer) : (size_t)size;
            if (!transfer(in, out, buffer, bytes))
                return false;
            size -= (int64_t)bytes;
        }
        return true;
    }

    printf("Converting and remapping 790%d %s disc image to %s format.\n",
           fixed_heads + 4, from_simh ? "SIMH" : "HPDrive", from_simh ? "HPDrive" : "SIMH");
    bool debug = !image_isatty(image_fileno(stdout));
    for (int platter = 0; platter < 2; ++platter) {
        int heads = platter ? fixed_heads : 2;
        for (int cyl = 0; cyl < CYLINDERS; ++cyl) {
            int platter_track = (platter ? CYLINDERS * 2 : 0) + cyl * heads;
            int cylinder_track = cyl * (2 + fixed_heads) + (platter ? 2 : 0);
            int src = from_simh ? platter_track : cylinder_track;
            int dst = from_simh ? cylinder_track : platter_track;
            if (debug) {
                if (heads == 1)
                    printf("track %d => %d\n", src, dst);
                else
                    printf("track %d, %d => %d, %d\n", src, src + 1, dst, dst + 1);
            }
            if (image_seek(in, (int64_t)src * TRACK_SIZE, SEEK_SET) != 0 ||
                image_seek(out, (int64_t)dst * TRACK_SIZE, SEEK_SET) != 0) {
                perror("Error positioning disc image");
                return false;
            }
            if (!transfer(in, out, buffer, (size_t)heads * TRACK_SIZE))
                return false;
        }
    }
    return true;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        puts("\nHPConvert version 1.1");
        puts("\nUsage: hpconvert <disc-image>");
        return 1;
    }
    const char *path = argv[1];
#ifdef _WIN32
    FILE *in = _fsopen(path, "rb", _SH_DENYWR);
#else
    FILE *in = fopen(path, "rb");
#endif
    if (!in) {
        perror(path);
        return 1;
    }
    int64_t size;
    if (image_seek(in, 0, SEEK_END) != 0 || (size = image_tell(in)) < 0 ||
        image_seek(in, 0, SEEK_SET) != 0) {
        perror(path);
        fclose(in);
        return 1;
    }
#ifdef _WIN32
    BY_HANDLE_FILE_INFORMATION info;
    HANDLE handle = (HANDLE)_get_osfhandle(_fileno(in));
    if (GetFileType(handle) != FILE_TYPE_DISK || !GetFileInformationByHandle(handle, &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_READONLY))) {
        fprintf(stderr, "Error: a writable regular disc image is required.\n");
        fclose(in);
        return 1;
    }
#else
    struct stat info;
    if (fstat(fileno(in), &info) != 0 || !S_ISREG(info.st_mode)) {
        fprintf(stderr, "Error: a regular disc image is required.\n");
        fclose(in);
        return 1;
    }
#endif
    int fixed_heads = size == HP7905_SIZE ? 1 : size == HP7906_SIZE ? 2 : 0;
    int format = fixed_heads ? source_format(in) : 0;
    if (format < 0) {
        fprintf(stderr, "Error: 790%d image OS signature not recognized or unreadable.\n", fixed_heads + 4);
        fclose(in);
        return 1;
    }
    char *scratch = NULL;
    FILE *out = open_scratch(path, &scratch);
    if (!out) {
        perror("Cannot create scratch image");
        fclose(in);
        return 1;
    }
    bool ok = convert(in, out, size, fixed_heads, format == 1);
#ifndef _WIN32
    if (ok && fchmod(fileno(out), info.st_mode & 0777) != 0) { perror(scratch); ok = false; }
#endif
    if (ok && (fflush(out) != 0 || image_sync(image_fileno(out)) != 0)) { perror(scratch); ok = false; }
    if (fclose(out) != 0) { perror(scratch); ok = false; }
    if (fclose(in) != 0) { perror(path); ok = false; }
    if (ok) {
#ifdef _WIN32
        if (!MoveFileExA(scratch, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            fprintf(stderr, "Cannot replace original file (Windows error %lu).\n",
                    (unsigned long)GetLastError());
            ok = false;
        }
#else
        if (rename(scratch, path) != 0) { perror(path); ok = false; }
#endif
    }
    if (!ok && remove(scratch) != 0)
        perror(scratch);
    free(scratch);
    return ok ? 0 : 1;
}
