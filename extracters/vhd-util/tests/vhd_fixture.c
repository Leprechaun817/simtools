/* Qualification fixture writer and independent Windows VHD metadata probe.
 * This executable is not installed or copied into the utility directory. */
#include <windows.h>
#include <virtdisk.h>
#include <stdio.h>
#include <stdlib.h>
#include <inttypes.h>
#include <errno.h>
#include "libvhd.h"
typedef char require_64bit_offsets[(sizeof(off_t) == 8) ? 1 : -1];
typedef char require_footer_layout[(sizeof(vhd_footer_t) == 512) ? 1 : -1];
typedef char require_header_layout[(sizeof(vhd_header_t) == 1024) ? 1 : -1];

static int library_contracts(const char *path)
{
    vhd_context_t disk;
    char *block = NULL;
    int err = vhd_open(&disk, path, VHD_OPEN_RDONLY);
    if (err) return 1;
    err = vhd_get_batmap(&disk);
    if (!err && vhd_write_batmap(&disk, &disk.batmap) >= 0)
        err = -EINVAL;
    vhd_close(&disk);
    if (err) return 1;
    err = vhd_open(&disk, path, VHD_OPEN_RDWR);
    if (err) return 1;
    err = vhd_read_block(&disk, 0, &block);
    if (!err) err = vhd_write_block(&disk, 0, block);
    if (!err && vhd_write_block(&disk, 0, block + 1) != -EINVAL)
        err = -EINVAL;
    _aligned_free(block);
    vhd_close(&disk);
    return err ? 1 : 0;
}

static int native_info(const char *path)
{
    VIRTUAL_STORAGE_TYPE storage = { VIRTUAL_STORAGE_TYPE_DEVICE_VHD,
        {0xec984aec, 0xa0f9, 0x47e9, {0x90,0x1f,0x71,0x41,0x5a,0x66,0x34,0x5b}} };
    OPEN_VIRTUAL_DISK_PARAMETERS params;
    GET_VIRTUAL_DISK_INFO info;
    HANDLE handle = INVALID_HANDLE_VALUE;
    WCHAR name[2048];
    ULONG size = sizeof(info);
    DWORD err;
    if (!MultiByteToWideChar(CP_ACP, 0, path, -1, name, 2048))
        return 1;
    memset(&params, 0, sizeof(params));
    params.Version = OPEN_VIRTUAL_DISK_VERSION_1;
    params.Version1.RWDepth = 0; /* Every store remains read-only. */
    err = OpenVirtualDisk(&storage, name, VIRTUAL_DISK_ACCESS_GET_INFO,
                         OPEN_VIRTUAL_DISK_FLAG_NONE, &params, &handle);
    if (err) {
        fprintf(stderr, "OpenVirtualDisk: %lu\n", (unsigned long)err);
        return 1;
    }
    memset(&info, 0, sizeof(info));
    info.Version = GET_VIRTUAL_DISK_INFO_SIZE;
    err = GetVirtualDiskInformation(handle, &size, &info, NULL);
    CloseHandle(handle);
    if (err) {
        fprintf(stderr, "GetVirtualDiskInformation: %lu\n", (unsigned long)err);
        return 1;
    }
    printf("native virtual-size=%" PRIu64 " sector=%lu\n",
           (uint64_t)info.Size.VirtualSize, (unsigned long)info.Size.SectorSize);
    return 0;
}

int main(int argc, char **argv)
{
    vhd_context_t disk;
    char *buf;
    uint64_t sector;
    unsigned long seed;
    size_t i;
    int err;
    if (argc == 3 && !strcmp(argv[1], "native-info"))
        return native_info(argv[2]);
    if (argc == 3 && !strcmp(argv[1], "contracts"))
        return library_contracts(argv[2]);
    if (argc != 5 || strcmp(argv[1], "write"))
        return 2;
    sector = strtoull(argv[3], NULL, 10);
    seed = strtoul(argv[4], NULL, 10);
    buf = _aligned_malloc(512, 512);
    if (!buf)
        return 1;
    for (i = 0; i < 512; ++i)
        buf[i] = (char)((i * 37 + seed) & 255);
    buf[9] = '\n'; buf[10] = '\r'; buf[11] = 26; buf[511] = 0;
    err = vhd_open(&disk, argv[2], VHD_OPEN_RDWR);
    if (!err) {
        err = vhd_io_write(&disk, buf, sector, 1);
        vhd_close(&disk);
    }
    _aligned_free(buf);
    if (err)
        fprintf(stderr, "fixture write failed: %d\n", err);
    return err ? 1 : 0;
}
