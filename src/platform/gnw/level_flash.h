#pragma once

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * One place in the external flash for the current level.
 *
 * The flash cache of the firmware never reuses the space of a file handed out
 * since boot, so a long game runs out of flash: with 16 MB level 5 does not
 * load. Here every level is written over the previous one. The last level
 * stays there for the next launch.
 *
 * work: scratch memory, at least 4 KB, 32 bytes aligned.
 * Returns NULL if the firmware is too old, there is no room or the file can not
 * be read: use the cache of the firmware then.
 */
const uint8_t *level_flash_load(const char *path, uint32_t *size_out,
                                uint8_t *work, uint32_t work_size);

#ifdef __cplusplus
}
#endif
