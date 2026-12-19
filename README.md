# NTFS Visualizer

> A read-only, educational viewer for analyzing the internal structures of the NTFS and FAT (FAT12, FAT16 and FAT32) file systems from a disk image, written entirely in C++: a low-level parser and a Qt 6 graphical interface.

---

### Project Status

**Functional.** The C++ parsing core and the graphical interface are finished. The parser is checked against The Sleuth Kit (`fsstat`, `istat`, `icat`, `fls`) on test images with fragmented files, a fragmented `$MFT`, sparse files, `$ATTRIBUTE_LIST` and multi-level directory B-trees, and on FAT12, FAT16 and FAT32 images with fragmented, deleted and damaged files.

---

### Objective

The purpose of this project is to provide an **educational tool** that simplifies the understanding of the complex internal data structures of the NTFS and FAT file systems. Through a **read-only** operation on a disk image (`.dd`, `.img`, etc.), the application allows students to safely and thoroughly explore how information is organized at a low level, from the boot sector to the metafiles of NTFS or the cluster chains of FAT.

---

### Key Features

The application is divided into a C++ parsing engine, a logic layer that turns parser structures into view models, and a Qt 6 user interface.

#### **Parser (C++17)**
The file system is detected from the boot sector.

**NTFS:**
* **Volume Boot Record ($Boot):** Parses and validates the boot sector to obtain vital volume parameters (including the signed encodings of the MFT entry and index record sizes).
* **Master File Table ($MFT):** Reads entries through the `$MFT` runlist (the MFT may be fragmented), applies the update sequence array (fixups) and resolves extension entries through `$ATTRIBUTE_LIST`.
* **File Attributes:** Differentiates between **resident** and **non-resident** attributes, decoding data runs to map Virtual Cluster Numbers (VCNs) to Logical Cluster Numbers (LCNs), including sparse runs and the initialized size of streams.
* **Indexes (B-Trees):** Interprets the complete B-tree (every level) of directories (`$I30`) and view indexes (`$SDH`, `$SII`, `$O`, `$Q`, `$R`) from `$INDEX_ROOT` and the INDX records of `$INDEX_ALLOCATION`.
* **Cluster Bitmap ($Bitmap) and $BadClus:** Determines the allocation status of every cluster in the volume.

**FAT12, FAT16 and FAT32:**
* **Boot Sector:** Obtains the volume parameters and the FAT type from the number of clusters, not from the label.
* **File Allocation Table:** Reads 12, 16 and 32-bit entries, follows cluster chains (detecting cycles and links to free, bad or nonexistent clusters) and compares the active FAT with its copy.
* **Directories:** Decodes 8.3 and long (LFN) names, dates and attributes, deleted entries included.

#### **GUI (Qt 6 Widgets)**
The graphical interface offers multiple specialized views for analysis.

**Every file system:**
* **Boot Sector Inspector:** Presents the VBR fields in a descriptive table alongside its hex dump.
* **Graphical Cluster Map:** A visual map of the volume that color-codes clusters based on their status (free, in-use, bad), with whole-volume and per-page statistics.

**NTFS:**
* **MFT Explorer:** Navigation through all allocated MFT entries (with jump to any entry number) and the attributes of each file, including those stored in extension entries.
* **Attribute Inspector:** A dedicated view for breaking down the fields of `$STANDARD_INFORMATION`, `$FILE_NAME`, `$VOLUME_NAME`, `$VOLUME_INFORMATION`, `$OBJECT_ID` and `$INDEX_ROOT`, plus a paginated hex view of any attribute content.
* **Educational File Record View:** Displays a single MFT entry in a structured format (header, fixups, attributes, end marker and free space), with its runlists and `$ATTRIBUTE_LIST` references.
* **B-Tree Visualizer:** A graphical representation of an index's B-Tree structure to understand how directory entries are organized.

**FAT:**
* **FAT Explorer:** The entries of the table and their meaning, the cluster chain that starts at the selected one drawn run by run, and the differences between the copies of the FAT.
* **Directory Explorer:** The directory tree, deleted files included, and how each entry is stored on disk: its LFN and 8.3 slots, field by field and in hex.

---

### Key Technologies

* **Parser and logic**: **C++17**, without external dependencies.
* **GUI**: **Qt 6** (Widgets and Concurrent).
* **Build**: **CMake** (a `Makefile` wrapper is provided).

---

### Project Layout

```
include/fs_analyzer/   Parser headers (core reader, structures and modules of each file system)
src/core/              Reader and file system detection
src/utils/             Helpers shared by the file system modules (headers in include/fs_analyzer/utils/)
src/fs_modules/ntfs/   NTFS parsing: boot sector, MFT entries, attributes, indexes, clusters
src/fs_modules/fat/    FAT parsing: boot sector, FAT entries and chains, directories, clusters
src/logic/             FsHandler (common views), NtfsHandler and FATHandler: view models consumed by the GUI
gui/                   Qt 6 interface (widgets mirror the tabs of the application)
tools/                 Command line inspectors (ntfs_inspect, fat_inspect), useful to compare with The Sleuth Kit
tests/                 Test image generators and checkers
```

#### Adding a File System

The parser and the GUI only depend on a file system in these places:

1. `include/fs_analyzer/core/context.h`: a value in `FSType` and the type of its metadata in `FSMetadata`.
2. `src/core/dispatcher.cpp`: an entry in `kProbes` with its name and a function that recognizes its boot sector.
3. `include/fs_analyzer/<fs>/` and `src/fs_modules/<fs>/`: the parser, as free functions over `FileSystemContext` inside `namespace <fs>` (like `namespace ntfs` and `namespace fat`), added to `fs_analyzer` in `CMakeLists.txt`. Constants go in the namespace as `constexpr`, not `#define`, so modules can reuse names (`BootSector`, `read_boot_sector`...) without clashing.
4. `src/logic/<fs>_handler.*`: a class derived from `logic::FsHandler`, which gives the Boot Sector and Data Area tabs, plus the methods of its own views; and its case in `from_context()` (`src/logic/fs_handler.cpp`).
5. `gui/widgets/tabs.cpp`: its case in `Tabs::addFileSystemTabs()` for its own tabs (the View menu follows the tabs).

