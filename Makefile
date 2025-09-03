# --- Configuración ---
CXX = g++
CXXFLAGS = -Wall -Wextra -std=c++17 -g -fPIC

PYTHON = .venv/bin/python3
PYBIND_INCLUDES = $(shell $(PYTHON) -m pybind11 --includes)
CXXFLAGS += $(PYBIND_INCLUDES)

INCLUDE_PATH = -Iinclude
MODULE_NAME = bindings
MODULE_PATH = bindings
MODULE = $(MODULE_PATH)/$(MODULE_NAME)$(shell $(PYTHON) -m pybind11 --extension-suffix)

# --- Archivos Fuente y Objeto ---
CORE_SRCS = $(wildcard src/core/*.cpp)
NTFS_SRCS = $(wildcard src/fs_modules/ntfs/*.cpp)
API_SRC = $(wildcard src/bindings/*.cpp)

# Lista combinada de todas las fuentes
SRCS = $(CORE_SRCS) $(NTFS_SRCS) $(API_SRC)

OBJ_DIR = bindings/obj
OBJS = $(addprefix $(OBJ_DIR)/, $(notdir $(SRCS:.cpp=.o)))

# --- Reglas de Construcción ---
.PHONY: all c-build run clean venv help

all: c-build run

c-build: $(MODULE)
	@echo "✅ Módulo de C++ compilado y listo en $(MODULE_PATH)/"

$(MODULE): $(OBJS)
	@echo "==> Enlazando el módulo de Python: $@"
	$(CXX) $(CXXFLAGS) -shared -o $@ $^

# ✅ CORREGIDO: Reglas de compilación explícitas
# Regla para compilar cualquier .cpp de 'src/core' en un .o dentro de OBJ_DIR
$(OBJ_DIR)/%.o: src/core/%.cpp
	@mkdir -p $(OBJ_DIR)
	@echo "==> Compilando (core): $<"
	$(CXX) $(CXXFLAGS) $(INCLUDE_PATH) -c $< -o $@

# Regla para compilar cualquier .cpp de 'src/fs_modules/ntfs'
$(OBJ_DIR)/%.o: src/fs_modules/ntfs/%.cpp
	@mkdir -p $(OBJ_DIR)
	@echo "==> Compilando (ntfs): $<"
	$(CXX) $(CXXFLAGS) $(INCLUDE_PATH) -c $< -o $@

# Regla para compilar cualquier .cpp de 'src/bindings'
$(OBJ_DIR)/%.o: src/bindings/%.cpp
	@mkdir -p $(OBJ_DIR)
	@echo "==> Compilando (bindings): $<"
	$(CXX) $(CXXFLAGS) $(INCLUDE_PATH) -c $< -o $@

run:
	@echo "🚀 Ejecutando la aplicación..."
	PYTHONPATH=.:$(MODULE_PATH) $(PYTHON) gui/main_window.py

clean:
	@echo "🧹 Limpiando el proyecto..."
	rm -rf $(OBJ_DIR) $(MODULE)
	find . -type d -name "__pycache__" -exec rm -rf {} +

venv:
	@echo "🐍 Creando entorno virtual..."
	python3 -m venv .venv
	$(PYTHON) -m pip install --upgrade pip
	$(PYTHON) -m pip install pybind11 PyQt6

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
