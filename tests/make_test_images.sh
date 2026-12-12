#!/usr/bin/env bash
# Generates small NTFS test images, one per scenario, so each one can be created
# (and deleted) on its own. Images are sparse files: they take much less disk
# space than their nominal size.
#
#   tests/make_test_images.sh [--docker | --native] [-o DIR] SCENARIO... | all
#
# Scenarios
#   basic           Resident/non-resident/empty/sparse files, hard link, DOS 8.3 name,
#                   Unicode names, alternate data streams (enough to force an
#                   $ATTRIBUTE_LIST with extension records), deleted files, a small
#                   directory B-tree.                                        (32 MiB)
#   fragmented      A file split in many runs and a fragmented $MFT (the volume is
#                   filled, every other file deleted, then new files created).  (48 MiB)
#   deep-index      One directory with 3000 long names: B-tree of 3+ levels.   (64 MiB)
#   large-clusters  32 KiB clusters: index records (4 KiB) smaller than a cluster,
#                   so index VCNs count 512-byte blocks.                     (64 MiB)
#   cluster-64k     64 KiB clusters (sectors per cluster byte = 0x80). The Sleuth
#                   Kit 4.x misreads this value (cluster size 0), so check_image.sh
#                   compares it with ntfs-3g tools instead.                  (64 MiB)
#   bad-clusters    A few files, then clusters 2000, 3070-3073 (across the 3072 page
#                   boundary of the Data Area), 6500-6507 and 8190 (the last one)
#                   marked as bad by tests/mark_bad_clusters.py, as chkdsk would:
#                   real runs in $BadClus:$Bad and set bits in $Bitmap.    (32 MiB)
#   corrupt         Copy of "basic" with deterministic garbage written into MFT
#                   entries and index records. Only to check the parser doesn't
#                   crash: there is no right answer to compare with.
#
# Each image gets a .manifest next to it with what the ntfs-3g
# driver reports for the finished volume: label, cluster counts, every name with
# its MFT entry and parent, and the size and MD5 of every data stream (including
# alternate data streams) and, for bad-clusters, the bad cluster runs that were
# marked. tests/check_image.sh compares the parser with it.
# corrupt.manifest only says that the image is to be walked, not compared.
#
# How images are built
#   --docker  (default if docker is available) runs mkntfs/ntfs-3g inside a
#             throwaway Debian container. Needs permission to run privileged
#             containers (FUSE).
#   --native  runs mkntfs/ntfs-3g on this machine. Needs root (sudo) and the
#             ntfs-3g and attr packages.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OUT_DIR="$SCRIPT_DIR/images"
MODE=auto
SCENARIOS=()
ALL_SCENARIOS=(basic fragmented deep-index large-clusters cluster-64k bad-clusters corrupt)
DOCKER_IMAGE="debian:stable-slim"

usage() {
    sed -n '2,/^set -euo/p' "$0" | sed '$d; s/^# \{0,1\}//'
    exit "${1:-0}"
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --docker) MODE=docker ;;
        --native) MODE=native ;;
        -o) OUT_DIR="$2"; shift ;;
        -h|--help) usage 0 ;;
        all) SCENARIOS=("${ALL_SCENARIOS[@]}") ;;
        -*) echo "Unknown option: $1" >&2; usage 1 ;;
        *) SCENARIOS+=("$1") ;;
    esac
    shift
