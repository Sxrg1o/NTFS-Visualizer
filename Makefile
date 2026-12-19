# Convenience wrapper around CMake

BUILD_DIR ?= build
BUILD_TYPE ?= RelWithDebInfo
JOBS ?= $(shell nproc 2>/dev/null || echo 4)
IMAGE ?=
PREFIX ?= $(HOME)/.local

.PHONY: all build configure run inspect install uninstall test-images fat-test-images check check-ntfs check-fat clean help

all: build run

configure:
	cmake -S . -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=$(BUILD_TYPE)

build: configure
	cmake --build $(BUILD_DIR) -j $(JOBS)

run:
	./$(BUILD_DIR)/ntfs_visualizer $(IMAGE)

install: build
	cmake --install $(BUILD_DIR) --prefix $(PREFIX)

uninstall:
	@test -f $(BUILD_DIR)/install_manifest.txt || { echo "Nothing to uninstall (no $(BUILD_DIR)/install_manifest.txt)"; exit 1; }
	xargs -d '\n' rm -fv < $(BUILD_DIR)/install_manifest.txt

# Example: make inspect IMAGE=disk.img ARGS="entry 5"
inspect:
	./$(BUILD_DIR)/ntfs_inspect $(IMAGE) $(ARGS)

# Test images (one per scenario): make test-images [SCENARIOS="basic fragmented"]
SCENARIOS ?= all
test-images:
	tests/make_test_images.sh $(SCENARIOS)

fat-test-images:
	tests/make_fat_images.py

# Compare the parsers with the expected values and The Sleuth Kit:
# make check, make check-ntfs [IMAGES="x.img"], make check-fat [FAT_IMAGES="x.img"]
IMAGES ?= $(wildcard tests/images/*.img)
FAT_IMAGES ?= $(wildcard tests/images/fat/*.img)
check: check-ntfs check-fat

check-ntfs: build
	tests/check_image.sh --inspect $(BUILD_DIR)/ntfs_inspect $(IMAGES)

check-fat: build
	tests/check_fat_image.py --inspect $(BUILD_DIR)/fat_inspect $(FAT_IMAGES)

clean:
	rm -rf $(BUILD_DIR)

help:
	@echo "Usage: make [option]"
	@echo ""
	@echo "Options:"
	@echo "  all        - Build and run the GUI."
	@echo "  build      - Configure (CMake) and compile everything."
	@echo "  run        - Run the GUI (optionally: make run IMAGE=disk.img)."
	@echo "  inspect    - Run the CLI inspector: make inspect IMAGE=disk.img ARGS=\"info\"."
	@echo "  install    - Build and install in PREFIX (default ~/.local), with a menu entry for app launchers."
	@echo "  uninstall  - Remove the files copied by the last install."
	@echo "  test-images - Create the NTFS test images in tests/images (SCENARIOS=\"basic ...\")."
	@echo "  fat-test-images - Create the FAT test images in tests/images/fat."
	@echo "  check      - Check the parsers on the test images: check-ntfs (IMAGES=\"disk.img ...\") and check-fat (FAT_IMAGES=...)."
	@echo "  clean      - Delete the build directory."
	@echo "  help       - Shows this."
