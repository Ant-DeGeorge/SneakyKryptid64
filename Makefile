BUILD_DIR = build
LIBDRAGON_PREVIEW = 2

include $(N64_INST)/include/n64.mk
include $(N64_INST)/include/t3d.mk

N64_CFLAGS += -std=gnu2x -O2 -Wno-misleading-indentation

PROJECT_NAME = SneakyKryptid64

src = $(wildcard src/*.c)

all: $(PROJECT_NAME).z64

$(BUILD_DIR)/$(PROJECT_NAME).elf: $(src:%.c=$(BUILD_DIR)/%.o)

$(PROJECT_NAME).z64: N64_ROM_TITLE = "SNEAKY KRYPTID 64"

clean:
	rm -rf $(BUILD_DIR) *.z64

-include $(wildcard $(BUILD_DIR)/*.d $(BUILD_DIR)/src/*.d)

.PHONY: all clean
