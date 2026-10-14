#!/usr/bin/env bash
# update_from_upstream.sh - bring a newer version of AleFunky's Geometry Dash Advance into this
# calculator project.
#
#   tools/update_from_upstream.sh            # newest "main"
#   tools/update_from_upstream.sh v1.0_beta  # a release tag (or any branch / commit)
#
# What it does (nothing in your project is touched until step 4 has succeeded):
#   1. downloads the upstream source at the version you asked for
#   2. converts its level files (.tmx/.json) into the assembler/C files the game builds from
#   3. applies tools/port_changes.patch - the few edits that make the original GBA game run on the
#      calculator (no audio, main() renamed, small safety fixes) - and removes the audio-only files
#   4. moves your old src/ include/ graphics/ levels/ into update_backup_<date>/ and puts the new
#      ones in place
#   5. refreshes the stand-in sound header and the level data checks
#
# If step 3 reports conflicts, upstream changed code that the port also changed.  Nothing is
# replaced; the half-patched source is left in update_failed/ with *.rej files showing exactly
# which edits did not fit.  See tools/UPDATING.md for how to fix those by hand.
#
# Needs: git, python3, patch, tar (Linux, macOS, WSL, GitHub Codespaces and GitHub Actions have them).
# UPSTREAM_URL can point at a fork or a local copy.
set -euo pipefail

cd "$(dirname "$0")/.."
ROOT="$PWD"
REF="${1:-main}"
URL="${UPSTREAM_URL:-https://github.com/AleFunky/geometry_dash_advance.git}"

for tool in git python3 patch tar; do
    command -v "$tool" >/dev/null 2>&1 || { echo "error: '$tool' is not installed" >&2; exit 1; }
done
[ -f tools/port_changes.patch ] || { echo "error: tools/port_changes.patch is missing" >&2; exit 1; }
[ -d port ] && [ -d src ] || { echo "error: run this from the calculator project (the folder with port/ and src/)" >&2; exit 1; }

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

echo "1/5  downloading upstream ($REF) ..."
git clone --quiet "$URL" "$WORK/up"
git -C "$WORK/up" checkout --quiet "$REF"
COMMIT="$(git -C "$WORK/up" rev-parse --short HEAD)"
SUBJECT="$(git -C "$WORK/up" log -1 --format=%s)"
echo "     upstream commit $COMMIT: $SUBJECT"

echo "2/5  converting the levels ..."
shopt -s nullglob
MINE=( my_levels/*.json )
if [ ${#MINE[@]} -eq 0 ]; then
    # export_levels.sh is saved with Windows line endings; bash chokes on those, so strip them first
    ( cd "$WORK/up" && tr -d '\r' < export_levels.sh | bash >"$WORK/export.log" 2>&1 ) \
        || { cat "$WORK/export.log" >&2; echo "error: the level export failed" >&2; exit 1; }
else
    # you have levels of your own in my_levels/: add them after upstream's list (see tools/CUSTOM_LEVELS.md)
    LIST="$(tr -d '\r' < "$WORK/up/export_levels.sh" | sed -n '/^levels=(/,/^)/p' | sed '1d;$d' | tr -s ' \n' ' ')"
    [ -n "$LIST" ] || { echo "error: could not read upstream's level list; remove my_levels/ for now and ask for help" >&2; exit 1; }
    for f in "${MINE[@]}"; do
        name="$(basename "$f" .json)"
        case "$name" in
            *[!a-z0-9_]*|""|[0-9_]*) echo "error: my_levels/$f: use lowercase letters, digits and _ only, starting with a letter" >&2; exit 1;;
        esac
        if [ -e "$WORK/up/levels/$name.json" ]; then
            echo "error: upstream now has a level called '$name' - rename my_levels/$name.json" >&2; exit 1
        fi
        cp "$f" "$WORK/up/levels/$name.json"
        LIST="$LIST $name"
        echo "     + your level: $name"
    done
    # shellcheck disable=SC2086
    ( cd "$WORK/up" && python3 export_levels.py $LIST >"$WORK/export.log" 2>&1 ) \
        || { cat "$WORK/export.log" >&2; echo "error: the level export failed" >&2; exit 1; }
fi

echo "3/5  applying the calculator changes ..."
mkdir "$WORK/new"
cp -r "$WORK/up/src" "$WORK/up/include" "$WORK/up/graphics" "$WORK/new/"
# audio-only files: the calculator version has no sound code
rm -rf "$WORK/new/include/libsavgba" "$WORK/new/include/mgba_log.h" \
       "$WORK/new/include/menus/sound_test.h" "$WORK/new/src/menus/sound_test.c" "$WORK/new/src/math.s"
if ! ( cd "$WORK/new" && patch -p1 --forward --no-backup-if-mismatch -s < "$ROOT/tools/port_changes.patch" ); then
    rm -rf "$ROOT/update_failed"
    mkdir "$ROOT/update_failed"
    cp -r "$WORK/new/." "$ROOT/update_failed/"
    echo >&2
    echo "CONFLICT: upstream changed code that the calculator version also changed." >&2
    echo "Your project was NOT modified.  Files that did not fit:" >&2
    ( cd "$ROOT/update_failed" && find . -name '*.rej' | sed 's/\.rej$//' | sort ) >&2
    echo "The half-patched source and the *.rej files are in update_failed/ - see tools/UPDATING.md." >&2
    exit 2
fi
find "$WORK/new" \( -name '*.orig' -o -name '*.rej' \) -delete

echo "4/5  replacing src/, include/, graphics/, levels/ (old ones go to the backup folder) ..."
BACKUP="$ROOT/update_backup_$(date -u +%Y%m%d_%H%M%S)"
mkdir "$BACKUP"
for d in src include graphics levels; do mv "$ROOT/$d" "$BACKUP/$d"; done
cp port/level_checks.h "$BACKUP/level_checks.h" 2>/dev/null || true
cp port/shim/soundbank.h "$BACKUP/soundbank.h"
mv "$WORK/new/src" "$WORK/new/include" "$WORK/new/graphics" "$ROOT/"
# only the generated level files and the two how-to notes; the editable .tmx/.json maps stay upstream
mkdir "$ROOT/levels"
( cd "$WORK/up/levels" && tar cf - --exclude='*.tmx' --exclude='*.json' . ) | tar xf - -C "$ROOT/levels"

echo "5/5  refreshing the sound stand-in and the level data checks ..."
python3 tools/gen_soundbank_stub.py "$ROOT"
python3 tools/gen_level_checks.py "$ROOT"

printf 'upstream: %s\nref: %s\ncommit: %s\nsubject: %s\nupdated: %s\n' \
    "$URL" "$REF" "$COMMIT" "$SUBJECT" "$(date -u +%Y-%m-%d)" > UPSTREAM_VERSION.txt

echo
echo "Done.  Project is now based on upstream $REF ($COMMIT).  Old files: ${BACKUP#$ROOT/}/"
echo "Next: build gd_advance.tns the same way as before (make, or the GitHub 'Build gd_advance.tns' action)."
echo "If the build stops with a compile error, see tools/UPDATING.md."
