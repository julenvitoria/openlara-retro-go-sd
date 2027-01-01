#include "gnw_internal.h"

extern "C" {
#include <stdio.h>
#include <string.h>
#ifdef HOST_BUILD
#include <stdlib.h>
#endif
#include "save_file.h"
#include "gw_malloc.h"
#include "rom_manager.h"
#include "odroid_system.h"
#include "odroid_overlay.h"
#ifdef HOST_BUILD
#include "host_compat.h"
#else
#include "gw_core_bridge.h"
#include "video_scratch.h"
#include "level_flash.h"
#endif
}

#include "ol/common.h"

static bool s_game_ready;
static uint8_t *s_level_blob;
static uint32_t s_level_blob_size;
static LevelID s_level_blob_id = LVL_MAX;
static uint8_t *s_title_scr;
static uint16_t s_palette_rgb555[256];
static uint32_t s_tick_ms;
bool gnw_skip_fmv; /* once */
LevelID gnw_loading_id = LVL_MAX; /* a video is played before it */

extern "C" bool gnw_game_ready(void)
{
    return s_game_ready;
}

extern "C" void gnw_set_game_ready(bool ready)
{
    s_game_ready = ready;
}

int32 fps;

void osSetPalette(const uint16 *palette)
{
    memcpy(s_palette_rgb555, palette, sizeof(s_palette_rgb555));
    gnw_set_palette_rgb555(s_palette_rgb555);
}

int32 osGetSystemTimeMS()
{
    return (int32)s_tick_ms;
}

void gnw_os_tick(uint32_t delta_ms)
{
    s_tick_ms += delta_ms;
}

void osJoyVibrate(int32 index, int32 L, int32 R)
{
    (void)index;
    (void)L;
    (void)R;
}

static void forget_level_blob(void)
{
#ifdef HOST_BUILD
    if (s_level_blob)
        free(s_level_blob);
#endif
    /* Flash cache owns the PKD bytes — drop our pointer only. */
    s_level_blob = NULL;
    s_level_blob_size = 0;
    s_level_blob_id = LVL_MAX;
}

#ifdef HOST_BUILD
extern "C" const char *host_get_data_dir(void);

static const char *const k_host_asset_dirs[] = {
    ".",
    "./data",
    "./openlara",
    "./openlara/data",
    NULL
};
#endif

static const char *const k_asset_dirs[] = {
    "/homebrews/openlara",
    "/homebrews/openlara/fmv",
    "/homebrews/openlara/data",
    "/roms/homebrew/openlara",
    "/roms/homebrew/openlara/fmv",
    "/roms/homebrew/openlara/data",
    NULL
};

static bool path_exists(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return false;
    fclose(f);
    return true;
}

extern "C" bool gnw_foreach_asset_path(const char *name, const char *ext,
                                       bool (*fn)(const char *path, void *ctx),
                                       void *ctx)
{
    char path[160];
    int i;
    const char *slash;
    size_t dir_len;

#ifdef HOST_BUILD
    const char *root = host_get_data_dir();

    if (root && root[0]) {
        snprintf(path, sizeof(path), "%s/%s.%s", root, name, ext);
        if (fn(path, ctx))
            return true;
        snprintf(path, sizeof(path), "%s/data/%s.%s", root, name, ext);
        if (fn(path, ctx))
            return true;
    }
    for (i = 0; k_host_asset_dirs[i]; i++) {
        snprintf(path, sizeof(path), "%s/%s.%s", k_host_asset_dirs[i], name, ext);
        if (fn(path, ctx))
            return true;
    }
#endif

    for (i = 0; k_asset_dirs[i]; i++) {
        snprintf(path, sizeof(path), "%s/%s.%s", k_asset_dirs[i], name, ext);
        if (fn(path, ctx))
            return true;
    }

    if (ACTIVE_FILE && ACTIVE_FILE->path[0]) {
        slash = strrchr(ACTIVE_FILE->path, '/');
        dir_len = slash ? (size_t)(slash - ACTIVE_FILE->path) : 0;
        if (dir_len > 0 && dir_len < sizeof(path) - 40) {
            memcpy(path, ACTIVE_FILE->path, dir_len);
            snprintf(path + dir_len, sizeof(path) - dir_len, "/%s.%s", name, ext);
            if (fn(path, ctx))
                return true;
            snprintf(path + dir_len, sizeof(path) - dir_len, "/openlara/%s.%s", name, ext);
            if (fn(path, ctx))
                return true;
            snprintf(path + dir_len, sizeof(path) - dir_len, "/data/%s.%s", name, ext);
            if (fn(path, ctx))
                return true;
        }
    }
    return false;
}

