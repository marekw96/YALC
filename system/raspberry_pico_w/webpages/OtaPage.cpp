#include "OtaPage.hpp"

#include "BuildInfo.hpp"
#include "WebHelpers.hpp"
#include "ota/OtaLayout.hpp"
#include "static/footer.html.hpp"

#include <string>

OtaPage::OtaPage(Application& app, OtaManager& otaManager)
    : app(app), otaManager(otaManager)
{
}

Response OtaPage::handlePage(const Request& request) {
    (void)request;
    Response response;
    response.headers.push_back(Headers::ContentType::text_html);
    web::printHeader(response, app);

    response.write("<h2>Firmware Update (OTA)</h2>");
    response.write("Current tag: ").write(BuildInfo::GIT_TAG).write("<br />");
    response.write("Commit: ").write(BuildInfo::GIT_COMMIT).write("<br />");
    response.write("Build time: ").write(BuildInfo::TIME).write("<br />");
    response.write("Last OTA error: ").write(ota::errorToString(otaManager.getLastError())).write("<br />");
    response.write("Max image size: ")
        .write(std::to_string(ota::STAGING_SIZE / 1024u))
        .write(" KiB (<code>RpiPicoW_YALC.ota.bin</code>)<br /><br />");

    response.write(
        "<input id=\"otaFile\" type=\"file\" accept=\".bin\" /> "
        "<button id=\"otaBtn\" type=\"button\">Upload &amp; Update</button><br /><br />"
        "<progress id=\"otaProgress\" value=\"0\" max=\"100\" style=\"width:100%;max-width:420px;display:none;\"></progress>"
        "<p id=\"otaStatus\"></p>"
        "<script>"
        "const btn = document.getElementById('otaBtn');"
        "const input = document.getElementById('otaFile');"
        "const bar = document.getElementById('otaProgress');"
        "const statusEl = document.getElementById('otaStatus');"
        "const maxBytes = " + std::to_string(ota::STAGING_SIZE) + ";"
        "btn.addEventListener('click', () => {"
        "  const file = input.files[0];"
        "  if (!file) { statusEl.textContent = 'Select a .ota.bin file first.'; return; }"
        "  if (file.size > maxBytes) { statusEl.textContent = 'File exceeds ' + Math.floor(maxBytes / 1024) + ' KiB limit.'; return; }"
        "  btn.disabled = true;"
        "  bar.style.display = 'block';"
        "  bar.value = 0;"
        "  statusEl.textContent = 'Uploading...';"
        "  const xhr = new XMLHttpRequest();"
        "  xhr.open('POST', '/api/ota/upload', true);"
        "  xhr.setRequestHeader('Content-Type', 'application/octet-stream');"
        "  xhr.upload.onprogress = (e) => {"
        "    if (e.lengthComputable) bar.value = Math.round((e.loaded / e.total) * 100);"
        "  };"
        "  xhr.onload = () => {"
        "    try {"
        "      const data = JSON.parse(xhr.responseText);"
        "      statusEl.textContent = data.msg || xhr.responseText;"
        "    } catch (_) {"
        "      statusEl.textContent = 'HTTP ' + xhr.status + ': ' + xhr.responseText;"
        "    }"
        "    if (xhr.status >= 200 && xhr.status < 300) {"
        "      statusEl.textContent += ' Wait ~20s for flash decompression, then reload.';"
        "    } else {"
        "      btn.disabled = false;"
        "    }"
        "  };"
        "  xhr.onerror = () => {"
        "    statusEl.textContent = 'Upload failed (network error).';"
        "    btn.disabled = false;"
        "  };"
        "  xhr.send(file);"
        "});"
        "</script>");

    response.write(footer_html);
    return response;
}

Response OtaPage::handleStatus(const Request& request) {
    (void)request;
    Response response;
    response.headers.push_back({"Content-Type", "application/json"});
    std::string json = "{\"status\":\"ok\",\"ota_enabled\":true,\"tag\":\"";
    json += BuildInfo::GIT_TAG;
    json += "\",\"commit\":\"";
    json += BuildInfo::GIT_COMMIT;
    json += "\",\"build_time\":\"";
    json += BuildInfo::TIME;
    json += "\",\"max_upload_bytes\":";
    json += std::to_string(ota::STAGING_SIZE);
    json += ",\"active_slot_bytes\":";
    json += std::to_string(ota::ACTIVE_SIZE);
    json += ",\"last_error\":\"";
    json += ota::errorToString(otaManager.getLastError());
    json += "\",\"upload_active\":";
    json += otaManager.isUploadActive() ? "true" : "false";
    json += "}";
    response.write(json);
    return response;
}

RequestHandler OtaPage::getPageHandler() {
    RequestHandler req;
    req.uri = "/ota";
    req.handlerObject = this;
    req.handler = reinterpret_cast<RequestHandlerFunc>(&OtaPage::handlePage);
    return req;
}

RequestHandler OtaPage::getStatusHandler() {
    RequestHandler req;
    req.uri = "/api/ota/status";
    req.handlerObject = this;
    req.handler = reinterpret_cast<RequestHandlerFunc>(&OtaPage::handleStatus);
    return req;
}

StreamRequestHandler OtaPage::getUploadStreamHandler() {
    StreamRequestHandler req;
    req.uri = "/api/ota/upload";
    req.methods = MethodType::POST;
    req.handlerObject = this;
    req.onStart = &OtaPage::onUploadStart;
    req.onChunk = &OtaPage::onUploadChunk;
    req.onFinish = &OtaPage::onUploadFinish;
    req.onAbort = &OtaPage::onUploadAbort;
    return req;
}

std::optional<Response> OtaPage::onUploadStart(void* obj, const Request& req, uint32_t contentLength) {
    (void)req;
    return static_cast<OtaPage*>(obj)->otaManager.beginUpload(contentLength);
}

bool OtaPage::onUploadChunk(void* obj, const uint8_t* data, size_t len) {
    return static_cast<OtaPage*>(obj)->otaManager.writeChunk(data, len);
}

Response OtaPage::onUploadFinish(void* obj) {
    return static_cast<OtaPage*>(obj)->otaManager.finishUpload();
}

void OtaPage::onUploadAbort(void* obj) {
    static_cast<OtaPage*>(obj)->otaManager.abortUpload();
}
