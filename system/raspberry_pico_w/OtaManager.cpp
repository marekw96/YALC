#include "OtaManager.hpp"

#include "EffectsManager.hpp"
#include "ota/OtaState.hpp"

#include "hardware/flash.h"
#include "hardware/sync.h"
#include "hardware/watchdog.h"

#include <cstdio>
#include <cstring>

namespace {
constexpr uint64_t REBOOT_DELAY_MS = 600;
constexpr uint32_t WATCHDOG_REBOOT_MS = 350;
} // namespace

OtaManager::OtaManager(Application& app)
    : app(app)
{
}

void OtaManager::init() {
    currentState = ota::readState();
    lastError = static_cast<ota::OtaError>(currentState.lastError);
    printf("[OtaManager]init seq=%u state=%u lastError=%s\n",
           currentState.sequence,
           currentState.state,
           ota::errorToString(lastError));
}

void OtaManager::periodic() {
    if (!rebootScheduled) {
        return;
    }
    if ((Time{}.current() - rebootRequestTime).asMiliseconds() >= REBOOT_DELAY_MS) {
        rebootScheduled = false;
        app.shouldBeRebooted = true;
        printf("[OtaManager]rebooting into bootloader to apply OTA\n");
        watchdog_reboot(0, SRAM_END, WATCHDOG_REBOOT_MS);
    }
}

Response OtaManager::makeJsonResponse(ResponseCode code, const std::string& json) {
    Response response;
    response.code = code;
    response.headers.push_back({"Content-Type", "application/json"});
    response.write(json);
    return response;
}

void OtaManager::restoreAfterUpload() {
    uploadActive = false;
    if (savedAnimationEnabled) {
        app.isAnimationEnabled = true;
    }
    if (vmDeinitialized && app.effectsManager != nullptr) {
        app.effectsManager->reloadCurrentEffect();
    }
    vmDeinitialized = false;
}

void OtaManager::failUpload(ResponseCode code, const char* msg) {
    uploadFailed = true;
    uploadErrorCode = code;
    uploadErrorMsg = msg;
    printf("[OtaManager]upload error: %s\n", msg);
}

std::optional<Response> OtaManager::beginUpload(uint32_t contentLength) {
    if (uploadActive || rebootScheduled) {
        return makeJsonResponse(
            ResponseCode::CONFLICT,
            "{\"status\":\"error\",\"msg\":\"OTA update already in progress\"}");
    }
    if (contentLength < sizeof(ota::ImageHeader)) {
        return makeJsonResponse(
            ResponseCode::BAD_REQUEST,
            "{\"status\":\"error\",\"msg\":\"Image smaller than OTA header\"}");
    }
    if (contentLength > ota::STAGING_SIZE) {
        return makeJsonResponse(
            ResponseCode::REQUEST_ENTITY_TOO_LARGE,
            "{\"status\":\"error\",\"msg\":\"Image exceeds staging slot size\"}");
    }

    uploadActive = true;
    uploadFailed = false;
    uploadErrorCode = ResponseCode::INTERNAL_SERVER_ERROR;
    uploadErrorMsg.clear();

    expectedBytes = contentLength;
    receivedBytes = 0;
    writeOffset = ota::STAGING_OFFSET;
    sectorPos = 0;

    savedAnimationEnabled = app.isAnimationEnabled;
    app.isAnimationEnabled = false;
    if (app.animationEngine != nullptr) {
        app.animationEngine->deinit();
        vmDeinitialized = true;
    } else {
        vmDeinitialized = false;
    }

    printf("[OtaManager]beginUpload size=%u\n", contentLength);
    return std::nullopt;
}

bool OtaManager::flushSector(bool padWithFF) {
    if (sectorPos == 0) {
        return true;
    }
    if (padWithFF && sectorPos < ota::FLASH_SECTOR_BYTES) {
        std::memset(sectorBuf + sectorPos, 0xFF, ota::FLASH_SECTOR_BYTES - sectorPos);
    }
    if (writeOffset + ota::FLASH_SECTOR_BYTES > ota::STAGING_OFFSET + ota::STAGING_SIZE) {
        failUpload(ResponseCode::REQUEST_ENTITY_TOO_LARGE, "Staging slot overflow");
        return false;
    }

    const uint32_t ints = save_and_disable_interrupts();
    flash_range_erase(writeOffset, ota::FLASH_SECTOR_BYTES);
    flash_range_program(writeOffset, sectorBuf, ota::FLASH_SECTOR_BYTES);
    restore_interrupts(ints);

    writeOffset += ota::FLASH_SECTOR_BYTES;
    sectorPos = 0;
    return true;
}

