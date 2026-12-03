/*
 * Compatibility file for Windows.
 * Compiler-forced #include at line 1 of every source.
 */

#include <windows.h>
#include <errno.h>
#include <io.h>
#include <stdlib.h>
#include <stddef.h>
#include <sys/types.h>
#include <stdio.h>
#include <limits.h>
#if defined(_MSC_VER)
#include <BaseTsd.h>
typedef SSIZE_T ssize_t;
#endif
#include <wingetopt.h>
#include "relative-path.h"
#define O_DIRECT 0

#define STDIN_FILENO 0
#define STDOUT_FILENO 1
#define STDERR_FILENO 2

#define open _open
#define close _close
#define lseek _lseeki64

/* The CRT uses int/unsigned int; atomicio requires ssize_t/size_t. */
static inline ssize_t vhd_win_read(int fd, void *buf, size_t size)
{
    return _read(fd, buf, (unsigned int)(size > INT_MAX ? INT_MAX : size));
}
static inline ssize_t vhd_win_write(int fd, const void *buf, size_t size)
{
    return _write(fd, buf, (unsigned int)(size > INT_MAX ? INT_MAX : size));
}
#define read vhd_win_read
#define write vhd_win_write

static inline int ftruncate(int fd, __int64 length)
{
 int err = _chsize_s(fd, length);
 if (err) {
     errno = err;
     return -1;
 }
 return 0;
}

#define fdatasync fsync

static inline int
fsync (int fd)
{
  HANDLE h = (HANDLE) _get_osfhandle (fd);
  DWORD err;

  if (h == INVALID_HANDLE_VALUE)
    {
      errno = EBADF;
      return -1;
    }

  if (!FlushFileBuffers (h))
    {
      err = GetLastError ();
      switch (err)
        {
        case ERROR_INVALID_HANDLE:
          errno = EINVAL;
          break;

        default:
          errno = EIO;
        }
      return -1;
    }

  return 0;
}

/* Emulated in libvhd */

char *basename( char *path );
