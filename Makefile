CXX = g++
CXXFLAGS = -Wall -Wextra -std=c++17 -g -fPIC

PYBIND_INCLUDES = $(shell python3 -m pybind11 --includes)
CXXFLAGS += $(PYBIND_INCLUDES)

INCLUDE_PATH = -Iinclude
VENV_PYTHON = .venv/bin/python
MODULE_NAME = bindings
MODULE = $(MODULE_NAME)$(shell python3-config --extension-suffix)

SRCS = \
	src/core/dispatcher.cpp \
	src/fs_modules/ntfs/attrProc.cpp \
	src/fs_modules/ntfs/bootProc.cpp \
	src/fs_modules/ntfs/clusterProc.cpp \
	src/fs_modules/ntfs/entryProc.cpp \
	src/fs_modules/ntfs/idxProc.cpp \
	src/bindings/api.cpp

VPATH = src/core:src/fs_modules/ntfs:src/bindings

OBJ_DIR = bindings/obj

OBJS = $(addprefix $(OBJ_DIR)/, $(notdir $(SRCS:.cpp=.o)))

.PHONY: all c-build run clean venv help

all: c-build run

c-build: $(MODULE)
	@echo "✅ Módulo de C++ compilado y listo."

$(MODULE): $(OBJS)
	@echo "==> Enlazando el módulo de Python: $@"
	$(CXX) $(CXXFLAGS) -shared -o $@ $^

$(OBJ_DIR)/%.o: %.cpp
	@mkdir -p $(OBJ_DIR)
	@echo "==> Compilando: $<"
	$(CXX) $(CXXFLAGS) $(INCLUDE_PATH) -c $< -o $@

run:
	@echo "🚀 Ejecutando la aplicación..."
	$(VENV_PYTHON) gui/main_window.py

clean:
	@echo "🧹 Limpiando el proyecto..."
	rm -rf $(OBJ_DIR) $(MODULE)
	find . -type d -name "__pycache__" -exec rm -rf {} +

venv:
	@echo "🐍 Creando entorno virtual..."
	python3 -m venv .venv
	$(VENV_PYTHON) -m pip install --upgrade pip
	$(VENV_PYTHON) -m pip install pybind11 PyQt6

help:
	@echo "Uso: make [opción]"
	@echo ""
	@echo "Opciones disponibles:"
	@echo "  all        - Compila el C++ y ejecuta la GUI."
	@echo "  c-build    - Compila solo el módulo de C++."
	@echo "  run        - Ejecuta la GUI (asume que ya está compilado)."
	@echo "  clean      - Elimina todos los archivos generados."
	@echo "  venv       - Crea el entorno virtual e instala las dependencias."
	@echo "  help       - Muestra esta ayuda."
