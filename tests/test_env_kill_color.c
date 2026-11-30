#include "../src/patches/uncensored/env_kill_color.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

int main(void)
{
    const size_t size = PUNISHER_ENV_KILL_BW_VA + 16;
    uint8_t *mem = calloc(1, size);
    if (!mem) return 2;

    CHECK(punisher_env_kill_color_mode(NULL) == PUNISHER_ENV_KILL_COLOR);
    CHECK(punisher_env_kill_color_mode("") == PUNISHER_ENV_KILL_COLOR);
    CHECK(punisher_env_kill_color_mode("0") == PUNISHER_ENV_KILL_RETAIL);
    CHECK(punisher_env_kill_color_mode("1") == PUNISHER_ENV_KILL_COLOR);
    CHECK(punisher_env_kill_color_mode("yes") == PUNISHER_ENV_KILL_INVALID);
    CHECK(punisher_env_kill_color_mode("10") == PUNISHER_ENV_KILL_INVALID);

    /* Retail mode never writes, even when the byte is the retail value. */
    mem[PUNISHER_ENV_KILL_BW_VA] = 1;
    CHECK(punisher_env_kill_color_patch(mem, size, PUNISHER_ENV_KILL_RETAIL) == PUNISHER_PATCH_SKIPPED);
    CHECK(mem[PUNISHER_ENV_KILL_BW_VA] == 1);

    /* Colour mode writes exactly one byte. */
    uint8_t *before = malloc(size);
    memcpy(before, mem, size);
    CHECK(punisher_env_kill_color_patch(mem, size, PUNISHER_ENV_KILL_COLOR) == PUNISHER_PATCH_APPLIED);
    CHECK(mem[PUNISHER_ENV_KILL_BW_VA] == 0);
    before[PUNISHER_ENV_KILL_BW_VA] = 0;
    CHECK(memcmp(before, mem, size) == 0);

    /* Second application (byte already 0) and foreign values are refused. */
    CHECK(punisher_env_kill_color_patch(mem, size, PUNISHER_ENV_KILL_COLOR) == PUNISHER_PATCH_UNEXPECTED);
    mem[PUNISHER_ENV_KILL_BW_VA] = 0x7f;
    CHECK(punisher_env_kill_color_patch(mem, size, PUNISHER_ENV_KILL_COLOR) == PUNISHER_PATCH_UNEXPECTED);
    CHECK(mem[PUNISHER_ENV_KILL_BW_VA] == 0x7f);

    /* Unmapped / short mappings and bad modes. */
    mem[PUNISHER_ENV_KILL_BW_VA] = 1;
    CHECK(punisher_env_kill_color_patch(NULL, size, PUNISHER_ENV_KILL_COLOR) == PUNISHER_PATCH_UNMAPPED);
    CHECK(punisher_env_kill_color_patch(mem, PUNISHER_ENV_KILL_BW_VA, PUNISHER_ENV_KILL_COLOR) == PUNISHER_PATCH_UNMAPPED);
    CHECK(punisher_env_kill_color_patch(mem, size, PUNISHER_ENV_KILL_INVALID) == PUNISHER_PATCH_BAD_MODE);
    CHECK(mem[PUNISHER_ENV_KILL_BW_VA] == 1);

    free(before);
    free(mem);
    if (failures) { fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    puts("env_kill_color: all checks passed");
    return 0;
}
