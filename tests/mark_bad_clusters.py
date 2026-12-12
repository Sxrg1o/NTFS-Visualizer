#!/usr/bin/env python3
"""Marks clusters of an NTFS image as bad, the way chkdsk records them.

    tests/mark_bad_clusters.py IMAGE RANGE...       RANGE = LCN or LCN+COUNT

This script does both:

  * rewrites the runlist of $BadClus:$Bad with the new runs (merged with the ones
    already there), resizing the attribute record inside entry 8;
  * sets the clusters' bits in $Bitmap;
  * re-applies the update sequence (fixups) of entry 8.

Only free clusters are accepted: a cluster that belongs to a file would leave the
volume inconsistent. The image must not be mounted. Prints the resulting bad runs
as "bad LCN COUNT" lines.
"""

import struct
import sys

END_OF_ATTRS = 0xFFFFFFFF
ATTR_DATA = 0x80
ENTRY_BITMAP = 6
ENTRY_BADCLUS = 8


def fail(message):
    sys.exit(f"mark_bad_clusters: {message}")


class Volume:
    def __init__(self, path):
        self.file = open(path, "r+b")
        boot = self.read(0, 512)
        if boot[3:11] != b"NTFS    " or boot[510:512] != b"\x55\xaa":
            fail("not an NTFS boot sector")
        bytes_per_sector = struct.unpack_from("<H", boot, 0x0B)[0]
        spc = boot[0x0D]
        sectors_per_cluster = spc if spc <= 0x80 else 1 << (256 - spc)
        self.cluster_size = bytes_per_sector * sectors_per_cluster
        self.total_clusters = struct.unpack_from("<Q", boot, 0x28)[0] // sectors_per_cluster
        self.mft_offset = struct.unpack_from("<Q", boot, 0x30)[0] * self.cluster_size
        raw = struct.unpack_from("<b", boot, 0x40)[0]
        self.entry_size = 1 << -raw if raw < 0 else raw * self.cluster_size

    def read(self, offset, size):
        self.file.seek(offset)
        data = self.file.read(size)
        if len(data) != size:
            fail(f"short read at offset {offset}")
        return data

    def write(self, offset, data):
        self.file.seek(offset)
        self.file.write(data)

    def entry_offset(self, number):
        return self.mft_offset + number * self.entry_size

    def read_entry(self, number):
        record = bytearray(self.read(self.entry_offset(number), self.entry_size))
        if record[0:4] != b"FILE":
            fail(f"MFT entry {number} has no FILE signature")
        usa_offset, usa_count = struct.unpack_from("<HH", record, 4)
        stride = len(record) // (usa_count - 1)
        usn = record[usa_offset:usa_offset + 2]
        for i in range(1, usa_count):
            end = i * stride - 2
            if record[end:end + 2] != usn:
                fail(f"MFT entry {number}: fixup mismatch in sector {i}")
            record[end:end + 2] = record[usa_offset + 2 * i:usa_offset + 2 * i + 2]
        return record

    def write_entry(self, number, record):
        record = bytearray(record)
        usa_offset, usa_count = struct.unpack_from("<HH", record, 4)
        stride = len(record) // (usa_count - 1)
        usn = record[usa_offset:usa_offset + 2]
        for i in range(1, usa_count):
            end = i * stride - 2
            record[usa_offset + 2 * i:usa_offset + 2 * i + 2] = record[end:end + 2]
            record[end:end + 2] = usn
        self.write(self.entry_offset(number), bytes(record))


def attributes(record):
    """Yields (offset, type, length, name, non_resident) for every attribute record."""
    offset = struct.unpack_from("<H", record, 0x14)[0]
    used = struct.unpack_from("<I", record, 0x18)[0]
    while offset + 4 <= used:
        attr_type = struct.unpack_from("<I", record, offset)[0]
        if attr_type == END_OF_ATTRS:
            return
        length = struct.unpack_from("<I", record, offset + 4)[0]
        if length < 24 or offset + length > used:
            fail(f"malformed attribute at offset {offset}")
        name_length, name_offset = record[offset + 9], struct.unpack_from("<H", record, offset + 10)[0]
        name = record[offset + name_offset:offset + name_offset + 2 * name_length].decode("utf-16-le")
        yield offset, attr_type, length, name, record[offset + 8] != 0
        offset += length


def find_attribute(record, attr_type, name):
    for found in attributes(record):
        if found[1] == attr_type and found[3] == name:
            return found
    fail(f"attribute 0x{attr_type:X} '{name}' not found")


def decode_runlist(data):
    """Returns [(vcn, length, lcn or None for sparse)]."""
    runs, pos, vcn, lcn = [], 0, 0, 0
    while pos < len(data) and data[pos] != 0:
        header = data[pos]
        length_size, offset_size = header & 0x0F, header >> 4
        pos += 1
        length = int.from_bytes(data[pos:pos + length_size], "little", signed=True)
        pos += length_size
        if offset_size:
            lcn += int.from_bytes(data[pos:pos + offset_size], "little", signed=True)
            runs.append((vcn, length, lcn))
        else:
            runs.append((vcn, length, None))
        pos += offset_size
        vcn += length
    return runs