bool OtaManager::writeChunk(const uint8_t* data, size_t len) {
    if (!uploadActive || uploadFailed) {
        return false;
    }
    if (receivedBytes + len > expectedBytes) {
        failUpload(ResponseCode::BAD_REQUEST, "Received more bytes than Content-Length");
        return false;
    }

    size_t offset = 0;
    while (offset < len) {
        const size_t space = ota::FLASH_SECTOR_BYTES - sectorPos;
        const size_t copyLen = (len - offset) < space ? (len - offset) : space;
        std::memcpy(sectorBuf + sectorPos, data + offset, copyLen);
        sectorPos += static_cast<uint32_t>(copyLen);
        offset += copyLen;
        receivedBytes += static_cast<uint32_t>(copyLen);

        if (sectorPos == ota::FLASH_SECTOR_BYTES) {
            if (!flushSector(false)) {
                return false;
            }
        }
    }

    return true;
}

Response OtaManager::finishUpload() {
    if (!uploadActive) {
        return makeJsonResponse(
            ResponseCode::BAD_REQUEST,
            "{\"status\":\"error\",\"msg\":\"No OTA upload active\"}");
    }

    if (!uploadFailed && sectorPos > 0) {
        flushSector(true);
    }

    if (uploadFailed) {
        const auto code = uploadErrorCode;
        const std::string msg = uploadErrorMsg;
        restoreAfterUpload();
        return makeJsonResponse(code, "{\"status\":\"error\",\"msg\":\"" + msg + "\"}");
    }

    if (receivedBytes != expectedBytes) {
        restoreAfterUpload();
        return makeJsonResponse(
            ResponseCode::BAD_REQUEST,
            "{\"status\":\"error\",\"msg\":\"Incomplete upload\"}");
    }

    ota::ImageHeader header{};
    ota::OtaError err = ota::OtaError::NONE;
    const char* validationErr = ota::validateStagingImage(header, err);
    if (validationErr != nullptr) {
        lastError = err;
        restoreAfterUpload();
        return makeJsonResponse(
            ResponseCode::BAD_REQUEST,
            std::string("{\"status\":\"error\",\"msg\":\"") + validationErr + "\"}");
    }

    if (sizeof(ota::ImageHeader) + header.compressedSize != receivedBytes) {
        lastError = ota::OtaError::BAD_HEADER;
        restoreAfterUpload();
        return makeJsonResponse(
            ResponseCode::BAD_REQUEST,
            "{\"status\":\"error\",\"msg\":\"Upload size does not match header\"}");
    }

    currentState = ota::readState();
    if (!ota::writeState(currentState, ota::BootState::APPLY_PENDING, 0, ota::OtaError::NONE)) {
        lastError = ota::OtaError::FLASH_FAILED;
        restoreAfterUpload();
        return makeJsonResponse(
            ResponseCode::INTERNAL_SERVER_ERROR,
            "{\"status\":\"error\",\"msg\":\"Failed to save OTA state\"}");
    }

    currentState = ota::readState();
    lastError = ota::OtaError::NONE;
    uploadActive = false;
    vmDeinitialized = false;
    rebootScheduled = true;
    rebootRequestTime = Time{}.current();

    std::string tag(header.gitTag, strnlen(header.gitTag, sizeof(header.gitTag)));
    printf("[OtaManager]staged OK tag=%s raw=%u comp=%u, reboot scheduled\n",
           tag.c_str(),
           header.uncompressedSize,
           header.compressedSize);

    return makeJsonResponse(
        ResponseCode::OK,
        "{\"status\":\"ok\",\"msg\":\"Update verified. Rebooting to apply firmware...\",\"tag\":\"" + tag + "\"}");
}

void OtaManager::abortUpload() {
    if (!uploadActive) {
        return;
    }
    printf("[OtaManager]upload aborted at %u/%u bytes\n", receivedBytes, expectedBytes);
    restoreAfterUpload();
}
