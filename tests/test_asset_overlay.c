/* Offline checks for the asset overlay's path mapping. */
#include "../src/patches/uncensored/asset_overlay.h"

#include <stdio.h>
#include <string.h>
#include <wchar.h>

static int failures, checks;

static void check(int ok, const char *what)
{
    checks++;
    if (!ok) {
        failures++;
        printf("FAIL %s\n", what);
    }
}

#ifdef _WIN32
/* The hook symbol normally lives in the framework's kernel_path.c. */
void (*g_xbox_host_path_override)(const char *, wchar_t *, unsigned long);

int main(void)
{
    wchar_t out[64];
    wcscpy(out, L"untouched");
    check(punisher_asset_overlay_map("\\Device\\CdRom0\\data\\tables.vpp", L"C:\\ov", out, 64) == 1
          && wcscmp(out, L"C:\\ov\\tables.vpp") == 0, "exact path maps");
    check(punisher_asset_overlay_map("\\DEVICE\\cdrom0\\DATA\\TABLES.VPP", L"C:\\ov", out, 64) == 1,
          "ASCII case-insensitive");
    wcscpy(out, L"untouched");
    check(punisher_asset_overlay_map("\\Device\\CdRom0\\data\\shaders.vpp", L"C:\\ov", out, 64) == 0
          && wcscmp(out, L"untouched") == 0, "other archive not redirected");
    check(punisher_asset_overlay_map("\\Device\\CdRom0\\data\\tables.vpp.bak", L"C:\\ov", out, 64) == 0,
          "suffix not redirected");
    check(punisher_asset_overlay_map("\\Device\\CdRom0\\data\\tables.vp", L"C:\\ov", out, 64) == 0,
          "prefix not redirected");
    check(punisher_asset_overlay_map("\\Device\\Harddisk0\\Partition5\\mini.vpp", L"C:\\ov", out, 64) == 0,
          "cache partition not redirected");
    check(punisher_asset_overlay_map("\\Device\\CdRom0\\data\\tables.vpp", L"C:\\ov", out, 10) == -1,
          "too small buffer refused");
    check(punisher_asset_overlay_map(NULL, L"C:\\ov", out, 64) == 0, "null path");
    check(punisher_asset_overlay_map("\\Device\\CdRom0\\data\\tables.vpp", NULL, out, 64) == 0, "null dir");
    check(punisher_asset_overlay_choice("0") == NULL, "0 selects retail tables");
    check(punisher_asset_overlay_choice("C:\\x") != NULL, "explicit directory kept");
    printf("%d/%d checks passed\n", checks - failures, checks);
    return failures != 0;
}
#else
#include <stdint.h>
/* The hook symbol normally lives in the framework's kernel_path.c. */
void (*g_xbox_host_path_override)(const char *, char *, uint32_t);

/* POSIX: the same cases through the char mapping ("<dir>/tables.vpp"). */
int main(void)
{
    char out[64];
    strcpy(out, "untouched");
    check(punisher_asset_overlay_map_posix("\\Device\\CdRom0\\data\\tables.vpp", "/ov", out, 64) == 1
          && strcmp(out, "/ov/tables.vpp") == 0, "exact path maps");
    check(punisher_asset_overlay_map_posix("\\DEVICE\\cdrom0\\DATA\\TABLES.VPP", "/ov", out, 64) == 1,
          "ASCII case-insensitive");
    strcpy(out, "untouched");
    check(punisher_asset_overlay_map_posix("\\Device\\CdRom0\\data\\shaders.vpp", "/ov", out, 64) == 0
          && strcmp(out, "untouched") == 0, "other archive not redirected");
    check(punisher_asset_overlay_map_posix("\\Device\\CdRom0\\data\\tables.vpp.bak", "/ov", out, 64) == 0,
          "suffix not redirected");
    check(punisher_asset_overlay_map_posix("\\Device\\CdRom0\\data\\tables.vp", "/ov", out, 64) == 0,
          "prefix not redirected");
    check(punisher_asset_overlay_map_posix("\\Device\\Harddisk0\\Partition5\\mini.vpp", "/ov", out, 64) == 0,
          "cache partition not redirected");
    check(punisher_asset_overlay_map_posix("\\Device\\CdRom0\\data\\tables.vpp", "/ov", out, 10) == -1,
          "too small buffer refused");
    check(punisher_asset_overlay_map_posix(NULL, "/ov", out, 64) == 0, "null path");
    check(punisher_asset_overlay_map_posix("\\Device\\CdRom0\\data\\tables.vpp", NULL, out, 64) == 0, "null dir");
    check(punisher_asset_overlay_choice("0") == NULL, "0 selects retail tables");
    check(punisher_asset_overlay_choice("/x") != NULL, "explicit directory kept");
    printf("%d/%d checks passed\n", checks - failures, checks);
    return failures != 0;
}
#endif
