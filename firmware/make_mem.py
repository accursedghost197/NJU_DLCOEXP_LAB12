"""Convert a linked little-endian RV32I section to a Vivado BRAM image."""
from pathlib import Path
import struct
import sys

source, target = map(Path, sys.argv[1:])
data = source.read_bytes()
capacity = 131072 if target.name == "audio_data.mem" else 65536
if len(data) > capacity or len(data) % 4:
    raise ValueError(f"{source} must be word-aligned and fit in the target bank")
words = struct.iter_unpack("<I", data.ljust(capacity, b"\0"))
target.write_text("".join(f"{word:08x}\n" for (word,) in words), encoding="ascii")
