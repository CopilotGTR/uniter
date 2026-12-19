#!/usr/bin/env python3
"""
Build a standards-compliant ISO-9660 + El Torito bootable CD/DVD image
using 1.44 MiB floppy emulation (ECMA-119 + El Torito Specification 1.0).
No external xorriso / grub-mkrescue dependency required.
"""

import struct
import sys
from pathlib import Path

SECTOR = 2048
FLOPPY_SIZE = 1440 * 1024  # 1,474,560 bytes (720 ISO sectors)
FLOPPY_ISO_SECTORS = FLOPPY_SIZE // SECTOR


def both_u16(val: int) -> bytes:
    return struct.pack("<H", val) + struct.pack(">H", val)


def both_u32(val: int) -> bytes:
    return struct.pack("<I", val) + struct.pack(">I", val)


def iso_str_d(text: str, length: int) -> bytes:
    return text.upper().encode("ascii", "replace").ljust(length, b" ")[:length]


def iso_str_a(text: str, length: int) -> bytes:
    return text.encode("ascii", "replace").ljust(length, b" ")[:length]


def dir_record(lba: int, size: int, name: bytes, is_dir: bool) -> bytes:
    name_len = len(name)
    rec_len = 33 + name_len
    if rec_len % 2 == 1:
        rec_len += 1
    flags = 0x02 if is_dir else 0x00
    date = bytes([126, 12, 19, 12, 0, 0, 0])  # 2026-12-19 12:00:00 UTC
    rec = bytearray(rec_len)
    rec[0] = rec_len
    rec[1] = 0
    rec[2:10] = both_u32(lba)
    rec[10:18] = both_u32(size)
    rec[18:25] = date
    rec[25] = flags
    rec[26] = 0
    rec[27] = 0
    rec[28:32] = both_u16(1)
    rec[32] = name_len
    rec[33:33 + name_len] = name
    return bytes(rec)


