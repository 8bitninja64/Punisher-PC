/*
 * Optional restoration support: a read-only asset overlay.
 *
 * PUNISHER_ASSET_OVERLAY=<directory> makes the guest's
 * \Device\CdRom0\data\tables.vpp open <directory>\tables.vpp instead of the
 * extracted disc copy. Nothing else is redirected, the disc files are never
 * written, and the overlay archive is produced offline by
 * tools/uncensor_candidate (identity-checked VPP repack; only env_kills.tbl
 * differs). The launcher verifies the overlay's SHA-256 before it starts the
 * game; this file adds a second guard at the first redirect: the overlay must
 * have exactly the retail archive's size (the patched table keeps its byte
 * length), or the process exits with code 92 instead of running on an
 * unexpected file.
 *
 * Uses the framework's g_xbox_host_path_override hook
 * (patches/xboxrecomp/...-host-path-override.patch).
 */
#include "asset_overlay.h"

#include <stdio.h>
#include <sys/stat.h>

/* Uncensored is the default (user decision 2026-11-26):
 *   unset / empty -> the overlay scripts/setup_from_iso.py builds, when it
 *                    exists (else retail tables, logged)
 *   "0"           -> retail tables
 *   anything else -> that directory, checked strictly (exit 92 if wrong). */
/* Runtime switch for the in-game Uncensored toggle: while 0 the hook leaves
 * every path alone, so the next tables.vpp open (a level load) reads the
 * retail archive again. Only meaningful once installed. */
static volatile int s_overlay_active = 1;
static volatile int s_overlay_installed;
void punisher_asset_overlay_set_active(int active) { s_overlay_active = active != 0; }
int punisher_asset_overlay_installed(void) { return s_overlay_installed; }

const char *punisher_asset_overlay_choice(const char *value)
{
    struct stat st;
    if (value != NULL && value[0] == '0' && value[1] == '\0')
        return NULL;
    if (value != NULL && value[0] != '\0')
        return value;
    if (stat(PUNISHER_OVERLAY_DEFAULT_DIR "/tables.vpp", &st) == 0)
        return PUNISHER_OVERLAY_DEFAULT_DIR;
    fputs("[UNCENSOR] asset overlay: none built at " PUNISHER_OVERLAY_DEFAULT_DIR
          " (run scripts/setup_from_iso.py)\n", stderr);
    return NULL;
}

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

static int ascii_ieq(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        unsigned char x = (unsigned char)*a, y = (unsigned char)*b;
        if (x >= 'A' && x <= 'Z') x = (unsigned char)(x + 32);
        if (y >= 'A' && y <= 'Z') y = (unsigned char)(y + 32);
        if (x != y)
            return 0;
    }
    return *a == *b;
}

int punisher_asset_overlay_map(const char *xbox_path, const wchar_t *dir,
                               wchar_t *out, size_t out_chars)
{
    if (!xbox_path || !dir || !out || !ascii_ieq(xbox_path, PUNISHER_OVERLAY_GUEST_PATH))
        return 0;
    size_t need = wcslen(dir) + 1 + wcslen(PUNISHER_OVERLAY_FILE) + 1;
    if (need > out_chars)
        return -1;
    swprintf(out, out_chars, L"%ls\\%ls", dir, PUNISHER_OVERLAY_FILE);
    return 1;
}

extern void (*g_xbox_host_path_override)(const char *xbox_path,
                                         wchar_t *host_path, unsigned long host_path_chars);

static wchar_t s_dir[MAX_PATH];
static wchar_t s_file[MAX_PATH];
static LONG s_first = 1;

static int file_size(const wchar_t *path, LONGLONG *size)
{
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &a)
            || (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
        return 0;
    *size = ((LONGLONG)a.nFileSizeHigh << 32) | a.nFileSizeLow;
    return 1;
}

static void overlay_hook(const char *xbox_path, wchar_t *host_path, unsigned long chars)
{
    wchar_t mapped[MAX_PATH];
    if (!s_overlay_active)
        return;
    if (punisher_asset_overlay_map(xbox_path, s_dir, mapped, MAX_PATH) != 1)
        return;
    if (InterlockedExchange(&s_first, 0)) {
        LONGLONG retail = -1, overlay = -2;
        if (!file_size(host_path, &retail) || !file_size(mapped, &overlay) || retail != overlay) {
            fprintf(stderr, "[UNCENSOR] asset overlay: refused, %ls is %lld bytes, retail %ls is %lld\n",
                    mapped, overlay, host_path, retail);
            fflush(stderr);
            exit(92);
        }
        fprintf(stderr, "[UNCENSOR] asset overlay: %s -> %ls (%lld bytes)\n", xbox_path, mapped, overlay);
        fflush(stderr);
    }
    if (wcslen(mapped) + 1 > chars) {
        fprintf(stderr, "[UNCENSOR] asset overlay: refused, host path buffer too small\n");
        fflush(stderr);
        exit(92);
    }
    wcscpy_s(host_path, chars, mapped);
}