Before writing a helper, check the shared ones: `include/fs_analyzer/utils/` for the parser (`StructReader`, `bits.h`, `encoding.h` with UTF-16LE to UTF-8, `error.h`), `CLUSTERS_X_CHUNK` and `ClusterStatus` in `core/cluster_status.h`, `src/logic/format.h` for the text of the view models (hex, sizes, dates, GUIDs, flags) and `FsHandler::make_cluster_chunk()`.

---

### Download

Prebuilt binaries are attached to each [release](https://github.com/Sxrg1o/NTFS-Visualizer/releases):

* **Linux:** `NTFS-Visualizer-<version>-linux-x86_64.AppImage` (`chmod +x` it and run it).
* **Windows:** `NTFS-Visualizer-<version>-windows-x64.zip` (unzip it and run `ntfs_visualizer.exe`).

The command line inspectors, `ntfs_inspect` and `fat_inspect`, are in the Windows zip and, for Linux, as separate files of the release.

---

### Usage

#### Prerequisites

* A C++ compiler that supports C++17 (e.g., `g++`, `clang++` or MinGW on Windows)
* CMake 3.19+
* Qt 6.2+ development packages (`qt6-base` on Arch, `qt6-base-dev` on Debian/Ubuntu)

#### Step-by-Step Instructions

1.  **Clone the repository:**
    ```bash
    git clone https://github.com/Sxrg1o/NTFS-Visualizer.git
    cd NTFS-Visualizer
    ```

2.  **Compile:**
    ```bash
    make build
    ```
    (equivalent to `cmake -S . -B build && cmake --build build`)

3.  **Run the Application:**
    ```bash
    make run
    ```
    Open a valid NTFS or FAT disk image file (e.g., `.img`, `.dd`) with *File > Open* or by dragging it onto the window. An image can also be passed directly: `make run IMAGE=disk.img`.

    Raw partitions can be opened with *File > Open > Partition / Device...* (e.g. `/dev/sdb1` or `\\.\D:`), always read-only. Reading a partition needs administrator rights, but the application itself never runs elevated: when access is denied, it asks the system to authorize just the opening of that device (the desktop's password dialog through UDisks2 and polkit on Linux, a UAC prompt on Windows). File > Refresh reuses that authorization.

#### All-in-One Command

```bash
make all
```

#### Command Line Inspectors

```bash
./build/ntfs_inspect disk.img info            # Volume information
./build/ntfs_inspect disk.img list 0 50       # Allocated entries and their names
./build/ntfs_inspect disk.img entry 5         # Attributes and runlists of an entry
./build/ntfs_inspect disk.img cat 64 128 > f  # Dump a stream (compare with: icat disk.img 64)
./build/ntfs_inspect disk.img index 5 '$I30'  # Walk a B-tree index
./build/ntfs_inspect disk.img walk            # Go through everything the GUI shows (crash check)
```

```bash
./build/fat_inspect disk.img info             # Volume information
./build/fat_inspect disk.img list docs        # Everything below a directory (the root if omitted), deleted files included
./build/fat_inspect disk.img entry docs/a.txt # Slots, fields and cluster chain of a file
./build/fat_inspect disk.img cat docs/a.txt > f
./build/fat_inspect disk.img chain 17         # Cluster chain that starts at a cluster
./build/fat_inspect disk.img diff             # Entries that differ between the copies of the FAT
./build/fat_inspect disk.img walk             # Go through everything the GUI shows (crash check)
```

#### Tests

`tests/make_test_images.sh` builds small NTFS images, one per scenario (fragmented `$MFT`, deep B-trees, alternate data streams, large clusters, corrupted structures...), and `tests/check_image.sh` checks the parser on them against ntfs-3g and The Sleuth Kit. `tests/make_fat_images.py` and `tests/check_fat_image.py` do the same for FAT, against mtools and The Sleuth Kit. See [tests/README.md](tests/README.md), which also has a checklist for the GUI.

```bash
make test-images       # needs Docker (or root + ntfs-3g with --native)
make fat-test-images   # needs dosfstools and mtools
make check             # both; or only one: make check-ntfs, make check-fat
```

#### Other Commands

* **`make install`**: Installs `ntfs_visualizer`, `ntfs_inspect`, `fat_inspect`, a desktop entry and the icon under `~/.local` (change it with `PREFIX=...`), so the app shows up in application launchers such as rofi.
* **`make uninstall`**: Removes the files copied by the last `make install`.
* **`make clean`**: Removes the build directory.
* **`make help`**: Displays a list of all available commands.

#### Making a Release

1. Set the new version in `CMakeLists.txt` (`project(NTFSVisualizer VERSION x.y.z ...)`) and commit it.
2. Tag that commit and push the tag:
   ```bash
   git tag -a vx.y.z -m "NTFS Visualizer x.y.z"
   git push origin vx.y.z
   ```
3. The [Release workflow](.github/workflows/release.yml) builds the AppImage and the Windows zip and creates a **draft** release with them. Review its notes on GitHub and publish it.

The [Build workflow](.github/workflows/build.yml) compiles every push to `main` on Linux and Windows: wait for it to pass before tagging.

The Release workflow checks that the tag matches the CMake version. To rebuild an existing tag, run it by hand from *Actions > Release > Run workflow*.