static bool probe_path_cb(const char *path, void *ctx)
{
    (void)ctx;
    return path_exists(path);
}

bool gnw_pkd_exists(const char *name)
{
    return gnw_foreach_asset_path(name, "PKD", probe_path_cb, NULL);
}

struct flash_load_ctx {
    uint8_t *buf;
    uint32_t size;
};

static bool flash_load_cb(const char *path, void *vctx)
{
    flash_load_ctx *ctx = (flash_load_ctx *)vctx;
    uint32_t size = 0;
    uint8_t *buf;

    wdog_refresh();
    buf = odroid_overlay_cache_file_in_flash(path, &size, false);
    wdog_refresh();
    if (!buf || size == 0)
        return false;

#ifndef HOST_BUILD
    /* The firmware programs the flash behind the data cache: lines read from
     * this address before the write are stale (a level with the header of
     * another file crashes). The flash is read only, nothing can be lost. */
    SCB_InvalidateDCache_by_Addr((void *)buf, (int32_t)((size + 31u) & ~31u));
#endif

    printf("openlara: %s → flash @ %p (%lu)\n", path, (void *)buf, (unsigned long)size);
    ctx->buf = buf;
    ctx->size = size;
    return true;
}

static uint32_t s_scr_size;

/* The pictures (.SCR) are always of this size, the middle of it is what is seen. */
#define SCR_WIDTH   240
#define SCR_HEIGHT  160
#define SCR_SIZE    (SCR_WIDTH * SCR_HEIGHT)

/*
 * TITLE.SCR (MODE4 framebuffer, 38 KiB) lives in the memory of the videos: none
 * is played in the title. It is read again from the SD card after a video.
 */
#ifdef HOST_BUILD
static uint8_t host_scr[80 * 1024]; /* as g_scratch */
#endif

static bool title_scr_load_cb(const char *path, void *vctx)
{
    const uint32_t size = s_scr_size;
    uint8_t *ram = (uint8_t *)vctx;
    FILE *f = fopen(path, "rb");
    bool ok;

    if (!f)
        return false;
    wdog_refresh();
    ok = true;
    for (uint32_t done = 0; ok && done < size; done += 4096u) {
        uint32_t len = size - done < 4096u ? size - done : 4096u;
        ok = fread(ram + done, 1, len, f) == len;
        wdog_refresh();
    }
    fclose(f);
    return ok;
}

#ifndef HOST_BUILD
extern Nav::Cell navCells[MAX_NAV_CELLS];

static bool level_slot_cb(const char *path, void *vctx)
{
    flash_load_ctx *ctx = (flash_load_ctx *)vctx;

    if (!path_exists(path))
        return false;

    /* The cells of the enemies are free between two levels. */
    uint8_t *work = (uint8_t *)(((uintptr_t)navCells + 31u) & ~(uintptr_t)31u);
    ctx->buf = (uint8_t *)level_flash_load(path, &ctx->size, work, sizeof(navCells) - 32u);
    return ctx->buf != NULL;
}
#endif

static bool load_named_pkd(const char *name, uint8_t **out, uint32_t *out_size)
{
    flash_load_ctx ctx = { NULL, 0 };

    /* DMA keeps playing the last filled halves during the flash write. */
    gnw_audio_silence_for_load();

#ifndef HOST_BUILD
    if (gnw_foreach_asset_path(name, "PKD", level_slot_cb, &ctx)) {
        *out = ctx.buf;
        *out_size = ctx.size;
        return true;
    }
#endif

    if (!gnw_foreach_asset_path(name, "PKD", flash_load_cb, &ctx)) {
        printf("openlara: missing %s.PKD (flash; tried /homebrews/openlara/)\n", name);
        return false;
    }
    *out = ctx.buf;
    *out_size = ctx.size;
    return true;
}

/* [head] bytes before the pixels, for the palette. */
static bool load_scr(const char *name, uint8_t *ram, uint32_t head)
{
    s_scr_size = head + SCR_SIZE;
#ifdef GNW_HIRES
    /* from the end of the memory to the start, the lines are never written over one not used */
    uint8_t *src = ram + 80 * 1024 - s_scr_size;

    if (!gnw_foreach_asset_path(name, "SCR", title_scr_load_cb, src))
        return false;
    memmove(ram, src, head);
    src += head;
    ram += head;
    for (int y = 0; y < FRAME_HEIGHT; y++) {
        const uint8_t *line = src + y * SCR_HEIGHT / FRAME_HEIGHT * SCR_WIDTH + 13;
        for (int x = 0; x < FRAME_WIDTH; x++)
            *ram++ = line[x * SCR_HEIGHT / FRAME_HEIGHT];
    }
    return true;
#else
    return gnw_foreach_asset_path(name, "SCR", title_scr_load_cb, ram);
#endif
}

