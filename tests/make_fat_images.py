#!/usr/bin/env python3
"""Generates small FAT test images, one per scenario. No root needed, only
mkfs.fat (dosfstools) and mtools.

    tests/make_fat_images.py [-o DIR] [SCENARIO...]     (default: all of them)

Scenarios
  fat12         1.5-byte entries, only 2025 clusters                         (2 MiB)
  fat16         2-byte entries                                              (32 MiB)
  fat32         4-byte entries, the root directory is a cluster chain       (64 MiB)
  bad-clusters  FAT16 with clusters 20, 1024-1027 (across the page boundary
                at 1026), 5000 and the last one marked as bad               (32 MiB)
  active-fat    FAT32 without mirroring: only FAT 1 is valid, FAT 0 is empty (64 MiB)
  corrupt       FAT16 with broken chains: a cycle, a cluster that points to
                itself, links to a free cluster, to a bad one and outside the
                volume                                                      (32 MiB)
  fat-diff      FAT32 with mirroring whose FAT 1 is not a copy of FAT 0: a
                half-deleted file, a cut chain, a bad and a used cluster    (64 MiB)

Every image has the same files: one fragmented, long and Unicode names, nested
directories, an empty file and deleted files. Next to each image, a .txt file lists
the clusters of every file (as mtools sees them) to compare with the GUI.

The images go to tests/images/fat. `make check-fat` checks the parser on them.
"""
import argparse
import os
import random
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ENV = {**os.environ, "SOURCE_DATE_EPOCH": "1700000000", "TZ": "UTC", "LC_ALL": "C.UTF-8", "MTOOLS_SKIP_CHECK": "1"}


def run(*args):
    result = subprocess.run([str(a) for a in args], env=ENV, capture_output=True, text=True)
    if result.returncode != 0:
        sys.exit(f"{' '.join(map(str, args))}\n{result.stdout}{result.stderr}")
    return result.stdout


