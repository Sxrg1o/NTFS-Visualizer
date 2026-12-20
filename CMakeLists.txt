cmake_minimum_required(VERSION 3.19)
project(NTFSVisualizer VERSION 2.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(GNUInstallDirs)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

option(NTFS_BUILD_GUI "Build the Qt graphical interface" ON)
option(NTFS_BUILD_TOOLS "Build the command line inspectors" ON)
option(NTFS_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer (GCC/Clang)" OFF)

if(MSVC)
    add_compile_options(/W4 /utf-8)
else()
    add_compile_options(-Wall -Wextra)
    if(NTFS_SANITIZE)
        add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
        add_link_options(-fsanitize=address,undefined)
    endif()
endif()

# ---------------------------------------------------------------------------
# Parsing core (no Qt dependency)
# ---------------------------------------------------------------------------
add_library(fs_analyzer STATIC
    src/core/read.cpp
    src/core/dispatcher.cpp
    src/utils/encoding.cpp
    src/fs_modules/fat/boot_proc.cpp
    src/fs_modules/fat/cluster_proc.cpp
    src/fs_modules/fat/dir_proc.cpp
    src/fs_modules/fat/fat_proc.cpp
    src/fs_modules/ntfs/attr_proc.cpp
    src/fs_modules/ntfs/boot_proc.cpp
    src/fs_modules/ntfs/cluster_proc.cpp
    src/fs_modules/ntfs/entry_proc.cpp
    src/fs_modules/ntfs/idx_proc.cpp
    # Application logic: turns parser structures into view models
    src/logic/format.cpp
    src/logic/fs_handler.cpp
    src/logic/ntfs_handler.cpp
    src/logic/fat_handler.cpp
)
target_include_directories(fs_analyzer PUBLIC include src)
# Version shown by the GUI (About) and the inspectors (--version)
target_compile_definitions(fs_analyzer PUBLIC NTFS_VISUALIZER_VERSION="${PROJECT_VERSION}")

# ---------------------------------------------------------------------------
# Command line inspectors
# ---------------------------------------------------------------------------
if(NTFS_BUILD_TOOLS)
    add_executable(ntfs_inspect tools/ntfs_inspect.cpp)
    target_link_libraries(ntfs_inspect PRIVATE fs_analyzer)
    add_executable(fat_inspect tools/fat_inspect.cpp)
    target_link_libraries(fat_inspect PRIVATE fs_analyzer)
    install(TARGETS ntfs_inspect fat_inspect RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()

# ---------------------------------------------------------------------------
# Qt 6 GUI
# ---------------------------------------------------------------------------
if(NTFS_BUILD_GUI)
    find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets Concurrent)
    qt_standard_project_setup()

    # Asking the system for access to a partition (see gui/platform/device_access.h)
    set(NTFS_PLATFORM_SOURCES gui/platform/device_access.cpp gui/platform/device_access.h)
    if(WIN32)
        list(APPEND NTFS_PLATFORM_SOURCES gui/platform/device_access_windows.cpp)
    elseif(UNIX AND NOT APPLE)
        find_package(Qt6 REQUIRED COMPONENTS DBus)
        list(APPEND NTFS_PLATFORM_SOURCES gui/platform/device_access_udisks.cpp)
    else()
        list(APPEND NTFS_PLATFORM_SOURCES gui/platform/device_access_none.cpp)
    endif()

    qt_add_executable(ntfs_visualizer WIN32
        gui/main.cpp
        gui/main_window.cpp gui/main_window.h
        ${NTFS_PLATFORM_SOURCES}
        gui/utils/format.cpp gui/utils/format.h
        gui/theme/theme.cpp gui/theme/theme.h
        gui/widgets/menubar.cpp gui/widgets/menubar.h
        gui/widgets/welcome.cpp gui/widgets/welcome.h
        gui/widgets/tabs.cpp gui/widgets/tabs.h
        gui/widgets/common/loading_screen.cpp gui/widgets/common/loading_screen.h
        gui/widgets/common/hex_view.cpp gui/widgets/common/hex_view.h
        gui/widgets/common/flag_color_delegate.cpp gui/widgets/common/flag_color_delegate.h
        gui/widgets/common/pagination.cpp gui/widgets/common/pagination.h
        gui/widgets/common/cluster_hex_dialog.cpp gui/widgets/common/cluster_hex_dialog.h
        gui/widgets/boot_sector/boot_sector.cpp gui/widgets/boot_sector/boot_sector.h
        gui/widgets/data_sector/cluster_map.cpp gui/widgets/data_sector/cluster_map.h
        gui/widgets/data_sector/stats_panel.cpp gui/widgets/data_sector/stats_panel.h
        gui/widgets/data_sector/data_area.cpp gui/widgets/data_sector/data_area.h
        gui/widgets/mft_sector/mft_tab.cpp gui/widgets/mft_sector/mft_tab.h
        gui/widgets/mft_sector/mft_entries_panel.cpp gui/widgets/mft_sector/mft_entries_panel.h
        gui/widgets/mft_sector/mft_attributes_panel.cpp gui/widgets/mft_sector/mft_attributes_panel.h
        gui/widgets/mft_sector/views/attribute_view.cpp gui/widgets/mft_sector/views/attribute_view.h
        gui/widgets/mft_sector/views/security_view.cpp gui/widgets/mft_sector/views/security_view.h
        gui/widgets/mft_sector/views/index/index_tree_model.cpp gui/widgets/mft_sector/views/index/index_tree_model.h
        gui/widgets/mft_sector/views/index/index_view.cpp gui/widgets/mft_sector/views/index/index_view.h
        gui/widgets/mft_sector/views/index/node_visualizer.cpp gui/widgets/mft_sector/views/index/node_visualizer.h
        gui/widgets/mft_sector/views/structured/mft_block_visualizer.cpp gui/widgets/mft_sector/views/structured/mft_block_visualizer.h
        gui/widgets/mft_sector/views/structured/mft_detail_inspector.cpp gui/widgets/mft_sector/views/structured/mft_detail_inspector.h
        gui/widgets/mft_sector/views/structured/special_structure_widgets.cpp gui/widgets/mft_sector/views/structured/special_structure_widgets.h
        gui/widgets/mft_sector/views/structured/structured_view.cpp gui/widgets/mft_sector/views/structured/structured_view.h
        gui/widgets/fat/fat_tab.cpp gui/widgets/fat/fat_tab.h
        gui/widgets/fat/fat_entries_panel.cpp gui/widgets/fat/fat_entries_panel.h
        gui/widgets/fat/fat_chain_panel.cpp gui/widgets/fat/fat_chain_panel.h
        gui/widgets/fat/fat_chain_view.cpp gui/widgets/fat/fat_chain_view.h
        gui/widgets/fat/fat_entry_text.h
        gui/widgets/dir_tab/dir_tab.cpp gui/widgets/dir_tab/dir_tab.h
        gui/widgets/dir_tab/dir_tree_panel.cpp gui/widgets/dir_tab/dir_tree_panel.h
        gui/widgets/dir_tab/dir_entry_panel.cpp gui/widgets/dir_tab/dir_entry_panel.h
    )
    qt_add_resources(ntfs_visualizer "assets"
        PREFIX "/"
        BASE gui
        FILES
            gui/assets/styles.css
            gui/assets/fonts/IBMPlexSans-Regular.ttf
            gui/assets/fonts/IBMPlexSans-Medium.ttf
            gui/assets/fonts/IBMPlexSans-SemiBold.ttf
            gui/assets/fonts/IBMPlexSans-Bold.ttf
            gui/assets/fonts/IBMPlexMono-Regular.ttf
            gui/assets/fonts/IBMPlexMono-Medium.ttf
            gui/assets/fonts/IBMPlexMono-SemiBold.ttf
    )
    target_include_directories(ntfs_visualizer PRIVATE gui)
    target_link_libraries(ntfs_visualizer PRIVATE fs_analyzer Qt6::Widgets Qt6::Concurrent)
    if(WIN32)
        target_link_libraries(ntfs_visualizer PRIVATE shell32 ole32)
    elseif(UNIX AND NOT APPLE)
        target_link_libraries(ntfs_visualizer PRIVATE Qt6::DBus)
    endif()

    # Binary + desktop entry + icon, so app launchers (rofi, GNOME, KDE...) list it
    install(TARGETS ntfs_visualizer RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    if(UNIX AND NOT APPLE)
        install(FILES packaging/ntfs-visualizer.desktop
                DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
        install(FILES packaging/ntfs-visualizer.svg
                DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
    endif()
endif()
