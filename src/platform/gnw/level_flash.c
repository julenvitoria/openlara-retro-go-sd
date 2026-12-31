#include "level_flash.h"

#include <stdio.h>
#include <string.h>

#ifdef LEVEL_FLASH_TEST
#include "level_flash_test.h"
#else
#include "main.h"
#include "gw_lcd.h"
#include "rg_storage.h"
#include "gw_core_bridge.h"
#include "gw_firmware_abi.h"

#define FLASH_BASE_ADDR 0x90000000u
#define INVALIDATE(p, n) SCB_InvalidateDCache_by_Addr((void *)(p), (int32_t)(((n) + 31u) & ~31u))
#endif

#define SLOT_KEY    "openlara/level"
#define SLOT_ALIGN  0x40000u  /* biggest erase block of the known chips */
#define SLOT_SIZE   (13u * SLOT_ALIGN) /* the biggest level has 3.2 MB */
#define DATA_OFFSET 4096u
#define CHECK_SIZE  0x10000u  /* between two refreshes of the watchdog */
#define SLOT_MAGIC  0x31564C4Fu /* "OLV1" */

/* Written after the data: a level cut by a power off has no header. */
typedef struct {
    uint32_t magic;
    uint32_t path_hash;
    uint32_t size;
    uint32_t mtime;
    uint32_t data_hash;
    uint32_t reserved[3];
} SlotHeader;

/* Same layout as flash_stream_t of the firmware (gw_flash_alloc.h), it belongs
 * to the caller. */
typedef struct {
    uint32_t key_crc;
    uint32_t flash_address;
    uint32_t prog_addr;
    uint32_t erase_addr;
    uint32_t erase_left;
    uint32_t total;
    uint32_t done;
    uint32_t erase_size_total;
    bool     active;
} FlashStream;

/* Slots added to the firmware table after the ones of our SDK (v2.0.0). */
typedef struct {
    gw_firmware_abi_t base;
    const uint8_t *(*lookup_data_in_flash)(const char *key, uint32_t *size_out);
    const uint8_t *(*store_data_in_flash)(const char *key, const uint8_t *data, uint32_t size);
    void           (*store_data_set_progress_cb)(void (*cb)(uint32_t done, uint32_t total));
    bool           (*store_data_begin)(void *st, const char *key, uint32_t total_size);
    bool           (*store_data_append)(void *st, const uint8_t *buf, uint32_t len);
    const uint8_t *(*store_data_finish)(void *st);
    void           (*store_data_abort)(void *st);
    int            (*lcd_get_mode)(void);
    void           (*draw_progress_bar)(const char *header, uint8_t progress);
} FirmwareAbi;

static const uint8_t *s_slot;

static const FirmwareAbi *get_abi(void)
{
    const FirmwareAbi *abi = (const FirmwareAbi *)gw_firmware_abi();

    if (abi->base.size < sizeof(FirmwareAbi))
        return NULL;
    if (!abi->lookup_data_in_flash || !abi->store_data_begin || !abi->store_data_append ||
        !abi->store_data_finish || !abi->draw_progress_bar)
        return NULL;
    return abi;
}

/* FNV-1a by words: fast enough to check the whole level. */
static uint32_t hash_data(uint32_t h, const uint8_t *data, uint32_t size)
{
    uint32_t v;

    for (; size >= 4; size -= 4, data += 4) {
        memcpy(&v, data, 4);
        h = (h ^ v) * 16777619u;
    }
    if (size) {
        v = 0;
        memcpy(&v, data, size);
        h = (h ^ v) * 16777619u;
    }
    return h;
}

static bool slot_is(const SlotHeader *want)
{
    SlotHeader h;

    /* the firmware does not touch the data cache when it writes */
    INVALIDATE(s_slot, sizeof(h));
    memcpy(&h, s_slot, sizeof(h));
    if (h.magic != want->magic || h.path_hash != want->path_hash ||
        h.size != want->size || h.mtime != want->mtime)
        return false;
    INVALIDATE(s_slot + DATA_OFFSET, h.size);

    /* reading 3 MB of flash can take most of the time of the watchdog */
    uint32_t hash = 2166136261u;
    for (uint32_t done = 0; done < h.size; done += CHECK_SIZE) {
        uint32_t len = h.size - done;
        wdog_refresh();
        hash = hash_data(hash, s_slot + DATA_OFFSET + done, len < CHECK_SIZE ? len : CHECK_SIZE);
    }
    wdog_refresh();
    return hash == h.data_hash;
}

