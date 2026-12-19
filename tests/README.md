# Tests

A few scripts, plus a checklist for the parts only a person can judge (the GUI).

| Script | What it does |
| --- | --- |
| `make_test_images.sh` | Builds small NTFS images, **one per scenario**, each with a `.manifest` of expected values read back with ntfs-3g. |
| `check_image.sh` | Checks the NTFS parser on any image: no crashes (`walk`), then compares with the manifest and with The Sleuth Kit. |
| `mark_bad_clusters.py` | Marks free clusters of an (unmounted) NTFS image as bad, like chkdsk: real runs in `$BadClus:$Bad` and set bits in `$Bitmap`. Used by the `bad-clusters` scenario; also works on your own images: `tests/mark_bad_clusters.py disk.img 500 900+16`. |
| `make_fat_images.py` | Builds small FAT12/16/32 images in `tests/images/fat/` (no root or Docker: only `dosfstools` and `mtools`). Each one has a `.txt` with the clusters of every file, as mtools sees them. See `--help` for the scenarios. |
| `check_fat_image.py` | Checks the FAT parser on any image: no crashes (`walk`), then compares with the `.txt`, with a minimal FAT reader of its own and with The Sleuth Kit. |

## Requirements

* `build/ntfs_inspect` and `build/fat_inspect` (`make build`).
* To create images: **Docker** (the default; runs ntfs-3g in a throwaway Debian container) **or** root plus the `ntfs-3g`, `attr` and `python3` packages (`--native`).
* To create FAT images: `dosfstools` and `mtools`.
* Optional: **The Sleuth Kit** (`fls`, `icat`, `fsstat`, `blkls`, `istat`) for the extra comparison. Without it those checks are skipped.

## Usage

```bash
make test-images                                 # every scenario, into tests/images/
tests/make_test_images.sh basic fragmented       # only some
tests/make_test_images.sh --native basic         # without Docker (as root)

make fat-test-images                             # the FAT ones, into tests/images/fat/

make check                                       # check every image (check-ntfs and check-fat)
tests/check_image.sh tests/images/basic.img      # one image
tests/check_image.sh my_own_partition.img        # your own images: walk + TSK (no manifest)
tests/check_fat_image.py my_usb_stick.img        # the same for FAT
```

Images are sparse files: all of them together need about 40 MB of disk.
Each one can be deleted and rebuilt on its own.

For memory errors, build the inspector with sanitizers and point the checker at it:

```bash
cmake -S . -B build-asan -DNTFS_SANITIZE=ON -DNTFS_BUILD_GUI=OFF && cmake --build build-asan
tests/check_image.sh --inspect build-asan/ntfs_inspect tests/images/*.img
tests/check_fat_image.py --inspect build-asan/fat_inspect tests/images/fat/*.img
```

## Scenarios

| Image | Size | What it exercises |
| --- | --- | --- |
| `basic` | 32 MiB | Resident, non-resident, empty and sparse files; hard link; Win32 + DOS 8.3 names; Unicode names; alternate data streams with an `$ATTRIBUTE_LIST` and extension entries; deleted files; a small directory B-tree. |
| `fragmented` | 48 MiB | A file in ~28 data runs and a `$MFT` in several runs (volume filled, half the files deleted, then new files). |
| `deep-index` | 64 MiB | A directory with 3000 long names: `$I30` B-tree with 4 levels. |
| `large-clusters` | 64 MiB | 32 KiB clusters: index records (4 KiB) smaller than a cluster, so index VCNs count 512-byte blocks. |
| `cluster-64k` | 64 MiB | 64 KiB clusters, sectors-per-cluster byte `0x80`. TSK 4.x can't read it (reports cluster size 0), so it's only compared with the manifest. |
| `corrupt` | 32 MiB | `basic` with garbage written into one of every three MFT entries and INDX records. Only walked: nothing may crash, but there is no right answer. |

## What `check_image.sh` compares

| Check | Reference |
| --- | --- |
| `walk` | Every call the GUI makes (entry list, entry layout, parsed attributes, attribute bytes, index trees, cluster pages) on every allocated entry. Fails on a crash, a non-zero exit or a sanitizer report. |
| `volume` | Label, cluster size, total and free clusters (`statfs` of ntfs-3g; `fsstat` and `blkls`). |
| `names` | The name the parser gives every entry, against every name of that entry (hard links). |
| `indexes` | The set of MFT entries in every directory's `$I30` B-tree, against `readdir` (ntfs-3g) and `fls -u`. |
| `streams` | Size and MD5 of every data stream, alternate streams included (ntfs-3g), and every allocated `$DATA` of TSK's listing, metadata files included (`icat`). |

