/* States of the Retro-Go menu (save, save and quit, power off). Part of main.cpp. */

extern bool gnw_skip_fmv;
extern LevelID gnw_loading_id;
bool gnw_check_state(const char *path);
bool gnw_read_state(const char *path);
bool gnw_write_state(const char *path);

#define STATE_ENTER 61 /* in the free part of invSlots: 1 reached by playing, 2 chosen in the list */

static char s_state_path[256]; /* state to load, "" if there is none */

/* Between two updates, from the menu of the firmware. It can also be opened
 * during a video, when the next level is not loaded yet. */
static bool gnw_save_state(const char *path)
{
    LevelID id = LVL_MAX;
    uint16 enter = 0; /* the level is not entered yet */

    if (!path)
        return false;

    if (s_state_path[0]) { /* loaded but not applied yet, it is what the player sees as his game */
        bool ok = gnw_read_state(s_state_path);
        gnw_skip_fmv = false;
        return ok && gnw_write_state(path);
    }

    bool demo = gDemoActive || gDemoStart; /* nothing of it is his, he is in the title */

    if (demo)
        id = LVL_TR1_TITLE;
    else if (gnw_loading_id != LVL_MAX)
        id = gnw_loading_id;
    else if (gNextLevel == LVL_LOAD) {
        if (!osLoadGame())
            return false;
        gnw_skip_fmv = false;
        return gnw_write_state(path);
    } else if (gNextLevel != LVL_MAX) {
        id = gNextLevel;
        enter = gNextLevelSelect ? 2 : 1;
    }
    else if (gLevelID == LVL_TR1_TITLE || isCutsceneLevel() || !players[0])
        id = gLevelID;

    if (id == LVL_MAX) {
        gameStore();
    } else { /* only the level and what Lara carries */
        gSaveGame.version = SAVEGAME_VER;
        gSaveGame.level = id;
        gSaveGame.dataSize = 0;
        if (demo)
            memcpy(gSaveGame.invSlots, gDemoSlots, sizeof(gDemoSlots));
        else
            inventory.getSlots(gSaveGame.invSlots);
        gSaveGame.invSlots[STATE_ENTER] = enter;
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

    demoReset();
    bool ok = gnw_read_state(s_state_path);
    s_state_path[0] = 0;
    if (!ok)
        return;

    inventory.state = INV_STATE_NONE;
    gNextLevel = LVL_MAX;
    endReset();

    if (gSaveGame.dataSize) {
        gameRestore();
    } else {
        LevelID id = (LevelID)gSaveGame.level;
        uint16 enter = gSaveGame.invSlots[STATE_ENTER];
        inventory.setSlots(gSaveGame.invSlots);
        if (enter)
            inventory.enterLevel(id, enter == 2);
        startLevel(id);
    }
    gnw_skip_fmv = false;
}
