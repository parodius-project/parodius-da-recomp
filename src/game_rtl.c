/*
 * Parodius Da! — per-game runtime glue.
 *
 * THIS FILE IS THE PORT. Everything else the scaffold produced is layout,
 * build wiring, and packaging; this is where the actual work happens.
 *
 * The framework does not, and cannot, drive an arbitrary SNES game on its
 * own. Two responsibilities always land on the game host:
 *
 *   1. Deciding what "one frame" means for THIS title, and returning from
 *      run_frame() at that boundary. A real ROM's reset vector never
 *      returns — it enters a main loop that waits on vblank — so somebody
 *      has to choose the yield point.
 *   2. Delivering NMI/IRQ at the hardware edge (see
 *      snesrecomp/docs/FRAME_MODEL_HOSTS.md).
 *
 * A new port starts on the framework's beam-aligned driver
 * (runner/src/beam_frame_driver.h): one frame is one PPU field, cut at the
 * beam's vblank edge; interrupts -- raster splits and a coprocessor's IRQ
 * line -- are taken where the beam latches them; parked time still runs the
 * beam, APU and coprocessors; and the field is rasterized from the raster
 * journal with real HDMA. It is the framework's, so a fix to it reaches this
 * port on a submodule pull.
 *
 * This file used to hold its own copy of a simpler driver: frames measured
 * from wherever the CPU last stopped, NMI delivered at an arbitrary beam
 * position, the field drawn with end-of-frame register state. A game that
 * uploads in vblank between INIDISP=$80 and $0F flickered black, and one
 * that chains raster splits fell apart. Replace these calls only for what
 * the driver does not do; MetalWarriorsSNESRecomp's src/mw_rtl.c and
 * GundamWingEndlessDuelSNESRecomp's src/game_rtl.c are developed examples of
 * title-specific drivers.
 */

#include "game_rtl.h"

#include "beam_frame_driver.h"
#include "common_rtl.h"
#include "cpu_state.h"
#include "mod_runtime.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int snes_frame_counter;

/* Test switch: PARODIUS_TEST_RAMDUMP=<dir> (with _FROM, _EVERY, _TO frame
 * numbers) writes WRAM snapshots, for finding where the game keeps a value. */
static void TestRamDump(void)
{
    static const char *dir; static int init, from, every = 60, to = 1 << 30;
    if (!init) {
        init = 1; dir = getenv("PARODIUS_TEST_RAMDUMP");
        const char *e;
        if ((e = getenv("PARODIUS_TEST_RAMDUMP_FROM"))) from = atoi(e);
        if ((e = getenv("PARODIUS_TEST_RAMDUMP_EVERY"))) every = atoi(e);
        if ((e = getenv("PARODIUS_TEST_RAMDUMP_TO"))) to = atoi(e);
        if (every < 1) every = 1;
    }
    int f = snes_frame_counter;
    if (!dir || f < from || f > to || (f - from) % every) return;
    char path[512]; FILE *fp;
    snprintf(path, sizeof path, "%s/%06d.wram", dir, f);
    if ((fp = fopen(path, "wb"))) { fwrite(g_ram, 1, 0x20000, fp); fclose(fp); }
}

/* The sound CPU runs on the master-clock APU timeline (as in the Jikkyou
 * Oshaberi Parodius port, where the default pacing never clocked the SPC700
 * during boot and the game waited forever for the IPL handshake). */
static void GameInitialize(void)
{
    RtlApuUseMasterClock(true, 0);
}

/* Cheats (launcher, Mods page, package parodius-da.cheats). Found by
 * comparing memory snapshots (see docs/NOTES.md): $0098 = lives left,
 * $0C1E = 1 makes the ship invincible (the same address as the European
 * release's Pro Action Replay code 7E0C1E01). Holding both from power-on
 * leaves the title and menus working (checked). */
static int s_cheat_lives, s_cheat_invincible;
static void CheatLivesOn(void) { s_cheat_lives = 1; }
static void CheatInvincibleOn(void) { s_cheat_invincible = 1; }
static void CheatsReset(void) { s_cheat_lives = s_cheat_invincible = 0; }
SNES_MOD_CONSTRUCTOR(register_parodius_da_cheats)
{
    snes_mod_register_reset_callback(CheatsReset);
    snes_mod_register_activation_plugin("parodius-da.infinite_lives", CheatLivesOn);
    snes_mod_register_activation_plugin("parodius-da.invincible", CheatInvincibleOn);
}

