"""Convert a linked little-endian RV32I section to a Vivado BRAM image."""
from pathlib import Path
import struct
import sys

source, target = map(Path, sys.argv[1:])
data = source.read_bytes()
if len(data) > 16384 or len(data) % 4:
    raise ValueError(f"{source} must be word-aligned and fit in a 16 KiB bank")
words = struct.iter_unpack("<I", data.ljust(16384, b"\0"))
target.write_text("".join(f"{word:08x}\n" for (word,) in words), encoding="ascii")
