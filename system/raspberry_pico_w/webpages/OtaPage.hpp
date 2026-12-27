#pragma once

#include "Application.hpp"
#include "OtaManager.hpp"
#include "WebServer.hpp"

class OtaPage {
public:
    OtaPage(Application& app, OtaManager& otaManager);

    Response handlePage(const Request& request);
    Response handleStatus(const Request& request);

    RequestHandler getPageHandler();
    RequestHandler getStatusHandler();
    StreamRequestHandler getUploadStreamHandler();

private:
    static std::optional<Response> onUploadStart(void* obj, const Request& req, uint32_t contentLength);
    static bool onUploadChunk(void* obj, const uint8_t* data, size_t len);
    static Response onUploadFinish(void* obj);
    static void onUploadAbort(void* obj);

    Application& app;
    OtaManager& otaManager;
};
