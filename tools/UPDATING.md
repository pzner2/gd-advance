# Getting a newer Geometry Dash Advance onto the calculator

This project is AleFunky's Geometry Dash Advance with a small set of edits that let it run on a
TI-Nspire CX II.  When AleFunky publishes something new, you do **not** redo the port: a script
downloads the new version, converts its levels, re-applies the calculator edits and replaces the
game files in this project.  Then you build `gd_advance.tns` exactly as before.

`UPSTREAM_VERSION.txt` (created by the first update) says which upstream version the project is
based on.  Before the first update the project is based on the v0.9_beta release.

New versions appear at https://github.com/AleFunky/geometry_dash_advance - look at "Releases" for
a numbered version (a *tag*, for example `v1.0_beta`), or use `main` for the very latest code.
Today there is no release newer than v0.9_beta, so `main` is the newer one.

## Way 1 - in the cloud (no tools needed on your computer)

One-time setup: make sure these four files are in your GitHub repository (same folders as here),
then commit them:

- `tools/update_from_upstream.sh`
- `tools/gen_soundbank_stub.py`
- `tools/port_changes.patch`
- `.github/workflows/update-from-upstream.yml`

To update:

1. Open the repository on github.com, click **Actions**, choose **Update from upstream**, click
   **Run workflow**, type the version (`main` or a tag such as `v1.0_beta`) and start it.
2. It finishes in about a minute.  It puts the updated project on a **new branch** called
   `upstream-<version>-<number>` - your main branch is never changed - and starts
   **Build gd_advance.tns** on that branch.  The first build after a long pause can take about 30
   minutes (it rebuilds the ARM toolchain); later ones take a few minutes.
3. When the build is green, open it and download the **gd_advance** artifact.  Copy
   `gd_advance.tns` to the calculator the same way as before.
4. Happy with it?  Merge the branch into main (Pull request -> Merge).  Not happy?  Delete the
   branch; nothing was lost.

If the workflow cannot push or start the build, check Settings -> Actions -> General ->
"Workflow permissions" and allow read and write permissions.

## Way 2 - on your own computer

Needs `git`, `python3`, `patch` and `tar` (Linux, macOS, WSL and GitHub Codespaces have them).
From the project folder:

    tools/update_from_upstream.sh            # newest main
    tools/update_from_upstream.sh v1.0_beta  # a release tag

Your old `src/`, `include/`, `graphics/` and `levels/` are moved into `update_backup_<date>/`
(to undo, move them back).  Then build as usual (`make`, or push to GitHub and use **Build
gd_advance.tns**).

## When the update stops with "CONFLICT"

Your project was not changed.  Upstream edited a place that the calculator version also edited, so
the script cannot decide by itself.  The half-updated source is in `update_failed/` (in the cloud:
the `update_failed` artifact of the run), and every `something.c.rej` file lists the edits that
did not fit.  Two ways forward:

- Send me the `.rej` files and the matching upstream lines; I merge them and give you a new
  `tools/port_changes.patch`.
- Or do it by hand: open `src/x.c.rej`, find the same spot in `src/x.c`, and make the same change.
  Almost all calculator edits are one of these:
  1. deleting calls to the sound code (`mmStart`, `mmStop`, `mmEffect`, anything starting with
     `mm`, and the `SFX_` / `MOD_` arguments that go with them);
  2. renaming the game's `main()` to `game_main()` (`src/main.c`);
  3. small bounds fixes so a bad array index cannot crash the calculator;
  4. the debug cheats being switched off.

## When the build stops with a compile error

- `'MOD_something' undeclared` or `'SFX_something' undeclared`: run
  `python3 tools/gen_soundbank_stub.py .` (the update script already does this) and build again.
- A call to a function starting with `mm`: it is sound code.  Delete the call, or ask me.
- Anything else: copy the first error line (and the file name before it) to me.

## Things to know

- **Saved progress:** `gd_advance.sav.tns` is always the same size (4096 bytes), so the game
  always loads it.  If upstream changed how progress is laid out inside the save, your old
  progress could show up scrambled.  Keep a copy of the file before trying a new version; to
  start fresh, delete it from the calculator.  Your key bindings and settings
  (`gd_advance.cfg.tns`) are not affected by game updates.
- **Self-tests:** the cloud build also runs `tests/run_tests.sh` and reports the result without
  ever blocking the build.  After an update its two "regression" lines will show a mismatch,
  because they compare the picture against the *old* game; that is expected.  The other checks
  (arithmetic, renderer, levels, timing) should still pass.  On a computer, `REBASE=1 tests/run_tests.sh`
  accepts the new game's pictures as the new reference once you have looked at the result.
- **New levels:** they come along automatically.  To add a level of your own, see the custom-level
  guide.
