#!/usr/bin/env python3
"""Pack YALC firmware into OTA image and combined RP2040 factory UF2/BIN."""

import argparse
import os
import struct
import subprocess
import sys
import zlib

FLASH_BASE_ADDR = 0x10000000
FLASH_SECTOR_BYTES = 4096
BOOTLOADER_SIZE = 0x008000     # 32 KiB
STATE0_OFFSET = 0x008000
STATE1_OFFSET = 0x009000
ACTIVE_OFFSET = 0x00A000
ACTIVE_SIZE = 0x118000         # 1120 KiB
STAGING_SIZE = 0x09E000        # 632 KiB
LITTLEFS_SIZE = 0x040000       # 256 KiB
TOTAL_FLASH_SIZE = 0x200000    # 2048 KiB

IMAGE_MAGIC = b"YALC"
IMAGE_FORMAT_VERSION = 1
COMPRESSION_RAW = 0
COMPRESSION_ZLIB = 1
HEADER_STRUCT = struct.Struct("<4sHBBIIII32sII")
HEADER_SIZE = HEADER_STRUCT.size
assert HEADER_SIZE == 64

MAX_STAGING_PAYLOAD = STAGING_SIZE - HEADER_SIZE

UF2_MAGIC_START0 = 0x0A324655
UF2_MAGIC_START1 = 0x9E5D5157
UF2_MAGIC_END = 0x0AB16F30
UF2_FLAG_FAMILY_ID_PRESENT = 0x00002000
UF2_FAMILY_RP2040 = 0xE48BFF56
UF2_PAYLOAD_SIZE = 256


def detect_git_tag(repo_dir: str) -> str:
    try:
        tags = subprocess.check_output(
            ["git", "-C", repo_dir, "tag", "--points-at", "HEAD"],
            text=True,
            stderr=subprocess.DEVNULL,
            timeout=5,
        ).strip()
        if tags:
            return tags.splitlines()[0].strip()
        return subprocess.check_output(
            ["git", "-C", repo_dir, "describe", "--tags", "--always"],
            text=True,
            stderr=subprocess.DEVNULL,
            timeout=5,
        ).strip()
    except (subprocess.SubprocessError, OSError):
        return "unknown"


def pack_ota_image(raw_fw: bytes, tag: str, compress: bool = True) -> bytes:
    if len(raw_fw) <= 264 or len(raw_fw) > ACTIVE_SIZE:
        raise ValueError(f"Firmware size {len(raw_fw)} out of bounds (265..{ACTIVE_SIZE})")

    if compress:
        compression = COMPRESSION_ZLIB
        payload = zlib.compress(raw_fw, level=9)
    else:
        compression = COMPRESSION_RAW
        payload = raw_fw

    if len(payload) > MAX_STAGING_PAYLOAD:
        raise ValueError(
            f"OTA payload size {len(payload)} exceeds staging limit {MAX_STAGING_PAYLOAD}"
        )

    uncompressed_crc = zlib.crc32(raw_fw) & 0xFFFFFFFF
    compressed_crc = zlib.crc32(payload) & 0xFFFFFFFF
    tag_bytes = tag.encode("utf-8", errors="ignore")[:31].ljust(32, b"\x00")

    header_wo_crc = struct.pack(
        "<4sHBBIIII32sI",
        IMAGE_MAGIC,
        IMAGE_FORMAT_VERSION,
        compression,
        0,
        len(payload),
        len(raw_fw),
        compressed_crc,
        uncompressed_crc,
        tag_bytes,
        0,
    )
    header_crc = zlib.crc32(header_wo_crc) & 0xFFFFFFFF
    header = header_wo_crc + struct.pack("<I", header_crc)
    assert len(header) == HEADER_SIZE
    return header + payload


def build_factory_bin(bootloader_bin: bytes, app_bin: bytes) -> bytes:
    if len(bootloader_bin) > BOOTLOADER_SIZE:
        raise ValueError(
            f"Bootloader size {len(bootloader_bin)} exceeds limit {BOOTLOADER_SIZE}"
        )
    if len(app_bin) > ACTIVE_SIZE:
        raise ValueError(f"App size {len(app_bin)} exceeds Active slot {ACTIVE_SIZE}")

    image = bytearray(b"\xFF" * (ACTIVE_OFFSET + len(app_bin)))
    image[0 : len(bootloader_bin)] = bootloader_bin
    # Leave STATE0/STATE1 erased (0xFF); bootloader interprets blank state as IDLE.
    image[ACTIVE_OFFSET : ACTIVE_OFFSET + len(app_bin)] = app_bin
    return bytes(image)


def bin_to_uf2(data: bytes, base_addr: int = FLASH_BASE_ADDR, family_id: int = UF2_FAMILY_RP2040) -> bytes:
    padded_len = (len(data) + UF2_PAYLOAD_SIZE - 1) // UF2_PAYLOAD_SIZE * UF2_PAYLOAD_SIZE
    padded = data + b"\xFF" * (padded_len - len(data))
    num_blocks = padded_len // UF2_PAYLOAD_SIZE
    out = bytearray(num_blocks * 512)

    for idx in range(num_blocks):
        chunk = padded[idx * UF2_PAYLOAD_SIZE : (idx + 1) * UF2_PAYLOAD_SIZE]
        target_addr = base_addr + idx * UF2_PAYLOAD_SIZE
        block = struct.pack(
            "<IIIIIIII",
            UF2_MAGIC_START0,
            UF2_MAGIC_START1,
            UF2_FLAG_FAMILY_ID_PRESENT,
            target_addr,
            UF2_PAYLOAD_SIZE,
            idx,
            num_blocks,
            family_id,
        )
        block += chunk + b"\x00" * (476 - UF2_PAYLOAD_SIZE)
        block += struct.pack("<I", UF2_MAGIC_END)
        out[idx * 512 : (idx + 1) * 512] = block

    return bytes(out)


