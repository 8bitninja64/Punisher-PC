#ifndef PUNISHER_ASSET_OVERLAY_H
#define PUNISHER_ASSET_OVERLAY_H

#include <stddef.h>
#include <wchar.h>

/* Optional read-only asset overlay (see asset_overlay.c). */

/* The only guest file the overlay may replace. */
#define PUNISHER_OVERLAY_GUEST_PATH "\\Device\\CdRom0\\data\\tables.vpp"
#define PUNISHER_OVERLAY_FILE L"tables.vpp"
/* Default overlay location, relative to the working directory (project root). */
#define PUNISHER_OVERLAY_DEFAULT_DIR "private/uncensor_assets/overlay"

/* Resolves PUNISHER_ASSET_OVERLAY to a directory, or NULL for retail tables. */
const char *punisher_asset_overlay_choice(const char *value);

/* In-game toggle support: 1 once a redirect hook is installed; while set
 * inactive, tables.vpp opens read the retail archive (next level load). */
int punisher_asset_overlay_installed(void);
void punisher_asset_overlay_set_active(int active);

/* Pure mapping step, exposed for tests: when xbox_path is the allowlisted
 * guest path (ASCII case-insensitive), writes "<dir>\tables.vpp" to out and
 * returns 1; otherwise leaves out alone and returns 0. Returns -1 when the
 * result would not fit. */
int punisher_asset_overlay_map(const char *xbox_path, const wchar_t *dir,
                               wchar_t *out, size_t out_chars);
#ifndef _WIN32
/* POSIX form of the same mapping ("<dir>/tables.vpp", char paths). The wide
 * form above maps nothing on POSIX. */
int punisher_asset_overlay_map_posix(const char *xbox_path, const char *dir,
                                     char *out, size_t out_chars);
#endif

/* Reads PUNISHER_ASSET_OVERLAY once. Unset or empty: retail assets, nothing
 * installed. Otherwise it must be an existing directory holding tables.vpp,
 * or the process exits with code 92. Returns 1 when installed, 0 when not. */
int punisher_asset_overlay_install(void);

#endif
