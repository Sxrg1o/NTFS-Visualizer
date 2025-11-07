cmake_minimum_required(VERSION 3.15)

project(NTFSVisualizer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED True)

find_package(Python COMPONENTS Interpreter Development REQUIRED)

find_package(pybind11 REQUIRED)

file(GLOB CORE_SRCS "src/core/*.cpp")
file(GLOB NTFS_SRCS "src/fs_modules/ntfs/*.cpp")
file(GLOB API_SRC "src/bindings/*.cpp")

list(APPEND SRCS ${CORE_SRCS} ${NTFS_SRCS} ${API_SRC})

pybind11_add_module(bindings SHARED ${SRCS})

target_include_directories(bindings PUBLIC
    ${CMAKE_SOURCE_DIR}/include
    ${pybind11_INCLUDE_DIRS}
    ${Python_INCLUDE_DIRS}
)

set(PY_MODULE_DEST_DIR "${CMAKE_SOURCE_DIR}/bindings_lib")
set_target_properties(bindings PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${PY_MODULE_DEST_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${PY_MODULE_DEST_DIR}"
)

find_program(PYINSTALLER_EXE pyinstaller
    PATHS "${CMAKE_SOURCE_DIR}/.venv/bin"
          "${CMAKE_SOURCE_DIR}/.venv/Scripts"
    DOC "PyInstaller path"
)

if(NOT PYINSTALLER_EXE)
    message(WARNING "PyInstaller not found. Target 'create_exe' not created. \nInstall with: pip install pyinstaller")
else()
    message(STATUS "Found PyInstaller: ${PYINSTALLER_EXE}")

    if(WIN32)
        set(PYINSTALLER_ASSET_SEPARATOR ";")
    else()
        set(PYINSTALLER_ASSET_SEPARATOR ":")
    endif()

    set(ASSET_PATH_SRC "${CMAKE_SOURCE_DIR}/gui/assets")
    set(ASSET_PATH_DST "gui/assets")

    add_custom_target(create_exe
        DEPENDS bindings

        COMMAND ${PYINSTALLER_EXE}
            --onefile
            --windowed
            --name NTFSVisualizer

            "--add-binary=$<TARGET_FILE:bindings>${PYINSTALLER_ASSET_SEPARATOR}."

            "--add-data=${ASSET_PATH_SRC}${PYINSTALLER_ASSET_SEPARATOR}${ASSET_PATH_DST}"

            "${CMAKE_SOURCE_DIR}/gui/main_window.py"

        WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
        COMMENT "Creating NTFSVisualizer.exe"
    )
endif()
