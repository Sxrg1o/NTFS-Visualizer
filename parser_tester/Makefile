# Compiler and flags
CXX = g++
CXXFLAGS = -Wall -Wextra -std=c++17 -g

# Dir for building
BUILD_DIR = build

PROJECT_ROOT = ..
INCLUDE_PATH = -I$(PROJECT_ROOT)/include

LIB_NAME = libfs_analyzer.a
TARGET = parser_tester

LIB_SOURCES = \
	$(PROJECT_ROOT)/src/core/dispatcher.cpp \
	$(PROJECT_ROOT)/src/fs_modules/ntfs/attrProc.cpp \
	$(PROJECT_ROOT)/src/fs_modules/ntfs/clusterProc.cpp \
	$(PROJECT_ROOT)/src/fs_modules/ntfs/entryProc.cpp \
	$(PROJECT_ROOT)/src/fs_modules/ntfs/bootProc.cpp \
	$(PROJECT_ROOT)/src/fs_modules/ntfs/idxProc.cpp

TEST_SRC = test_cluster_info.cpp

LIB_OBJECTS = $(addprefix $(BUILD_DIR)/, $(notdir $(LIB_SOURCES:.cpp=.o)))
TEST_OBJECT = $(addprefix $(BUILD_DIR)/, $(notdir $(TEST_SRC:.cpp=.o)))

LIB_ARCHIVE = $(BUILD_DIR)/$(LIB_NAME)
EXECUTABLE = $(BUILD_DIR)/$(TARGET)

# Rules

# Default
all: $(EXECUTABLE)

# Rule for linking executable
$(EXECUTABLE): $(TEST_OBJECT) $(LIB_ARCHIVE)
	@echo "==> Linking executable: $@"
	$(CXX) $(CXXFLAGS) -o $@ $(TEST_OBJECT) $(LIB_ARCHIVE)

# Rule for just creating the .a
$(LIB_ARCHIVE): $(LIB_OBJECTS)
	@echo "==> Creating static library: $@"
	ar rcs $@ $^

$(BUILD_DIR)/%.o: $(PROJECT_ROOT)/src/core/%.cpp
	@mkdir -p $(BUILD_DIR)
	@echo "==> Compiling: $<"
	$(CXX) $(CXXFLAGS) $(INCLUDE_PATH) -c $< -o $@

$(BUILD_DIR)/%.o: $(PROJECT_ROOT)/src/fs_modules/ntfs/%.cpp
	@mkdir -p $(BUILD_DIR)
	@echo "==> Compiling: $<"
	$(CXX) $(CXXFLAGS) $(INCLUDE_PATH) -c $< -o $@

$(BUILD_DIR)/%.o: %.cpp
	@mkdir -p $(BUILD_DIR)
	@echo "==> Compiling: $<"
	$(CXX) $(CXXFLAGS) $(INCLUDE_PATH) -c $< -o $@

clean:
	@echo "==> Cleaning build directory..."
	rm -rf $(BUILD_DIR)

.PHONY: all clean
