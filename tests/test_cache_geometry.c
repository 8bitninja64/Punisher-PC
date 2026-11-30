#include <stdio.h>
#include <string.h>
#include "cache_geometry.h"

static int check(const char *path, uint32_t flags, uint32_t expected) {
    uint32_t got = recomp_cache_volume_sectors(path, strlen(path), flags);
    if (got == expected) return 0;
    fprintf(stderr, "cache geometry mismatch: %s flags=%08X got=%u expected=%u\n",
            path, flags, got, expected);
    return 1;
}
int main(void) {
    int failures = 0;
    failures += check("\\Device\\Harddisk0\\Partition5\\", 0x80000005u, 128);
    failures += check("\\device\\harddisk0\\partition3", 0, 32);
    failures += check("\\Device\\Harddisk0\\Partition4", 0x40000000u, 64);
    failures += check("\\??\\\\Device\\Harddisk0\\Partition5", 0xC0000000u, 256);
    failures += check("\\Device\\Harddisk0\\Partition1\\", 0x80000005u, 0);
    failures += check("\\Device\\Harddisk0\\Partition50", 0x80000005u, 0);
    failures += check("\\Device\\Harddisk0\\Partition5\\data", 0x80000005u, 0);
    failures += check("\\Device\\CdRom0", 0x80000005u, 0);
    return failures != 0;
}
