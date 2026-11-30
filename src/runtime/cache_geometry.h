/* Utility-volume geometry, derived from XBE initialization flags.
 * This describes guest cache volumes; it performs no host disk operations.
 */
#ifndef RECOMP_CACHE_GEOMETRY_H
#define RECOMP_CACHE_GEOMETRY_H
#include <stddef.h>
#include <stdint.h>

static int recomp_ascii_equal(char a, char b) {
    if (a >= 'A' && a <= 'Z') a = (char)(a + 'a' - 'A');
    if (b >= 'A' && b <= 'Z') b = (char)(b + 'a' - 'A');
    return a == b;
}

/* Only an exact cache-volume device name (optional trailing slash) qualifies.
 * An ordinary file beneath that volume must not become a volume handle.
 */
static uint32_t recomp_cache_volume_sectors(const char *path, size_t length,
                                           uint32_t init_flags) {
    static const char prefix[] = "\\Device\\Harddisk0\\Partition";
    size_t i, prefix_length = sizeof(prefix) - 1;
    if (!path) return 0;
    if (length >= 4 && path[0] == '\\' && path[1] == '?' &&
        path[2] == '?' && path[3] == '\\') {
        path += 4;
        length -= 4;
    }
    if (length != prefix_length + 1 && length != prefix_length + 2) return 0;
    for (i = 0; i < prefix_length; ++i)
        if (!recomp_ascii_equal(path[i], prefix[i])) return 0;
    if (path[i] < '3' || path[i] > '5') return 0;
    if (length == prefix_length + 2 && path[i+1] != '\\') return 0;
    return 32u << (init_flags >> 30); /* 512-byte sectors: 16/32/64/128 KiB */
}
#endif
