#!/usr/bin/env python3
"""Package an nRF51822 application .bin into Legacy Nordic DFU v0.5 zip
compatible with YDKB / Adafruit blefriend32 OTA bootloader (nRF Connect / Bluefruit LE Connect).
"""

import json
import struct
import sys
import zipfile
from pathlib import Path


def crc16_ccitt(data: bytes, init: int = 0xFFFF) -> int:
    crc = init
    for byte in data:
        crc = ((crc >> 8) & 0xFF) | ((crc << 8) & 0xFFFF)
        crc ^= byte
        crc ^= (crc & 0xFF) >> 4
        crc ^= (crc << 12) & 0xFFFF
        crc ^= ((crc & 0xFF) << 5) & 0xFFFF
    return crc & 0xFFFF


def pack_dfu_zip(bin_path: Path, out_zip: Path) -> None:
    fw_bytes = bin_path.read_bytes()
    crc = crc16_ccitt(fw_bytes)

    # Legacy DFU v0.5 init packet (14 bytes for nRF Connect zip)
    init_dat = struct.pack("<HHIHHH", 0xFFFF, 0xFFFF, 0xFFFFFFFF, 1, 0xFFFE, crc)
    # 16-byte init.dat for iOS/macOS Bluefruit LE Connect custom firmware picker
    bluefruit_dat = struct.pack("<HHIHHHH", 0xFFFF, 0xFFFF, 0x00000000, 1, 0xFFFE, crc, 0x0000)
    bluefruit_dat_path = out_zip.parent / (bin_path.stem + "_init.dat")
    bluefruit_dat_path.write_bytes(bluefruit_dat)

    bin_name = bin_path.name
    dat_name = bin_path.with_suffix(".dat").name

    manifest = {
        "manifest": {
            "application": {
                "bin_file": bin_name,
                "dat_file": dat_name,
                "init_packet_data": {
                    "application_version": 0xFFFFFFFF,
                    "device_revision": 0xFFFF,
                    "device_type": 0xFFFF,
                    "firmware_crc16": crc,
                    "softdevice_req": [0xFFFE],
                },
            },
            "dfu_version": 0.5,
        }
    }

    with zipfile.ZipFile(out_zip, "w", compression=zipfile.ZIP_DEFLATED) as zf:
        zf.writestr(bin_name, fw_bytes)
        zf.writestr(dat_name, init_dat)
        zf.writestr("manifest.json", json.dumps(manifest, indent=4))

    print(f"Packed {out_zip} (size={len(fw_bytes)} B, crc16=0x{crc:04X})")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        print("Usage: pack_ble_dfu.py <input.bin> <output.zip>")
        sys.exit(1)
    pack_dfu_zip(Path(sys.argv[1]), Path(sys.argv[2]))