def signed_bytes(value):
    size = 1
    while not -(1 << (8 * size - 1)) <= value < (1 << (8 * size - 1)):
        size += 1
    return value.to_bytes(size, "little", signed=True)


def encode_bad_runlist(bad_ranges, total_vcns):
    """Runlist of a $Bad stream: sparse gaps around runs whose LCN equals their VCN."""
    out, vcn, previous_lcn = bytearray(), 0, 0
    for start, count in bad_ranges:
        if start > vcn:
            length = signed_bytes(start - vcn)
            out += bytes([len(length)]) + length
        length, delta = signed_bytes(count), signed_bytes(start - previous_lcn)
        out += bytes([len(delta) << 4 | len(length)]) + length + delta
        previous_lcn, vcn = start, start + count
    if vcn < total_vcns:
        length = signed_bytes(total_vcns - vcn)
        out += bytes([len(length)]) + length
    return bytes(out + b"\x00")


def merge(ranges):
    merged = []
    for start, count in sorted(ranges):
        if merged and start <= merged[-1][0] + merged[-1][1]:
            last_start, last_count = merged[-1]
            merged[-1] = (last_start, max(last_start + last_count, start + count) - last_start)
        else:
            merged.append((start, count))
    return merged


def parse_range(text):
    start, _, count = text.partition("+")
    return int(start), int(count or 1)


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    volume = Volume(sys.argv[1])
    wanted = merge(parse_range(arg) for arg in sys.argv[2:])
    for start, count in wanted:
        if count < 1 or start + count > volume.total_clusters:
            fail(f"clusters {start}+{count} are outside the volume ({volume.total_clusters} clusters)")

    bitmap_entry = volume.read_entry(ENTRY_BITMAP)
    offset, _, _, _, non_resident = find_attribute(bitmap_entry, ATTR_DATA, "")
    if not non_resident:
        fail("$Bitmap:$DATA is resident")
    runlist_offset = struct.unpack_from("<H", bitmap_entry, offset + 0x20)[0]
    bitmap_runs = decode_runlist(bitmap_entry[offset + runlist_offset:])

    def bitmap_byte_offset(index):
        vcn, within = divmod(index, volume.cluster_size)
        for run_vcn, length, lcn in bitmap_runs:
            if run_vcn <= vcn < run_vcn + length and lcn is not None:
                return (lcn + vcn - run_vcn) * volume.cluster_size + within
        fail(f"$Bitmap byte {index} is not mapped")

    bad_entry = volume.read_entry(ENTRY_BADCLUS)
    attr_offset, _, attr_length, _, non_resident = find_attribute(bad_entry, ATTR_DATA, "$Bad")
    if not non_resident:
        fail("$BadClus:$Bad is resident")
    runlist_offset = struct.unpack_from("<H", bad_entry, attr_offset + 0x20)[0]
    vcn_start, vcn_end = struct.unpack_from("<QQ", bad_entry, attr_offset + 0x10)
    if vcn_start != 0:
        fail("$BadClus:$Bad is split across several MFT entries (not supported)")
    old_runs = decode_runlist(bad_entry[attr_offset + runlist_offset:attr_offset + attr_length])
    existing = [(vcn, length) for vcn, length, lcn in old_runs if lcn is not None]
    if any(vcn != lcn for vcn, _, lcn in old_runs if lcn is not None):
        fail("$BadClus:$Bad has a run whose LCN is not its VCN")

    already_bad = {c for start, count in existing for c in range(start, start + count)}
    for start, count in wanted:
        for cluster in range(start, start + count):
            if cluster in already_bad:
                continue
            byte = volume.read(bitmap_byte_offset(cluster // 8), 1)[0]
            if byte >> (cluster % 8) & 1:
                fail(f"cluster {cluster} is in use: only free clusters can be marked as bad")

    bad_ranges = merge(existing + wanted)
    runlist = encode_bad_runlist(bad_ranges, vcn_end + 1)
    new_attr = bytearray(bad_entry[attr_offset:attr_offset + runlist_offset]) + runlist
    new_attr += b"\x00" * (-len(new_attr) % 8)
    struct.pack_into("<I", new_attr, 4, len(new_attr))

    used, allocated = struct.unpack_from("<II", bad_entry, 0x18)
    new_used = used - attr_length + len(new_attr)
    if new_used > allocated:
        fail(f"the new runlist does not fit in MFT entry {ENTRY_BADCLUS} ({new_used} > {allocated} bytes)")
    tail = bad_entry[attr_offset + attr_length:used]
    bad_entry = bad_entry[:attr_offset] + new_attr + tail
    bad_entry += b"\x00" * (volume.entry_size - len(bad_entry))
    struct.pack_into("<I", bad_entry, 0x18, new_used)

    for start, count in wanted:
        for cluster in range(start, start + count):
            where = bitmap_byte_offset(cluster // 8)
            byte = volume.read(where, 1)[0] | 1 << (cluster % 8)
            volume.write(where, bytes([byte]))
    volume.write_entry(ENTRY_BADCLUS, bad_entry)
    volume.file.close()

    for start, count in bad_ranges:
        print(f"bad\t{start}\t{count}")


if __name__ == "__main__":
    main()
