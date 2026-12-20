# Bootloader build
# `make` builds build/Bootloader.{elf,bin,hex}; `make flash` writes it to 0x08000000 over ST-Link

BUILD_DIR := build
TOOLCHAIN := ../platform/cmake/toolchain.cmake

.PHONY: all configure flash erase dump-symbols dump-size clean

all: configure
	cmake --build $(BUILD_DIR)

configure:
	cmake -B $(BUILD_DIR) -G Ninja -DCMAKE_TOOLCHAIN_FILE=$(TOOLCHAIN)

flash:
	cmake --build $(BUILD_DIR) --target flash

erase:
	cmake --build $(BUILD_DIR) --target erase

dump-symbols:
	cmake --build $(BUILD_DIR) --target dump-symbols

dump-size:
	cmake --build $(BUILD_DIR) --target dump-size

clean:
	rm -rf $(BUILD_DIR)
