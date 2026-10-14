#!/bin/bash
# run_tests.sh - builds the PC test build of the port and runs every automatic check.
# Needs: gcc, make, python3 (+ Pillow is NOT required). Run from the project root:  tests/run_tests.sh
# REBASE=1 tests/run_tests.sh  accepts the current frame hashes as the new expected ones (after an upstream update).
set -u
REBASE=${REBASE:-0}
cd "$(dirname "$0")/.."
FLAGS="-std=gnu99 -funsigned-char -fwrapv -fno-strict-aliasing -w"
INC="-Iport/shim -Iport -iquote include -iquote include/menus -iquote levels -iquote src -iquote ."
fail=0
step() { printf "%-62s" "$1"; }
ok()   { echo "PASS${1:+  ($1)}"; }
bad()  { echo "FAIL${1:+  ($1)}"; fail=$((fail+1)); }

step "PC test build (make -f Makefile.host)"
make -f Makefile.host -j4 >/tmp/gd_build.log 2>&1 && ok || { bad; tail -5 /tmp/gd_build.log; }

step "level checksum table is up to date"
python3 tools/gen_level_checks.py . /tmp/level_checks_new.h >/dev/null && cmp -s /tmp/level_checks_new.h port/level_checks.h && ok || bad "run: make level_checks"

step "game start-up: arithmetic + level-data self-tests"
out=$(./gd_host 5 "" "" /tmp/gd_t 2>&1); echo "$out" | grep -q FATAL && bad "$(echo "$out" | grep FATAL | head -1)" || ok

while read -r frames script expected; do
  case "$frames" in \#*|"") continue;; esac
  step "regression: $frames frames, every pixel hashed"
  got=$(./gd_host "$frames" "$script" "" /tmp/gd_t 2>&1 | grep -o 'fullhash [0-9a-f]*' | cut -d' ' -f2)
  if [ "$REBASE" = 1 ] && [ -n "$got" ]; then
    # write a new file and rename it over the old one: this loop is still reading the old file
    awk -v f="$frames" -v s="$script" -v g="$got" '$1==f && $2==s {$3=g} {print}' tests/regress_expected.txt > tests/.regress_expected.new && mv -f tests/.regress_expected.new tests/regress_expected.txt
    ok "rebased to $got"
  else
    [ "$got" = "$expected" ] && ok "$got" || bad "got $got, expected $expected"
  fi
done < tests/regress_expected.txt

step "60 FPS pacer simulation (8 scenarios)"
gcc -O1 $FLAGS -o /tmp/pacer_test tests/pacer_test.c port/pacer.c -lm && /tmp/pacer_test >/tmp/pacer.log 2>&1 && ok || { bad; cat /tmp/pacer.log; }

step "hardware timer start-up / validation / restore"
gcc -O1 $FLAGS -DGD_HW_SIM -o /tmp/timer_test tests/timer_sim_test.c port/nspire_timer.c && /tmp/timer_test >/tmp/timer.log 2>&1 && ok || { bad; cat /tmp/timer.log; }

step "renderer vs reference renderer (3000 random GBA states)"
gcc -O1 $FLAGS -Iport -Iport/shim -o /tmp/render_fuzz tests/render_fuzz.c tests/render_ref.c port/render.c port/shim/tonc_shim.c port/shim/tonc_sin_lut.c && /tmp/render_fuzz 3000 >/tmp/fuzz.log 2>&1 && ok || { bad; tail -3 /tmp/fuzz.log; }

OBJS=$(find build/host -name '*.o' | grep -v 'port/port_main.o')
step "level decoder vs independent decoder (all levels)"
gcc -O1 $FLAGS $INC -c tests/level_dump.c -o /tmp/level_dump.o && gcc -o /tmp/level_dump /tmp/level_dump.o $OBJS 2>/dev/null && /tmp/level_dump /tmp/level_dump.bin >/dev/null && python3 tests/level_check.py /tmp/level_dump.bin . >/tmp/levels.log 2>&1 && ok "$(tail -1 /tmp/levels.log)" || { bad; tail -3 /tmp/levels.log; }

step "level data integrity check (damage detection)"
gcc -O1 $FLAGS $INC -c tests/level_verify_test.c -o /tmp/lvt.o && gcc -o /tmp/lvt /tmp/lvt.o $OBJS 2>/dev/null && /tmp/lvt >/tmp/lvt.log 2>&1 && ok || { bad; cat /tmp/lvt.log; }

echo; [ $fail -eq 0 ] && echo "ALL CHECKS PASSED" || echo "$fail CHECK(S) FAILED"
exit $fail
