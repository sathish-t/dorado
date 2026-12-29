"""Validate both --emit-current files against POD5 samples and unaligned SAM records.

Usage: python validate_current.py POD5_DIR CALLS.sam EXPORT_PREFIX
EXPORT_PREFIX names EXPORT_PREFIX.samples.bin and EXPORT_PREFIX.reads.bin.
Generate CALLS.sam with --emit-sam --emit-moves so it includes the model's move table.
"""

import math
import struct
import sys
import uuid
from pathlib import Path

import numpy as np
import pod5

pod5_dir, sam_path, export_prefix = sys.argv[1:]
pod5_dir, sam_path = Path(pod5_dir), Path(sam_path)
index_record = struct.Struct("<16sQI4f8sQ16s")
signals = {}
for path in pod5_dir.glob("*.pod5"):
    with pod5.Reader(path) as reader:
        for read in reader.reads():
            signals[str(read.read_id)] = read.signal, read.calibration

calls = {}
with open(sam_path) as sam:
    for line in sam:
        if line.startswith("@"):
            continue
        fields = line.rstrip().split("\t")
        tags = {tag[:2]: tag[5:] for tag in fields[11:]}
        sequence = fields[9]
        # Compare RNA in acquisition order, just like the SAM move table.
        if "rna004" in tags["RG"]:
            sequence = sequence[::-1]
        calls[uuid.UUID(fields[0])] = sequence, tags

assert calls
with (
    open(f"{export_prefix}.samples.bin", "rb") as samples,
    open(f"{export_prefix}.reads.bin", "rb") as index,
):
    blocks = []
    for read_id, (sequence, tags) in sorted(calls.items()):
        record = index.read(index_record.size)
        (
            uuid_bytes,
            byte_offset,
            sample_count,
            sm,
            sd,
            offset,
            scale,
            sv,
            pod5_sample_offset,
            pod5_uuid_bytes,
        ) = index_record.unpack(record)
        assert int.from_bytes(uuid_bytes, "little") == read_id.int
        assert sample_count == int(tags["ns"]) - int(tags["ts"])
        assert sv.rstrip(b"\0").decode() == tags["sv"]
        assert math.isclose(sm, float(tags["sm"]), rel_tol=1e-5)
        assert math.isclose(sd, float(tags["sd"]), rel_tol=1e-5)

        # Split reads identify their POD5 parent with pi. sp is the split position
        # in that parent and ts counts samples trimmed from the start of the subread.
        expected_parent = tags.get("pi", str(read_id))
        expected_first_sample = int(tags.get("sp", 0)) + int(tags["ts"])
        pod5_read_id = str(uuid.UUID(int=int.from_bytes(pod5_uuid_bytes, "little")))
        assert pod5_read_id == expected_parent
        assert pod5_sample_offset == expected_first_sample

        adc, calibration = signals[pod5_read_id]
        assert (offset, scale) == (calibration.offset, calibration.scale)
        samples.seek(byte_offset)
        np.testing.assert_array_equal(
            np.fromfile(samples, "<i2", sample_count),
            adc[pod5_sample_offset : pod5_sample_offset + sample_count],
        )

        packed_codes = np.fromfile(samples, "u1", (3 * sample_count + 7) // 8)
        blocks.append((byte_offset, samples.tell()))
        bits = np.unpackbits(packed_codes, bitorder="little")
        assert not bits[3 * sample_count :].any()
        codes = bits[: 3 * sample_count].reshape(sample_count, 3) @ [1, 2, 4]
        stride, *moves = map(int, tags["mv"].split(",")[1:])
        base_starts = np.flatnonzero(moves) * stride
        assert len(base_starts) == len(sequence)
        np.testing.assert_array_equal(np.flatnonzero(codes & 4), base_starts)
        # Each sample belongs to the most recent start, or the first base before any move.
        base_indices = np.cumsum(codes >> 2) - 1
        bases = np.array(["ACGT".index(base) for base in sequence])
        np.testing.assert_array_equal(codes & 3, bases[np.maximum(base_indices, 0)])

    # In file order the blocks must cover the samples file without gaps or overlaps.
    expected_offset = 0
    for block_start, block_end in sorted(blocks):
        assert block_start == expected_offset
        expected_offset = block_end
    assert samples.seek(0, 2) == expected_offset and not index.read(1)