int punisher_asset_overlay_install(void)
{
    const char *value = punisher_asset_overlay_choice(getenv("PUNISHER_ASSET_OVERLAY"));
    if (value == NULL) {
        fputs("[UNCENSOR] asset overlay: retail assets\n", stderr);
        fflush(stderr);
        return 0;
    }
    int n = MultiByteToWideChar(CP_ACP, 0, value, -1, s_dir, MAX_PATH);
    size_t len = n > 0 ? wcslen(s_dir) : 0;
    while (len > 0 && (s_dir[len - 1] == L'\\' || s_dir[len - 1] == L'/'))
        s_dir[--len] = L'\0';
    LONGLONG size = 0;
    if (len == 0 || punisher_asset_overlay_map(PUNISHER_OVERLAY_GUEST_PATH, s_dir, s_file, MAX_PATH) != 1
            || !file_size(s_file, &size)) {
        fprintf(stderr, "[UNCENSOR] asset overlay: refused, no tables.vpp in PUNISHER_ASSET_OVERLAY=%s\n", value);
        fflush(stderr);
        exit(92);
    }
    g_xbox_host_path_override = overlay_hook;
    s_overlay_installed = 1;
    fprintf(stderr, "[UNCENSOR] asset overlay: installed %ls (%lld bytes)\n", s_file, size);
    fflush(stderr);
    return 1;
}

#else /* POSIX: same allowlist and guards, with char host paths. */
#include <stdint.h>
#include <sys/stat.h>

static int ascii_ieq(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        unsigned char x = (unsigned char)*a, y = (unsigned char)*b;
        if (x >= 'A' && x <= 'Z') x = (unsigned char)(x + 32);
        if (y >= 'A' && y <= 'Z') y = (unsigned char)(y + 32);
        if (x != y)
            return 0;
    }
    return *a == *b;
}

/* Wide-path mapping is the Windows form; on POSIX it maps nothing. */
int punisher_asset_overlay_map(const char *xbox_path, const wchar_t *dir,
                               wchar_t *out, size_t out_chars)
{
    (void)xbox_path; (void)dir; (void)out; (void)out_chars;
    return 0;
}

int punisher_asset_overlay_map_posix(const char *xbox_path, const char *dir, char *out, size_t out_chars)
{
    if (!xbox_path || !dir || !out || !ascii_ieq(xbox_path, PUNISHER_OVERLAY_GUEST_PATH))
        return 0;
    int n = snprintf(out, out_chars, "%s/tables.vpp", dir);
    return n > 0 && (size_t)n < out_chars ? 1 : -1;
}

extern void (*g_xbox_host_path_override)(const char *xbox_path,
                                         char *host_path, uint32_t host_path_chars);

static char s_dir[4096];
static int s_first = 1;

static int file_size(const char *path, long long *size)
{
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode))
        return 0;
    *size = (long long)st.st_size;
    return 1;
}

static void overlay_hook(const char *xbox_path, char *host_path, uint32_t chars)
{
    char mapped[4200];
    if (!s_overlay_active)
        return;
    if (punisher_asset_overlay_map_posix(xbox_path, s_dir, mapped, sizeof mapped) != 1)
        return;
    if (__atomic_exchange_n(&s_first, 0, __ATOMIC_ACQ_REL)) {
        long long retail = -1, overlay = -2;
        if (!file_size(host_path, &retail) || !file_size(mapped, &overlay) || retail != overlay) {
            fprintf(stderr, "[UNCENSOR] asset overlay: refused, %s is %lld bytes, retail %s is %lld\n",
                    mapped, overlay, host_path, retail);
            fflush(stderr);
            exit(92);
        }
        fprintf(stderr, "[UNCENSOR] asset overlay: %s -> %s (%lld bytes)\n", xbox_path, mapped, overlay);
        fflush(stderr);
    }
    if (strlen(mapped) + 1 > chars) {
        fprintf(stderr, "[UNCENSOR] asset overlay: refused, host path buffer too small\n");
        fflush(stderr);
        exit(92);
    }
    memcpy(host_path, mapped, strlen(mapped) + 1);
}

int punisher_asset_overlay_install(void)
{
    const char *value = punisher_asset_overlay_choice(getenv("PUNISHER_ASSET_OVERLAY"));
    if (value == NULL) {
        fputs("[UNCENSOR] asset overlay: retail assets\n", stderr);
        fflush(stderr);
        return 0;
    }
    size_t len = strlen(value);
    while (len > 1 && value[len - 1] == '/')
        len--;
    char file[4200];
    long long size = 0;
    if (len == 0 || len >= sizeof s_dir) {
        fprintf(stderr, "[UNCENSOR] asset overlay: refused, bad PUNISHER_ASSET_OVERLAY=%s\n", value);
        exit(92);
    }
    memcpy(s_dir, value, len);
    s_dir[len] = '\0';
    if (punisher_asset_overlay_map_posix(PUNISHER_OVERLAY_GUEST_PATH, s_dir, file, sizeof file) != 1 || !file_size(file, &size)) {
        fprintf(stderr, "[UNCENSOR] asset overlay: refused, no tables.vpp in PUNISHER_ASSET_OVERLAY=%s\n", value);
        fflush(stderr);
        exit(92);
    }
    g_xbox_host_path_override = overlay_hook;
    s_overlay_installed = 1;
    fprintf(stderr, "[UNCENSOR] asset overlay: installed %s (%lld bytes)\n", file, size);
    fflush(stderr);
    return 1;
}

#endif
