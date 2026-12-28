# The game that docs/FIRST_GAME.md makes. `make` builds the last step, `make STEP=3` another (1, 3, 4, 5 or 6: step 2 has no code).
RIDGELINE := ../..
STEP      ?= 6

NAME      := first$(STEP)
TITLE     := STAR ISLE
SOURCES   := steps/step$(STEP).c
B         := build/step$(STEP)
HEIGHT    := $(RIDGELINE)/starter/art/height.png
OBJECTS   := $(RIDGELINE)/starter/art/objects.txt
ifeq ($(STEP),6)
SOUNDBANK := $(RIDGELINE)/examples/fivefires/sound/soundbank.bin
endif

include $(RIDGELINE)/ridgeline.mk
