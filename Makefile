# Ridgeline's own examples and tests. For a game of your own, see ridgeline.mk.
#
#     make          the example ROMs, in build/
#     make test     build and run every test (about 25 minutes; fetches mGBA once)
#     make check    only the quick ones (about two minutes)
#     make clean
#
# Needs arm-none-eabi-gcc and Python 3 with numpy and Pillow. docs/FIRST_GAME.md says how
# to get them.
ifeq ($(filter grouped-target,$(.FEATURES)),)
$(error This needs GNU make 4.3 or newer; yours is $(MAKE_VERSION). On a Mac: brew install make, then use gmake)
endif
ifneq ($(and $(DEVKITARM),$(wildcard $(DEVKITARM)/bin/arm-none-eabi-gcc*)),)
PREFIX  ?= $(DEVKITARM)/bin/arm-none-eabi-
endif
PREFIX  ?= arm-none-eabi-
GBAFIX  ?= $(firstword $(if $(DEVKITPRO),$(wildcard $(DEVKITPRO)/tools/bin/gbafix*)) gbafix)
PYTHON  ?= python3
export PREFIX PYTHON GBAFIX
# Smallest map plane the renderer supports, as a power of two: a 1024 map with the
# default plan needs 8, a 512 map 7, a 256 map 6. Higher saves IWRAM.
PLANES_FROM ?= 8
B       := build
ASFLAGS := -mcpu=arm7tdmi -mthumb-interwork
ARCH    := $(ASFLAGS) -mtune=arm7tdmi
CFLAGS  := $(ARCH) -mthumb -O2 -g -Wall -Wextra -ffreestanding -fno-strict-aliasing -Iinclude -I$(B)
LIBOBJ  := $(B)/rl_core.o $(B)/rl_column.o $(B)/rl_objects.o $(B)/rl_object_column.o \
           $(B)/rl_changes.o $(B)/rl_changed_column.o $(B)/rl_play.o $(B)/rl_sine.o
ART     := examples/flyover/art

all: $(B)/flyover.gba $(B)/fivefires.gba $(B)/hwcheck.gba
bench: $(B)/bench.gba $(B)/project.gba $(B)/occlude.gba $(B)/change.gba $(B)/play.gba $(B)/sound_test.gba $(B)/gamebot.gba

$(B)/libridgeline.a: $(LIBOBJ)
	$(PREFIX)ar rcs $@ $^
$(B)/%.o: src/%.c include/ridgeline.h src/rl_internal.h | $(B)
	$(PREFIX)gcc $(CFLAGS) -c $(filter %.c,$^) -o $@
$(B)/%.o: src/%.s | $(B)
	$(PREFIX)as $(ASFLAGS) --defsym RL_PLANES_FROM=$(PLANES_FROM) $< -o $@
$(B)/crt0.o: platform/crt0.s | $(B)
	$(PREFIX)as $(ASFLAGS) $< -o $@

$(ART)/height.png $(ART)/colour.png $(ART)/places.txt $(ART)/sites.h &: tools/mkland.py
	$(PYTHON) tools/mkland.py $(ART)
$(ART)/objects.txt: examples/flyover/mkart.py
	$(PYTHON) examples/flyover/mkart.py $(ART)
$(B)/objects.s $(B)/objects.h $(B)/objects.json &: $(ART)/objects.txt $(ART)/places.txt tools/mkobjects.py | $(B)
	$(PYTHON) tools/mkobjects.py $(ART)/objects.txt $(B)/objects --place $(ART)/places.txt
$(B)/highlands.s $(B)/highlands.h $(B)/highlands.bin &: $(ART)/height.png $(ART)/colour.png $(B)/objects.json tools/mkmap.py | $(B)
	$(PYTHON) tools/mkmap.py $(ART)/height.png $(ART)/colour.png $(B)/highlands --haze 190,206,230 --objects $(B)/objects.json
$(B)/highlands.o: $(B)/highlands.s $(B)/highlands.bin
	$(PREFIX)as $(ASFLAGS) $< -o $@
$(B)/objects.o: $(B)/objects.s
	$(PREFIX)as $(ASFLAGS) $< -o $@