def build_iso(img_path: Path, iso_path: Path) -> None:
    floppy = img_path.read_bytes()
    if len(floppy) > FLOPPY_SIZE:
        raise ValueError(f"Floppy image too large: {len(floppy)} > {FLOPPY_SIZE}")
    floppy = floppy.ljust(FLOPPY_SIZE, b"\x00")

    # Layout (in 2048-byte sectors):
    # 0..15  : System Area (zeroed)
    # 16     : Primary Volume Descriptor (PVD)
    # 17     : El Torito Boot Record Volume Descriptor
    # 18     : Volume Descriptor Set Terminator
    # 19     : Boot Catalog (1 sector)
    # 20     : Path Table (LSB)
    # 21     : Path Table (MSB)
    # 22     : Root Directory
    # 23..742: UNITER.IMG (1.44 MiB floppy image = 720 sectors)
    boot_catalog_lba = 19
    pt_l_lba = 20
    pt_m_lba = 21
    root_dir_lba = 22
    boot_img_lba = 23
    total_sectors = boot_img_lba + FLOPPY_ISO_SECTORS

    # Root directory contents
    root_entries = (
        dir_record(root_dir_lba, SECTOR, b"\x00", True)
        + dir_record(root_dir_lba, SECTOR, b"\x01", True)
        + dir_record(boot_img_lba, FLOPPY_SIZE, b"UNITER.IMG;1", False)
    )
    root_dir_sector = root_entries.ljust(SECTOR, b"\x00")

    # Path tables (root only)
    pt_l = struct.pack("<BBIH", 1, 0, root_dir_lba, 1) + b"\x00\x00"
    pt_m = struct.pack(">BBIH", 1, 0, root_dir_lba, 1) + b"\x00\x00"

    # Primary Volume Descriptor (sector 16)
    pvd = bytearray(SECTOR)
    pvd[0] = 1
    pvd[1:6] = b"CD001"
    pvd[6] = 1
    pvd[8:40] = iso_str_a("UNITER_OS", 32)
    pvd[40:72] = iso_str_d("UNITER_OS", 32)
    pvd[80:88] = both_u32(total_sectors)
    pvd[120:124] = both_u16(1)
    pvd[124:128] = both_u16(1)
    pvd[128:132] = both_u16(SECTOR)
    pvd[132:140] = both_u32(len(pt_l))
    struct.pack_into("<I", pvd, 140, pt_l_lba)
    struct.pack_into(">I", pvd, 148, pt_m_lba)
    root_rec = dir_record(root_dir_lba, SECTOR, b"\x00", True)
    pvd[156:156 + len(root_rec)] = root_rec
    pvd[190:318] = iso_str_a("UNITER OS", 128)
    pvd[318:446] = iso_str_a("UNITER PROJECT", 128)
    pvd[446:574] = iso_str_a("UNITER_OS 0.2", 128)
    pvd[574:702] = iso_str_a("UNITER_OS", 128)
    date_ascii = b"2026121912000000\x00"
    pvd[813:830] = date_ascii
    pvd[830:847] = date_ascii
    pvd[847:864] = b"0000000000000000\x00"
    pvd[864:881] = b"0000000000000000\x00"
    pvd[881] = 1

    # El Torito Boot Record Volume Descriptor (sector 17)
    brvd = bytearray(SECTOR)
    brvd[0] = 0
    brvd[1:6] = b"CD001"
    brvd[6] = 1
    brvd[7:39] = b"EL TORITO SPECIFICATION".ljust(32, b"\x00")
    struct.pack_into("<I", brvd, 71, boot_catalog_lba)

    # Volume Descriptor Set Terminator (sector 18)
    term = bytearray(SECTOR)
    term[0] = 255
    term[1:6] = b"CD001"
    term[6] = 1

    # El Torito Boot Catalog (sector 19)
    catalog = bytearray(SECTOR)
    # Validation Entry (32 bytes)
    val = bytearray(32)
    val[0] = 0x01  # Header ID
    val[1] = 0x00  # Platform ID: x86
    val[4:28] = b"UNITER OS 0.2".ljust(24, b"\x00")
    val[30] = 0x55
    val[31] = 0xAA
    # Compute 16-bit checksum so sum of all 16 words == 0 mod 65536
    words = struct.unpack("<16H", val)
    checksum = (-sum(words)) & 0xFFFF
    struct.pack_into("<H", val, 28, checksum)
    catalog[0:32] = val

    # Initial / Default Entry (32 bytes)
    entry = bytearray(32)
    entry[0] = 0x88  # Bootable
    entry[1] = 0x02  # 1.44 MiB floppy emulation
    struct.pack_into("<H", entry, 2, 0x0000)  # Load segment (default 0x07C0)
    entry[4] = 0x00  # System type
    struct.pack_into("<H", entry, 6, 1)  # Sector count (512-byte virtual sectors)
    struct.pack_into("<I", entry, 8, boot_img_lba)  # Load RBA (2048-byte ISO sector)
    catalog[32:64] = entry

    iso_data = bytearray()
    iso_data.extend(b"\x00" * (16 * SECTOR))
    iso_data.extend(pvd)
    iso_data.extend(brvd)
    iso_data.extend(term)
    iso_data.extend(catalog)
    iso_data.extend(pt_l.ljust(SECTOR, b"\x00"))
    iso_data.extend(pt_m.ljust(SECTOR, b"\x00"))
    iso_data.extend(root_dir_sector)
    iso_data.extend(floppy)

    iso_path.write_bytes(iso_data)


def main() -> None:
    if len(sys.argv) != 3:
        print(f"Usage: {sys.argv[0]} <uniter.img> <uniter.iso>", file=sys.stderr)
        sys.exit(2)
    build_iso(Path(sys.argv[1]), Path(sys.argv[2]))


if __name__ == "__main__":
    main()
