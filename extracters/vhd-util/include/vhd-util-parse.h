#ifndef VHD_UTIL_PARSE_H
#define VHD_UTIL_PARSE_H
#include <stdint.h>
#include <errno.h>
#include <stdlib.h>
#include <limits.h>

/* Keep rounded capacities within the library's 32-bit sector address space. */
#define VHD_UTIL_MAX_MIB ((UINT64_C(1) << 21) - 2)
static inline int vhd_parse_uint(const char *text, uint64_t min,
                                 uint64_t max, uint64_t *value)
{
    const char *p;
    char *end;
    unsigned long long n;
    if (!text || !*text)
        return -EINVAL;
    for (p = text; *p; ++p)
        if (*p < '0' || *p > '9')
            return -EINVAL;
    errno = 0;
    n = strtoull(text, &end, 10);
    if (errno || *end || n < min || n > max)
        return -EINVAL;
    *value = (uint64_t)n;
    return 0;
}
#endif