Known differences with TSK, handled by the script:
* `fls` doesn't list `.` and hides the metadata files' unnamed index entries; the root may contain more entries on our side.
* `icat` prints nothing for `$BadClus:$Bad` (a sparse stream as large as the volume); the parser returns all of it.
* `fls` shows control characters in names as `^`.
* With a corrupted 48-bit file reference, TSK only keeps the low part; the parser shows the whole value.

## What `check_fat_image.py` compares

| Check | Reference |
| --- | --- |
| `walk` | Every call the GUI makes: FAT entries, cluster pages and the detail of every directory entry. |
| `volume` | FAT type, cluster size and used, free and bad clusters, against the reader in the script. |
| `copies` | The entries that differ between the active FAT and the other one, against the same reader. |
| `chains` | The clusters of every file and directory (`.txt`, from mtools), broken chains included, and the content those clusters hold. |
| `names` | Path, size, modification date and deleted mark of every entry (`fls`). |
| `content` | The content of every file that is not deleted (`icat`). |

The Sleuth Kit always reads FAT 0, so it is skipped when another FAT is the active one (`active-fat`). Files with a broken chain are left out of `content`: `icat` and the parser stop at different points. `fls` also leaves out the entries with a size but no first cluster (some deleted files end up like that); the parser lists them.

## Manual GUI checklist

Find an entry number with `build/ntfs_inspect IMAGE list 0 100000 | grep NAME`, then type it in **Entry #** on the MFT tab.

**basic.img**
- Boot Sector: values match `fsstat`; Hex View highlights the field selected in the table.
- `hard_link.txt` / `small_resident.txt` (same entry): two `FILE_NAME` attributes, hard link count 2.
- `Nombre largo del archivo.txt`: two `FILE_NAME` attributes (Win32 and `NOMBRE~1.TXT`); the list shows the long name.
- `año_canción_日本語.txt`: name displayed correctly everywhere (list, attribute view, index tree).
- `ads.txt`: `ATTRIBUTE_LIST`, attributes marked `[in entry N]`, the extension entries listed as `[extension of #N]`. In *View Entry Structure*, the attribute list table opens the extension entries on double click.
- `sparse.bin`: runlist with `sparse` runs in *View Entry Structure*; in the raw `DATA` view, *Go to offset* `2DC6C0` shows `middle` after zeros.
- `docs`: *View Index Tree ($I30)* shows the root node and an INDX node; selecting an entry and *Open MFT entry* jumps to it.
- `deleted`: index has 5 entries (the even ones).
- Data Area: free/used totals match `check_image.sh`; clicking a cluster opens its hex dump.
- *File > Refresh* (F5), theme switch, and opening a second image without restarting.

**fragmented.img**
- `$MFT` (entry 0): runlist with several runs; entries past the first run still open.
- `fragmented.bin`: ~28 runs; hex view pages through the whole file.

**deep-index.img**
- `deep`: index tree with 4 levels; node visualizer and expand/collapse stay responsive.

**large-clusters.img / cluster-64k.img**
- Boot Sector shows the right cluster size (`0x80` → 64 KiB).
- `dir` index tree opens (VCNs in 512-byte units); Data Area page count is right.

**bad-clusters.img**
- Data Area: clusters 2000, 3070–3073, 6500–6507 and 8190 in the bad color; 3070–3071 on page 3 and 3072–3073 on page 4. *Bad (volume)* in the stats panel is 14, and those clusters are not counted as used.
- `$BadClus` (entry 8), *View Entry Structure*: the `$Bad` runlist alternates `sparse` runs with the real runs above.

**corrupt.img**
- The app opens it and every tab works without crashing (some entries simply look wrong).

## To test

Opening a partition without administrator rights (2.1.0):

* **Linux** (`/dev/sdX1` of a USB drive, app started normally): the desktop's password dialog appears, and after typing it the partition opens. Cancelling the dialog shows "Access to the partition was not granted" with the alternatives. *File > Refresh* doesn't ask again.
* **Windows** (`\\.\E:`, app started normally, not as administrator): the UAC prompt appears and the volume opens; "No" in the prompt shows the same message as above. *File > Refresh* doesn't ask again.
* Both: a partition the user can already read (Linux after `setfacl`, Windows started as administrator) opens without any prompt.
