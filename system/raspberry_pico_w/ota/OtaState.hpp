#pragma once

#include "OtaLayout.hpp"

#include <cstddef>
#include <cstdint>

namespace ota {

uint32_t crc32Update(uint32_t crc, const uint8_t* data, size_t len);
uint32_t crc32Finalize(uint32_t crc);
uint32_t crc32Compute(const uint8_t* data, size_t len);

// Compute IEEE CRC32 reading directly from XIP_NOCACHE_NOALLOC_BASE.
uint32_t crc32Flash(uint32_t flashOffset, uint32_t length);

bool isHeaderMagicValid(const ImageHeader& header);
OtaError validateImageHeader(const ImageHeader& header);

StateRecord readState();
bool writeState(const StateRecord& current, BootState nextState, uint32_t applyAttempts, OtaError lastError);

const char* validateStagingImage(ImageHeader& outHeader, OtaError& outError);
bool readStagingHeader(ImageHeader& outHeader);

} // namespace ota
