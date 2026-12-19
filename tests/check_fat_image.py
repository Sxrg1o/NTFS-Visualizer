#!/usr/bin/env python3
"""Checks the FAT parser (through build/fat_inspect) on test images.

    tests/check_fat_image.py [--no-tsk] [--inspect PATH] IMAGE...

For every image:
  walk      Every call the GUI makes on the whole volume (fat_inspect walk). Fails on a
            crash or a non-zero exit, and in a sanitizer build also on memory errors.
  volume    Type, cluster size and used, free and bad clusters, against a minimal FAT
            reader in this script.
  copies    The clusters whose entry is not the same in both FATs, against the same reader.
  chains    If IMAGE's .txt exists (written by make_fat_images.py from what mtools reports):
            the clusters of every file and directory, and the content of every file.
  names     If The Sleuth Kit is installed (and not --no-tsk): path, size, date and
            deleted mark of every entry (fls).
  content   Same: the content of every file (icat).

Exit status is 0 only if every check passed.
"""
import argparse
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
failed = False


def result(color, word, check, text, details=()):
    print(f"  \033[{color}m{word}\033[0m {check:<9} {text}")
    for line in details[:15]:
        print(f"         {line}")


def report(check, text, problems):
    global failed
    if problems:
        failed = True
        result(31, "FAIL", check, f"{text}: {len(problems)} mismatches", problems)
    else:
        result(32, "PASS", check, text)


def skip(check, text):
    result(33, "SKIP", check, text)


def run(*args):
    return subprocess.run([str(a) for a in args], capture_output=True, env={**os.environ, "TZ": "UTC"})


def stream_md5(*args):
    """(md5, size, exit status) of what a command prints, without keeping it in memory."""
    md5, size = hashlib.md5(), 0
    with subprocess.Popen([str(a) for a in args], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL) as process:
        while block := process.stdout.read(1 << 20):
            md5.update(block)
            size += len(block)
    return md5.hexdigest(), size, process.returncode


def parallel(function, items):
    with ThreadPoolExecutor(os.cpu_count() or 4) as pool:
        return list(pool.map(function, items))


