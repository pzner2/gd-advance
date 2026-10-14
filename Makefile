# Makefile - Geometry Dash Advance for the TI-Nspire CX II (Ndless r2022, OS 6.2.0.333)
#
#   make                -> gd_advance.tns  (+ gd_advance.prg.tns, the same program with the
#                          compatibility loader on top; either file runs on Ndless r2022)
#   make clean
#   make level_checks   -> regenerate port/level_checks.h after changing a level (needs python3)
#
# Needs the Ndless SDK on the PATH (nspire-gcc, nspire-ld, genzehn, make-prg), see README.md.
# Run make from the project root: the data files include their binaries by relative path.
#
# Options (pass on the command line):
#   EXTRA_CFLAGS="-DGD_TIMER_FORCE=0"   no hardware timer, wall-clock pacing only
#                                       (=1: first timer only, =2: second timer only)
#   ZEHN_EXTRA="--compress"             smaller .tns, slower to start
#   OPT=-O3                             optimisation level (default -O2)

EXE      := gd_advance
NAME     := Geometry Dash Advance

CC       := nspire-gcc
LD       := nspire-ld
GENZEHN  := genzehn
MAKEPRG  := make-prg

OPT      ?= -O2
EXTRA_CFLAGS ?=
ZEHN_EXTRA   ?=

BUILD    := build/nspire

# ---- sources ---------------------------------------------------------------
# the game (unchanged apart from the documented port fixes), its level and graphics data ...
GAME_C   := $(wildcard src/*.c) $(wildcard src/menus/*.c) \
            $(shell find levels graphics -name '*.c' | sort)
DATA_S   := $(shell find levels graphics -name '*.s' | sort)

# ... and the port layer (platform_host.c is the PC test harness and is not part of this build)
PORT_C   := port/frame.c port/level_loader.c port/math_port.c port/nspire_timer.c \
            port/pacer.c port/physics.c port/platform_nspire.c port/port_main.c \
            port/render.c port/save_port.c port/scale.c port/overlay.c port/hud.c port/settings.c \
            port/shim/tonc_shim.c port/shim/tonc_sin_lut.c port/shim/tonc_tte.c

OBJS     := $(patsubst %.c,$(BUILD)/%.o,$(GAME_C) $(PORT_C)) \
            $(patsubst %.s,$(BUILD)/%.o,$(DATA_S))

# ---- flags -----------------------------------------------------------------
# -marm            Ndless entry code must be ARM state
# -funsigned-char  the GBA toolchain's default; the game's text and tables assume it
# -fwrapv          fixed-point maths relies on two's-complement wrap-around
# -iquote ...      the game's own include/math.h must NOT shadow the toolchain's <math.h>
#                  (physics_defines.h uses sqrt() of constants), so game directories are
#                  searched for "quoted" includes only; port/shim provides <tonc.h>
CFLAGS   := -std=gnu99 -marm $(OPT) -funsigned-char -fwrapv -fno-strict-aliasing -w \
            -Iport/shim -Iport \
            -iquote include -iquote include/menus -iquote levels -iquote src -iquote . \
            -MMD -MP $(EXTRA_CFLAGS)
ASFLAGS  := -marm -Wa,-I.
LDFLAGS  :=
ZEHNFLAGS := --name "$(NAME)" --240x320-support true $(ZEHN_EXTRA)

# ---- rules -----------------------------------------------------------------
all: $(EXE).tns $(EXE).prg.tns
	@echo "Built $(EXE).tns and $(EXE).prg.tns - copy one of them to the calculator."

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%.o: %.s
	@mkdir -p $(dir $@)
	$(CC) $(ASFLAGS) -c $< -o $@

$(EXE).elf: $(OBJS)
	$(LD) $(LDFLAGS) $(OBJS) -o $@

$(EXE).tns: $(EXE).elf
	$(GENZEHN) --input $< --output $@ $(ZEHNFLAGS)

$(EXE).prg.tns: $(EXE).tns
	$(MAKEPRG) $< $@

level_checks:
	python3 tools/gen_level_checks.py . port/level_checks.h

clean:
	rm -rf $(BUILD) $(EXE).elf $(EXE).tns $(EXE).prg.tns

.PHONY: all clean level_checks

-include $(OBJS:.o=.d)