def format_size_line(label: str, size: int, limit: int) -> str:
    size_kib = size / 1024.0
    limit_kib = limit / 1024.0
    pct = (size / limit * 100.0) if limit > 0 else 0.0
    free_kib = (limit - size) / 1024.0
    return (
        f"  {label:<11}: {size:>9,} B ({size_kib:>6.1f} KiB) / {limit_kib:>6.1f} KiB "
        f"({pct:>5.1f}%)  free: {free_kib:>6.1f} KiB"
    )


def format_size_report(
    app_size: int,
    bootloader_size: int | None = None,
    ota_size: int | None = None,
    factory_uf2_size: int | None = None,
) -> str:
    lines = ["[YALC Flash Usage]"]
    if bootloader_size is not None:
        lines.append(format_size_line("Bootloader", bootloader_size, BOOTLOADER_SIZE))
        lines.append(format_size_line("Active app", app_size, ACTIVE_SIZE))
    else:
        lines.append(format_size_line("App", app_size, TOTAL_FLASH_SIZE - LITTLEFS_SIZE))
    if ota_size is not None:
        lines.append(format_size_line("OTA image", ota_size, STAGING_SIZE))
    lines.append(f"  {'LittleFS':<11}: reserved  ({LITTLEFS_SIZE / 1024.0:>6.1f} KiB)")
    if factory_uf2_size is not None:
        lines.append(
            f"  {'Factory UF2':<11}: {factory_uf2_size:>9,} B ({factory_uf2_size / 1024.0:>6.1f} KiB)"
        )
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser(description="YALC OTA image packager")
    sub = parser.add_subparsers(dest="cmd", required=True)

    pack_cmd = sub.add_parser("pack", help="Pack raw app .bin into .ota.bin")
    pack_cmd.add_argument("--input", required=True, help="Raw firmware .bin path")
    pack_cmd.add_argument("--output", required=True, help="Output .ota.bin path")
    pack_cmd.add_argument("--tag", default=None, help="Version tag string")
    pack_cmd.add_argument("--repo-dir", default=".", help="Git repo directory for tag lookup")
    pack_cmd.add_argument("--no-compress", action="store_true", help="Store raw uncompressed payload")

    factory_cmd = sub.add_parser("factory", help="Combine bootloader + app into factory BIN/UF2")
    factory_cmd.add_argument("--bootloader", required=True, help="Bootloader .bin path")
    factory_cmd.add_argument("--app", required=True, help="Active app .bin path")
    factory_cmd.add_argument("--output-bin", required=True, help="Output factory .bin path")
    factory_cmd.add_argument("--output-uf2", required=True, help="Output factory .uf2 path")

    report_cmd = sub.add_parser("report", help="Print flash usage summary for built images")
    report_cmd.add_argument("--app", required=True, help="App .bin path")
    report_cmd.add_argument("--bootloader", default=None, help="Bootloader .bin path")
    report_cmd.add_argument("--ota", default=None, help="OTA .ota.bin path")
    report_cmd.add_argument("--factory-uf2", default=None, help="Factory .uf2 path")

    args = parser.parse_args()

    if args.cmd == "pack":
        with open(args.input, "rb") as f:
            raw_fw = f.read()
        tag = args.tag if args.tag is not None else detect_git_tag(args.repo_dir)
        ota_image = pack_ota_image(raw_fw, tag, compress=not args.no_compress)
        os.makedirs(os.path.dirname(os.path.abspath(args.output)), exist_ok=True)
        with open(args.output, "wb") as f:
            f.write(ota_image)
        mode = "raw" if args.no_compress else "zlib"
        print(
            f"[pack_ota] {args.output}: {len(ota_image)} B ({mode}, "
            f"raw={len(raw_fw)} B, tag='{tag}')"
        )
        return 0

    if args.cmd == "factory":
        with open(args.bootloader, "rb") as f:
            bl = f.read()
        with open(args.app, "rb") as f:
            app = f.read()
        factory_bin = build_factory_bin(bl, app)
        factory_uf2 = bin_to_uf2(factory_bin)
        os.makedirs(os.path.dirname(os.path.abspath(args.output_bin)), exist_ok=True)
        with open(args.output_bin, "wb") as f:
            f.write(factory_bin)
        os.makedirs(os.path.dirname(os.path.abspath(args.output_uf2)), exist_ok=True)
        with open(args.output_uf2, "wb") as f:
            f.write(factory_uf2)
        print(
            f"[pack_ota] factory: bin={len(factory_bin)} B (bl={len(bl)} B, app={len(app)} B), "
            f"uf2={len(factory_uf2)} B"
        )
        return 0

    if args.cmd == "report":
        app_size = os.path.getsize(args.app)
        bl_size = os.path.getsize(args.bootloader) if args.bootloader else None
        ota_size = os.path.getsize(args.ota) if args.ota else None
        uf2_size = os.path.getsize(args.factory_uf2) if args.factory_uf2 else None
        print(format_size_report(app_size, bl_size, ota_size, uf2_size))
        return 0

    return 1


if __name__ == "__main__":
    sys.exit(main())