/* Slowdown. The vblank handler ($00:812C) runs the whole frame's game
 * logic and keeps $3C set while it does; when the next vblank finds $3C
 * still set it takes the short path ($00:814B) and that frame's logic is
 * skipped: the game slows down. Everything runs on the console's main CPU
 * (no coprocessor), so by default it runs at 200%: each instruction costs
 * half the master clocks, picture and sound keep real time. "Original
 * slowdown" on the Mods page (package parodius-da.speed, "CPU speed")
 * puts it back to 100%. Test switches: PARODIUS_CPU_SPEED=<100..400>
 * overrides both; PARODIUS_TEST_LATE=1 prints how many frames ended with
 * $3C still set, every 1200 frames. */
enum { kCpuSpeedDefault = 200 };
static int s_original_slowdown;
static void OriginalSlowdownOn(void) { s_original_slowdown = 1; }
static void SpeedReset(void) { s_original_slowdown = 0; }
SNES_MOD_CONSTRUCTOR(register_parodius_da_speed)
{
    snes_mod_register_reset_callback(SpeedReset);
    snes_mod_register_activation_plugin("parodius-da.original_slowdown", OriginalSlowdownOn);
}

static void ApplyCpuSpeed(void)
{
    static int env = -1;
    if (env < 0) {
        const char *e = getenv("PARODIUS_CPU_SPEED");
        env = (e && e[0]) ? atoi(e) : 0;
    }
    unsigned want = env ? (unsigned)env
                        : (s_original_slowdown ? 100u : (unsigned)kCpuSpeedDefault);
    if (cpu_main_overclock_percent() != want) cpu_set_main_overclock_percent(want);
}

static void TestLateFrames(void)
{
    static int on = -1; static unsigned late, total;
    if (on < 0) on = getenv("PARODIUS_TEST_LATE") != NULL;
    if (!on) return;
    total++; if (g_ram[0x3C]) late++;
    if (total % 1200 == 0) {
        fprintf(stderr, "[late] f=%d late=%u of %u\n", snes_frame_counter, late, total);
        late = total = 0;
    }
}

static void ApplyCheats(void)
{
    if (s_cheat_lives && g_ram[0x98] < 2) g_ram[0x98] = 2;
    if (s_cheat_invincible) g_ram[0xC1E] = 1;
}

void GameRunOneFrame(void)
{
    ApplyCpuSpeed();
    ApplyCheats();
    snes_beam_frame_driver_run_frame();
    TestLateFrames();
    TestRamDump();
    /* Test switch: PARODIUS_TEST_POKE=addr:value[,addr:value] holds WRAM bytes
     * every frame (hex), for trying out cheats. */
    static int init, n, poke_from; static unsigned addr[8], val[8];
    if (!init) {
        init = 1;
        const char *f = getenv("PARODIUS_TEST_POKE_FROM");
        if (f) poke_from = atoi(f);
        const char *e = getenv("PARODIUS_TEST_POKE");
        while (e && *e && n < 8) {
            if (sscanf(e, "%x:%x", &addr[n], &val[n]) == 2) n++;
            e = strchr(e, ',');
            if (e) e++;
        }
    }
    for (int i = 0; i < n && snes_frame_counter >= poke_from; i++) g_ram[addr[i] & 0x1FFFF] = (uint8_t)val[i];
}

void GameDrawPpuFrame(void)
{
    snes_beam_frame_driver_draw_ppu_frame();
}

void GameSessionReset(void)
{
    /* Rematch / soft-return: clear anything that must not survive a new
     * session. recomp-ai-rules/NETPLAY.md §3 — sticky state that "has always
     * been fine" is the usual desync culprit, because single-player never
     * re-enters the boot path twice in one process. */
    snes_beam_frame_driver_reset();
}

const RtlGameInfo kGameInfo = {
    .title = "parodiusda",
    .initialize = &GameInitialize,
    .run_frame = &GameRunOneFrame,
    .draw_ppu_frame = &GameDrawPpuFrame,
    .save_name_prefix = "save",
    .session_reset = &GameSessionReset,
    .hardware_reset = &GameSessionReset,
    .state_save_extra = &snes_beam_frame_driver_state_save,
    .state_load_extra = &snes_beam_frame_driver_state_load,
    .on_state_loaded = &snes_beam_frame_driver_state_loaded,
    .snapshot_guard_identity = &snes_beam_frame_driver_state_identity,
    .snapshot_preflight = &snes_beam_frame_driver_state_preflight,
};
