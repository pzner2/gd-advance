# Putting your own level on the calculator

**Short answer:** you design the level on a computer with a free level editor called **Tiled**,
then a script turns it into game data and you rebuild `gd_advance.tns`.  There is no editor on
the calculator: your level becomes part of the program file you copy over, exactly like the levels
that come with the game.  After that it shows up in the game's **custom levels** list.

## What you need

- **Tiled** (free, https://www.mapeditor.org) on your computer.
- The upstream game's level files, because the Tiled template and its pictures live there:
  https://github.com/AleFunky/geometry_dash_advance -> green **Code** button -> **Download ZIP**,
  then unzip it.  Everything you need is in its `levels/` folder.
- To convert and build: either a computer with `git`, `python3` (3.12 or newer) and `tar`, or just
  your GitHub repository and the cloud build (see "Building" below).

## 1. Design the level

1. In the unzipped upstream `levels/` folder, copy **`.template.tmx`** (a hidden file - turn on
   "show hidden files" in your file manager, or copy any other `.tmx`, such as `test.tmx`) and
   name the copy `mylevel.tmx` **in the same folder**, so Tiled can find its pictures.
2. Open `mylevel.tmx` in Tiled.  There are three layers:
   - **L1** and **L2**: blocks, painted from the tileset called "famidash";
   - **SP**: objects (spikes, portals, saws, color triggers ...) placed freely from the tileset
     called "sprites".
3. Set the level's properties in Tiled under **Map -> Map Properties** (upstream's notes call
   them "map attributes"):
   - **Level name** - shown in the menu (lowercase becomes uppercase)
   - **Gamemode** - 0 cube, 1 ship, 2 ball
   - **Speed** - 0 = 0.5x, 1 = 1x, 2 = 2x, 3 = 3x, 4 = 4x
   - **Difficulty** - EASY, NORMAL, HARD, HARDER, INSANE, DEMON, AUTO, NA, EASY_DEMON,
     MEDIUM_DEMON, HARD_DEMON, INSANE_DEMON, EXTREME_DEMON
   - **Stars** - 0 to 99
   - **BG** and **GROUND** - start colors
   - **Song** - the calculator version has no sound, but keep an existing name (for example
     `STEREOMA`); the game needs the field to be filled in.
4. Limits from the original game: at most 96 objects on screen at once, at most 124 blocks high, and
   at most 32 different rotation angles (5 are already used by the game itself).  Upstream's own
   notes, with more detail, are in `levels/.HOW TO MAKE A LEVEL.txt`.

## 2. Export it as JSON

In Tiled: **File -> Export As ...**, type **JSON**, save as `mylevel.json`.

The file name decides the level's internal name.  Use only **lowercase letters, digits and `_`**,
and do not reuse the name of a level that comes with the game.

## 3. Add it to the calculator project

1. In the calculator project (the folder with `port/` and `src/`), make a folder called
   **`my_levels`** and copy `mylevel.json` into it.  You can put several levels there.
2. Run, from the project folder:

       tools/add_custom_levels.sh

   It downloads the same upstream version your project is based on, adds every `.json` from
   `my_levels/`, converts all levels, and replaces the project's `levels/` folder (the old one is
   kept as `levels_backup_<date>/`).  If your level has a problem, the script prints upstream's
   error message and changes nothing.
3. Do not edit anything else: the level list, the data checks and the sound names are all updated
   by the script.

## 4. Building

- **In the cloud, no terminal needed:** upload `mylevel.json` into the `my_levels` folder of your GitHub
  repository (github.com -> `my_levels` -> **Add file -> Upload files** -> Commit), then **Actions -> Add custom
  levels -> Run workflow**.  It converts the levels, puts the result on a **new branch** called
  `custom-levels-<number>` (main is never changed) and starts **Build gd_advance.tns** on it.  When that build is
  green, download the **gd_advance** artifact.  Happy with it?  Merge the branch (Pull request -> Merge).
  (Instead of step 3 above; the workflow runs the same script.  It needs `.github/workflows/add-custom-levels.yml`
  and `tools/add_custom_levels.sh` in your repository.)
- **On your computer:** do step 3, then `make`, the same as before.

Then copy `gd_advance.tns` to the calculator as before.

## 5. Playing your level

Your levels are placed **after** all the levels that come with the game, so they appear in the
**custom levels** list: on the title screen press the game's **R** button (the **X** key unless you
changed it in the settings menu), then move to the end of the list.  The levels in the main list
are only the first 18 (`NUM_MAIN_MENU_LEVELS` in `include/defines.h`).

Changing a level later: edit `mylevel.tmx` in Tiled, export the JSON again over the old file in
`my_levels/`, run `tools/add_custom_levels.sh` again, and rebuild.  To remove a level, delete its
`.json` from `my_levels/` and run the script again.

## What the converter insists on (from upstream's `export_levels.py`)

If the conversion stops with an error, it is almost always one of these:

- **Do not rename or delete the three layers** of the template: the converter looks for the exact names
  `l1`, `l2` and `SP`.
- **The map must have its properties** (Map -> Map Properties).  Without them the converter stops with "doesn't
  have attributes".
- **Color triggers** need their *Channel* (BG, GROUND, OBJ, LINE, 1, 2, 3 or 4), and *Copy from channel* may also
  be P1 or P2.  **Z index** is 0 to 30.
- **Teleport orbs and portals come in pairs**: a blue one and an orange one at exactly the same x, lined up to
  the pixel (select them and use the arrow keys in Tiled).  Otherwise it stops with "No orange teleport ...".
- **Difficulty** must be one of the names listed above, spelled exactly.
- **Song**: the converter writes it as `MOD_<name>`; this port has no sound, and `tools/gen_soundbank_stub.py`
  (run by the script) adds any name that is new, so the value does not matter.
- It needs **Python 3.12 or newer**; older versions stop with a syntax error.

## Things to know

- Because your levels go at the end of the list, the numbers of the existing levels do not change,
  so your progress on them should not be affected.  This has not been tested on a real save.
- If you updated the project to a newer upstream version first (see `tools/UPDATING.md`), run
  `tools/add_custom_levels.sh` **after** the update: the update script replaces `levels/`.
- The `Add custom levels` workflow has only had its syntax checked; it has not run on GitHub.
- Tested: on the PC test build, a copy of an existing level added through this script is
  converted, passes the project's level-data checks, loads from the custom list and plays for
  14,000 frames without errors.  Not tested: Tiled itself, and anything on a real calculator.
