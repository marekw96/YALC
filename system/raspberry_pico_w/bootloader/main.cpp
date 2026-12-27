#include "OtaLayout.hpp"
#include "OtaState.hpp"
#include "inflate.h"

#include "hardware/flash.h"
#include "hardware/regs/addressmap.h"
#include "hardware/structs/nvic.h"
#include "hardware/structs/scb.h"
#include "hardware/structs/systick.h"
#include "hardware/structs/watchdog.h"
#include "hardware/sync.h"
#include "hardware/watchdog.h"
#include "pico/bootrom.h"

#include <cstdint>
#include <cstring>

namespace {

struct FlashWriteCtx {
    uint32_t offset = ota::ACTIVE_OFFSET;
    uint32_t maxEnd = ota::ACTIVE_OFFSET + ota::ACTIVE_SIZE;
    uint8_t sectorBuf[ota::FLASH_SECTOR_BYTES];
};

int writeActiveChunk(void* rawCtx, const uint8_t* data, size_t len) {
    auto* ctx = static_cast<FlashWriteCtx*>(rawCtx);
    if (len == 0 || len > ota::FLASH_SECTOR_BYTES) {
        return -1;
    }
    if (ctx->offset + ota::FLASH_SECTOR_BYTES > ctx->maxEnd) {
        return -2;
    }

    if (len == ota::FLASH_SECTOR_BYTES) {
        std::memcpy(ctx->sectorBuf, data, len);
    } else {
        std::memset(ctx->sectorBuf, 0xFF, sizeof(ctx->sectorBuf));
        std::memcpy(ctx->sectorBuf, data, len);
    }

    const uint32_t ints = save_and_disable_interrupts();
    flash_range_erase(ctx->offset, ota::FLASH_SECTOR_BYTES);
    flash_range_program(ctx->offset, ctx->sectorBuf, ota::FLASH_SECTOR_BYTES);
    restore_interrupts(ints);

    ctx->offset += ota::FLASH_SECTOR_BYTES;
    return 0;
}

bool applyStagingImage(const ota::ImageHeader& header, ota::OtaError& outError) {
    static FlashWriteCtx ctx;
    ctx.offset = ota::ACTIVE_OFFSET;
    ctx.maxEnd = ota::ACTIVE_OFFSET + ota::ACTIVE_SIZE;

    const auto* payload = reinterpret_cast<const uint8_t*>(
        XIP_NOCACHE_NOALLOC_BASE + ota::STAGING_OFFSET + sizeof(ota::ImageHeader));

    if (header.compression == ota::COMPRESSION_ZLIB) {
        if (ota_zlib_inflate(payload, header.compressedSize, header.uncompressedSize, writeActiveChunk, &ctx) != 0) {
            outError = ota::OtaError::DECOMPRESS_FAILED;
            return false;
        }
    } else if (header.compression == ota::COMPRESSION_RAW) {
        uint32_t remaining = header.uncompressedSize;
        uint32_t srcPos = 0;
        while (remaining > 0) {
            const size_t chunk = remaining > ota::FLASH_SECTOR_BYTES ? ota::FLASH_SECTOR_BYTES : remaining;
            if (writeActiveChunk(&ctx, payload + srcPos, chunk) != 0) {
                outError = ota::OtaError::FLASH_FAILED;
                return false;
            }
            srcPos += static_cast<uint32_t>(chunk);
            remaining -= static_cast<uint32_t>(chunk);
        }
    } else {
        outError = ota::OtaError::BAD_HEADER;
        return false;
    }

    const uint32_t activeCrc = ota::crc32Flash(ota::ACTIVE_OFFSET, header.uncompressedSize);
    if (activeCrc != header.uncompressedCrc32) {
        outError = ota::OtaError::BAD_ACTIVE_CRC;
        return false;
    }

    outError = ota::OtaError::NONE;
    return true;
}

bool isActiveVectorTableValid() {
    const auto* vec = reinterpret_cast<const uint32_t*>(ota::ACTIVE_VEC_ADDR);
    const uint32_t msp = vec[0];
    const uint32_t resetHandler = vec[1];

    if (msp < ota::RP2040_SRAM_START || msp > ota::RP2040_SRAM_END) {
        return false;
    }
    if ((resetHandler & 1u) == 0u) {
        return false;
    }
    const uint32_t resetAddr = resetHandler & ~1u;
    if (resetAddr < ota::ACTIVE_VEC_ADDR || resetAddr >= (ota::ACTIVE_XIP_ADDR + ota::ACTIVE_SIZE)) {
        return false;
    }
    return true;
}

[[noreturn]] void jumpToActive() {
    const auto* vec = reinterpret_cast<const uint32_t*>(ota::ACTIVE_VEC_ADDR);
    const uint32_t msp = vec[0];
    const uint32_t resetHandler = vec[1];

    __asm volatile("cpsid i" ::: "memory");
    systick_hw->csr = 0;
    systick_hw->rvr = 0;
    systick_hw->cvr = 0;
    nvic_hw->icer = 0xFFFFFFFFu;
    nvic_hw->icpr = 0xFFFFFFFFu;
    scb_hw->vtor = ota::ACTIVE_VEC_ADDR;
    __asm volatile(
        "dsb\n"
        "isb\n"
        "msr msp, %0\n"
        "isb\n"
        // Re-enable IRQs because pico-sdk crt0 assumes reset PRIMASK == 0.
        "cpsie i\n"
        "bx %1\n"
        :
        : "r"(msp), "r"(resetHandler)
        : "memory");
    __builtin_unreachable();
}

} // namespace

int main() {
    if (watchdog_hw->scratch[0] == ota::BOOTSEL_SCRATCH_MAGIC) {
        watchdog_hw->scratch[0] = 0;
        reset_usb_boot(0, 0);
    }

    ota::StateRecord state = ota::readState();

    if (state.state == static_cast<uint32_t>(ota::BootState::APPLY_PENDING)) {
        if (state.applyAttempts >= ota::MAX_APPLY_ATTEMPTS) {
            ota::writeState(state, ota::BootState::IDLE, state.applyAttempts, ota::OtaError::MAX_RETRIES);
            reset_usb_boot(0, 0);
        }

        const uint32_t nextAttempt = state.applyAttempts + 1u;
        ota::writeState(state, ota::BootState::APPLY_PENDING, nextAttempt, ota::OtaError::NONE);
        state = ota::readState();

        ota::ImageHeader header{};
        ota::OtaError err = ota::OtaError::NONE;
        if (ota::validateStagingImage(header, err) != nullptr) {
            // Leave existing Active image untouched if Staging fails verification.
            ota::writeState(state, ota::BootState::IDLE, 0, err);
        } else if (applyStagingImage(header, err)) {
            ota::writeState(state, ota::BootState::IDLE, 0, ota::OtaError::NONE);
        } else {
            ota::writeState(state, ota::BootState::APPLY_PENDING, state.applyAttempts, err);
            watchdog_reboot(0, SRAM_END, 50);
            for (;;) {
            }
        }
    }

    if (!isActiveVectorTableValid()) {
        reset_usb_boot(0, 0);
    }

    jumpToActive();
}
