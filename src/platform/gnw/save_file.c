#include "save_file.h"

#include <stdio.h>
#include <string.h>

#ifndef SAVE_FILE_TEST
#include "main.h" /* wdog_refresh: a card can be slow in each of these steps */
#endif

#define MAGIC     0x5653524Fu /* ORSV */
#define PATH_SIZE 280
#define MAX_SIZE  0x10000u

typedef struct {
    uint32_t magic;
    uint32_t kind;
    uint32_t size;
    uint32_t hash;
} header_t;

static uint32_t hash_add(uint32_t h, const void *data, uint32_t size)
{
    const uint8_t *p = (const uint8_t *)data;

    while (size--)
        h = (h ^ *p++) * 16777619u;
    return h;
}

static uint32_t hash_start(uint32_t kind, uint32_t size)
{
    uint32_t h = hash_add(2166136261u, &kind, sizeof(kind));
    return hash_add(h, &size, sizeof(size));
}

static bool new_path(char *out, const char *path)
{
    int n = snprintf(out, PATH_SIZE, "%s.new", path);
    return n > 0 && n < PATH_SIZE;
}

static uint32_t check_one(const char *path, uint32_t kind)
{
    uint8_t buf[256];
    header_t h;
    uint32_t left, hash;
    bool ok = false;
    FILE *f;

    wdog_refresh();
    f = fopen(path, "rb");
    if (!f)
        return 0;

    if (fread(&h, 1, sizeof(h), f) == sizeof(h) && h.magic == MAGIC && h.kind == kind &&
        h.size > 0 && h.size <= MAX_SIZE) {
        hash = hash_start(h.kind, h.size);
        for (left = h.size; left > 0; ) {
            uint32_t n = left < sizeof(buf) ? left : (uint32_t)sizeof(buf);
            wdog_refresh();
            if (fread(buf, 1, n, f) != n)
                break;
            hash = hash_add(hash, buf, n);
            left -= n;
        }
        ok = (left == 0 && hash == h.hash);
    }
    fclose(f);
    return ok ? h.size : 0;
}

static bool write_one(const char *path, const header_t *h, const void *a, uint32_t a_size,
                      const void *b, uint32_t b_size)
{
    bool ok;
    FILE *f;

    wdog_refresh();
    f = fopen(path, "wb");
    if (!f)
        return false;
    wdog_refresh();
    ok = fwrite(h, 1, sizeof(*h), f) == sizeof(*h) &&
         fwrite(a, 1, a_size, f) == a_size &&
         (b_size == 0 || fwrite(b, 1, b_size, f) == b_size);
    wdog_refresh();
    if (fclose(f) != 0)
        ok = false;
    /* read it back, a full card does not always fail when it is written */
    return ok && check_one(path, h->kind) == h->size;
}

bool save_file_write(const char *path, uint32_t kind, const void *a, uint32_t a_size,
                     const void *b, uint32_t b_size)
{
    char tmp[PATH_SIZE];
    header_t h;

    if (!path || !new_path(tmp, path))
        return false;

    h.magic = MAGIC;
    h.kind = kind;
    h.size = a_size + b_size;
    h.hash = hash_add(hash_add(hash_start(kind, h.size), a, a_size), b, b_size);

    /* After a cut the only good copy can be the new one, it must stay until the
     * real file is right again. */
    if (check_one(path, kind) || !check_one(tmp, kind)) {
        if (!write_one(tmp, &h, a, a_size, b, b_size)) {
            remove(tmp);
            return false;
        }
    }

    if (write_one(path, &h, a, a_size, b, b_size)) {
        wdog_refresh();
        remove(tmp);
        wdog_refresh();
        return true;
    }

    /* A damaged file is skipped by the reader, an old one is not. */
    if (check_one(path, kind))
        remove(path);
    if (!check_one(path, kind) && check_one(tmp, kind) == h.size)
        return true;
    return false;
}

static const char *valid_path(const char *path, uint32_t kind, char *tmp, uint32_t *size)
{
    if (!path)
        return NULL;
    *size = check_one(path, kind);
    if (*size)
        return path;
    if (!new_path(tmp, path))
        return NULL;
    *size = check_one(tmp, kind);
    return *size ? tmp : NULL;
}

uint32_t save_file_check(const char *path, uint32_t kind)
{
    char tmp[PATH_SIZE];
    uint32_t size = 0;

    return valid_path(path, kind, tmp, &size) ? size : 0;
}

bool save_file_read(const char *path, uint32_t kind, void *a, uint32_t a_size,
                    void *b, uint32_t b_max)
{
    char tmp[PATH_SIZE];
    uint32_t size = 0;
    bool ok;
    FILE *f;
    const char *p = valid_path(path, kind, tmp, &size);

    if (!p || size < a_size || size - a_size > b_max)
        return false;

    wdog_refresh();
    f = fopen(p, "rb");
    if (!f)
        return false;
    size -= a_size;
    ok = fseek(f, (long)sizeof(header_t), SEEK_SET) == 0 &&
         fread(a, 1, a_size, f) == a_size &&
         (size == 0 || fread(b, 1, size, f) == size);
    fclose(f);
    return ok;
}
