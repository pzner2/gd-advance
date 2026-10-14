# Geometry Dash Advance for the TI-Nspire CX II

A native port of AleFunky's GBA demake ([geometry_dash_advance](https://github.com/AleFunky/geometry_dash_advance), based on v0.9_beta, MIT)
for the TI-Nspire CX II with Ndless r2022 (OS 6.2.0.333). The game code is the original C; only the
GBA hardware layer was replaced, and the audio was removed.

**Status:** the first version of this port was run on a calculator and worked. The later changes (picture
stretched to the full screen, settings menu, quit gesture, speed-ups, update and custom-level tools) have been
checked on a PC, and the compiled ARM code of the renderer and the key handling on an ARM simulator /
against the real Ndless headers, but **not yet on a calculator**. The `.tns` file has to be built with the
Ndless SDK (instructions below).

## 1. Build `gd_advance.tns`

You need the Ndless SDK (`nspire-gcc`, `nspire-ld`, `genzehn`, `make-prg`) on your PATH. Pick one route.

### A. Linux, macOS or WSL (Windows)
```sh
sudo apt install binutils g++ gcc git libboost-program-options-dev libgmp-dev libmpc-dev libmpfr-dev \
                 libtool-bin python3-dev texinfo wget zlib1g-dev        # macOS: xcode-select --install and brew
git clone --recursive https://github.com/ndless-nspire/Ndless.git
cd Ndless/ndless-sdk/toolchain && ./build_toolchain.sh && cd ../..       # about 30 minutes, once
export PATH="$PWD/ndless-sdk/toolchain/install/bin:$PWD/ndless-sdk/bin:$PATH"
make                                                                     # builds Ndless + SDK tools
cd /path/to/this/project && make                                         # -> gd_advance.tns
```

### B. GitHub Actions (nothing to install)
1. Put this whole folder (including `.github/workflows`) into a GitHub repository. The project has about 700
   files and the web upload page takes roughly 100 per batch, so `git push` (or route C) is much easier.
2. Open the **Actions** tab, choose **Build gd_advance.tns**, press **Run workflow**.
3. The first run builds the toolchain (about 30 minutes); later runs take minutes.
4. Download the **gd_advance** artifact: it contains `gd_advance.tns` and `gd_advance.prg.tns`.
   (The "Run workflow" box has an optional field for extra compiler flags; leave it empty. A test build for
   timer problems uses `-DGD_TIMER_FORCE=0`, which makes the Diagnostics page show "NONE (SOFT PACING)".)

### C. GitHub Codespaces (works from a browser only)
Create a codespace on any repository, drag the project zip into its file explorer, open the
terminal, `unzip` it, and run the commands of route A there (use `sudo` for the apt line).

## 2. Put it on the calculator
Copy `gd_advance.tns` to the calculator like any document (TI-Nspire software, TILP, ...) and open it from
the Documents screen. If it does not start, try `gd_advance.prg.tns` (same program, with a compatibility loader).

## 3. Controls
The keys below are the defaults; every one can be changed in the settings menu (MENU). Settings are saved next to the program in `gd_advance.cfg.tns`.

| GBA button | Keys |
|---|---|
| A (jump / confirm) | CTRL, SPACE, touchpad click |
| B (back) | SHIFT, DEL |
| START (pause) | ENTER |
| SELECT (practice mode, in the pause menu) | TAB |
| L / R (place / delete checkpoint, icon kit tabs, custom levels) | Z / X |
| D-pad | touchpad arrows, or 8 / 2 / 4 / 6 |
| Settings menu (key bindings, FPS counter, screen mode, diagnostics, quit) | MENU |
| Quit to the OS | hold ESC for about 0.4 s (a red bar fills along the bottom edge) |

Progress is saved next to the program in `gd_advance.sav.tns`.

**FPS counter:** turn it on in the settings menu. It shows the game speed (60 is full speed), how many frames
were really drawn, and the average and worst time the game plus drawing needed per frame in milliseconds
(16.7 ms is the limit for 60 FPS). Two more lines split that time into LOGIC (the game's own code, including
reading the keys), VBLANK (its per-frame update), RENDER (drawing) and SHOW (stretching and copying to the screen),
so a slow level shows which part is too slow.

