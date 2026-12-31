/* States of the Retro-Go menu (save, save and quit, power off). Part of main.cpp. */

extern bool gnw_skip_fmv;
extern LevelID gnw_loading_id;
bool gnw_check_state(const char *path);
bool gnw_read_state(const char *path);
bool gnw_write_state(const char *path);

static char s_state_path[256]; /* state to load, "" if there is none */

/* Between two updates, from the menu of the firmware. It can also be opened
 * during a video, when the next level is not loaded yet. */
static bool gnw_save_state(const char *path)
{
    LevelID id = LVL_MAX;

    if (!path)
        return false;

    if (s_state_path[0]) { /* loaded but not applied yet, it is what the player sees as his game */
        bool ok = gnw_read_state(s_state_path);
        gnw_skip_fmv = false;
        return ok && gnw_write_state(path);
    }

    if (gnw_loading_id != LVL_MAX)
        id = gnw_loading_id;
    else if (gNextLevel == LVL_LOAD) {
        if (!osLoadGame())
            return false;
        gnw_skip_fmv = false;
        return gnw_write_state(path);
    } else if (gNextLevel != LVL_MAX)
        id = gNextLevel;
    else if (gLevelID == LVL_TR1_TITLE || isCutsceneLevel() || !players[0])
        id = gLevelID;

    if (id == LVL_MAX) {
        gameStore();
    } else { /* only the level and what Lara carries */
        gSaveGame.version = SAVEGAME_VER;
        gSaveGame.level = id;
        gSaveGame.dataSize = 0;
        memset(gSaveGame.invSlots, 0, sizeof(gSaveGame.invSlots));
        memcpy(gSaveGame.invSlots, inventory.counts, sizeof(inventory.counts));
    }

    return gnw_write_state(path);
}

static bool gnw_load_state(const char *path)
{
    if (!path || strlen(path) >= sizeof(s_state_path) || !gnw_check_state(path))
        return false;
    strcpy(s_state_path, path);
    return true;
}

/* When the console wakes up with a state it goes to its level, not to the title,
 * and without the boot videos. */
static LevelID gnw_boot_level(void)
{
    if (s_state_path[0] && gnw_read_state(s_state_path))
        return (LevelID)gSaveGame.level;
    s_state_path[0] = 0;
    return LVL_TR1_TITLE;
}

static void gnw_apply_state(void)
{
    if (!s_state_path[0])
        return;

    bool ok = gnw_read_state(s_state_path);
    s_state_path[0] = 0;
    if (!ok)
        return;

    inventory.state = INV_STATE_NONE;
    gNextLevel = LVL_MAX;

    if (gSaveGame.dataSize) {
        gameRestore();
    } else {
        LevelID id = (LevelID)gSaveGame.level;
        inventory.setSlots(gSaveGame.invSlots);
        startLevel(id);
    }
    gnw_skip_fmv = false;
}