#ifdef GNW_HIRES
/* The image under the inventory, no video is played with it open. */
void *osGetBackground()
{
    s_title_scr = NULL;
#ifdef HOST_BUILD
    return host_scr;
#else
    return video_scratch_acquire() ? g_scratch : NULL;
#endif
}
#endif

const void *osLoadScreen(LevelID id)
{
    uint8_t *ram;
    (void)id;

    if (s_title_scr)
        return s_title_scr;

#ifdef HOST_BUILD
    ram = host_scr;
#else
    ram = video_scratch_acquire() ? g_scratch : NULL;
#endif
    if (ram && load_scr("TITLE", ram, 0))
        s_title_scr = ram;
    else
        printf("openlara: missing TITLE.SCR — title bg will be noise\n");
    return s_title_scr;
}

/* A picture of the credits, in the same memory: 256 colours (RGB555) and the pixels. */
const void *osLoadPicture(const char *name)
{
    uint8_t *ram;

    s_title_scr = NULL;
#ifdef HOST_BUILD
    ram = host_scr;
#else
    ram = video_scratch_acquire() ? g_scratch : NULL;
#endif
    return ram && load_scr(name, ram, 512) ? ram : NULL;
}

const void *osLoadLevel(LevelID id)
{
    const char *name;
    uint8_t *buf = NULL;
    uint32_t size = 0;

    if (id < 0 || id >= LVL_MAX)
        return NULL;

    bool skip_fmv = gnw_skip_fmv;
    gnw_skip_fmv = false;

    if (s_level_blob && s_level_blob_id == id)
        return s_level_blob;

    name = (const char *)gLevelInfo[id].data;
    if (!name || !name[0])
        return NULL;

    s_title_scr = NULL; /* a video overwrites it */
    gnw_loading_id = id;
    gnw_play_fmv_for_level((int)id, skip_fmv);
    gnw_loading_id = LVL_MAX;

    forget_level_blob();
    if (!load_named_pkd(name, &buf, &size))
        return NULL;

    s_level_blob = buf;
    s_level_blob_size = size;
    s_level_blob_id = id;
    (void)s_level_blob_size;
    wdog_refresh();
    return s_level_blob;
}

/* The recorded demo of a level, LEVEL2.DEM: it was inside the original file of the level. */
struct demo_load_ctx {
    void *data;
    size_t max;
    size_t size;
};

static bool demo_load_cb(const char *path, void *vctx)
{
    demo_load_ctx *ctx = (demo_load_ctx *)vctx;
    FILE *f = fopen(path, "rb");

    if (!f)
        return false;
    wdog_refresh();
    ctx->size = fread(ctx->data, 1, ctx->max, f);
    fclose(f);
    return true;
}

int32 osLoadDemo(LevelID id, void *data, int32 maxSize)
{
    demo_load_ctx ctx = { data, (size_t)maxSize, 0 };
    const char *name = (const char *)gLevelInfo[id].data;

    if (!name || !gnw_pkd_exists(name) ||
        !gnw_foreach_asset_path(name, "DEM", demo_load_cb, &ctx))
        return 0;
    return (int32)ctx.size;
}

/* ---- Saved games: the passport, the options and the Retro-Go menu ---------- */

#define KIND_SETTINGS (0x100u + SETTINGS_VER)
#define KIND_GAME     (0x200u + SAVEGAME_VER)
#define KIND_STATE    (0x300u + SAVEGAME_VER)

struct save_dir_ctx {
    const char *name;
    char path[160];
};

#ifndef HOST_BUILD
static bool save_dir_cb(const char *path, void *vctx)
{
    save_dir_ctx *ctx = (save_dir_ctx *)vctx;
    const char *slash;

    if (!path_exists(path))
        return false;
    slash = strrchr(path, '/');
    snprintf(ctx->path, sizeof(ctx->path), "%.*s%s",
             slash ? (int)(slash - path + 1) : 0, path, ctx->name);
    return true;
}
#endif

/* Next to the levels. */
static bool get_save_path(save_dir_ctx *ctx, const char *name)
{
    ctx->name = name;
#ifdef HOST_BUILD
    const char *dir = getenv("OPENLARA_SAVES");
    snprintf(ctx->path, sizeof(ctx->path), "%s/%s", dir ? dir : "./saves", name);
    return true;
#else
    return gnw_foreach_asset_path("TITLE", "PKD", save_dir_cb, ctx);
#endif
}

