#!/usr/bin/env python3
"""Unit tests for tools/pack_ota.py."""

import os
import struct
import sys
import unittest
import zlib

sys.path.insert(0, os.path.dirname(__file__))
import pack_ota


class PackOtaTests(unittest.TestCase):
    def test_pack_zlib_roundtrip(self):
        raw = b"YALC_TEST" * 1024 + bytes(range(256)) * 16
        packed = pack_ota.pack_ota_image(raw, "v1.2.3", compress=True)
        header = pack_ota.HEADER_STRUCT.unpack(packed[:64])
        magic, ver, comp, res0, comp_sz, raw_sz, comp_crc, raw_crc, tag, res1, hdr_crc = header
        payload = packed[64:]

        self.assertEqual(magic, b"YALC")
        self.assertEqual(ver, 1)
        self.assertEqual(comp, pack_ota.COMPRESSION_ZLIB)
        self.assertEqual(res0, 0)
        self.assertEqual(res1, 0)
        self.assertEqual(comp_sz, len(payload))
        self.assertEqual(raw_sz, len(raw))
        self.assertEqual(comp_crc, zlib.crc32(payload) & 0xFFFFFFFF)
        self.assertEqual(raw_crc, zlib.crc32(raw) & 0xFFFFFFFF)
        self.assertEqual(tag.split(b"\x00", 1)[0], b"v1.2.3")
        self.assertEqual(hdr_crc, zlib.crc32(packed[:60]) & 0xFFFFFFFF)
        self.assertEqual(zlib.decompress(payload), raw)

    def test_pack_raw_roundtrip(self):
        raw = bytes([0xAA]) * 2048
        packed = pack_ota.pack_ota_image(raw, "v0.0.1", compress=False)
        header = pack_ota.HEADER_STRUCT.unpack(packed[:64])
        self.assertEqual(header[2], pack_ota.COMPRESSION_RAW)
        self.assertEqual(header[4], len(raw))
        self.assertEqual(header[5], len(raw))
        self.assertEqual(packed[64:], raw)

    def test_rejects_oversized_payload(self):
        raw = os.urandom(pack_ota.MAX_STAGING_PAYLOAD + 1024)
        with self.assertRaises(ValueError):
            pack_ota.pack_ota_image(raw, "big", compress=True)

    def test_factory_bin_and_uf2_offsets(self):
        bl = b"\x11" * 1024
        app = b"\x22" * 512
        factory = pack_ota.build_factory_bin(bl, app)
        self.assertEqual(len(factory), pack_ota.ACTIVE_OFFSET + len(app))
        self.assertEqual(factory[: len(bl)], bl)
        self.assertEqual(factory[pack_ota.STATE0_OFFSET : pack_ota.ACTIVE_OFFSET], b"\xFF" * 8192)
        self.assertEqual(factory[pack_ota.ACTIVE_OFFSET :], app)

        uf2 = pack_ota.bin_to_uf2(factory)
        self.assertEqual(len(uf2) % 512, 0)
        first = struct.unpack("<IIIIIIII", uf2[:32])
        self.assertEqual(first[0], pack_ota.UF2_MAGIC_START0)
        self.assertEqual(first[1], pack_ota.UF2_MAGIC_START1)
        self.assertEqual(first[2], pack_ota.UF2_FLAG_FAMILY_ID_PRESENT)
        self.assertEqual(first[3], pack_ota.FLASH_BASE_ADDR)
        self.assertEqual(first[4], pack_ota.UF2_PAYLOAD_SIZE)
        self.assertEqual(first[7], pack_ota.UF2_FAMILY_RP2040)
        self.assertEqual(struct.unpack("<I", uf2[508:512])[0], pack_ota.UF2_MAGIC_END)

    def test_format_size_report(self):
        ota_report = pack_ota.format_size_report(
            app_size=953908,
            bootloader_size=18932,
            ota_size=583835,
            factory_uf2_size=1990144,
        )
        self.assertIn("Bootloader", ota_report)
        self.assertIn("Active app", ota_report)
        self.assertIn("OTA image", ota_report)
        self.assertIn("LittleFS", ota_report)
        self.assertIn("Factory UF2", ota_report)

        no_ota_report = pack_ota.format_size_report(app_size=934656)
        self.assertIn("App", no_ota_report)
        self.assertIn("1792.0 KiB", no_ota_report)
        self.assertNotIn("Bootloader", no_ota_report)


if __name__ == "__main__":
    unittest.main()
