/*
 * Host build: FMV playback is device-only (HW JPEG + 48 kHz handoff).
 */
#include "gnw_internal.h"

void gnw_play_fmv(const char *clip_name)
{
    (void)clip_name;
}

void gnw_play_fmv_for_level(int level_id, bool skip)
{
    (void)level_id;
    (void)skip;
}
