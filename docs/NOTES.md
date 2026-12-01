# Parodius Da! — how the game works (notes)

## Boot (Dec 1, 2026)

The scaffolded build booted to a black screen at 5 frames/s. The game's
interrupt handlers (`$00:812C` NMI, `$00:81BD` IRQ/BRK) were running with the
CPU in a broken state: an RTL in the raster IRQ routine (`$00:8F65`, which
waits for H-blank to split the screen) returned into data at `$07:F0B5`, which
ran an `XCE` into emulation mode and then a storm of BRKs into `$81BD`.
The fix is the same as for Jikkyou Oshaberi Parodius: run the APU on the
master-clock timeline (`RtlApuUseMasterClock(true, 0)` in `src/game_rtl.c`).
After that: Konami logo, title, the attract demo ("the evolution of Gradius"
on a TV set), Player Select, and stage 1, at about 270 frames/s headless.

Menus: on the title, the cursor starts on 1PLAYER; Down = OPTION. Player
Select confirms with B; A and Start move between the two halves.

## Memory (found by comparing WRAM snapshots)

- `$0098`: lives left for player 1 (2 → 1 → 0). `$1FE4` counts deaths.
- `$0C1E` = 1: the ship is invincible (the European release's Pro Action
  Replay code `7E0C1E01` works here unchanged).
- Both can be held from power-on; the title and menus still work. They are
  the launcher's cheats (Mods page, package `parodius-da.cheats`).

## Konami's hidden options

On the OPTION screen press Up, Right, Down, Left, X, A, B, Y: a ROUND SELECT
line appears under the options (pick the starting stage). The options also
set REST (lives), game level, the button layout, autoshot, roulette, stereo
and a music test.

## Test switches (`src/game_rtl.c`)

- `PARODIUS_TEST_RAMDUMP=<dir>` (`_FROM`, `_EVERY`, `_TO`): WRAM snapshots.
- `PARODIUS_TEST_POKE=addr:value[,addr:value]` (hex), from frame
  `PARODIUS_TEST_POKE_FROM`: hold bytes every frame.

## The whole game, start to ending (Dec 1, 2026)

One headless run with invincibility (`$0C1E`) and infinite lives (`$0098`)
and the simple autopilot (hold fire, drift up and down) played the whole game
in about 15 minutes (230,000 frames, 260 frames/s): the pirate-cat ship and
the penguin, the constellations and the dancer, the eagle, the pachinko and
candy stage, Mt Fuji and the cherry trees, the moai and the battleship, the
space stage, the pink tube and the reclining Venus, the underwater stage and
the pufferfish, the bath-house stage, the fortress, the final boss, then the
staff roll ("...AND YOU!") and the second loop from stage 1. No crashes,
freezes or broken graphics seen in the captures (one picture every 25 s).
