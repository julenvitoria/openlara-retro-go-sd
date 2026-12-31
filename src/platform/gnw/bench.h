/*
 * Speed test (make BENCH=1, never in a release): goes through levels 1, 2, 3A,
 * 8A and 1 again by itself, stands still and then runs in the last ones, with
 * the memory of the videos taken, and leaves the numbers in gBench
 * for a debugger or an emulator to read. Nothing is written to the card.
 * Included once, by main.cpp, after the engine.
 */
#pragma once

#ifdef GNW_BENCH

#define BENCH_MAGIC   0x4E42504F /* "OPBN" */
#define SETTLE_TICKS  90
#define STILL_TICKS   300
#define MOVE_TICKS    600

#ifdef HOST_BUILD
#include <time.h>
static uint32_t DEMCR, DWT_CTRL, DWT_CYCCNT;
#define HAL_GetTick() ((uint32_t)(clock() / (CLOCKS_PER_SEC / 1000)))
#else
extern "C" {
#include "video_scratch.h"
}
#define DEMCR      (*(volatile uint32_t *)0xE000EDFC)
#define DWT_CTRL   (*(volatile uint32_t *)0xE0001000)
#define DWT_CYCCNT (*(volatile uint32_t *)0xE0001004)
#endif

struct BenchPhase {
    uint32_t level;
    uint32_t moving;
    uint32_t ms;          /* wall clock */
    uint32_t ticks;       /* game steps, 30 per second at full speed */
    uint32_t draws;       /* pictures drawn */
    uint32_t min_draws;   /* worst window of 30 steps */
    uint32_t max_tick_ms; /* longest step */
    uint32_t update_kcyc; /* processor cycles / 1024 */
    uint32_t render_kcyc;
    uint32_t render_max_kcyc;
    uint32_t distance;    /* units run by Lara */
};

extern "C" {
volatile struct {
    uint32_t magic;
    uint32_t state;       /* 0 loading, 1 settling, 2 still, 3 moving, 4 done */
    uint32_t index;
    uint32_t alive;       /* steps since boot: if it stops, the game hangs */
    uint32_t free_ram;    /* bytes left after the video and title buffers */
    uint32_t phases;
    BenchPhase phase[6];
} gBench;
}

static const uint8_t k_levels[] = { LVL_TR1_1, LVL_TR1_2, LVL_TR1_3A, LVL_TR1_8A, LVL_TR1_1 };
static const uint8_t k_measure[] = { 0, 1, 0, 1, 1 }; /* 3 at most, see gBench.phase */

static uint32_t s_ticks, s_start_ms, s_last_ms, s_window_ticks, s_window_draws, s_t0;
static vec3i s_last_pos;

static void bench_init(void)
{
    memset((void *)&gBench, 0, sizeof(gBench));
    gBench.magic = BENCH_MAGIC;
    common_emu_state.pause_after_frames = 0; /* no menu when launched from /CONFIG */
#ifndef HOST_BUILD
    video_scratch_acquire();
#endif
    DEMCR |= 1u << 24;
    DWT_CTRL |= 1;
}

static void phase_begin(uint32_t state)
{
    volatile BenchPhase *p = &gBench.phase[gBench.phases];
    p->level = k_levels[gBench.index];
    p->moving = state == 3;
    p->min_draws = 0xFFFF;
    gBench.state = state;
    s_ticks = s_window_ticks = s_window_draws = 0;
    s_start_ms = s_last_ms = HAL_GetTick();
    s_last_pos = players[0]->pos;
}

/* Before gameUpdate(), after the buttons are read. */
static void bench_input(void)
{
    gBench.alive++;

    if (gBench.state != 0) {
        /* nothing may stop the run */
        players[0]->health = LARA_MAX_HEALTH;
        players[0]->oxygen = LARA_MAX_OXYGEN;
    }

    keys = 0;
    switch (gBench.state) {
    case 0:
        if (gLevelID != k_levels[gBench.index]) {
            inventory.state = INV_STATE_NONE;
            inventory.page = INV_PAGE_MAIN;
            gNextLevel = (LevelID)k_levels[gBench.index];
        } else {
            gBench.free_ram = ram_get_free_size();
            gBench.state = 1;
            s_ticks = 0;
        }
        break;
    case 1:
        if (++s_ticks <= SETTLE_TICKS)
            break;
        if (k_measure[gBench.index]) {
            phase_begin(2);
        } else {
            gBench.index++;
            gBench.state = 0;
        }
        break;
    case 3: {
        uint32_t t = s_ticks % 75;
        keys = IK_UP;
        if (t >= 50)
            keys |= ((s_ticks / 300) & 1) ? IK_LEFT : IK_RIGHT;
        if (t >= 20 && t < 24)
            keys |= IK_B; /* jump */
        break;
    }
    }
}

static void bench_mark(void) { s_t0 = DWT_CYCCNT; }

static void bench_update_done(void)
{
    if (gBench.state == 2 || gBench.state == 3)
        gBench.phase[gBench.phases].update_kcyc += (DWT_CYCCNT - s_t0) >> 10;
    s_t0 = DWT_CYCCNT;
}

static void bench_render_done(void)
{
    if (gBench.state != 2 && gBench.state != 3)
        return;
    volatile BenchPhase *p = &gBench.phase[gBench.phases];
    uint32_t k = (DWT_CYCCNT - s_t0) >> 10;
    p->render_kcyc += k;
    if (k > p->render_max_kcyc)
        p->render_max_kcyc = k;
    p->draws++;
    s_window_draws++;
}

/* End of the main loop, after waiting for the sound. */
static void bench_tick(void)
{
    if (gBench.state != 2 && gBench.state != 3)
        return;

    volatile BenchPhase *p = &gBench.phase[gBench.phases];
    uint32_t now = HAL_GetTick();
    if (now - s_last_ms > p->max_tick_ms)
        p->max_tick_ms = now - s_last_ms;
    s_last_ms = now;
    p->ms = now - s_start_ms;
    p->ticks = ++s_ticks;

    vec3i d = players[0]->pos - s_last_pos;
    p->distance += X_MAX(abs(d.x), abs(d.z));
    s_last_pos = players[0]->pos;

    if (++s_window_ticks == 30) {
        if (s_window_draws < p->min_draws)
            p->min_draws = s_window_draws;
        s_window_ticks = s_window_draws = 0;
    }

    if (s_ticks < (gBench.state == 2 ? STILL_TICKS : MOVE_TICKS))
        return;

    gBench.phases++;
    if (gBench.state == 2) {
        phase_begin(3);
    } else if (++gBench.index < sizeof(k_levels)) {
        gBench.state = 0;
    } else {
        gBench.state = 4;
    }
}

#else
#define bench_init()
#define bench_input()
#define bench_mark()
#define bench_update_done()
#define bench_render_done()
#define bench_tick()
#endif
