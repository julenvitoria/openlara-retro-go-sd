# OpenLara for Game & Watch (Retro-Go SD)

GWHB homebrew port of [XProger/OpenLara](https://github.com/XProger/OpenLara)
**fixed-point** engine + GBA MODE4 software rasterizer (C path, no GBA ASM)
for the STM32H7B0 Game & Watch with [Retro-Go SD](https://github.com/sylverb/game-and-watch-retro-go-sd).

*[En español](README.es.md)*

This is a fork of [sylverb/openlara-retro-go-sd](https://github.com/sylverb/openlara-retro-go-sd).
It plays Tomb Raider 1 from **your own copy of the game**: no game data is
included here or in the releases. It is a test version: every level can be finished
(checked on a computer) and opens on the console, but none has been played there from
start to end yet.

## Install

1. Copy `OpenLara.bin` from the releases to `/homebrews/` on the SD card.
2. Prepare the files of the game from your own PC version, see
   [below](#converting-your-own-psxphd-later), and copy them to
   `/homebrews/openlara/`:

   | File | What it is | |
   |------|------------|---|
   | `*.PKD` | The levels | needed |
   | `TITLE.SCR` | Background of the title | optional |
   | `TRACKS.AD4` | Music of the demo of OpenLara, and the voices if you [add them](#converting-your-own-psxphd-later) | optional |
   | `*.AVI` | Videos | optional |
   | `END.SCR`, `CRED0.SCR`..`CRED3.SCR` | Pictures of the credits | optional |
   | `LEVEL2.DEM`, `LEVEL3A.DEM` | Recorded demos of the title | optional |

3. Start OpenLara from the homebrew list. Retro-Go SD 2.0.0 or newer is
   recommended.

## Saving

- The passport of the inventory ring (TIME) saves and loads **four** games. The
  files are `OPENLARA.SAV` (the one of the first versions) and `OPENLARA2.SAV` to
  `OPENLARA4.SAV`, next to the levels; the options are in `OPENLARA.CFG`.
  - To save: TIME, Down, B on the passport, choose one of the four and B. A
    message says if the game was saved or not.
  - To load: TIME, Down, B on the passport, Left, choose the game and B. From the
    title, B on the passport.
- Save, save and quit and power off of the Retro-Go menu keep the game too.
- Saved games can stop working from one version to the next. They are refused
  then, not damaged.

## What this fork changes

- Larson, the cowboy, the skater, Mr. T and the hand of Midas do not crash the
  game any more, and enemies do not stay frozen.
- Rooms that change, blocks, lava, boulders, spikes, swords, presses, flames,
  bridges, the boat, the cabin, the eggs, the giant and Natla work.
- Saving and loading, which were missing on the console.
- Changing level does not crash, and a long game does not fill the external
  flash.
- New buttons, everything can be done on both models.
- Weapons, ammo and medipacks as in the original: Lara starts with the pistols, finds
  the rest, the ammo runs out and she loses her weapons in Natla's Mines. A level
  chosen in the list starts with what is usual for it.
- The statistics at the end of each level, and the credits at the end of the game.
- Mutants and centaurs burst in pieces.
- The image is 320x240, all the dots of the screen, and not 240x160 stretched
  (`make HIRES=0` builds the old one).
- Separate volumes for the music and the effects.
- The recorded demos, if nobody touches the title for a while.
- The voices of the bosses, the ambient sound of the levels and the sound of the four
  cutscenes, with a script that takes them out of your own copy of the game. The part
  of the CD is only tested with a made-up CD so far.

Still missing, compared with the original PC game:

- Choosing the buttons.

There is no multiplayer.

## Requirements

- `arm-none-eabi-gcc` (v10+, hard-float `fpv5-d16`) **or** Docker image
  `sylverb/retro-go-sd-builder` (default tag `v1.5`)
- Python 3 + Pillow (`pip install -r requirements.txt`) for the cover JPEG
- OpenLara submodule under `third_party/OpenLara` (see below)

## Init OpenLara submodule

```bash
git submodule update --init --recursive
# or:
./scripts/fetch_openlara.sh
```

Uses [julenvitoria/OpenLara](https://github.com/julenvitoria/OpenLara), a fork of
[sylverb/OpenLara](https://github.com/sylverb/OpenLara), branch `gnw`.
GNW / host changes are committed on that branch (see `patches/` for the
historical diffs used during the port).

## Build

```bash
make                    # PROJECT_KIND=homebrew by default
# or:
make docker
```

Output: `OpenLara.bin` → copy to the SD card as `/homebrews/OpenLara.bin`.

### Desktop dev (macOS / Linux, no FMV)

Requires SDL2 (`brew install sdl2` on macOS):

```bash
make host
./OpenLara_host sd_assets/openlara/
# or: OPENLARA_DATA=/path/to/pkds ./OpenLara_host
```

PKDs are read from the path argument, `OPENLARA_DATA`, or `./data/` / `./openlara/`.
Cutscenes are not played on host (device-only HW MJPEG player).

## SD layout (levels)

This homebrew needs **`.PKD`** levels (OpenLara GBA packed format), **not**
raw `.PSX` / `.PHD` from the retail game.

| You have | Use for this port? |
|----------|--------------------|
| `LEVEL1.PSX` (PlayStation dump) | No — wrong container |
| `LEVEL1.PHD` (PC) | No — must be packed to PKD first |
| `LEVEL1.PKD` (GBA OpenLara data) | Yes |

Pre-built PKDs live in the upstream repo under
[`src/platform/gba/data/`](https://github.com/XProger/OpenLara/tree/master/src/platform/gba/data).
A copy for local testing is in `sd_assets/openlara/` after you fetch them
(or copy from that GitHub path).

```
/homebrews/OpenLara.bin
/homebrews/openlara/TITLE.PKD
/homebrews/openlara/TITLE.SCR
/homebrews/openlara/TRACKS.AD4
/homebrews/openlara/GYM.PKD
/homebrews/openlara/LEVEL1.PKD
/homebrews/openlara/LEVEL2.PKD
```

(Also accepted: `/roms/homebrew/openlara/*` for older layouts.)

PKDs are loaded into the **QSPI flash cache** (too large for RAM_EMU). `ROM_READ`
keeps mutable texture tables in RAM so fixups do not write the flash mapping.
`TRACKS.AD4` (~3 MiB) is **streamed from the SD** so it does not fight the PKD
for the flash-cache slot; SFX live inside each PKD.

### Cutscenes (optional FMV)

When you run ``phd_to_pkd.py``, cutscenes are converted automatically if
``FMV/*.RPL`` exists next to your ``DATA/`` folder (typical TR1 PC / GOG
layout) and ``ffmpeg`` is installed:

```bash
python3 scripts/phd_to_pkd.py /path/to/TR1_PC -o sd_assets/openlara
# → sd_assets/openlara/fmv/CAFE.AVI, SNOW.AVI, …
```

Copy the whole ``sd_assets/openlara/`` tree to ``/homebrews/openlara/`` on
the SD card (including the ``fmv/`` subfolder). Missing clips are skipped at
runtime. To convert FMV only:

```bash
python3 scripts/rpl_to_avi.py /path/to/FMV -o sd_assets/openlara/fmv --clips-only
# or: ./scripts/rpl_to_avi.sh /path/to/FMV sd_assets/openlara/fmv
# Must be MJPEG yuvj420p + mono MP3 @ 48 kHz (default ffmpeg MJPEG is often
# yuvj444p and crashes the G&W JPEG decoder).
```

| Level enter | Clip |
|-------------|------|
| TITLE (1st boot) | CORE → CAFE |
| GYM | MANSION |
| LEVEL1 | SNOW |
| LEVEL4 | LIFT |
| LEVEL8A | VISION |
| LEVEL10A | CANYON |
| LEVEL10B | PYRAMID |
| CUT4 | PRISON |
| End of LEVEL10C | END |

During playback: **A** skips the cutscene. **PAUSE/SET** opens the normal
Retro-Go game menu (no video transport OSD).

AVI files can live in either place:

```
/homebrews/openlara/CAFE.AVI
/homebrews/openlara/fmv/CAFE.AVI
```

### Converting your own PSX/PHD later

Retail **`.PSX` cannot be converted** today (`TR1_PSX.h` in the upstream packer
is empty). You need Tomb Raider 1 **PC** levels (`.PHD`).

```bash
# Demo PKDs already published by OpenLara (TITLE/GYM/LEVEL1/LEVEL2 + TRACKS):
python3 scripts/fetch_openlara_pkd.py

# Full game from PC PHD files (builds a native Unix port of packer.exe):
python3 scripts/phd_to_pkd.py /path/to/TR1_PC -o sd_assets/openlara
# expects TR1_PC/DATA/TITLE.PHD, LEVEL1.PHD, …
```

The pictures of the credits and the demos are optional, they come from the same game:

```bash
python3 scripts/credits_to_scr.py /path/to/TR1_PC/DATA -o sd_assets/openlara
python3 scripts/phd_to_demo.py /path/to/TR1_PC/DATA sd_assets/openlara
```

`TRACKS.AD4` has the music of the demo of OpenLara. The voices of the bosses are in the
PC levels, and the ambient sound and the sound of the cutscenes are in the audio tracks
3 to 10 of the PC CD:

```bash
python3 scripts/music_to_ad4.py sd_assets/openlara/TRACKS.AD4 -o TRACKS.NEW \
    --data /path/to/TR1_PC/DATA --cd /path/to/game.cue
```

`--cd` also takes a folder with the tracks in audio files. Any of the two options can be
left out. Rename the new file to `TRACKS.AD4`.

Then copy `sd_assets/openlara/*` to `/homebrews/openlara/` on the SD card.

### Controls

| G&W | OpenLara |
|-----|----------|
| D-pad | Move |
| B | **Action** (shoot, grab, switches, push/pull) / confirm |
| A | Jump, swim / cancel |
| GAME | Walk (hold) |
| GAME + B | Draw / holster weapon |
| GAME + A | Roll |
| GAME + TIME | Look around (hold, with the D-pad) |
| TIME | Inventory ring (the passport saves, loads and exits to the title) |
| START (Zelda) | Draw / holster weapon |
| SELECT (Zelda) | Walk (hold) |
| PAUSE/SET | Retro-Go menu |

Hold GAME first and then press A or B. Everything can be done on the Mario model, START and SELECT are shortcuts of the Zelda one.

To push a block: face it, hold **B** and press into it. Holster weapons first if Lara has pistols out, Action shoots instead.

Copy `TITLE.SCR` (38 KiB) next to the PKDs for the title background, and
`TRACKS.AD4` for music (both from OpenLara GBA `data/`).
Without `TRACKS.AD4` the game still runs; only music is silent.

## Layout

```
Makefile                 Homebrew pack → OpenLara.bin
src/platform/gnw/        OS, present, input, sound, app_main
src/platform/gnw/ol →    symlink to third_party/OpenLara/src/fixed
third_party/OpenLara/    submodule: julenvitoria/OpenLara @ gnw
patches/                 historical GNW diffs (applied on the submodule branch)
sdk/                     Retro-Go SD core SDK (ABI bridge)
scripts/fetch_openlara.sh  submodule init helper
```

`src/main.c` is the old template skeleton and is **not** linked for this
project.

## Notes / next milestones

- Render is GBA MODE4 240×160, stretched to the LCD; `make HIRES=1 BUILD_DIR=build/hires`
  draws 320×240 with the same rasterizer, its speed on the console is not measured yet.
- Retail `.PSX` levels are not supported by the fixed engine (no `fmt/psx.h`);
  keep using GBA `.PKD` (from PC `.PHD` via the upstream packer).
- Hot paths may move to ITCM later; v1 keeps everything in RAM_EMU.

## License

Port glue in this repo is MIT (see `LICENSE`). OpenLara remains
BSD-2-Clause (see `third_party/OpenLara/LICENSE`). Vendored SDK headers keep
their upstream licenses. You need legally obtained Tomb Raider level data
(PKD); this repo does not ship game assets.

## Credits

- [XProger](https://github.com/XProger/OpenLara): OpenLara, the engine.
- [sylverb](https://github.com/sylverb): Retro-Go SD and this port to the Game & Watch.
- julenvitoria: the changes of this fork.
- Cover: original drawing for this project; title in the Cinzel font (SIL OFL).
- Tomb Raider belongs to its owners. This project is not related to them.
