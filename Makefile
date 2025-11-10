CXX = g++
CXXFLAGS = -Wall -Wextra -std=c++17 -g -fPIC

PYTHON = .venv/bin/python3
PYBIND_INCLUDES = $(shell $(PYTHON) -m pybind11 --includes)
CXXFLAGS += $(PYBIND_INCLUDES)

INCLUDE_PATH = -Iinclude
MODULE_NAME = bindings
MODULE_PATH = bindings_lib
MODULE = $(MODULE_PATH)/$(MODULE_NAME)$(shell $(PYTHON) -m pybind11 --extension-suffix)

CORE_SRCS = $(wildcard src/core/*.cpp)
NTFS_SRCS = $(wildcard src/fs_modules/ntfs/*.cpp)
API_SRC = $(wildcard src/bindings/*.cpp)

SRCS = $(CORE_SRCS) $(NTFS_SRCS) $(API_SRC)

OBJ_DIR = bindings_lib/obj
OBJS = $(addprefix $(OBJ_DIR)/, $(notdir $(SRCS:.cpp=.o)))

.PHONY: all c-build run clean venv help

all: c-build run

c-build: $(MODULE)
	@echo "Compiled in $(MODULE_PATH)/"

$(MODULE): $(OBJS)
	$(CXX) $(CXXFLAGS) -shared -o $@ $^

$(OBJ_DIR)/%.o: src/core/%.cpp
	@mkdir -p $(OBJ_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDE_PATH) -c $< -o $@

$(OBJ_DIR)/%.o: src/fs_modules/ntfs/%.cpp
	@mkdir -p $(OBJ_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDE_PATH) -c $< -o $@

$(OBJ_DIR)/%.o: src/bindings/%.cpp
	@mkdir -p $(OBJ_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDE_PATH) -c $< -o $@

run:
	PYTHONPATH=.:$(MODULE_PATH) $(PYTHON) gui/main_window.py

clean:
	rm -rf $(OBJ_DIR) $(MODULE)
	find . -type d -name "__pycache__" -exec rm -rf {} +

venv:
	python3 -m venv .venv
	$(PYTHON) -m pip install --upgrade pip
	$(PYTHON) -m pip install pybind11 PyQt6

help:
	@echo "Usage: make [option]"
	@echo ""
	@echo "Options:"
	@echo "  all        - Compile C++ and runs the GUI."
	@echo "  c-build    - Just compile C++."
	@echo "  run        - Just runs GUI (it assumes it's already compiled)."
	@echo "  clean      - Deletes generated files."
	@echo "  venv       - Creates virtual environment and installs dependencies."
	@echo "  help       - Shows this."
