# Bootloader build
# `make` builds build/Bootloader.{elf,bin,hex} and checks its size
# `make flash` does the same, then writes it to the start of both banks over ST-Link

BUILD_DIR := build
TOOLCHAIN := ../platform/cmake/toolchain.cmake
BIN := $(BUILD_DIR)/Bootloader.bin

# 24K, matches BOOTLOADER in flash_layout.ld
MAX_BLDR_SIZE := 24576

define check_size
	@size=$$(($$(wc -c < $(BIN)))); \
	echo "$(BIN): $$size / $(MAX_BLDR_SIZE) bytes"; \
	[ $$size -le $(MAX_BLDR_SIZE) ] || { echo "error: bootloader too big" >&2; exit 1; }
endef

.PHONY: all configure flash erase dump-symbols dump-size clean

all: configure
	cmake --build $(BUILD_DIR)
	$(check_size)

configure:
	cmake -B $(BUILD_DIR) -G Ninja -DCMAKE_TOOLCHAIN_FILE=$(TOOLCHAIN)

# Flash bldr to start of user flash on both banks
flash: all
	openocd -f ../openocd-stm32g4x.cfg \
		-c "program $(BIN) 0x08000000 verify" \
		-c "program $(BIN) 0x08040000 verify" \
		-c "reset run" -c "shutdown"

erase:
	cmake --build $(BUILD_DIR) --target erase

dump-symbols:
	cmake --build $(BUILD_DIR) --target dump-symbols

dump-size:
	cmake --build $(BUILD_DIR) --target dump-size

clean:
	rm -rf $(BUILD_DIR)
