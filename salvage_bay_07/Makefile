# Sneaky Kryptid 64: Salvage Bay 07 (N64 demo)
# Toolchain: libdragon RDK preview + Tiny3D (same as native_test). Needs N64_INST and T3D_INST.
#   make                -> SK64_SalvageBay07.z64
#   make AUTOPLAY=1     -> input-only autopilot (1/2/3 = last crate deck/catwalk/pond, 4 = coolant, 5 = camera test, 6 = idle)
#   make PERF=n         -> profiling switches (see README)
#   make SHOW_FPS=1     -> frame counter overlay
BUILD_DIR = build
T3D_INST ?= $(HOME)/n64dl/tiny3d
include $(N64_INST)/include/n64.mk
include $(T3D_INST)/t3d.mk

PROJECT_NAME = SK64_SalvageBay07
N64_CFLAGS += -std=gnu2x -O2 -Wno-unused-variable -Wno-format-truncation
ifdef AUTOPLAY
N64_CFLAGS += -DAUTOPLAY=$(AUTOPLAY)
PROJECT_NAME = SK64_Autoplay$(AUTOPLAY)
endif
ifdef TRAILER
N64_CFLAGS += -DTRAILER
PROJECT_NAME = SK64_Trailer$(AUTOPLAY)
endif
ifdef PERF
N64_CFLAGS += -DPERF=$(PERF)
endif
ifdef SHOW_FPS
N64_CFLAGS += -DSHOW_FPS
endif

src = $(wildcard src/*.c)

MODELS = $(wildcard assets/models/*.glb)
SPRITES = $(wildcard assets/sprites/*.png)
SFX = $(wildcard assets/audio/sfx_*.wav)
MUS = $(wildcard assets/audio/mus_*.wav)
FONTS = filesystem/body.font64 filesystem/small.font64 filesystem/hud.font64 filesystem/big.font64

assets_conv = $(addprefix filesystem/,$(notdir $(MODELS:%.glb=%.t3dm))) \
              $(addprefix filesystem/,$(notdir $(SPRITES:%.png=%.sprite))) \
              $(addprefix filesystem/,$(notdir $(SFX:%.wav=%.wav64))) \
              $(addprefix filesystem/,$(notdir $(MUS:%.wav=%.wav64))) \
              $(FONTS)

all: $(PROJECT_NAME).z64

filesystem/%.t3dm: assets/models/%.glb
	@mkdir -p $(dir $@)
	@echo "    [T3D-MODEL] $@"
	$(T3D_GLTF_TO_3D) "$<" $@ --base-scale=64
	$(N64_BINDIR)/mkasset -c 2 -w 256 -o filesystem $@

filesystem/%.sprite: assets/sprites/%.png
	@mkdir -p $(dir $@)
	@echo "    [SPRITE] $@"
	$(N64_MKSPRITE) -f RGBA16 -o filesystem "$<"

filesystem/sfx_%.wav64: assets/audio/sfx_%.wav
	@mkdir -p $(dir $@)
	@echo "    [SFX] $@"
	$(N64_AUDIOCONV) --wav-compress 0 -o filesystem "$<"

filesystem/mus_%.wav64: assets/audio/mus_%.wav
	@mkdir -p $(dir $@)
	@echo "    [MUSIC] $@"
	$(N64_AUDIOCONV) --wav-compress 1 -o filesystem "$<"

filesystem/body.font64: assets/fonts/PressStart2P.ttf
	@mkdir -p $(dir $@)
	$(N64_MKFONT) --size 8 --outline 1 --monochrome -o filesystem "$<" && mv filesystem/PressStart2P.font64 $@
filesystem/small.font64: assets/fonts/PressStart2P.ttf
	@mkdir -p $(dir $@)
	$(N64_MKFONT) --size 8 --monochrome -o filesystem "$<" && mv filesystem/PressStart2P.font64 $@
filesystem/hud.font64: assets/fonts/LuckiestGuy.ttf
	@mkdir -p $(dir $@)
	$(N64_MKFONT) --size 16 --outline 1.5 -o filesystem "$<" && mv filesystem/LuckiestGuy.font64 $@
filesystem/big.font64: assets/fonts/LuckiestGuy.ttf
	@mkdir -p $(dir $@)
	$(N64_MKFONT) --size 30 --outline 2 -o filesystem "$<" && mv filesystem/LuckiestGuy.font64 $@

$(BUILD_DIR)/$(PROJECT_NAME).dfs: $(assets_conv)
$(BUILD_DIR)/$(PROJECT_NAME).elf: $(src:%.c=$(BUILD_DIR)/%.o)

$(PROJECT_NAME).z64: N64_ROM_TITLE = "SNEAKY KRYPTID 64"
$(PROJECT_NAME).z64: $(BUILD_DIR)/$(PROJECT_NAME).dfs

clean:
	rm -rf $(BUILD_DIR) filesystem *.z64

-include $(wildcard $(BUILD_DIR)/*.d)
-include $(wildcard $(BUILD_DIR)/src/*.d)
.PHONY: all clean
