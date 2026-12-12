#!/usr/bin/env bash
# Checks the parser (through build/ntfs_inspect) on test images.
#
#   tests/check_image.sh [--no-tsk] [--inspect PATH] IMAGE...
#
# For every image:
#   walk      Runs every view-model call the GUI makes on every entry, attribute,
#             index and cluster page (ntfs_inspect walk). Fails on a crash or a
#             non-zero exit. With a -DNTFS_SANITIZE=ON build it also catches
#             memory errors. It is the only check for images whose manifest
#             says "mode walk-only" (corrupt.img).
#   manifest  If IMAGE's .manifest exists (written by make_test_images.sh from
#             what ntfs-3g reports): volume label and cluster counts, the name of
#             every entry, the inode set of every directory B-tree ($I30), the
#             size + MD5 of every data stream, alternate streams included, and the
#             bad cluster runs (none, unless the manifest lists some).
#   tsk       If The Sleuth Kit is installed (and not --no-tsk): the same kind of
#             checks against fsstat, blkls, fls, icat and istat (the runlist of
#             $BadClus:$Bad), which also cover the metadata files ($MFT,
#             $Secure:$SDS, $UpCase...) ntfs-3g hides.
#
# Exit status is 0 only if every check passed.
set -uo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
INSPECT="${NTFS_INSPECT:-$SCRIPT_DIR/../build/ntfs_inspect}"
USE_TSK=auto
JOBS="$(nproc 2>/dev/null || echo 4)"
IMAGES=()

while [[ $# -gt 0 ]]; do
    case "$1" in
        --no-tsk) USE_TSK=no ;;
        --inspect) INSPECT="$2"; shift ;;
        -h|--help) sed -n '2,/^set -uo/p' "$0" | sed '$d; s/^# \{0,1\}//'; exit 0 ;;
        *) IMAGES+=("$1") ;;
    esac
    shift
