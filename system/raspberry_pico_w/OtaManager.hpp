#pragma once

#include "Application.hpp"
#include "Time.hpp"
#include "WebServer.hpp"
#include "ota/OtaLayout.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

class OtaManager {
public:
    explicit OtaManager(Application& app);

    void init();
    void periodic();

    std::optional<Response> beginUpload(uint32_t contentLength);
    bool writeChunk(const uint8_t* data, size_t len);
    Response finishUpload();
    void abortUpload();

    bool isUploadActive() const { return uploadActive; }
    ota::OtaError getLastError() const { return lastError; }
    uint32_t getBytesReceived() const { return receivedBytes; }
    uint32_t getExpectedBytes() const { return expectedBytes; }

private:
    bool flushSector(bool padWithFF);
    void failUpload(ResponseCode code, const char* msg);
    void restoreAfterUpload();
    static Response makeJsonResponse(ResponseCode code, const std::string& json);

    Application& app;
    ota::StateRecord currentState{};
    ota::OtaError lastError = ota::OtaError::NONE;

    bool uploadActive = false;
    bool uploadFailed = false;
    bool savedAnimationEnabled = true;
    bool vmDeinitialized = false;
    ResponseCode uploadErrorCode = ResponseCode::INTERNAL_SERVER_ERROR;
    std::string uploadErrorMsg;

    uint32_t expectedBytes = 0;
    uint32_t receivedBytes = 0;
    uint32_t writeOffset = ota::STAGING_OFFSET;
    uint32_t sectorPos = 0;
    uint8_t sectorBuf[ota::FLASH_SECTOR_BYTES]{};

    bool rebootScheduled = false;
    TimePoint rebootRequestTime{0};
};
