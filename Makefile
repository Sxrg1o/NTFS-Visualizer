# Convenience wrapper around CMake

BUILD_DIR ?= build
BUILD_TYPE ?= RelWithDebInfo
JOBS ?= $(shell nproc 2>/dev/null || echo 4)
IMAGE ?=

.PHONY: all build configure run inspect test-images check clean help

all: build run

configure:
	cmake -S . -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=$(BUILD_TYPE)

build: configure
	cmake --build $(BUILD_DIR) -j $(JOBS)

run:
	./$(BUILD_DIR)/ntfs_visualizer $(IMAGE)

# Example: make inspect IMAGE=disk.img ARGS="entry 5"
inspect:
	./$(BUILD_DIR)/ntfs_inspect $(IMAGE) $(ARGS)

# Test images (one per scenario): make test-images [SCENARIOS="basic fragmented"]
SCENARIOS ?= all
test-images:
	tests/make_test_images.sh $(SCENARIOS)

# Compare the parser with the manifests and The Sleuth Kit: make check [IMAGES="x.img"]
IMAGES ?= $(wildcard tests/images/*.img)
check: build
	tests/check_image.sh --inspect $(BUILD_DIR)/ntfs_inspect $(IMAGES)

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
	@echo "  test-images - Create the test images in tests/images (SCENARIOS=\"basic ...\")."
	@echo "  check      - Check the parser on the test images (IMAGES=\"disk.img ...\")."
	@echo "  clean      - Delete the build directory."
	@echo "  help       - Shows this."