done
[[ ${#IMAGES[@]} -gt 0 ]] || { echo "Usage: $0 [--no-tsk] [--inspect PATH] IMAGE..." >&2; exit 1; }
[[ -x "$INSPECT" ]] || { echo "ntfs_inspect not found at $INSPECT (build it with: make build)" >&2; exit 1; }
if [[ "$USE_TSK" == auto ]]; then
    if command -v fls >/dev/null && command -v icat >/dev/null; then USE_TSK=yes; else USE_TSK=no; fi
fi

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
FAILED=0

pass() { printf '  \e[32mPASS\e[0m %-9s %s\n' "$1" "$2"; }
fail() { printf '  \e[31mFAIL\e[0m %-9s %s\n' "$1" "$2"; FAILED=1; }
skip() { printf '  \e[33mSKIP\e[0m %-9s %s\n' "$1" "$2"; }
details() { sed 's/^/         /' | head -n 15; }   # First lines of a mismatch list

# Compares the "<entry>\t<stream>\t<expected md5>" lines of $1 with `ntfs_inspect cat`,
# in parallel. Prints the lines that differ.
compare_streams() {
    export INSPECT IMG
    # shellcheck disable=SC2016
    tr '\n' '\0' < "$1" | xargs -0 -r -P "$JOBS" -n 1 bash -c '
        tab=$'"'\t'"' rest="${1#*$tab}"
        entry="${1%%$tab*}" stream="${rest%%$tab*}" expected="${rest#*$tab}"
        got="$("$INSPECT" "$IMG" cat "$entry" 128 "$stream" 2>/dev/null | md5sum | cut -d" " -f1)"
        [[ "$got" == "$expected" ]] || printf "%s:%s expected %s got %s\n" "$entry" "$stream" "$expected" "$got"
    ' _
}

# Compares the inode set of every directory listed in $1 ("<dir>\t<child>") with
# the entries of its $I30 B-tree. ntfs-3g and fls leave out "." and (outside of
# fls) the metadata files of the root, so those may only appear on our side.
compare_indexes() {
    local dir
    for dir in $(cut -f1 "$1" | sort -un); do
        awk -F'\t' -v d="$dir" '$1 == d { print $2 }' "$1" | sort -u > "$TMP/expected"
        "$INSPECT" "$IMG" index "$dir" '$I30' 2>/dev/null | cut -f1 | grep -E '^[0-9]+$' | sort -u > "$TMP/ours"
        local missing extra
        missing="$(comm -23 "$TMP/expected" "$TMP/ours" | tr '\n' ' ')"
        extra="$(comm -13 "$TMP/expected" "$TMP/ours" | awk -v d="$dir" '$1 != d && !(d == 5 && $1 < 16)' | tr '\n' ' ')"
        [[ -z "$missing$extra" ]] || echo "directory $dir: missing [${missing% }] unexpected [${extra% }]"
    done
}

# Checks that ours ("<entry>\t<name>") gives each entry of $1 ("<entry>\t<name>",
# one line per hard link) one of its names. With $2 = tsk, control characters in
# our names are shown as '^', like fls does.
compare_names() {
    awk -F'\t' -v tsk="${2:-}" '
        NR == FNR { names[$1] = names[$1] "\t" $2 "\t"; next }
        { if (tsk == "tsk") gsub(/[\001-\037]/, "^", $2); ours[$1] = $2; have[$1] = 1 }
        END {
            for (e in names) {
                if (!(e in have)) { print "entry " e ": not listed"; continue }
                if (index(names[e], "\t" ours[e] "\t") == 0) {
                    n = names[e]; gsub(/\t+/, " | ", n)
                    print "entry " e ": got \"" ours[e] "\" expected one of" n
                }
            }
        }' "$1" "$TMP/list"
}

check_volume() { # source expected_label expected_cluster expected_total expected_free
    local label cluster total free problems=""
    label="$(sed -n 's/^Volume name: *//p' "$TMP/info")"
    cluster="$(sed -n 's/^Cluster size: *//p' "$TMP/info")"
    total="$(sed -n 's/^Total clusters: *//p' "$TMP/info")"
    free="$(sed -n 's/^Free clusters: *//p' "$TMP/info")"
    [[ -z "$2" || "$label" == "$2" ]] || problems+="label '$label'≠'$2' "
    [[ "$cluster" == "$3" ]] || problems+="cluster size $cluster≠$3 "
    [[ "$total" == "$4" ]] || problems+="total clusters $total≠$4 "
    [[ "$free" == "$5" ]] || problems+="free clusters $free≠$5 "
    if [[ -z "$problems" ]]; then
        pass volume "($1) cluster $cluster, $total clusters, $free free"
    else
        fail volume "($1) $problems"
    fi
}

report() { # check description mismatch-file
    if [[ -s "$3" ]]; then
        fail "$1" "$2: $(wc -l < "$3") mismatches"
        details < "$3"
    else
        pass "$1" "$2"
    fi
}

# Bad cluster runs: expected "<first>\t<count>" lines in $1 against `ntfs_inspect bad`
# (in $TMP/bad_ours). Adjacent runs are merged on both sides before comparing.
merge_runs() { sort -n -k1,1 | awk -F'\t' '
    NF == 2 { if (n && $1 == s + c) { c += $2 } else { if (n) print s "\t" c; s = $1; c = $2; n = 1 } }
    END { if (n) print s "\t" c }'; }
compare_bad() { # expected-file source
    merge_runs < "$1" > "$TMP/bad_expected"
    local clusters runs
    clusters="$(awk -F'\t' '{ n += $2 } END { print n + 0 }' "$TMP/bad_expected")"
    runs="$(wc -l < "$TMP/bad_expected")"
    { comm -23 <(sort "$TMP/bad_expected") <(sort "$TMP/bad_ours") | sed 's/\t/+/; s/^/missing run /'
      comm -13 <(sort "$TMP/bad_expected") <(sort "$TMP/bad_ours") | sed 's/\t/+/; s/^/unexpected run /'
    } > "$TMP/bad"
    report bad "$clusters bad clusters in $runs runs ($2)" "$TMP/bad"
}

check_manifest() {
    local manifest="$1"
    check_volume ntfs-3g \
        "$(awk -F'\t' '$1 == "volume" && $2 == "label" { print $3 }' "$manifest")" \
        "$(awk -F'\t' '$1 == "volume" && $2 == "cluster_size" { print $3 }' "$manifest")" \
        "$(awk -F'\t' '$1 == "volume" && $2 == "total_clusters" { print $3 }' "$manifest")" \
        "$(awk -F'\t' '$1 == "volume" && $2 == "free_clusters" { print $3 }' "$manifest")"

    awk -F'\t' '$1 == "name" { print $2 "\t" $4 }' "$manifest" > "$TMP/names"
    compare_names "$TMP/names" > "$TMP/bad"
    report names "$(cut -f1 "$TMP/names" | sort -u | wc -l) entries (ntfs-3g)" "$TMP/bad"

    awk -F'\t' '$1 == "name" { print $3 "\t" $2 }' "$manifest" > "$TMP/dirs"
    compare_indexes "$TMP/dirs" > "$TMP/bad"
    report indexes "$(cut -f1 "$TMP/dirs" | sort -u | wc -l) directories (ntfs-3g)" "$TMP/bad"

    awk -F'\t' '$1 == "stream" { print $2 "\t" $3 "\t" $5 }' "$manifest" | sort -u > "$TMP/streams"
    compare_streams "$TMP/streams" > "$TMP/bad"
    report streams "$(wc -l < "$TMP/streams") data streams, size+MD5 (ntfs-3g)" "$TMP/bad"

    awk -F'\t' '$1 == "bad" { print $2 "\t" $3 }' "$manifest" > "$TMP/bad_manifest"
    compare_bad "$TMP/bad_manifest" manifest
}

check_tsk() {
    local cluster
    fsstat "$IMG" > "$TMP/fsstat" 2>&1
    cluster="$(sed -n 's/^Cluster Size: *//p' "$TMP/fsstat")"
    if [[ "$cluster" == 0 || -z "$cluster" ]]; then
        # TSK 4.x reads the sectors-per-cluster byte as signed: 0x80 (64 KiB clusters) gives 0
        skip tsk "The Sleuth Kit can't read this volume (it reports a cluster size of '${cluster}')"
        return
    fi
    check_volume tsk \
        "$(sed -n 's/^Volume Name: *//p' "$TMP/fsstat")" "$cluster" \
        "$(sed -n 's/^Total Cluster Range: 0 - //p' "$TMP/fsstat" | awk '{ print $1 + 1 }')" \
        "$(blkls -A -l "$IMG" | grep -c '|f$')"

    # Allocated names: "<type> <entry>-<type>-<id>:\t<path>[:<stream>]"
    fls -r -p "$IMG" > "$TMP/fls" 2>/dev/null
    awk -F'\t' '$1 !~ /\*/ { split($1, m, " "); split(m[2], id, "-"); n = split($2, p, "/");
                 sub(/:.*/, "", p[n]); if (id[1] ~ /^[0-9]+$/) print id[1] "\t" p[n] }' "$TMP/fls" > "$TMP/names"
    # Entries TSK made up (orphan files directory) are past the end of the MFT
    awk -F'\t' -v max="$(sed -n 's/^MFT entries: *//p' "$TMP/info")" '$1 < max' "$TMP/names" > "$TMP/names2"
    compare_names "$TMP/names2" tsk > "$TMP/bad"
    report names "$(cut -f1 "$TMP/names2" | sort -u | wc -l) entries (fls)" "$TMP/bad"

    # Directory B-trees: fls -u on every allocated directory
    : > "$TMP/dirs"
    local dir
    for dir in $(awk -F'\t' '$1 ~ /^d\/d [0-9]+-144-/ { split($1, m, " "); split(m[2], id, "-"); print id[1] }' "$TMP/fls" | sort -un) 5; do
        fls -u "$IMG" "$dir" 2>/dev/null | awk -F'\t' -v d="$dir" '{ split($1, m, " "); split(m[2], id, "-"); if (id[1] ~ /^[0-9]+$/) print d "\t" id[1] }'
    done | awk -F'\t' -v max="$(sed -n 's/^MFT entries: *//p' "$TMP/info")" '$2 < max' | sort -u > "$TMP/dirs"
    compare_indexes "$TMP/dirs" > "$TMP/bad"
    report indexes "$(cut -f1 "$TMP/dirs" | sort -u | wc -l) directories (fls -u)" "$TMP/bad"

    # Every allocated $DATA stream, metadata files included, against icat.
    # $BadClus:$Bad is left out: it is a sparse stream as large as the volume, and
    # icat prints nothing for it while the parser returns all of it (zeros).
    awk -F'\t' '$1 ~ /^r\/r [0-9]+-128-/ { split($1, m, " "); sub(/:$/, "", m[2]); n = split($2, p, "/");
                 s = index(p[n], ":") ? substr(p[n], index(p[n], ":") + 1) : "";
                 if (!(m[2] ~ /^8-/ && s == "$Bad")) print m[2] "\t" s }' "$TMP/fls" \
        | sort -u > "$TMP/tsk_streams"
    export IMG
    # shellcheck disable=SC2016
    tr '\n' '\0' < "$TMP/tsk_streams" | xargs -0 -r -P "$JOBS" -n 1 bash -c '
        tab=$'"'\t'"' id="${1%%$'"'\t'"'*}" stream="${1#*$'"'\t'"'}"
        printf "%s\t%s\t%s\n" "${id%%-*}" "$stream" "$(icat "$IMG" "$id" 2>/dev/null | md5sum | cut -d" " -f1)"
    ' _ > "$TMP/streams"
    compare_streams "$TMP/streams" > "$TMP/bad"
    report streams "$(wc -l < "$TMP/streams") data streams (icat)" "$TMP/bad"

    # Real runs of $BadClus:$Bad as TSK decodes them ("Starting address: 3070, length: 4")
    istat -r "$IMG" 8 2>/dev/null | awk '
        /^Type: / { in_bad = ($0 ~ /Name: \$Bad /); next }
        in_bad && /Starting address: [0-9]/ { gsub(/[:,]/, " "); print $3 "\t" $5 }' > "$TMP/bad_tsk"
    compare_bad "$TMP/bad_tsk" "istat"
}

for IMG in "${IMAGES[@]}"; do
    echo "== $IMG"
    if [[ ! -f "$IMG" ]]; then fail image "not found"; continue; fi

    "$INSPECT" "$IMG" walk > "$TMP/walk" 2> "$TMP/walk.err"
    status=$?
    if [[ $status -eq 0 ]] && ! grep -q "ERROR: AddressSanitizer\|runtime error:" "$TMP/walk.err"; then
        pass walk "$(sed 's/^walk: //' "$TMP/walk")"
    else
        fail walk "exit status $status"
        grep -m 5 "ERROR\|runtime error\|^Error" "$TMP/walk.err" | details
    fi

    manifest="${IMG%.img}.manifest"
    if [[ -f "$manifest" ]] && grep -qP '^mode\twalk-only' "$manifest"; then
        skip compare "corrupted on purpose: only walked"
        continue
    fi
    "$INSPECT" "$IMG" info > "$TMP/info" 2>/dev/null || { fail info "the parser rejected the image"; continue; }
    "$INSPECT" "$IMG" list 0 100000000 > "$TMP/list" 2>/dev/null
    "$INSPECT" "$IMG" bad 2>/dev/null | merge_runs > "$TMP/bad_ours"
    if [[ -f "$manifest" ]]; then check_manifest "$manifest"; else skip manifest "no $(basename "$manifest")"; fi
    if [[ "$USE_TSK" == yes ]]; then check_tsk; else skip tsk "The Sleuth Kit not installed or --no-tsk"; fi
done

if [[ $FAILED -eq 0 ]]; then echo "All checks passed"; else echo "Some checks FAILED"; fi
exit $FAILED
