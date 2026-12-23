#!/usr/bin/env python3
"""Real ELF .text + reserved BSS budget gate for OVL22 modular bridge (strictly < 600 KiB)."""
import struct
import sys
from pathlib import Path

elf = Path(sys.argv[1])
out = Path(sys.argv[2])
bss = int(sys.argv[3], 0) if len(sys.argv) > 3 else 491520
LIMIT = 614400  # 600 KiB

data = elf.read_bytes()
if data[:7] != b"\x7fELF\x01\x01\x01" or data[18:20] != struct.pack("<H", 40):
    raise SystemExit("unexpected ELF format")
e_shoff = struct.unpack_from("<I", data, 32)[0]
e_shentsize, e_shnum, e_shstrndx = struct.unpack_from("<HHH", data, 46)
sh = [struct.unpack_from("<10I", data, e_shoff + i * e_shentsize) for i in range(e_shnum)]
ns = sh[e_shstrndx]
names = data[ns[4]:ns[4] + ns[5]]
text_size = None
for sec in sh:
    name = names[sec[0]:names.index(0, sec[0])].decode("ascii", "replace")
    if name == ".text":
        text_size = int(sec[5])
        break
if text_size is None:
    raise SystemExit("ELF missing .text")
total = text_size + bss
print(f"ELF text={text_size} BSS={bss} code+BSS={total} limit={LIMIT} strict_lt={total < LIMIT}")
if total >= LIMIT:
    raise SystemExit(2)
out.write_text(
    f"ELF_text_bytes={text_size}\nBSS_reservation={bss}\ncode_plus_BSS={total}\nmax_exclusive={LIMIT}\nstrict_lt={total < LIMIT}\n",
    encoding="utf-8", newline="\n")