## 4. What changed from the GBA game
* **Hardware layer replaced:** `port/shim` (GBA memory map, tonc subset), `port/render.c` (software GBA video
  chip drawing the 240x160 picture), `port/scale.c` (stretches it to the full 320x240 screen; the settings menu can
  switch back to a centred picture), `port/frame.c` (the frame boundary), `port/pacer.c` + `port/nspire_timer.c`
  (60 FPS from a validated 32 kHz hardware timer, with fallbacks), `port/platform_nspire.c` (screen, keys, saves),
  `port/settings.c` + `port/hud.c` + `port/overlay.c` (settings menu, FPS counter, quit bar).
* **Speed:** the touchpad is read once per key poll instead of up to five times, and the background painter
  draws whole 8-pixel tile rows in one unrolled step (about 5 % less renderer work on an ARM simulator).
* **Audio removed:** Maxmod, the sound test menu, all sound calls. The pulsing background objects now follow
  a fixed 120 BPM beat instead of the music.
* **Bug fixes in the original code** (found with address/UB sanitizers while playing all levels): the star
  sprite table of the level select was missing a word (it drew garbage sprites), out-of-range indexes in
  `get_sprite_fade_index`, `obtain_level_buffer_index`/`obtain_block` and three camera-seam lookups,
  two array declarations smaller than their data, and an out-of-bounds sprite-tile read in the renderer.
* **DEBUG cheats off** (noclip on LEFT, overlay on RIGHT inside a level): the touchpad arrows would trigger them
  by accident. `-DGD_KEEP_DEBUG` brings them back.
* Speed of the game: its constants assume the GBA's 59.73 Hz; at the requested 60 Hz it runs 0.45 % faster.

## 5. Newer versions and your own levels
* **A newer upstream version:** `tools/update_from_upstream.sh` (or the **Update from upstream** action on
  GitHub) downloads it, converts its levels and re-applies the calculator changes. Read `tools/UPDATING.md`.
  `UPSTREAM_VERSION.txt` appears after the first update and names the version the project is based on.
* **Your own level:** design it in Tiled, export JSON, drop it into `my_levels/`, run
  `tools/add_custom_levels.sh`. It appears in the custom levels list (title screen, R / X key).
  Or, with no terminal: upload the JSON into `my_levels/` on GitHub and run the **Add custom levels** action.
  Read `tools/CUSTOM_LEVELS.md`.

## 6. If something goes wrong
* **Message box "Arithmetic self-test failed (code N)":** the toolchain's integer maths differs from what the
  physics needs (bit mask in `port/physics.c`). Please report the code.
* **Message box "Level data check failed (level N)":** the program file is damaged or was not relocated
  correctly: copy it again, or try the other file (`.prg.tns`).
* **Game runs too fast or too slow:** the pacer self-calibrates after about 9 s. To disable the hardware timer:
  `make clean && make EXTRA_CFLAGS="-DGD_TIMER_FORCE=0"` (wall-clock pacing only).
* **Build error about a `KEY_NSPIRE_...` name:** check the names against `ndless-sdk/include/keys.h` and fix
  the key table (`keys_build()`) in `port/platform_nspire.c`.
* **Choppy picture:** the pacer skips drawing (not game logic) when the machine falls behind. Turn on the FPS
  counter and send the numbers.

## 7. Checks (PC)
`tests/run_tests.sh` builds the PC test build and runs: start-up self-tests, two full-frame regression hashes
(2300 frames through every menu, gameplay, pause and practice mode), the 60 FPS pacer on a simulated clock
(8 scenarios), the timer validation logic, the renderer against a reference renderer on random GBA states,
the level decoder against an independent decoder for all levels, and the level-data damage detection.
After an upstream update or a custom level the second regression hash is *expected* to differ (it describes
the old game); the other checks should still pass.
Not checked: anything on a real calculator.

## Licence
The original game is MIT licensed (see LICENSE); the port files are offered under the same licence.
Geometry Dash belongs to RobTop Games. Keep the credits of the original team when sharing.
