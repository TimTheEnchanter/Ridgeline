# Ridgeline's build rules for your own game. Your Makefile needs two lines:
#
#     RIDGELINE := ../ridgeline
#     include $(RIDGELINE)/ridgeline.mk
#
# and any of these settings between them:
#
#     NAME      := mygame               the ROM becomes mygame.gba
#     TITLE     := MY GAME              in the ROM's header, 12 letters at most
#     CODE      := AMYG                 four letters, also in the header
#     SOURCES   := main.c               C files; every .c in the folder if left out
#     HEIGHT    := art/height.png       the land: square, 256, 512 or 1024 across
#     COLOUR    :=                      a colour picture of your own; made for you if empty
#     PLACES    :=                      a list of props of your own; made for you if empty
#     OBJECTS   := art/objects.txt      the pictures of things
#     SEA       := 30                   heights up to this are water (also SEA in C)
#     TREES     := 700                  how many props to plant
#     PLANT     := oak=6,pine=3,bush=3  which, and how common each is
#     HAZE      := 190,206,230          the colour of far away (LAND_HAZE in C)
#     PLAN      :=                      drawing distance; see tools/mkmap.py -h
#     SOUNDBANK := sound/soundbank.bin  adds Maxmod and extras/sound.c
#
# In C, #include "land.h" gives the map `land`, and "things.h" gives the pictures by
# name and the planted props as `things_scenery`.

ifeq ($(filter grouped-target,$(.FEATURES)),)
$(error This needs GNU make 4.3 or newer; yours is $(MAKE_VERSION). On a Mac: brew install make, then use gmake)
endif

NAME    ?= game
TITLE   ?= $(NAME)
CODE    ?= ARDG
SOURCES ?= $(wildcard *.c)
HEIGHT  ?= art/height.png
COLOUR  ?=
PLACES  ?=
OBJECTS ?= art/objects.txt
SEA     ?= 30
TREES   ?= 700
PLANT   ?= oak=6,pine=3,bush=3
HAZE    ?= 190,206,230
SOUNDBANK ?=
B       ?= build
PYTHON  ?= python3

# devkitPro's tools if they are installed, else whatever is on the path.
ifneq ($(and $(DEVKITARM),$(wildcard $(DEVKITARM)/bin/arm-none-eabi-gcc*)),)
PREFIX  ?= $(DEVKITARM)/bin/arm-none-eabi-
endif
PREFIX  ?= arm-none-eabi-
GBAFIX  ?= $(firstword $(if $(DEVKITPRO),$(wildcard $(DEVKITPRO)/tools/bin/gbafix*)) gbafix)

