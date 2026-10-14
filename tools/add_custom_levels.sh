#!/usr/bin/env bash
# add_custom_levels.sh - put your own levels into this calculator project.
#
#   1. design the level in Tiled (see tools/CUSTOM_LEVELS.md) and export it as JSON
#   2. copy the .json file into the my_levels/ folder of this project
#   3. run   tools/add_custom_levels.sh
#   4. build gd_advance.tns as usual
#
# Every .json in my_levels/ is added after the levels that come with the game, so they appear in
# the game's CUSTOM LEVELS list (title screen -> R button, which is X on the calculator unless you
# changed it).  Running the script again is safe: it always rebuilds the level files from upstream's
# levels plus everything in my_levels/.
#
# It uses the same upstream version as the project (written to UPSTREAM_VERSION.txt by
# update_from_upstream.sh; a project that was never updated is based on v0.9_beta).
# The old levels/ folder is kept in levels_backup_<date>/ in case you want it back.
#
# Needs: git, python3, tar.  UPSTREAM_URL can point at a fork or a local copy.
set -euo pipefail

cd "$(dirname "$0")/.."
ROOT="$PWD"
URL="${UPSTREAM_URL:-https://github.com/AleFunky/geometry_dash_advance.git}"

for tool in git python3 tar; do
    command -v "$tool" >/dev/null 2>&1 || { echo "error: '$tool' is not installed" >&2; exit 1; }
done
[ -d port ] && [ -d src ] || { echo "error: run this from the calculator project (the folder with port/ and src/)" >&2; exit 1; }

shopt -s nullglob
MINE=( my_levels/*.json )
[ ${#MINE[@]} -gt 0 ] || { echo "error: no .json files in my_levels/ - export your level from Tiled as JSON and copy it there" >&2; exit 1; }

if [ -f UPSTREAM_VERSION.txt ]; then
    REF="$(sed -n 's/^commit: //p' UPSTREAM_VERSION.txt)"
else
    REF="v0.9_beta"
fi
[ -n "$REF" ] || REF="v0.9_beta"

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

echo "1/4  downloading upstream ($REF) ..."
git clone --quiet "$URL" "$WORK/up"
git -C "$WORK/up" checkout --quiet "$REF"

echo "2/4  adding your levels ..."
NAMES=()
for f in "${MINE[@]}"; do
    name="$(basename "$f" .json)"
    case "$name" in
        *[!a-z0-9_]*|"") echo "error: '$f': use only lowercase letters, digits and _ in the file name" >&2; exit 1;;
        [0-9_]*) echo "error: '$f': the file name must start with a letter (it becomes part of names in the game's C code)" >&2; exit 1;;
    esac
    if [ -e "$WORK/up/levels/$name.json" ]; then
        echo "error: '$name' is already the name of a level that comes with the game - rename your file" >&2; exit 1
    fi
    cp "$f" "$WORK/up/levels/$name.json"
    NAMES+=( "$name" )
    echo "     + $name"
done

# upstream's list of levels (export_levels.sh has Windows line endings: strip them), then yours
LIST="$(tr -d '\r' < "$WORK/up/export_levels.sh" | sed -n '/^levels=(/,/^)/p' | sed '1d;$d' | tr -s ' \n' ' ')"
for n in "${NAMES[@]}"; do
    case " $LIST " in *" $n "*) ;; *) LIST="$LIST $n";; esac
done

echo "3/4  converting the levels ..."
# shellcheck disable=SC2086
( cd "$WORK/up" && python3 export_levels.py $LIST >"$WORK/export.log" 2>&1 ) \
    || { cat "$WORK/export.log" >&2; echo "error: the level export failed - see the message above (usually a problem inside the level)" >&2; exit 1; }

echo "4/4  installing the levels ..."
BACKUP="$ROOT/levels_backup_$(date -u +%Y%m%d_%H%M%S)"
mv "$ROOT/levels" "$BACKUP"
mkdir "$ROOT/levels"
( cd "$WORK/up/levels" && tar cf - --exclude='*.tmx' --exclude='*.json' . ) | tar xf - -C "$ROOT/levels"
python3 tools/gen_soundbank_stub.py "$ROOT"
python3 tools/gen_level_checks.py "$ROOT"

echo
echo "Done.  Added ${#NAMES[@]} level(s): ${NAMES[*]}   (old levels/ is in ${BACKUP#$ROOT/}/)"
echo "They are at the end of the CUSTOM LEVELS list (title screen, press R).  Build gd_advance.tns now."