static bool get_slot(const FirmwareAbi *abi)
{
    FlashStream st;
    uint32_t size = 0;

    if (s_slot)
        return true;

    s_slot = abi->lookup_data_in_flash(SLOT_KEY, &size);
    if (s_slot && size == SLOT_SIZE)
        return true;
    s_slot = NULL;

    if (!abi->store_data_begin(&st, SLOT_KEY, SLOT_SIZE))
        return false;
    st.done = st.total; /* only take the place, there is nothing to write yet */
    s_slot = abi->store_data_finish(&st);
    return s_slot != NULL;
}

static void stream_open(FlashStream *st, uint32_t offset, uint32_t erase_size)
{
    uint32_t slot = (uint32_t)(uintptr_t)s_slot;

    memset(st, 0, sizeof(*st));
    st->flash_address = slot;
    st->erase_addr = slot - FLASH_BASE_ADDR;
    st->prog_addr = st->erase_addr + offset;
    st->erase_left = erase_size;
    st->total = st->erase_size_total = SLOT_SIZE;
    st->active = true;
}

static void show_progress(const FirmwareAbi *abi, uint32_t done, uint32_t total)
{
    lcd_sleep_while_swap_pending();
    abi->draw_progress_bar("Loading level", (uint8_t)(done / (total / 100u + 1u)));
    lcd_sync();
    lcd_swap();
}

static bool write_level(const FirmwareAbi *abi, const char *path, SlotHeader *h,
                        uint8_t *work, uint32_t work_size)
{
    FlashStream st;
    uint32_t done = 0;
    uint32_t chunks = 0;
    FILE *f = fopen(path, "rb");

    if (!f)
        return false;

    h->data_hash = 2166136261u;
    /* the first append erases the old header before anything else */
    stream_open(&st, DATA_OFFSET, (DATA_OFFSET + h->size + SLOT_ALIGN - 1u) & ~(SLOT_ALIGN - 1u));

    while (done < h->size) {
        uint32_t len = h->size - done;
        if (len > work_size)
            len = work_size;

        if ((chunks++ & 7u) == 0)
            show_progress(abi, done, h->size);

        if (fread(work, 1, len, f) != len || !abi->store_data_append(&st, work, len)) {
            fclose(f);
            return false;
        }
        h->data_hash = hash_data(h->data_hash, work, len);
        done += len;
        wdog_refresh();
    }
    fclose(f);

    stream_open(&st, 0, 0);
    memcpy(work, h, sizeof(*h));
    return abi->store_data_append(&st, work, sizeof(*h));
}

const uint8_t *level_flash_load(const char *path, uint32_t *size_out,
                                uint8_t *work, uint32_t work_size)
{
    const FirmwareAbi *abi = get_abi();
    SlotHeader h;
    rg_stat_t st;

    work_size &= ~4095u;
    if (work_size > 16384u)
        work_size = 16384u;
    if (!abi || !work_size)
        return NULL;

    st = rg_storage_stat(path);
    if (!st.exists || st.size == 0 || st.size > SLOT_SIZE - DATA_OFFSET)
        return NULL;

    if (!get_slot(abi))
        return NULL;

    memset(&h, 0, sizeof(h));
    h.magic = SLOT_MAGIC;
    h.path_hash = hash_data(2166136261u, (const uint8_t *)path, (uint32_t)strlen(path));
    h.size = (uint32_t)st.size;
    h.mtime = (uint32_t)st.mtime;

    if (!slot_is(&h)) {
        /* the check after writing catches a bad read of the card */
        if ((!write_level(abi, path, &h, work, work_size) || !slot_is(&h)) &&
            (!write_level(abi, path, &h, work, work_size) || !slot_is(&h))) {
            printf("openlara: %s: level write failed\n", path);
            return NULL;
        }
    }

    *size_out = h.size;
    return s_slot + DATA_OFFSET;
}