# Sound for the demo: Maxmod, and a sound bank. The bank is kept with the source, so
# mmutil is needed only to change it: `make sounds MMUTIL=/path/to/mmutil`.
MM      := third_party/maxmod
MMOBJ   := $(patsubst $(MM)/source/%.s,$(B)/%.o,$(wildcard $(MM)/source/*.s))
SOUND   := examples/flyover/sound
MMUTIL  ?= mmutil
$(B)/mm_%.o: $(MM)/source/mm_%.s | $(B)
	$(PREFIX)gcc -x assembler-with-cpp $(ASFLAGS) -DSYS_GBA -DUSE_IWRAM -Wa,--no-warn -I$(MM)/asm_include -c $< -o $@
$(B)/libmaxmod.a: $(MMOBJ)
	$(PREFIX)ar rcs $@ $^
$(B)/sound.o: extras/sound.c extras/sound.h include/ridgeline.h | $(B)
	$(PREFIX)gcc $(CFLAGS) -isystem $(MM)/include -D__GBA__ -c $< -o $@
$(B)/soundbank.o: $(SOUND)/soundbank.bin
	printf '.section .rodata\n.align 2\n.global soundbank\nsoundbank: .incbin "$<"\n' | $(PREFIX)as $(ASFLAGS) -o $@ -
sounds:
	$(PYTHON) examples/flyover/mksound.py $(B)/sound
	cd $(B)/sound && $(abspath $(MMUTIL)) explore.xm battle.xm fire.wav blast.wav crumble.wav throw.wav splash.wav pop.wav step.wav growl.wav -osoundbank.bin -hsoundbank.h
	cp $(B)/sound/soundbank.bin $(B)/sound/soundbank.h $(SOUND)/
$(B)/flyover.elf $(B)/hwcheck.elf: $(B)/sound.o $(B)/soundbank.o $(B)/libmaxmod.a

# The game. Same land as the demo, reworked, with its own objects and sounds.
G       := examples/fivefires
$(G)/art/world.h $(G)/art/places.txt $(G)/art/height.png $(G)/art/colour.png $(G)/art/routes.bin &: $(G)/mkworld.py $(ART)/height.png $(ART)/colour.png $(ART)/places.txt $(ART)/sites.h
	$(PYTHON) $(G)/mkworld.py $(ART) $(G)/art
$(G)/art/objects.txt $(G)/art/sprites.h &: $(G)/mkart.py examples/flyover/mkart.py
	$(PYTHON) $(G)/mkart.py $(G)/art
$(B)/things.s $(B)/things.h $(B)/things.json &: $(G)/art/objects.txt $(G)/art/places.txt tools/mkobjects.py | $(B)
	$(PYTHON) tools/mkobjects.py $(G)/art/objects.txt $(B)/things --place $(G)/art/places.txt
$(B)/valley.s $(B)/valley.h $(B)/valley.bin &: $(G)/art/height.png $(G)/art/colour.png $(B)/things.json tools/mkmap.py | $(B)
	$(PYTHON) tools/mkmap.py $(G)/art/height.png $(G)/art/colour.png $(B)/valley --haze 190,206,230 --objects $(B)/things.json
$(B)/valley.o: $(B)/valley.s $(B)/valley.bin
	$(PREFIX)as $(ASFLAGS) $< -o $@
$(B)/things.o: $(B)/things.s
	$(PREFIX)as $(ASFLAGS) $< -o $@
$(B)/soundbank5.o: $(G)/sound/soundbank.bin
	printf '.section .rodata\n.align 2\n.global soundbank\nsoundbank: .incbin "$<"\n' | $(PREFIX)as $(ASFLAGS) -o $@ -
$(B)/display.o: $(G)/display.c $(G)/display.h $(G)/font.h $(G)/art/sprites.h include/ridgeline.h
	$(PREFIX)gcc $(CFLAGS) -c $< -o $@
GAMEDEPS := $(G)/main.c $(G)/display.h $(G)/art/sprites.h $(G)/art/world.h $(G)/sound/soundbank.h $(B)/valley.h $(B)/things.h include/ridgeline.h
GAMEOBJ  := $(B)/routes.o $(B)/display.o $(B)/sound.o $(B)/soundbank5.o $(B)/crt0.o $(B)/valley.o $(B)/things.o $(B)/libridgeline.a $(B)/libmaxmod.a
$(B)/game.o: $(GAMEDEPS)
	$(PREFIX)gcc $(CFLAGS) -iquote $(G) -iquote extras -c $< -o $@
$(B)/routes.o: $(G)/routes.s $(G)/art/routes.bin | $(B)
	$(PREFIX)gcc $(ARCH) -c $< -o $@
$(B)/fivefires.elf: $(B)/game.o $(GAMEOBJ) platform/gba.ld
	$(PREFIX)gcc $(ARCH) -mthumb -nostartfiles -T platform/gba.ld -Wl,--no-warn-rwx-segments $(filter %.o,$^) $(filter %.a,$^) -lc -lgcc -o $@
# The same game played by itself, for tests/game.
$(B)/gamebot.o: $(GAMEDEPS) tests/game/bot.h
	$(PREFIX)gcc $(CFLAGS) -DBOT -iquote $(G) -iquote extras -iquote tests/game -c $< -o $@
$(B)/gamebot.elf: $(B)/gamebot.o $(GAMEOBJ) platform/gba.ld
	$(PREFIX)gcc $(ARCH) -mthumb -nostartfiles -T platform/gba.ld -Wl,--no-warn-rwx-segments $(filter %.o,$^) $(filter %.a,$^) -lc -lgcc -o $@
sounds5:
	$(PYTHON) $(G)/mksound.py $(B)/sound5
	cd $(B)/sound5 && $(abspath $(MMUTIL)) explore.xm battle.xm king.xm home.xm fire.wav blast.wav crumble.wav throw.wav splash.wav pop.wav step.wav growl.wav light.wav hurt.wav heal.wav roar.wav stomp.wav wind.wav -osoundbank.bin -hsoundbank.h
	cp $(B)/sound5/soundbank.bin $(B)/sound5/soundbank.h $(G)/sound/

$(B)/highlands_sum.h: $(B)/highlands.bin
	$(PYTHON) -c "import array; d=array.array('I',open('$<','rb').read()); n=len(d)//8*8; print('#define HIGHLANDS_WORDS %d\n#define HIGHLANDS_SUM 0x%08Xu'%(n,sum(d[:n])&0xFFFFFFFF))" > $@
$(B)/hwcheck.o: examples/hwcheck/main.c examples/hwcheck/font.h examples/hwcheck/expected.h extras/sound.h $(B)/highlands_sum.h $(B)/highlands.h $(B)/objects.h include/ridgeline.h
	$(PREFIX)gcc $(CFLAGS) -Iextras -Iexamples/flyover -c $< -o $@

$(B)/flyover.o: extras/sound.h $(ART)/sites.h examples/flyover/main.c examples/flyover/sprites.h $(B)/highlands.h $(B)/objects.h include/ridgeline.h
	$(PREFIX)gcc $(CFLAGS) -Iextras -c $(filter %.c,$^) -o $@
$(B)/bench.o: tests/bench/main.c $(B)/highlands.h $(B)/objects.h include/ridgeline.h
	$(PREFIX)gcc $(CFLAGS) -c $(filter %.c,$^) -o $@

$(B)/sound_test.o: tests/sound/main.c extras/sound.h $(B)/highlands.h $(B)/objects.h include/ridgeline.h
	$(PREFIX)gcc $(CFLAGS) -Iextras -Iexamples/flyover -c $< -o $@
$(B)/sound_test.elf: $(B)/sound.o $(B)/soundbank.o $(B)/libmaxmod.a
$(B)/play.o: tests/play/main.c $(B)/highlands.h $(B)/objects.h include/ridgeline.h
	$(PREFIX)gcc $(CFLAGS) -c $(filter %.c,$^) -o $@
$(B)/change.o: tests/change/main.c $(B)/highlands.h $(B)/objects.h include/ridgeline.h
	$(PREFIX)gcc $(CFLAGS) -c $(filter %.c,$^) -o $@
$(B)/occlude.o: tests/occlude/main.c $(B)/highlands.h include/ridgeline.h
	$(PREFIX)gcc $(CFLAGS) -c $(filter %.c,$^) -o $@
$(B)/project.o: tests/project/main.c $(B)/highlands.h $(B)/objects.h include/ridgeline.h
	$(PREFIX)gcc $(CFLAGS) -c $(filter %.c,$^) -o $@

$(B)/%.elf: $(B)/%.o $(B)/crt0.o $(B)/highlands.o $(B)/objects.o $(B)/libridgeline.a platform/gba.ld
	$(PREFIX)gcc $(ARCH) -mthumb -nostartfiles -T platform/gba.ld -Wl,--no-warn-rwx-segments $(filter %.o,$^) $(filter %.a,$^) -lc -lgcc -o $@
$(B)/%.gba: $(B)/%.elf
	$(PREFIX)objcopy -O binary $< $@
	@$(PYTHON) tools/romheader.py $@ --gbafix "$(GBAFIX)"

$(B):
	mkdir -p $@
clean:
	rm -rf $(B)

# Tests run ROMs without a window, in tests/gbarun, which is built on mGBA.
GBARUN  ?= $(B)/gbarun
ifeq ($(GBARUN),$(B)/gbarun)
$(GBARUN): tests/gbarun/gbarun.c tests/gbarun/build.sh
	sh tests/gbarun/build.sh
endif
QUICK   := first project occlude play change
check: bench $(GBARUN)
	@for t in $(QUICK); do echo "== $$t"; $(PYTHON) tests/$$t/run.py $(GBARUN) || exit 1; done
	@echo "== game routes"; $(PYTHON) tests/game/routes.py
test: check
	@echo "== sound"; $(PYTHON) tests/sound/run.py $(GBARUN)
	@echo "== game walk"; $(PYTHON) tests/game/walk.py $(GBARUN)
	@for k in 0 1 2; do echo "== game, player $$k"; $(PYTHON) tests/game/run.py $(GBARUN) $$k | grep -v "walk\|glide\|fallen\|won\|title\|intro\|ending " ; done
.PHONY: all bench check test sounds sounds5 clean
.PRECIOUS: $(B)/%.o $(B)/%.elf