class Fat:
    """Direct access to the FAT of an image, for what mtools can't write."""

    def __init__(self, path):
        self.path = path
        self.data = bytearray(path.read_bytes())
        bps, spc, reserved, self.n_fats, root, small, _, size16 = struct.unpack_from("<HBHBHHBH", self.data, 11)
        big, size32 = struct.unpack_from("<II", self.data, 32)
        sectors = size16 or size32
        overhead = reserved + self.n_fats * sectors + (root * 32 + bps - 1) // bps
        self.clusters = ((small or big) - overhead) // spc
        self.bits = 12 if self.clusters < 4085 else 16 if self.clusters < 65525 else 32
        self.offset, self.size = reserved * bps, sectors * bps
        self.last = self.clusters + 1
        self.bad = {12: 0xFF7, 16: 0xFFF7, 32: 0x0FFFFFF7}[self.bits]

    def get(self, n):
        at = self.offset + n * self.bits // 8
        if self.bits == 12:
            value = struct.unpack_from("<H", self.data, at)[0]
            return value >> 4 if n % 2 else value & 0xFFF
        return struct.unpack_from("<H" if self.bits == 16 else "<I", self.data, at)[0] & 0x0FFFFFFF

    def put(self, n, value, fats=None):
        assert self.bits != 12, "only needed on FAT16/32"
        for fat in range(self.n_fats) if fats is None else fats:
            struct.pack_into("<H" if self.bits == 16 else "<I", self.data,
                             self.offset + fat * self.size + n * self.bits // 8, value)

    def chain(self, n):
        clusters = [n]
        while 2 <= self.get(clusters[-1]) <= self.last:
            clusters.append(self.get(clusters[-1]))
        return clusters

    def save(self):
        self.path.write_bytes(self.data)


def format_volume(img, size, label, *options):
    img.unlink(missing_ok=True)
    with open(img, "wb") as f:
        f.truncate(size)
    run("mkfs.fat", "--invariant", "-n", label, *options, img)


def copy_files(img, work):
    """The same files in every image. Sizes are in clusters, so that the chains look alike."""
    cluster = img.read_bytes()[13] * 512
    rng = random.Random(1)

    def add(name, size):
        (work / "data").write_bytes(rng.randbytes(size))
        run("mcopy", "-o", "-i", img, work / "data", f"::{name}")

    add("contiguous.bin", 12 * cluster)
    for i in range(1, 11):
        add(f"hole{i}.tmp", 3 * cluster)
    run("mdel", "-i", img, *[f"::hole{i}.tmp" for i in range(1, 11, 2)])    # Leaves five holes of 3 clusters
    fat = Fat(img)
    if fat.bits == 32:                                                      # Search for free clusters from the start again
        fsinfo = struct.unpack_from("<H", fat.data, 48)[0] * 512
        struct.pack_into("<I", fat.data, fsinfo + 492, 2)
        fat.save()
    add("fragmented.bin", 20 * cluster - 100)                               # Fills the holes and goes on after them
    add("one cluster.txt", 11)
    add("empty.txt", 0)
    add("Un nombre de archivo bastante largo.txt", 2 * cluster)
    add("año_canción_日本語.txt", 2 * cluster)
    run("mmd", "-i", img, "::docs", "::docs/sub")
    for i in range(1, 41):                                                  # Enough entries for several clusters
        add(f"docs/documento_{i}.txt", 10)
    add("docs/sub/nested.bin", 5 * cluster)
    for i in range(1, 4):
        add(f"deleted_{i}.bin", 4 * cluster)
    run("mdel", "-i", img, "::deleted_1.bin", "::deleted_3.bin")
    run("mattrib", "+r", "+h", "+s", "-i", img, "::contiguous.bin")


def file_clusters(img):
    """[(path, "<3-14> <20>")] of every file and directory, read by mtools."""
    paths = [line.strip() for line in run("mdir", "-/", "-a", "-b", "-i", img, "::").splitlines() if line.strip()]
    files = []
    for path in paths:
        runs = re.findall(r"<\d+(?:-\d+)?>", run("mshowfat", "-i", img, path.rstrip("/")))
        files.append((path.removeprefix("::"), " ".join(runs)))
    return files


def notes(img, files, extra=()):
    fat = Fat(img)
    lines = [f"{img.name}: FAT{fat.bits}, clusters 2-{fat.last}", *extra, "", "Clusters of every file (mshowfat):"]
    lines += [f"  {path:<45} {runs or '(no clusters)'}" for path, runs in files]
    img.with_suffix(".txt").write_text("\n".join(lines) + "\n", encoding="utf-8")


def build_plain(img, work, size, *options):
    format_volume(img, size, img.stem.upper(), *options)
    copy_files(img, work)
    notes(img, file_clusters(img))


def build_bad_clusters(img, work):
    format_volume(img, 32 << 20, "BADCLUS", "-F", "16", "-s", "4")
    fat = Fat(img)
    for n in (20, 1024, 1025, 1026, 1027, 5000, fat.last):      # Before the files: mtools has to avoid them
        fat.put(n, fat.bad)
    fat.save()
    copy_files(img, work)
    notes(img, file_clusters(img), [f"Bad clusters: 20, 1024-1027, 5000, {fat.last}"])


def build_active_fat(img, work):
    format_volume(img, 64 << 20, "ACTIVEFAT", "-F", "32", "-s", "1")
    copy_files(img, work)
    files = file_clusters(img)
    fat = Fat(img)
    backup = struct.unpack_from("<H", fat.data, 50)[0] * 512
    for sector in (0, backup):
        struct.pack_into("<H", fat.data, sector + 40, 0x81)     # No mirroring, FAT 1 is the active one
    fat.data[fat.offset + 8:fat.offset + fat.size] = bytes(fat.size - 8)
    fat.save()
    notes(img, files, ["Only FAT 1 is valid. If every cluster looks free, FAT 0 was read instead"])


def build_corrupt(img, work):
    format_volume(img, 32 << 20, "CORRUPT", "-F", "16", "-s", "4")
    copy_files(img, work)
    names = ("cycle", "itself", "to_free", "to_bad", "outside")
    for name in names:
        (work / "data").write_bytes(name.encode() * 2000)       # 5 clusters or more
        run("mcopy", "-i", img, work / "data", f"::{name}.bin")
    files = file_clusters(img)
    fat = Fat(img)
    first = {path.strip("/"): int(re.search(r"\d+", runs)[0]) for path, runs in files if runs}
    chains = {name: fat.chain(first[f"{name}.bin"]) for name in names}
    assert fat.get(9000) == fat.get(9001) == 0
    targets = {                             # (position in the chain, where it points now)
        "cycle": (3, chains["cycle"][1], "already in the chain: cycle"),
        "itself": (2, chains["itself"][2], "itself: cycle"),
        "to_free": (2, 9000, "a free cluster"),
        "to_bad": (2, 9001, "a bad cluster"),
        "outside": (2, fat.last + 10, "a cluster that does not exist"),
    }
    broken = ["", "Broken chains, from the first cluster of each file:"]
    for name, (at, target, why) in targets.items():
        fat.put(chains[name][at], target)
        broken.append(f"  {name + '.bin':<12} {' '.join(map(str, chains[name][:at + 1]))} -> {target}, {why}")
    fat.put(9001, fat.bad)
    fat.save()
    notes(img, files, broken + ["", "The list below is from before breaking them."])


def build_fat_diff(img, work):
    format_volume(img, 64 << 20, "FATDIFF", "-F", "32", "-s", "1")
    copy_files(img, work)
    (work / "data").write_bytes(b"half" * 500)                  # 4 clusters
    run("mcopy", "-i", img, work / "data", "::half_deleted.bin")
    first = {path.strip("/"): int(re.search(r"\d+", runs)[0]) for path, runs in file_clusters(img) if runs}
    deleted = Fat(img).chain(first["half_deleted.bin"])
    run("mdel", "-i", img, "::half_deleted.bin")
    files = file_clusters(img)

    fat = Fat(img)
    eoc = 0x0FFFFFFF
    cut = fat.chain(first["fragmented.bin"])[2]
    changes = [(n, following, "half_deleted.bin, only deleted in FAT 0") for n, following in zip(deleted, deleted[1:] + [eoc])]
    changes += [(cut, eoc, "cuts the chain of fragmented.bin"), (100000, fat.bad, "marked as bad"), (fat.last, eoc, "the last cluster, in use")]
    lines = []
    for n, value, why in sorted(changes):
        lines.append(f"  {n:<8} {fat.get(n):#010x}   {value:#010x}   {why}")
        assert fat.get(n) != value
        fat.put(n, value, fats=[1])
    # These two are not differences: reserved bits, and entry 1 (the "clean shutdown" flag)
    fat.put(120000, 0x10000000, fats=[1])
    fat.put(1, 0x07FFFFFF, fats=[1])
    fat.save()
    notes(img, files, ["", f"{len(changes)} clusters differ:", "  cluster  FAT 0        FAT 1", *lines,
                       "Not differences: 120000 (only its 4 reserved bits change) and entry 1 (volume flags, not a cluster)"])


SCENARIOS = {
    "fat12": lambda img, work: build_plain(img, work, 2 << 20, "-F", "12", "-s", "2"),
    "fat16": lambda img, work: build_plain(img, work, 32 << 20, "-F", "16", "-s", "4"),
    "fat32": lambda img, work: build_plain(img, work, 64 << 20, "-F", "32", "-s", "1"),
    "bad-clusters": build_bad_clusters,
    "active-fat": build_active_fat,
    "corrupt": build_corrupt,
    "fat-diff": build_fat_diff,
}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("-o", dest="out", type=Path, default=Path(__file__).resolve().parent / "images" / "fat")
    parser.add_argument("scenarios", nargs="*", metavar="SCENARIO")
    args = parser.parse_args()
    unknown = set(args.scenarios) - set(SCENARIOS)
    if unknown:
        parser.error(f"unknown scenario: {', '.join(sorted(unknown))}")
    for tool in ("mkfs.fat", "mcopy", "mshowfat"):
        if not shutil.which(tool):
            sys.exit(f"Missing {tool} (packages: dosfstools, mtools)")

    args.out.mkdir(parents=True, exist_ok=True)
    for name in args.scenarios or SCENARIOS:
        img = args.out / f"{name}.img"
        print(f">> {name} -> {img}")
        with tempfile.TemporaryDirectory() as work:
            SCENARIOS[name](img, Path(work))
        subprocess.run(["fallocate", "--dig-holes", img], capture_output=True)   # Zero blocks take no disk space


if __name__ == "__main__":
    main()
