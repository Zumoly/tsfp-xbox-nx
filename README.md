### TimeSplitters: Future Perfect for Nintendo Switch

![License: MIT](https://img.shields.io/badge/license-MIT-blue) ![Platform: Nintendo Switch](https://img.shields.io/badge/platform-Nintendo%20Switch-red) ![No game data](https://img.shields.io/badge/game%20data-not%20included-lightgrey)

An unofficial port of the original Xbox game **TimeSplitters: Future Perfect** (Free Radical
Design, 2005) to a hacked Nintendo Switch. It is not an emulator: a script lifts the game's x86
code to C and builds it as a native Switch program. The Xbox GPU commands go to Vulkan (NVK).

> **This repository has no game code and no game data.** You build the program from your
> **own** copy of the game. No ready-made build is published yet.

## Status (December 2026, work in progress)

Tested on a real Switch (handheld):

| What | State |
|---|---|
| Boot, intro, main menu, profiles, saves | works |
| Arcade | plays, up to 60 fps |
| Story mode (campaign) | plays; about 40-60 fps depending on the scene (GPU-bound in handheld) |
| Sound, music, movies | work |
| Port Menu | Press **−** and **+** together to access it and change aspect ratio, etc, not all menu items tested|
| Sun / lens-flare flicker | fixed (vertex programs multiply like the Xbox GPU: 0 x anything = 0) |
| First campaign mission | The intermittent dark polygon near the crashed ship is fixed. Verified on a physical Switch with build 15. |
| Gyro aim | works on hardware while zoomed: R3 or L toggles it (sensitivity and flips in the port menu, **−** and **+** together) |
| Cheats menu | off; `CLX_CHEATS=1` in `clx_env.txt` turns on a test list (unlock everything, untested) |
| Local split screen | up to four controllers (four pads checked in a PC test build, not yet on a Switch); gyro is player 1 only |
| Network multiplayer, Xbox Live | no |

## What you need

- Your **own** copy of the game for the original Xbox: the **Europe** disc
  (En, Fr, De, Es, It). Its `default.xbe` must have this SHA-1:
  `c8d2cd76b5abbc17202ab963c4dc1ce28aed1fca`. The build script stops on any other file.
- A PC with Docker to build on: 16 GB of RAM and about 20 GB of free disk.
- A Switch with [Atmosphère](https://github.com/Atmosphere-NX/Atmosphere) and hbmenu, and
  about 5 GB free on the microSD card.

## How to build

1. Unpack your disc image to a folder, for example with
   [extract-xiso](https://github.com/XboxDev/extract-xiso), and check the SHA-1 of
   `default.xbe`.
2. Clone this repository.
3. Build in Docker:

   ```bash
   docker build -t tsfpx-build .
   docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp -e VARIANTS=vulkan \
     -v "$PWD:/src" -v "/path/to/tsfp-disc:/xbe:ro" \
     tsfpx-build ./build_from_xbe.sh /xbe/default.xbe
   ```

   The script checks the XBE, makes the homebrew icon and the loading logo from it, lifts the
   x86 code to C and builds the Vulkan NRO.
4. Copy `out/sdmc/switch/tsfpx/` to `sdmc:/switch/tsfpx/` on the SD card, and your unpacked
   disc (`default.xbe`, `pak/`, `xmv/`) to `sdmc:/switch/tsfpx/game/`.
5. Start the NRO from hbmenu with **title takeover** (hold R while starting a game), so the
   port gets the full memory.

The from-scratch build path is inherited from the port this one started from and has not yet
been re-run end to end for TSFP from a fresh clone. Reports are welcome.

**Do not share what you build:** it contains code generated from the game.

## Controls

- **Players**: each controller is a player in the order it connects, up to four. The
  console's attached Joy-Cons count as one. `RECOMP_NX_JOYCON=single` in `clx_env.txt` makes
  each detached Joy-Con its own sideways pad (one stick, so no aiming).
- **− and + together**: opens the port menu, at any time in game. It has the render scale,
  aspect, FXAA, FPS counter, volume, and gyro sensitivity and axis flips.
  While the menu is open the game gets no input. **−** or **B** closes it and saves
  `clx_options.txt`.
- **R3 or L** while zoomed: turns gyro aim on or off.
- The game's own controls are unchanged from the Xbox version.

## Settings

- Port menu in game: press **−** and **+** together (see Controls).
- `sdmc:/switch/tsfpx/clx_options.txt`: render scale per mode, aspect, FXAA, anisotropic
  filtering, FPS counter, volume.
- `sdmc:/switch/tsfpx/clx_env.txt`: runtime switches. `RECOMP_ASYNC_IO=1` is required: the
  game's pak streamer expects Xbox-style pending reads, and without it story mode and the
  arcade character select hang.
- Clocks: if you run a clock manager (sys-clk, Horizon OC), set this game's clocks in its
  profile; the port's own clock lines are then ignored.

## How it works

- `xboxrecomp/`: the lifter (x86 → C) and the runtime: Xbox kernel, NV2A GPU → Vulkan,
  MCPX audio. Vendored from sp00nznet's xboxrecomp, with changes from earlier ports.
- `config/`: function seeds and split-function merges found for TSFP's `default.xbe`.
- `src/recomp_manual.c`: hand-written replacements for a few game and XDK library functions.
- `switch/`: the Switch build script and the default `clx_env.txt`.

The code base is a retarget of an earlier Xbox port that started from
[conker-lr-recomp](https://github.com/rashevskyv/conker-lr-recomp). Some pages in `docs/`
still describe the Conker port and will be rewritten.

## Licence

MIT for the port's own code ([LICENSE](LICENSE)); third-party parts and their licences are in
[THIRD_PARTY.md](THIRD_PARTY.md). TimeSplitters: Future Perfect belongs to its owners.
Nothing from the game is in this repository.