ifeq ($(wildcard $(RIDGELINE)/include/ridgeline.h),)
$(error Cannot find Ridgeline in "$(RIDGELINE)". Set RIDGELINE in your Makefile to where it is)
endif
ifeq ($(MAKECMDGOALS),clean)
else ifeq ($(shell $(PREFIX)gcc -dumpversion 2>/dev/null),)
$(error Cannot run $(PREFIX)gcc. See "What you need" in Ridgeline's docs/FIRST_GAME.md)
else ifneq ($(shell $(PYTHON) -c "import numpy, PIL; print(1)" 2>/dev/null),1)
$(error $(PYTHON) needs numpy and Pillow. See "What you need" in Ridgeline's docs/FIRST_GAME.md)
else ifeq ($(wildcard $(HEIGHT)),)
$(error There is no $(HEIGHT). Make one with: $(PYTHON) $(RIDGELINE)/tools/island.py $(HEIGHT))
endif

# The view must stay under half the map, and the renderer is built for the map's size.
SIZE    := $(if $(wildcard $(HEIGHT)),$(shell $(PYTHON) -c "from PIL import Image; print(Image.open('$(HEIGHT)').size[0])"))
PLAN_256  := 1:0:0 1:0:0 1:0:8 2:0:18 2:1:38
PLAN_512  := 1:0:0 1:0:0 2:0:0 2:1:6 4:1:18 4:1:38
PLAN_1024 := 1:0:0 1:0:0 2:0:0 2:1:4 4:1:10 4:1:18 8:2:32 8:2:50
PLAN    ?= $(PLAN_$(SIZE))
PLANES_256 := 6
PLANES_512 := 7
PLANES_1024 := 8
PLANES_FROM ?= $(or $(PLANES_$(SIZE)),6)

R       := $(RIDGELINE)
MM      := $(R)/third_party/maxmod
ARCH    := -mcpu=arm7tdmi -mthumb-interwork
CFLAGS  += $(ARCH) -mtune=arm7tdmi -mthumb -O2 -g -Wall -ffreestanding -fno-strict-aliasing \
           -DSEA=$(SEA) -I$(R)/include -I$(R)/extras -I$(B) $(if $(SOUNDBANK),-DWITH_SOUND -isystem $(MM)/include -D__GBA__ -I$(dir $(SOUNDBANK)))
ENGINE  := $(patsubst $(R)/src/%,$(B)/rl/%.o,$(wildcard $(R)/src/*.c $(R)/src/*.s))
EXTRAS  := $(B)/rl/gba.c.o $(B)/rl/hud.c.o $(if $(SOUNDBANK),$(B)/rl/sound.c.o)
MAXMOD  := $(if $(SOUNDBANK),$(patsubst $(MM)/source/%,$(B)/mm/%.o,$(wildcard $(MM)/source/*.s)))
OWN     := $(patsubst %,$(B)/%.o,$(SOURCES))
LINK    := $(B)/crt0.o $(OWN) $(EXTRAS) $(B)/land.o $(B)/things.o $(if $(SOUNDBANK),$(B)/soundbank.o)

.DEFAULT_GOAL := $(NAME).gba

$(NAME).gba: $(B)/$(NAME).elf $(R)/tools/romheader.py
	@$(PREFIX)objcopy -O binary $< $@
	@$(PYTHON) $(R)/tools/romheader.py $@ --title "$(TITLE)" --code "$(CODE)" --gbafix "$(GBAFIX)"

$(B)/$(NAME).elf: $(LINK) $(B)/libridgeline.a $(if $(SOUNDBANK),$(B)/libmaxmod.a) $(R)/platform/gba.ld
	@echo linking
	@$(PREFIX)gcc $(ARCH) -mthumb -nostartfiles -T $(R)/platform/gba.ld -Wl,--no-warn-rwx-segments $(filter %.o,$^) $(filter %.a,$^) -lc -lgcc -o $@

# Rebuilt when a setting changes.
SETTINGS := $(SEA)|$(TREES)|$(PLANT)|$(HAZE)|$(PLAN)|$(PLANES_FROM)|$(SOUNDBANK)|$(COLOUR)|$(PLACES)|$(SIZE)|$(OBJECTS)
ifneq ($(MAKECMDGOALS),clean)
$(shell mkdir -p $(B)/rl $(B)/mm $(addprefix $(B)/,$(dir $(SOURCES))))
$(if $(filter-out x$(shell cat $(B)/settings 2>/dev/null | tr ' ' '~'),x$(shell echo '$(SETTINGS)' | tr ' ' '~')),$(file >$(B)/settings,$(SETTINGS)))
endif

$(OWN): $(B)/%.o: % $(B)/land.h $(B)/things.h $(B)/settings
	@echo compiling $<
	@$(PREFIX)gcc $(CFLAGS) -MMD -MP -c $< -o $@
$(B)/rl/%.c.o: $(R)/src/%.c $(B)/settings
	@$(PREFIX)gcc $(CFLAGS) -MMD -MP -c $< -o $@
$(B)/rl/%.c.o: $(R)/extras/%.c $(B)/settings
	@$(PREFIX)gcc $(CFLAGS) -MMD -MP -c $< -o $@
$(B)/rl/%.s.o: $(R)/src/%.s $(B)/settings
	@$(PREFIX)as $(ARCH) --defsym RL_PLANES_FROM=$(PLANES_FROM) $< -o $@
$(B)/mm/%.s.o: $(MM)/source/%.s
	@$(PREFIX)gcc -x assembler-with-cpp $(ARCH) -DSYS_GBA -DUSE_IWRAM -Wa,--no-warn -I$(MM)/asm_include -c $< -o $@
$(B)/crt0.o: $(R)/platform/crt0.s $(B)/settings
	@$(PREFIX)as $(ARCH) $< -o $@
$(B)/libridgeline.a: $(ENGINE)
	@rm -f $@; $(PREFIX)ar rcs $@ $^
$(B)/libmaxmod.a: $(MAXMOD)
	@rm -f $@; $(PREFIX)ar rcs $@ $^
$(B)/soundbank.o: $(SOUNDBANK) $(B)/settings
	@printf '.section .rodata\n.align 2\n.global soundbank\nsoundbank: .incbin "$(SOUNDBANK)"\n' | $(PREFIX)as $(ARCH) -o $@ -

# The land and the things on it.
$(B)/colour.png $(B)/places.txt &: $(HEIGHT) $(R)/tools/dress.py $(R)/tools/mkland.py $(B)/settings
	@echo colouring the land
	@$(PYTHON) $(R)/tools/dress.py $(HEIGHT) $(B)/colour.png --sea $(SEA) --places $(B)/places.txt --trees $(TREES) --plant $(PLANT)
COLOURED := $(or $(COLOUR),$(B)/colour.png)
PLACED   := $(or $(PLACES),$(B)/places.txt)
PICTURES := $(wildcard $(dir $(OBJECTS))*.png)
$(B)/things.s $(B)/things.h $(B)/things.json &: $(OBJECTS) $(PICTURES) $(PLACED) $(R)/tools/mkobjects.py $(B)/settings
	@$(PYTHON) $(R)/tools/mkobjects.py $(OBJECTS) $(B)/things --place $(PLACED) --size $(SIZE) --even
$(B)/land.s $(B)/land.h $(B)/land.bin &: $(HEIGHT) $(COLOURED) $(B)/things.json $(R)/tools/mkmap.py $(B)/settings
	@$(PYTHON) $(R)/tools/mkmap.py $(HEIGHT) $(COLOURED) $(B)/land --haze $(HAZE) --plan "$(PLAN)" --objects $(B)/things.json
$(B)/land.o: $(B)/land.s $(B)/land.bin
	@$(PREFIX)as $(ARCH) $< -o $@
$(B)/things.o: $(B)/things.s
	@$(PREFIX)as $(ARCH) $< -o $@

clean:
	rm -rf $(B) $(NAME).gba
.PHONY: clean
.DELETE_ON_ERROR:
.SECONDARY:
-include $(wildcard $(B)/*.d $(B)/*/*.d)