done
[[ ${#SCENARIOS[@]} -gt 0 ]] || usage 1
for s in "${SCENARIOS[@]}"; do
    [[ " ${ALL_SCENARIOS[*]} " == *" $s "* ]] || { echo "Unknown scenario: $s" >&2; exit 1; }
done
mkdir -p "$OUT_DIR"
OUT_DIR="$(cd "$OUT_DIR" && pwd)"

# ---------------------------------------------------------------------------
# Scenario builders. They run as root with mkntfs and ntfs-3g available.
# $1 = image path, $2 = mount point.
# ---------------------------------------------------------------------------
new_volume() { # image size label [mkntfs options...]
    local img="$1" size="$2" label="$3"; shift 3
    VOLUME_LABEL="$label"
    rm -f "$img"
    truncate -s "$size" "$img"
    local log
    log="$(mkntfs --fast --force --quiet --label "$label" "$@" "$img" 2>&1)" || { echo "$log" >&2; return 1; }
}

mount_volume() { ntfs-3g -o streams_interface=windows "$1" "$2"; }
umount_volume() { sync; umount "$1"; }

build_basic() {
    local img="$1" mnt="$2"
    new_volume "$img" 32M BASIC
    mount_volume "$img" "$mnt"
    (
        cd "$mnt"
        echo "hola mundo" > small_resident.txt                       # Resident $DATA
        head -c 200000 /dev/urandom > nonresident.bin               # Non-resident, 1 run
        : > empty.txt
        truncate -s 8M sparse.bin                                   # Sparse runs
        echo "middle" | dd of=sparse.bin bs=1 seek=3000000 conv=notrunc status=none
        echo "end" >> sparse.bin
        ln small_resident.txt hard_link.txt                         # Two $FILE_NAME in one entry
        echo "short name" > "Nombre largo del archivo.txt"
        setfattr -h -n system.ntfs_dos_name -v "NOMBRE~1.TXT" "Nombre largo del archivo.txt"  # Win32 + DOS names
        echo "unicode" > "año_canción_日本語.txt"
        mkdir -p docs/sub
        for i in $(seq 1 40); do echo "doc $i" > "docs/documento_$i.txt"; done   # Root + INDX node
        echo "nested" > docs/sub/nested.txt
        echo "main stream" > ads.txt                                # Many ADS -> $ATTRIBUTE_LIST
        for i in $(seq 1 3); do echo "tiny $i" > "ads.txt:tiny_$i"; done
        for i in $(seq 1 60); do head -c 300 /dev/urandom > "ads.txt:stream_$i"; done
        head -c 100000 /dev/urandom > "ads.txt:big_stream"
        mkdir deleted                                               # Deleted entries / index slack
        for i in $(seq 1 10); do echo "bye $i" > "deleted/borrado_$i.txt"; done
        sync
        rm deleted/borrado_{1..10..2}.txt
    )
    umount_volume "$mnt"
}

build_fragmented() {
    local img="$1" mnt="$2" i=0
    new_volume "$img" 48M FRAGMENTED
    mount_volume "$img" "$mnt"
    (
        cd "$mnt"
        mkdir fill
        while head -c 8192 /dev/zero > "fill/f$i" 2>/dev/null; do i=$((i + 1)); done
        rm -f "fill/f$i"
        sync
        for j in $(seq 0 2 "$i"); do rm -f "fill/f$j"; done      # Leave one hole every 8 KiB
        sync
        head -c 3000000 /dev/urandom > fragmented.bin || true       # Data runs scattered across the holes
        mkdir many                                                  # New entries make $MFT grow into the holes
        for k in $(seq 1 1500); do echo "$k" > "many/file_$k" || break; done
    )
    umount_volume "$mnt"
}

build_deep_index() {
    local img="$1" mnt="$2"
    new_volume "$img" 64M DEEPINDEX
    mount_volume "$img" "$mnt"
    (
        cd "$mnt"
        mkdir deep
        for i in $(seq 1 3000); do
            echo "$i" > "deep/un_nombre_de_archivo_bastante_largo_para_llenar_indices_$i.dat"
        done
    )
    umount_volume "$mnt"
}

build_large_clusters() { # image mountpoint [cluster size]
    local img="$1" mnt="$2" cluster="${3:-32768}"
    new_volume "$img" 64M "CLUSTER${cluster}" --cluster-size "$cluster"
    mount_volume "$img" "$mnt"
    (
        cd "$mnt"
        mkdir dir
        for i in $(seq 1 1000); do echo "$i" > "dir/archivo_con_nombre_largo_$i.txt"; done
        echo "small" > small.txt
        for i in $(seq 1 6); do head -c 70000 /dev/urandom >> a.bin; sync; head -c 70000 /dev/urandom >> b.bin; sync; done
        truncate -s 5M sparse.bin; echo "end" >> sparse.bin
    )
    umount_volume "$mnt"
}

# Bad clusters can't be made with mkntfs: they are written into the finished
# (unmounted) image. Only free clusters can be marked, so the files stay small.
build_bad_clusters() {
    local img="$1" mnt="$2"
    new_volume "$img" 32M BADCLUS
    mount_volume "$img" "$mnt"
    (
        cd "$mnt"
        echo "hola" > small.txt
        head -c 1000000 /dev/urandom > data.bin
        mkdir dir
        for i in $(seq 1 20); do echo "file $i" > "dir/file_$i.txt"; done
    )
    umount_volume "$mnt"
    BAD_RUNS="$(python3 "$SCRIPT_DIR/mark_bad_clusters.py" "$img" 2000 3070+4 6500+8 8190)"
}

# Overwrites a few bytes at fixed places (deterministic) inside MFT entries and
# index records of a copy of the "basic" image.
build_corrupt() {
    local img="$1" mnt="$2" base="$OUT_DIR/basic.img" offset
    [[ -f "$base" ]] || build_basic "$base" "$mnt"
    cp --sparse=always "$base" "$img"
    # Byte offsets of every MFT entry and INDX record in the image
    mapfile -t offsets < <(grep -obUaP 'FILE0|INDX' "$img" | cut -d: -f1)
    local garbage=(00 FF 7F 80 41 01 FE 10)
    local n=0
    for offset in "${offsets[@]}"; do
        n=$((n + 1))
        (( n % 3 == 0 )) || continue                     # One of every three structures
        local pos=$(( offset + (n * 37) % 1000 ))        # Somewhere inside the structure
        local byte=${garbage[$(( n % ${#garbage[@]} ))]}
        printf "\\x$byte\\x$byte\\x$byte\\x$byte" | dd of="$img" bs=1 seek="$pos" conv=notrunc status=none
    done
}

# Writes $img.manifest (tab separated) by mounting the finished image read-only.
write_manifest() { # image mountpoint
    local img="$1" mnt="$2" out="${1%.img}.manifest"
    ntfs-3g -o ro,streams_interface=windows "$img" "$mnt"
    {
        echo "# Expected values for $(basename "$img"), read back with $(ntfs-3g --version 2>&1 | head -1)"
        echo "# volume <key> <value> | name <entry> <parent entry> <name> | stream <entry> <stream> <size> <md5> <path>"
        echo "# bad <first cluster> <count> (runs of \$BadClus:\$Bad; none means no bad clusters)"
        printf 'volume\tlabel\t%s\n' "$VOLUME_LABEL"
        printf 'volume\tcluster_size\t%s\n' "$(stat -f -c %S "$mnt")"
        printf 'volume\ttotal_clusters\t%s\n' "$(stat -f -c %b "$mnt")"
        printf 'volume\tfree_clusters\t%s\n' "$(stat -f -c %f "$mnt")"
        (
            cd "$mnt"
            find . -mindepth 1 -print0 | while IFS= read -r -d '' path; do
                local entry parent
                entry="$(stat -c %i "$path")"
                parent="$(stat -c %i "$(dirname "$path")")"
                printf 'name\t%s\t%s\t%s\n' "$entry" "$parent" "$(basename "$path")"
                [[ -f "$path" ]] || continue
                # Unnamed $DATA plus every alternate data stream (NUL separated list)
                local streams=("") stream
                while IFS= read -r -d '' stream || [[ -n "$stream" ]]; do
                    streams+=("$stream")
                done < <(getfattr -h --only-values -n ntfs.streams.list "$path" 2>/dev/null)
                for stream in "${streams[@]}"; do
                    local target="$path${stream:+:$stream}"
                    printf 'stream\t%s\t%s\t%s\t%s\t%s\n' "$entry" "$stream" "$(stat -c %s "$target")" \
                        "$(md5sum < "$target" | cut -d' ' -f1)" "${path#./}"
                done
            done
        )
        [[ -z "${BAD_RUNS:-}" ]] || printf '%s\n' "$BAD_RUNS"
    } > "$out"
    umount "$mnt"
}

build_all() { # scenarios...
    local mnt
    mnt="$(mktemp -d)"
    for s in "$@"; do
        local img="$OUT_DIR/$s.img"
        BAD_RUNS=""
        echo ">> $s -> $img"
        case "$s" in
            basic) build_basic "$img" "$mnt" ;;
            fragmented) build_fragmented "$img" "$mnt" ;;
            deep-index) build_deep_index "$img" "$mnt" ;;
            large-clusters) build_large_clusters "$img" "$mnt" 32768 ;;
            cluster-64k) build_large_clusters "$img" "$mnt" 65536 ;;
            bad-clusters) build_bad_clusters "$img" "$mnt" ;;
            corrupt) build_corrupt "$img" "$mnt" ;;
        esac
        rm -f "${img%.img}.manifest"
        if [[ "$s" == corrupt ]]; then
            printf '# Corrupted on purpose: there are no right answers, only check that nothing crashes\nmode\twalk-only\n' \
                > "${img%.img}.manifest"
        else
            write_manifest "$img" "$mnt"
        fi
        fallocate --dig-holes "$img" 2>/dev/null || true   # Zero blocks take no disk space
        if [[ -n "${HOST_UID:-}" ]]; then chown "$HOST_UID:$HOST_GID" "$img" "${img%.img}.manifest" 2>/dev/null || true; fi
    done
    rmdir "$mnt"
}

# ---------------------------------------------------------------------------
# Entry point
# ---------------------------------------------------------------------------
if [[ "${INSIDE_CONTAINER:-}" == 1 ]]; then
    build_all "${SCENARIOS[@]}"
    exit 0
fi

if [[ "$MODE" == auto ]]; then
    if command -v docker >/dev/null 2>&1; then MODE=docker; else MODE=native; fi
fi

if [[ "$MODE" == docker ]]; then
    docker run --rm --privileged --device /dev/fuse \
        -e INSIDE_CONTAINER=1 -e HOST_UID="$(id -u)" -e HOST_GID="$(id -g)" \
        -v "$SCRIPT_DIR/make_test_images.sh:/make_test_images.sh:ro" \
        -v "$SCRIPT_DIR/mark_bad_clusters.py:/mark_bad_clusters.py:ro" \
        -v "$OUT_DIR:/out" \
        "$DOCKER_IMAGE" bash -c '
            set -e
            apt-get update -qq >/dev/null
            DEBIAN_FRONTEND=noninteractive apt-get install -y -qq ntfs-3g attr python3-minimal >/dev/null 2>&1
            bash /make_test_images.sh -o /out "$@"' _ "${SCENARIOS[@]}"
else
    [[ $EUID -eq 0 ]] || { echo "--native needs root (mounting with ntfs-3g). Try: sudo $0 --native ${SCENARIOS[*]}" >&2; exit 1; }
    for tool in mkntfs ntfs-3g setfattr python3; do
        command -v "$tool" >/dev/null || { echo "Missing $tool (packages: ntfs-3g, attr, python3)" >&2; exit 1; }
    done
    [[ -n "${SUDO_UID:-}" ]] && export HOST_UID="$SUDO_UID" HOST_GID="$SUDO_GID"
    build_all "${SCENARIOS[@]}"
fi

ls -lhs "$OUT_DIR"/*.img "$OUT_DIR"/*.manifest 2>/dev/null
