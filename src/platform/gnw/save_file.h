#ifndef SAVE_FILE_H
#define SAVE_FILE_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Small files that survive a power cut while they are written: the data goes to
 * "<path>.new" first, and the real file is only touched once that copy has been
 * read back and is right. Every file has its size and a checksum.
 *
 * The data is two blocks, b can be NULL.
 */
bool save_file_write(const char *path, uint32_t kind, const void *a, uint32_t a_size,
                     const void *b, uint32_t b_size);

/* Size of the data, 0 if there is no valid file of this kind. */
uint32_t save_file_check(const char *path, uint32_t kind);

/* a_size is exact, the rest of the file goes to b. Nothing is written to a and b
 * if the file is not valid or does not fit. */
bool save_file_read(const char *path, uint32_t kind, void *a, uint32_t a_size,
                    void *b, uint32_t b_max);

#ifdef __cplusplus
}
#endif

#endif