class Volume:
    """Minimal FAT reader, written apart from the parser."""

    def __init__(self, path):
        self.file = open(path, "rb")
        boot = self.file.read(512)
        bps, spc, reserved, self.n_fats, root, small, _, size16 = struct.unpack_from("<HBHBHHBH", boot, 11)
        big, size32, flags = struct.unpack_from("<IIH", boot, 32)
        sectors = size16 or size32
        first_data = reserved + self.n_fats * sectors + (root * 32 + bps - 1) // bps
        clusters = ((small or big) - first_data) // spc
        self.bits = 12 if clusters < 4085 else 16 if clusters < 65525 else 32
        self.clusters = min(clusters, sectors * bps * 8 // self.bits - 2)
        self.cluster_size, self.data = bps * spc, first_data * bps
        self.active = flags & 0x0F if self.bits == 32 and flags & 0x80 else 0
        self.fats = [self.read_fat(reserved * bps + i * sectors * bps) for i in range(self.n_fats)]

    def read_fat(self, offset):
        """Values of the clusters 2, 3, ..."""
        count = self.clusters + 2
        self.file.seek(offset)
        raw = self.file.read((count * self.bits + 7) // 8)
        if self.bits == 12:
            pairs = (raw[i * 3 // 2] | raw[i * 3 // 2 + 1] << 8 for i in range(count))
            return [value >> 4 if i % 2 else value & 0xFFF for i, value in enumerate(pairs)][2:]
        values = struct.unpack(f"<{count}{'H' if self.bits == 16 else 'I'}", raw)
        return [value & 0x0FFFFFFF for value in values[2:]]

    def content(self, clusters, size):
        data = b""
        for n in clusters:
            self.file.seek(self.data + (n - 2) * self.cluster_size)
            data += self.file.read(self.cluster_size)
        return data[:size]


def expand(runs):
    """[14, 15, 16, 20] from "<14-16> <20>" or "14–16 → 20"."""
    clusters = []
    for first, last in re.findall(r"(\d+)(?:[-–](\d+))?", runs):
        clusters += range(int(first), int(last or first) + 1)
    return clusters


def read_notes(path, volume):
    """Clusters of every path, and the files whose chain was broken on purpose."""
    text = path.read_text(encoding="utf-8")
    chains = {name.strip("/"): expand(runs) for name, runs in
              re.findall(r"^  (/.*?) +(<.*>|\(no clusters\))$", text, re.M)}
    broken = set()
    for name, clusters, target in re.findall(r"^  (\S+) +((?:\d+ )+)-> (\d+),", text, re.M):
        chain, target = expand(clusters), int(target)
        if target not in chain and target <= volume.clusters + 1:
            chain.append(target)        # The walk enters the free or bad cluster, and stops there
        chains[name] = chain
        broken.add(name)
    return chains, broken


def check_walk(inspect, img):
    walk = run(inspect, img, "walk")
    errors = [line for line in walk.stderr.decode(errors="replace").splitlines()
              if re.search(r"ERROR|runtime error|^Error", line)]
    if walk.returncode != 0 or errors:
        report("walk", f"exit status {walk.returncode}", errors or ["no message"])
        return False
    report("walk", walk.stdout.decode().strip().removeprefix("walk: "), [])
    return True


def check_volume(inspect, img, volume):
    info = dict(re.findall(r"^([^:\n]+): (.*)$", run(inspect, img, "info").stdout.decode(), re.M))
    fat = volume.fats[volume.active]
    bad_value = {12: 0xFF7, 16: 0xFFF7, 32: 0x0FFFFFF7}[volume.bits]
    free, bad = fat.count(0), fat.count(bad_value)
    expected = {"FAT entry size": f"{volume.bits} bits", "Cluster size": volume.cluster_size,
                "Total clusters": volume.clusters, "Used clusters": volume.clusters - free - bad,
                "Free clusters": free, "Bad clusters": bad}
    report("volume", f"FAT{volume.bits}, cluster {volume.cluster_size}, {volume.clusters} clusters, {free} free, {bad} bad",
           [f"{key}: got {info.get(key)}, expected {value}" for key, value in expected.items() if info.get(key) != str(value)])


def check_copies(inspect, img, volume):
    if volume.n_fats < 2:
        return skip("copies", "only one FAT")
    other = 1 if volume.active == 0 else 0
    expected = {(n, a, b) for n, (a, b) in enumerate(zip(volume.fats[volume.active], volume.fats[other]), 2) if a != b}
    lines = run(inspect, img, "diff").stdout.decode().splitlines()
    ours = {tuple(int(value, 0) for value in line.split("\t")) for line in lines}
    if len(expected) > len(ours) == 10000:      # The parser lists the first 10000
        expected = set(sorted(expected)[:10000])
    report("copies", f"FAT {volume.active} (active) and FAT {other}: {len(expected)} entries differ",
           [f"missing {x}" for x in sorted(expected - ours)] + [f"unexpected {x}" for x in sorted(ours - expected)])


def check_chains(inspect, img, volume, entries, notes):
    chains, broken = read_notes(notes, volume)
    live = {path: entry for path, entry in entries.items() if not entry["deleted"] and entry["type"] != "v"}
    problems = [f"{path}: not listed" for path in chains.keys() - live.keys()]
    problems += [f"{path}: not in {notes.name}" for path in live.keys() - chains.keys()]
    paths = sorted(chains.keys() & live.keys())

    def check(path):
        detail = run(inspect, img, "entry", path).stdout.decode()
        ours = expand(re.search(r"^Chain: +(.*)$", detail, re.M)[1]) if "Chain:" in detail else None
        if "more runs" not in detail and ours != chains[path]:
            return f"{path}: got {ours}, expected {chains[path]}"
        if live[path]["type"] != "r":
            return None
        md5, size, status = stream_md5(inspect, img, "cat", path)
        if (status != 0) != (path in broken):
            return f"{path}: cat returned {status}"
        return (path, md5, size)

    contents = 0
    for checked in parallel(check, paths):
        if isinstance(checked, str):
            problems.append(checked)
        elif checked:
            path, md5, size = checked
            expected = volume.content(chains[path], live[path]["size"])
            contents += 1
            if hashlib.md5(expected).hexdigest() != md5:
                problems.append(f"{path}: content of {size} bytes, expected {len(expected)}")
    note = f", {len(broken)} broken on purpose" if broken else ""
    report("chains", f"{len(paths)} chains{note}, {contents} contents ({notes.name})", problems)


def list_entries(inspect, img):
    entries, rows = {}, set()
    for line in run(inspect, img, "list").stdout.decode(errors="replace").splitlines():
        kind, cluster, size, modified, path = line.split("\t", 4)
        deleted = kind.endswith("*")
        # TSK leaves out the entries with a size but no first cluster
        if kind[0] == "v" or int(size) == 0 or cluster not in ("0", "-"):
            rows.add((kind[0], deleted, "" if kind[0] == "d" else size, modified, path))
        if path not in entries or entries[path]["deleted"]:
            entries[path] = {"type": kind[0], "deleted": deleted, "size": int(size)}
    return entries, rows


def fls(img):
    """Fields of every line of fls. It goes directory by directory because `fls -r` on
    the root also looks for orphan files, which reads the whole volume."""
    def listing(*args):
        output = run("fls", "-p", "-l", "-z", "UTC", *args).stdout.decode(errors="replace")
        return [line.split("\t") for line in output.splitlines()]

    for row in listing(img):
        yield row
        if row[0].startswith("d/d") and " * " not in row[0]:
            for head, path, *rest in listing("-r", img, re.search(r"(\d+):$", row[0])[1]):
                yield [head, f"{row[1]}/{path}", *rest]


def check_tsk(inspect, img, entries, rows):
    expected, files = set(), []
    for head, path, modified, _, _, _, size, *_ in fls(img):
        if path.startswith("$OrphanFiles") or head.startswith("v/v") or head.startswith("V/V"):
            continue                    # Made up by TSK
        deleted, kind = " * " in head, head[0]
        if path.endswith("(Volume Label Entry)"):
            path, kind = path.removesuffix("(Volume Label Entry)").rstrip(), "v"
        modified = "Not set" if modified.startswith("0000") else modified[:19]
        expected.add((kind, deleted, "" if kind == "d" else size, modified, path))
        if kind == "r" and not deleted:
            files.append((path, re.search(r"(\d+):$", head)[1]))
    # fls shows control characters as '^'
    ours = {(*row[:4], re.sub(r"[\x01-\x1f]", "^", row[4])) for row in rows}
    report("names", f"{len(expected)} entries, {sum(row[1] for row in expected)} deleted (fls)",
           [f"missing {row}" for row in sorted(expected - ours)] + [f"unexpected {row}" for row in sorted(ours - expected)])

    def check(file):
        path, inode = file
        md5, _, status = stream_md5(inspect, img, "cat", path)
        if status != 0:
            return "broken"
        return None if md5 == stream_md5("icat", img, inode)[0] else f"{path}: not the same content"

    checked = parallel(check, files)
    broken = checked.count("broken")
    note = f", {broken} with a broken chain left out" if broken else ""
    report("content", f"{len(files) - broken} files (icat){note}", [x for x in checked if x and x != "broken"])


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--no-tsk", action="store_true")
    parser.add_argument("--inspect", type=Path, default=ROOT / "build" / "fat_inspect")
    parser.add_argument("images", nargs="+", type=Path, metavar="IMAGE")
    args = parser.parse_args()
    if not shutil.which(args.inspect.resolve()):
        sys.exit(f"fat_inspect not found at {args.inspect} (build it with: make build)")
    inspect = args.inspect.resolve()
    tsk = not args.no_tsk and shutil.which("fls") and shutil.which("icat")

    for img in args.images:
        print(f"== {img}", flush=True)
        if not os.access(img, os.R_OK):
            report("image", "can't be read", ["not found, or no permission"])
            continue
        if not check_walk(inspect, img):
            continue
        volume = Volume(img)
        check_volume(inspect, img, volume)
        check_copies(inspect, img, volume)
        entries, rows = list_entries(inspect, img)
        notes = img.with_suffix(".txt")
        if notes.is_file():
            check_chains(inspect, img, volume, entries, notes)
        else:
            skip("chains", f"no {notes.name}")
        if not tsk:
            skip("tsk", "The Sleuth Kit not installed or --no-tsk")
        elif volume.active != 0:
            skip("tsk", f"The Sleuth Kit always reads FAT 0, and the active one is FAT {volume.active}")
        else:
            check_tsk(inspect, img, entries, rows)

    print("Some checks FAILED" if failed else "All checks passed")
    sys.exit(failed)


if __name__ == "__main__":
    main()