static bool level_is_valid(uint32_t id)
{
    const char *name = id < (uint32_t)LVL_MAX ? (const char *)gLevelInfo[id].data : NULL;
    return name && name[0] && gnw_pkd_exists(name);
}

bool osSaveSettings()
{
    save_dir_ctx ctx;
    return get_save_path(&ctx, "OPENLARA.CFG") &&
           save_file_write(ctx.path, KIND_SETTINGS, &gSettings, sizeof(gSettings), NULL, 0);
}

bool osLoadSettings()
{
    save_dir_ctx ctx;
    uint32_t size;

    if (!get_save_path(&ctx, "OPENLARA.CFG"))
        return false;
    size = save_file_check(ctx.path, KIND_SETTINGS);
    /* The volumes came later, without them their defaults stay. */
    if (size != sizeof(gSettings) && size != offsetof(Settings, volume_sfx))
        return false;
    if (!save_file_read(ctx.path, KIND_SETTINGS, &gSettings, size, NULL, 0))
        return false;
    if (!gSettings.audio_sfx)
        gSettings.volume_sfx = 0;
    if (!gSettings.audio_music)
        gSettings.volume_music = 0;
    if (gSettings.volume_sfx > SND_VOLUME_MAX)
        gSettings.volume_sfx = SND_VOLUME_MAX;
    if (gSettings.volume_music > SND_VOLUME_MAX)
        gSettings.volume_music = SND_VOLUME_MAX;
    return true;
}

/* The first one has the name of the versions with only one saved game. */
static const char *const k_save_names[SAVE_SLOTS] = {
    "OPENLARA.SAV", "OPENLARA2.SAV", "OPENLARA3.SAV", "OPENLARA4.SAV"
};

/* The levels of the saved games, they are read only once. */
static SaveInfo s_saves[SAVE_SLOTS];
static uint8_t s_saves_known;

bool osCheckSave()
{
    SaveInfo info;
    return osGetSaveInfo(gSettings.save_slot, info);
}

bool osSaveGame()
{
    save_dir_ctx ctx;

    s_saves_known &= ~(1u << gSettings.save_slot);
    return gSaveGame.dataSize <= sizeof(gSaveData) && get_save_path(&ctx, k_save_names[gSettings.save_slot]) &&
           save_file_write(ctx.path, KIND_GAME, &gSaveGame, sizeof(gSaveGame),
                           gSaveData, gSaveGame.dataSize);
}

static bool read_game(const char *path, uint32_t kind)
{
    SaveGame old = gSaveGame;

    /* no video when a saved game starts */
    gnw_skip_fmv = true;

    if (save_file_read(path, kind, &gSaveGame, sizeof(gSaveGame), gSaveData, sizeof(gSaveData)) &&
        gSaveGame.dataSize <= sizeof(gSaveData) && level_is_valid(gSaveGame.level))
        return true;

    gnw_skip_fmv = false;
    gSaveGame = old;
    return false;
}

bool osLoadGame()
{
    save_dir_ctx ctx;
    return get_save_path(&ctx, k_save_names[gSettings.save_slot]) && read_game(ctx.path, KIND_GAME);
}

bool osGetSaveInfo(int32 slot, SaveInfo &info)
{
    if (!(s_saves_known & (1u << slot))) {
        save_dir_ctx ctx;
        SaveGame save;

        s_saves[slot].level = -1;
        gSaveGame.dataSize = 0; /* gSaveData is used here */
        if (get_save_path(&ctx, k_save_names[slot]) &&
            save_file_read(ctx.path, KIND_GAME, &save, sizeof(save), gSaveData, sizeof(gSaveData)) &&
            level_is_valid(save.level)) {
            s_saves[slot].level = save.level;
            s_saves[slot].time = (int32)save.time;
        }
        s_saves_known |= 1u << slot;
    }
    info = s_saves[slot];
    return info.level >= 0;
}

bool gnw_read_state(const char *path)
{
    return read_game(path, KIND_STATE);
}

bool gnw_check_state(const char *path)
{
    return save_file_check(path, KIND_STATE) != 0;
}

bool gnw_write_state(const char *path)
{
    return gSaveGame.dataSize <= sizeof(gSaveData) &&
           save_file_write(path, KIND_STATE, &gSaveGame, sizeof(gSaveGame),
                           gSaveData, gSaveGame.dataSize);
}
