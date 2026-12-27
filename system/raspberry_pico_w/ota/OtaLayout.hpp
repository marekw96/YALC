#pragma once

#include <cstdint>

namespace ota {

inline constexpr uint32_t FLASH_BASE_ADDR = 0x10000000u;
inline constexpr uint32_t FLASH_SECTOR_BYTES = 4096u;
inline constexpr uint32_t FLASH_PAGE_BYTES = 256u;
inline constexpr uint32_t BOOT2_SIZE = 256u;

inline constexpr uint32_t BOOTLOADER_OFFSET = 0x000000u;
inline constexpr uint32_t BOOTLOADER_SIZE = 0x008000u;   // 32 KiB

inline constexpr uint32_t STATE0_OFFSET = 0x008000u;       // 4 KiB
inline constexpr uint32_t STATE1_OFFSET = 0x009000u;       // 4 KiB

inline constexpr uint32_t ACTIVE_OFFSET = 0x00A000u;
inline constexpr uint32_t ACTIVE_SIZE = 0x118000u;       // 1120 KiB

inline constexpr uint32_t STAGING_OFFSET = 0x122000u;
inline constexpr uint32_t STAGING_SIZE = 0x09E000u;      // 632 KiB

inline constexpr uint32_t LITTLEFS_OFFSET = 0x1C0000u;
inline constexpr uint32_t LITTLEFS_SIZE = 0x040000u;     // 256 KiB

inline constexpr uint32_t ACTIVE_XIP_ADDR = FLASH_BASE_ADDR + ACTIVE_OFFSET;
inline constexpr uint32_t ACTIVE_VEC_ADDR = ACTIVE_XIP_ADDR + BOOT2_SIZE;
inline constexpr uint32_t STAGING_XIP_ADDR = FLASH_BASE_ADDR + STAGING_OFFSET;

inline constexpr uint32_t RP2040_SRAM_START = 0x20000000u;
inline constexpr uint32_t RP2040_SRAM_END = 0x20042000u;

inline constexpr uint32_t IMAGE_FORMAT_VERSION = 1u;
inline constexpr uint8_t COMPRESSION_RAW = 0u;
inline constexpr uint8_t COMPRESSION_ZLIB = 1u;

inline constexpr uint32_t MAX_APPLY_ATTEMPTS = 3u;

// Written to watchdog_hw->scratch[0] to force USB BOOTSEL on next reset.
inline constexpr uint32_t BOOTSEL_SCRATCH_MAGIC = 0x59414C43u; // "YALC"

enum class BootState : uint32_t {
    IDLE = 0,
    APPLY_PENDING = 1,
};

enum class OtaError : uint32_t {
    NONE = 0,
    BAD_HEADER = 1,
    BAD_STAGING_CRC = 2,
    DECOMPRESS_FAILED = 3,
    BAD_ACTIVE_CRC = 4,
    FLASH_FAILED = 5,
    MAX_RETRIES = 6,
};

struct __attribute__((packed)) ImageHeader {
    uint8_t magic[4];           // "YALC"
    uint16_t formatVersion;     // IMAGE_FORMAT_VERSION
    uint8_t compression;        // COMPRESSION_RAW or COMPRESSION_ZLIB
    uint8_t reserved0;
    uint32_t compressedSize;    // Payload bytes immediately following header
    uint32_t uncompressedSize;  // Raw firmware bytes written to Active slot
    uint32_t compressedCrc32;   // IEEE CRC32 of compressed/raw payload
    uint32_t uncompressedCrc32; // IEEE CRC32 of uncompressed firmware image
    char gitTag[32];            // Null-terminated tag string
    uint32_t reserved1;
    uint32_t headerCrc32;       // IEEE CRC32 of bytes [0..59]
};

static_assert(sizeof(ImageHeader) == 64, "ImageHeader must be 64 bytes");

inline constexpr uint32_t MAX_STAGING_PAYLOAD = STAGING_SIZE - sizeof(ImageHeader);

struct __attribute__((packed)) StateRecord {
    uint8_t magic[4];           // "YSTA"
    uint32_t sequence;          // Monotonic counter; highest valid record wins
    uint32_t state;             // BootState
    uint32_t applyAttempts;
    uint32_t lastError;         // OtaError
    uint32_t recordCrc32;       // IEEE CRC32 of bytes [0..19]
};

static_assert(sizeof(StateRecord) == 24, "StateRecord must be 24 bytes");

inline const char* errorToString(OtaError error) {
    switch (error) {
        case OtaError::NONE: return "none";
        case OtaError::BAD_HEADER: return "bad_header";
        case OtaError::BAD_STAGING_CRC: return "bad_staging_crc";
        case OtaError::DECOMPRESS_FAILED: return "decompress_failed";
        case OtaError::BAD_ACTIVE_CRC: return "bad_active_crc";
        case OtaError::FLASH_FAILED: return "flash_failed";
        case OtaError::MAX_RETRIES: return "max_retries";
        default: return "unknown";
    }
}

} // namespace ota
