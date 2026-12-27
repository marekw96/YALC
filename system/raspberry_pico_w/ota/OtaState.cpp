#include "OtaState.hpp"

#include "hardware/flash.h"
#include "hardware/regs/addressmap.h"
#include "hardware/sync.h"

#include <cstddef>
#include <cstring>

namespace ota {
namespace {

constexpr uint8_t kImageMagic[4] = {'Y', 'A', 'L', 'C'};
constexpr uint8_t kStateMagic[4] = {'Y', 'S', 'T', 'A'};

const uint8_t* flashPtr(uint32_t flashOffset) {
    return reinterpret_cast<const uint8_t*>(XIP_NOCACHE_NOALLOC_BASE + flashOffset);
}

bool isValidStateRecord(const StateRecord& rec) {
    if (std::memcmp(rec.magic, kStateMagic, sizeof(kStateMagic)) != 0) {
        return false;
    }
    if (rec.state != static_cast<uint32_t>(BootState::IDLE) &&
        rec.state != static_cast<uint32_t>(BootState::APPLY_PENDING)) {
        return false;
    }
    const uint32_t expected = crc32Compute(
        reinterpret_cast<const uint8_t*>(&rec),
        offsetof(StateRecord, recordCrc32));
    return rec.recordCrc32 == expected;
}

uint32_t targetSectorForWrite(const StateRecord& current) {
    // Alternate between STATE0 and STATE1 so the prior valid record stays intact on power loss.
    StateRecord r0{};
    std::memcpy(&r0, flashPtr(STATE0_OFFSET), sizeof(r0));
    const bool r0Valid = isValidStateRecord(r0);

    StateRecord r1{};
    std::memcpy(&r1, flashPtr(STATE1_OFFSET), sizeof(r1));
    const bool r1Valid = isValidStateRecord(r1);

    if (r0Valid && r0.sequence == current.sequence && (!r1Valid || static_cast<int32_t>(r0.sequence - r1.sequence) >= 0)) {
        return STATE1_OFFSET;
    }
    if (r1Valid && r1.sequence == current.sequence) {
        return STATE0_OFFSET;
    }
    return STATE0_OFFSET;
}

} // namespace

uint32_t crc32Update(uint32_t crc, const uint8_t* data, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit) {
            const uint32_t mask = -(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return crc;
}

uint32_t crc32Finalize(uint32_t crc) {
    return ~crc;
}

uint32_t crc32Compute(const uint8_t* data, size_t len) {
    return crc32Finalize(crc32Update(0xFFFFFFFFu, data, len));
}

uint32_t crc32Flash(uint32_t flashOffset, uint32_t length) {
    return crc32Compute(flashPtr(flashOffset), length);
}

bool isHeaderMagicValid(const ImageHeader& header) {
    return std::memcmp(header.magic, kImageMagic, sizeof(kImageMagic)) == 0;
}

OtaError validateImageHeader(const ImageHeader& header) {
    if (!isHeaderMagicValid(header)) {
        return OtaError::BAD_HEADER;
    }
    if (header.formatVersion != IMAGE_FORMAT_VERSION) {
        return OtaError::BAD_HEADER;
    }
    if (header.compression != COMPRESSION_RAW && header.compression != COMPRESSION_ZLIB) {
        return OtaError::BAD_HEADER;
    }
    if (header.compressedSize == 0 || header.compressedSize > MAX_STAGING_PAYLOAD) {
        return OtaError::BAD_HEADER;
    }
    if (header.uncompressedSize <= BOOT2_SIZE + 8u || header.uncompressedSize > ACTIVE_SIZE) {
        return OtaError::BAD_HEADER;
    }
    if (header.compression == COMPRESSION_RAW && header.compressedSize != header.uncompressedSize) {
        return OtaError::BAD_HEADER;
    }
    const uint32_t expectedCrc = crc32Compute(
        reinterpret_cast<const uint8_t*>(&header),
        offsetof(ImageHeader, headerCrc32));
    if (header.headerCrc32 != expectedCrc) {
        return OtaError::BAD_HEADER;
    }
    return OtaError::NONE;
}

StateRecord readState() {
    StateRecord r0{};
    StateRecord r1{};
    std::memcpy(&r0, flashPtr(STATE0_OFFSET), sizeof(r0));
    std::memcpy(&r1, flashPtr(STATE1_OFFSET), sizeof(r1));

    const bool v0 = isValidStateRecord(r0);
    const bool v1 = isValidStateRecord(r1);

    if (v0 && v1) {
        // Unsigned subtraction handles sequence wrap-around cleanly.
        return static_cast<int32_t>(r1.sequence - r0.sequence) > 0 ? r1 : r0;
    }
    if (v0) {
        return r0;
    }
    if (v1) {
        return r1;
    }

    StateRecord empty{};
    std::memcpy(empty.magic, kStateMagic, sizeof(kStateMagic));
    empty.sequence = 0;
    empty.state = static_cast<uint32_t>(BootState::IDLE);
    empty.applyAttempts = 0;
    empty.lastError = static_cast<uint32_t>(OtaError::NONE);
    empty.recordCrc32 = crc32Compute(
        reinterpret_cast<const uint8_t*>(&empty),
        offsetof(StateRecord, recordCrc32));
    return empty;
}

bool writeState(const StateRecord& current, BootState nextState, uint32_t applyAttempts, OtaError lastError) {
    StateRecord next{};
    std::memcpy(next.magic, kStateMagic, sizeof(kStateMagic));
    next.sequence = current.sequence + 1u;
    next.state = static_cast<uint32_t>(nextState);
    next.applyAttempts = applyAttempts;
    next.lastError = static_cast<uint32_t>(lastError);
    next.recordCrc32 = crc32Compute(
        reinterpret_cast<const uint8_t*>(&next),
        offsetof(StateRecord, recordCrc32));

    uint8_t page[FLASH_PAGE_BYTES];
    std::memset(page, 0xFF, sizeof(page));
    std::memcpy(page, &next, sizeof(next));

    const uint32_t sectorOffset = targetSectorForWrite(current);
    const uint32_t ints = save_and_disable_interrupts();
    flash_range_erase(sectorOffset, FLASH_SECTOR_BYTES);
    flash_range_program(sectorOffset, page, sizeof(page));
    restore_interrupts(ints);

    StateRecord verify{};
    std::memcpy(&verify, flashPtr(sectorOffset), sizeof(verify));
    return std::memcmp(&verify, &next, sizeof(next)) == 0;
}

bool readStagingHeader(ImageHeader& outHeader) {
    std::memcpy(&outHeader, flashPtr(STAGING_OFFSET), sizeof(outHeader));
    return true;
}

const char* validateStagingImage(ImageHeader& outHeader, OtaError& outError) {
    readStagingHeader(outHeader);
    outError = validateImageHeader(outHeader);
    if (outError != OtaError::NONE) {
        return "Invalid OTA image header";
    }

    const uint32_t payloadOffset = STAGING_OFFSET + sizeof(ImageHeader);
    const uint32_t actualCrc = crc32Flash(payloadOffset, outHeader.compressedSize);
    if (actualCrc != outHeader.compressedCrc32) {
        outError = OtaError::BAD_STAGING_CRC;
        return "Staging payload CRC32 mismatch";
    }

    outError = OtaError::NONE;
    return nullptr;
}

} // namespace ota
