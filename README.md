# NTFS Visualizer

> A read-only, educational viewer for analyzing the internal structures of the NTFS file system from a disk image, featuring a low-level C++ parser and a PyQt6 graphical interface.

---

### Project Status

**Partially functional.** The C++ parsing core is finished, and the graphical interface is currently in progress.

---

### Objective

The purpose of this project is to provide an **educational tool** that simplifies the understanding of the complex internal data structures of the NTFS file system. Through a **read-only** operation on a disk image (`.dd`, `.img`, etc.), the application allows students to safely and thoroughly explore how information is organized at a low level, from the boot sector to the structure of metafiles.

---

### Key Features

The application is divided into a C++ parsing engine and an intuitive Python-based user interface.

#### **Parser (C++)**
The parsing engine is capable of interpreting the following fundamental NTFS structures:
* **Volume Boot Record ($Boot):** Parses the boot sector to obtain vital volume parameters.
* **Master File Table ($MFT):** Performs a full parse of the MFT, correctly handling File Record Segments (FRS) and resolving extended references via the `$AttributeList` attribute.
* **File Attributes:** Differentiates between **resident** and **non-resident** attributes, processing data runs to map Virtual Cluster Numbers (VCNs) to Logical Cluster Numbers (LCNs), including support for sparse files.
* **Indexes (B-Trees):** Interprets the B-Tree structures used to organize directories, based on the `$INDEX_ROOT` and `$INDEX_ALLOCATION` attributes.
* **Cluster Bitmap ($Bitmap):** Reads the `$Bitmap` metafile to determine and display the allocation status of every cluster in the volume.

#### **GUI (PyQt6 / pybind11)**
The graphical interface, connected to the backend via `pybind11`, offers multiple specialized views for analysis:
* **Boot Sector Inspector:** Presents the VBR fields in a descriptive table alongside its hex dump.
* **MFT Explorer:** Allows navigation through all MFT entries, providing a detailed analysis of each file's attributes. 
* **Attribute Inspector:** A dedicated view for breaking down the fields of each attribute, complete with descriptions and an option to view their content as a hex dump.
* **Educational File Record View:** Displays a single MFT entry in a structured format, explaining each header and attribute. It visualizes `$AttributeList` references and the clusters targeted by non-resident attributes.
* **B-Tree Visualizer:** A graphical representation of an index's B-Tree structure to understand how directory entries are organized.
* **Graphical Cluster Map:** A visual map of the volume that color-codes clusters based on their status (free, in-use, belonging to a specific file, etc.). 

---

### Key Technologies

* **Parser**: **C++17** for high-performance, low-level parsing.
* **GUI**: **Python 3** with the **PyQt6** framework for a modern, cross-platform user interface.
* **Binding**: **pybind11** to create an efficient and clean binding between the C++ core and the Python UI logic.

---

### TODO List

* [ ] **Enhance Attribute Views**: Develop dedicated UI views for complex attributes (e.g., `$FILE_NAME`, `$STANDARD_INFORMATION`) to better visualize their internal fields and flags.
* [ ] **Refine Index View**: Improve the B-Tree visualization for directories, enhancing node navigation and the clarity of index entry displays.
* [ ] **Implement High-Level Structure View**: Create a graphical view that illustrates the relationships between an MFT record, its attributes, and its corresponding data clusters on the volume map.
* [ ] **Resolve Security Descriptors**: Implement logic to resolve the Security ID from a file's `$STANDARD_INFORMATION` attribute by cross-referencing it with entries in the `$Secure` metafile.
* [ ] **Large Volume Stress Testing**: Conduct comprehensive performance and stability testing using large disk images (1TB+) to identify and resolve potential bottlenecks or memory management issues.

---

### Usage

This project uses `make` to simplify the compilation and execution process.

#### Prerequisites

Before you begin, ensure you have the following installed on your system:
* A C++ compiler that supports C++17 (e.g., `g++`)
* Python 3.8+ (including the `venv` module)
* `make`

#### Step-by-Step Instructions

1.  **Clone the repository:**
    ```bash
    git clone [https://github.com/Sxrg1o/NTFS-Visualizer.git](https://github.com/Sxrg1o/NTFS-Visualizer.git)
    cd NTFS-Visualizer
    ```

2.  **Create the virtual environment and install dependencies:**
    This command will set up a local Python environment in a `.venv` directory and install PyQt6 and pybind11.
    ```bash
    make venv
    ```

3.  **Compile the C++ Backend:**
    This command compiles all C++ source files and links them into a Python module that the GUI can import.
    ```bash
    make c-build
    ```

4.  **Run the Application:**
    Once the backend is compiled, you can launch the graphical interface.
    ```bash
    make run
    ```
    The application will start, and you will need to open a valid NTFS disk image file (e.g., `.img`, `.dd`) to begin the analysis.

#### All-in-One Command

After setting up the virtual environment (`make venv`) for the first time, you can compile and run the application in a single step:
```bash
make all
```

#### Other Commands

* **`make clean`**: Removes all compiled files and caches.
* **`make help`**: Displays a list of all available commands.
