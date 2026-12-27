#include "WebServer.hpp"
#include "converts.hpp"
#include "lwipopts.h"
#include <cctype>

enum class ParseResult {
    DONE,
    IN_PROGRESS,
    ERROR
};

struct httpState {
    WebServer* webserver;
    tcp_pcb* socket;
    int tries;
    char payload[12*1024];
    uint32_t parsed;
    uint32_t payloadSize;
    ParseResult parseResult;
    bool streamActive;
    bool responseSent;
    const StreamRequestHandler* streamHandler;
    uint32_t streamRemaining;
};

const char* to_char(ParseResult result){
    switch(result) {
        case ParseResult::DONE:
            return "DONE";
        case ParseResult::IN_PROGRESS:
            return "IN_PROGRESS";
        case ParseResult::ERROR:
            return "ERROR";
        default:
            return "???";
    }
}

struct ParseProgress {
    ParseResult result;
    uint32_t end_at = 0;
};

static err_t close_connection(tcp_pcb* pcb, httpState * hs, bool abort = false);

ParseProgress parseHttpVersion(Request& request, char* data, uint32_t data_size) {
    if(data_size < 8)
        return {ParseResult::IN_PROGRESS, 0};

    if(data[0] != 'H'
       || data[1] != 'T'
       || data[2] != 'T'
       || data[3] != 'P'
       || data[4] != '/')
        return {ParseResult::ERROR, 0};

    if(data[5] == '1'
       && data[6] == '.'
       && data[7] == '1') {
        request.version = Version::HTTP_1_1;
    }
    else if(data[5] == '1'
            && data[6] == '.'
            && data[7] == '0'){
        request.version = Version::HTTP_1_1;
    }
    else{
        request.version = Version::OTHER;
    }

    return {ParseResult::DONE, 7};
}

ParseProgress parseUri(Request& request, char* data, uint32_t data_size) {
    auto max_size = data_size < 256 ? data_size : 256;

    uint32_t i = 0;
    for(i; i < max_size && data[i] != ' ' && data[i] != '?'; ++i) { }
    request.uri = std::string(data, i);

    return {ParseResult::DONE, i};
}

ParseProgress parseMethod(Request& request, char* data, uint32_t data_size) {
    if(data_size < 3)
        return {ParseResult::IN_PROGRESS, 0};

    if(data[0] == 'G' && data[1] == 'E' && data[2] == 'T'){
        request.method = MethodType::GET;
        return {ParseResult::DONE, 3};
    }
    else if(data_size >= 4 && data[0] == 'P' && data[1] == 'O' && data[2] == 'S' && data[3] == 'T'){
        request.method = MethodType::POST;
        return {ParseResult::DONE, 4};
    }
    else if(data_size >= 4 && data[0] == 'H' && data[1] == 'E' && data[2] == 'A' && data[3] == 'D'){
        request.method = MethodType::HEAD;
        return {ParseResult::DONE, 4};
    }
    else if(data[0] == 'P' && data[1] == 'U' && data[2] == 'T'){
        request.method = MethodType::PUT;
        return {ParseResult::DONE, 3};
    }
    else if(data_size >= 6 && data[0] == 'D' && data[1] == 'E' && data[2] == 'L' && data[3] == 'E' && data[4] == 'T' && data[5] == 'E'){
        request.method = MethodType::DELETE;
        return {ParseResult::DONE, 6};
    }
    else if(data_size >= 7 && data[0] == 'O' && data[1] == 'P' && data[2] == 'T' && data[3] == 'I' && data[4] == 'O' && data[5] == 'N' && data[6] == 'S'){
        request.method = MethodType::OPTIONS;
        return {ParseResult::DONE, 7};
    }
    else if(data_size >= 5 && data[0] == 'T' && data[1] == 'R' && data[2] == 'A' && data[3] == 'C' && data[4] == 'E'){
        request.method = MethodType::TRACE;
        return {ParseResult::DONE, 5};
    }
    else if(data_size >= 7 && data[0] == 'C' && data[1] == 'O' && data[2] == 'N' && data[3] == 'N' && data[4] == 'E' && data[5] == 'C' && data[6] == 'T'){
        request.method = MethodType::CONNECT;
        return {ParseResult::DONE, 7};
    }
    else if(data_size >= 5 && data[0] == 'P' && data[1] == 'A' && data[2] == 'T' && data[3] == 'C' && data[4] == 'H'){
        request.method = MethodType::PATCH;
        return {ParseResult::DONE, 5};
    }
    else {
        request.method = MethodType::OTHER_WRONG;
        return {ParseResult::ERROR, 0};
    }
}

ParseProgress parseHeader(Request& request, char* data, uint32_t data_size) {
    if(data_size < 2)
        return {ParseResult::IN_PROGRESS, 0};

    //printf("parseHeader  data[0] %d data[1] %d\n",data[0], data[1]);
    if(data[0] == '\r' && data[1] == '\n')
        return {ParseResult::DONE, 2};

    //Find name
    auto separator_pos = 0u;
    for(; separator_pos < data_size && data[separator_pos] != ':' && data[separator_pos] != '\r' && data[separator_pos] != '\n'; ++separator_pos){}
    //printf("separator_pos %d\n", separator_pos);

    if(separator_pos == data_size)
        return {ParseResult::IN_PROGRESS, 0};
    if(data[separator_pos] != ':')
        return {ParseResult::ERROR, 0};

    //Find value
    auto value_start = separator_pos + 1;
    while(value_start < data_size && (data[value_start] == ' ' || data[value_start] == '\t')) {
        ++value_start;
    }

    auto value_end = value_start;
    while(value_end < data_size && data[value_end] != '\r' && data[value_end] != '\n') {
        ++value_end;
    }

    if(value_end == data_size)
        return {ParseResult::IN_PROGRESS, 0};

    uint32_t line_end = value_end;
    if(data[line_end] == '\r') {
        if(line_end + 1 >= data_size)
            return {ParseResult::IN_PROGRESS, 0};
        if(data[line_end + 1] == '\n')
            line_end += 2;
        else
            line_end += 1;
    } else {
        line_end += 1;
    }

    Header newHeader;
    newHeader.name = std::string(data, separator_pos);
    newHeader.value = std::string(data + value_start, value_end - value_start);

    request.headers.push_back(newHeader);

    return {ParseResult::IN_PROGRESS, line_end};
}

std::string escapeHTML(const std::string& data) {
    struct pair {std::string key; char value;};
    static pair pairs[] = {
        {"20", ' '},
        {"21", '!'},
        {"22", '"'},
        {"23", '#'},
        {"24", '$'},
        {"25", '%'},
        {"26", '&'},
        {"27", '\''},
        {"28", '('},
        {"29", ')'},
        {"2A", '*'},
        {"2B", '+'},
        {"2C", ','},
        {"2D", '-'},
        {"2E", '.'},
        {"2F", '/'},
        {"3A", ':'},
        {"3B", ';'},
        {"3C", '<'},
        {"3D", '='},
        {"3E", '>'},
        {"3F", '?'},
        {"40", '@'},
        {"5B", '['},
        {"5C", '\\'},
        {"5D", ']'},
        {"5E", '^'},
        {"5F", '_'},
        {"60", '`'},
        {"7B", '{'},
        {"7C", '|'},
        {"7D", '}'},
        {"7E", '~'},
        {"0A", '\n'},
        {"0D", '\r'},
        {"09", '\t'},
    };

    auto findReplace = [](const std::string& key) -> char {
        for(const auto& item: pairs){
            if(key == item.key) {
                return item.value;
            }
        }

        printf("[WebServer] Unable to find encoded value %s\n", key.c_str());
        return ' ';
    };

    std::string output;
    output.reserve(data.size());

    std::string tmp;
    bool parsingChar = false;

    for(auto letter : data) {
        if(letter == '%') {
            parsingChar = true;
        }
        else if(letter == '+') {
            output.push_back(' ');
        }
        else if(parsingChar) {
            tmp.push_back(letter);

            if(tmp.size() >= 2) {
                auto replace = findReplace(tmp);
                output.push_back(replace);
                tmp = "";
                parsingChar = false;
            }
        }
        else {
            output.push_back(letter);
        }
    }

    //printf("escapeHTML before: %s\n", data.c_str());
    //printf("escapeHTML after : %s\n", output.c_str());

    return output;
}

ParseProgress parseParameters(Request& request, char* data, uint32_t data_size, Parameter::Type type) {
    if(data_size == 0)
        return {ParseResult::DONE, 0};

    if(data[0] == ' ' || data[0] == 0)
        return {ParseResult::DONE, 1};

    if(data[0] == '&')
        return {ParseResult::IN_PROGRESS, 1};

    //Find and copy name
    auto separator_pos = 0u;
    for(; separator_pos < data_size && data[separator_pos] != '='  && data[separator_pos] != ' ' && data[separator_pos] != 0; ++separator_pos){}

    //printf("data_size %d\n", data_size);
    //printf("separator_pos %d\n", separator_pos);

    if(separator_pos == data_size)
        return {ParseResult::ERROR, 0};
    if(separator_pos == 0)
        return {ParseResult::DONE, 0};

    //Find and copy value
    auto* data2 = data + separator_pos + 1;
    data_size -= separator_pos + 1;
    auto value_pos = 0u;
    for(; value_pos < data_size && data2[value_pos] != '&' && data2[value_pos] != ' ' && data2[value_pos] != 0; ++value_pos){}

    // printf("value_pos %d\n", value_pos);
    // printf("data_size %d\n", data_size);
    // printf("data2[value_pos-1] %c\n", data2[value_pos-1]);
    // printf("data2[value_pos-1] %d\n", data2[value_pos-1]);
    // printf("data2[value_pos] %c\n", data2[value_pos]);
    // printf("data2[value_pos] %d\n", data2[value_pos]);
    // printf("end %d\n", separator_pos + 1 + value_pos);

    if(type == Parameter::Type::GET && value_pos == data_size)
        return {ParseResult::ERROR, 0};
    if(value_pos == 0)
        return {ParseResult::DONE, 0};

    Parameter newParameter;
    newParameter.type = type;
    newParameter.name = escapeHTML(std::string(data, separator_pos));
    newParameter.value = escapeHTML(std::string(data2, value_pos));
    request.parameters.push_back(newParameter);

    //printf("Added new parameter: %s -> %s\n", newParameter.name.c_str(), newParameter.value.c_str());

    return {ParseResult::IN_PROGRESS, separator_pos+ value_pos+1};
}

ParseProgress parseHeaders(char* data, uint32_t data_size, Request& request) {
    constexpr int CLFR_SIZE = 2;
    auto offset = 0u;
    auto result = parseMethod(request, data, data_size);
    if(result.result != ParseResult::DONE)
        return {result.result, offset};
    offset += result.end_at + 1;
    if(offset >= data_size)
        return {ParseResult::IN_PROGRESS, 0};

    result = parseUri(request, data + offset, data_size - offset);
    if(result.result == ParseResult::ERROR)
        return {ParseResult::ERROR, offset};
    offset += result.end_at;
    if(offset >= data_size)
        return {ParseResult::IN_PROGRESS, 0};

    if(data[offset] == '?'){
        result.result = ParseResult::IN_PROGRESS;
        ++offset;
        auto maxParameters = 32;
        for(int i = 0; i < maxParameters && offset < data_size; ++i) {
            result = parseParameters(request, data + offset, data_size - offset, Parameter::Type::GET);
            if(result.result != ParseResult::IN_PROGRESS)
                break;

            offset += result.end_at;
        }
    }
    ++offset;
    if(offset >= data_size)
        return {ParseResult::IN_PROGRESS, 0};

    result = parseHttpVersion(request, data + offset, data_size - offset);
    if(result.result != ParseResult::DONE)
        return {result.result, offset};
    offset += result.end_at + 1 + CLFR_SIZE;

    result.result = ParseResult::IN_PROGRESS;
    constexpr int maxHeaders = 64;
    for(int i = 0; i < maxHeaders; ++i){
        if(offset >= data_size) {
            result.result = ParseResult::IN_PROGRESS;
            break;
        }

        result = parseHeader(request, data + offset, data_size - offset);
        if(result.result != ParseResult::IN_PROGRESS) {
            if(result.result == ParseResult::DONE) {
                offset += result.end_at;
            }
            break;
        }

        offset += result.end_at;
    }

    return {result.result, offset};
}

uint32_t strlen(const char* str) {
    uint32_t len = 0;
    for(len; str[len] != 0; ++len){}
    return len;
}

Response WebServer::prepareResponse(tcp_pcb* pcb, const Request& request) {
    for(auto& handler: handlers){
        auto uri = handler.uri;
        bool capture = false;
        if(uri.back() == '*') {
            uri.pop_back();
            uri.pop_back();
            capture = true;
        }

        if(capture?request.uri.find(uri) == 0: uri == request.uri)
        {
            return handler.handler(handler.handlerObject, request);
        }
    }

    return defaultHandler.handler(defaultHandler.handlerObject, request);
}

const StreamRequestHandler* WebServer::findStreamHandler(const std::string& uri, MethodType method) const {
    for (const auto& handler : streamHandlers) {
        if ((handler.methods & static_cast<uint32_t>(method)) == 0) {
            continue;
        }
        auto pattern = handler.uri;
        bool capture = false;
        if (pattern.size() >= 2 && pattern.back() == '*') {
            pattern.pop_back();
            pattern.pop_back();
            capture = true;
        }
        if (capture ? uri.find(pattern) == 0 : pattern == uri) {
            return &handler;
        }
    }
    return nullptr;
}

static const char* statusReason(ResponseCode code) {
    switch (code) {
        case ResponseCode::OK: return "OK";
        case ResponseCode::BAD_REQUEST: return "Bad Request";
        case ResponseCode::NOT_FOUND: return "Not Found";
        case ResponseCode::CONFLICT: return "Conflict";
        case ResponseCode::LENGTH_REQUIRED: return "Length Required";
        case ResponseCode::REQUEST_ENTITY_TOO_LARGE: return "Payload Too Large";
        case ResponseCode::INTERNAL_SERVER_ERROR: return "Internal Server Error";
        case ResponseCode::INSUFFICIENT_STORAGE: return "Insufficient Storage";
        default: return "OK";
    }
}

static err_t sendHeaders(tcp_pcb* pcb, const Response& response) {
    std::string headers = "HTTP/1.1 " + std::to_string(static_cast<int>(response.code)) + " "
                          + statusReason(response.code) + "\r\n"
                          "Server: YALC webserver\r\n";

    for(const auto& header: response.headers)
        headers +=  header.name + std::string(": ") + header.value + "\r\n";

    headers += "Content-Length: " + std::to_string(response.payload.size()) + "\r\n"
               "\r\n";

    tcp_write(pcb, headers.c_str(), headers.size(), TCP_WRITE_FLAG_COPY);
    tcp_output(pcb);

    return ERR_OK;
}

static err_t sendResponse(tcp_pcb* pcb, const Response& response){
    tcp_write(pcb, response.payload.c_str(), response.payload.size(), TCP_WRITE_FLAG_COPY);
    tcp_output(pcb);

    return ERR_OK;
}

static bool equalsIgnoreCase(const std::string& a, const char* b) {
    size_t i = 0;
    for(; i < a.size() && b[i] != '\0'; ++i) {
        if(std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
            return false;
    }
    return i == a.size() && b[i] == '\0';
}

static ParseProgress parsePOST(char* data, uint32_t size, Request& request) {
    uint32_t contentLength = size;

    for(const auto& header: request.headers) {
        if(equalsIgnoreCase(header.name, "Content-Length")) {
            auto parsedLength = to_uint32(header.value);
            if(!parsedLength)
                return {ParseResult::ERROR, 0};
            contentLength = *parsedLength;
            break;
        }
    }

    if(contentLength == 0) {
        return {ParseResult::DONE, 0};
    }

    if(contentLength > size) {
        return {ParseResult::IN_PROGRESS, 0};
    }

    ParseProgress result;
    result.result = ParseResult::IN_PROGRESS;
    result.end_at = 0;
    auto maxParameters = 32;
    for(int i = 0; i < maxParameters; ++i) {
        auto partialResult = parseParameters(request, data + result.end_at, contentLength - result.end_at, Parameter::Type::POST);
        if(partialResult.result != ParseResult::IN_PROGRESS)
            break;

        result.end_at += partialResult.end_at;

        if(result.end_at >= contentLength)
            break;
    }

    result.result = ParseResult::DONE;
    return result;
}

static void sendFinalResponse(tcp_pcb* pcb, httpState* hs, const Response& response) {
    hs->streamActive = false;
    hs->streamHandler = nullptr;
    hs->streamRemaining = 0;
    hs->responseSent = true;
    sendHeaders(pcb, response);
    sendResponse(pcb, response);
}

static bool feedStreamBytes(tcp_pcb* pcb, httpState* hs, const uint8_t* data, size_t len) {
    if (len == 0 || hs->streamRemaining == 0) {
        return true;
    }
    const size_t accepted = len < hs->streamRemaining ? len : hs->streamRemaining;
    if (!hs->streamHandler->onChunk(hs->streamHandler->handlerObject, data, accepted)) {
        Response response = hs->streamHandler->onFinish(hs->streamHandler->handlerObject);
        sendFinalResponse(pcb, hs, response);
        return false;
    }
    hs->streamRemaining -= static_cast<uint32_t>(accepted);
    return true;
}

static bool feedStreamFromPbuf(tcp_pcb* pcb, httpState* hs, pbuf* p, uint32_t startOffset) {
    uint8_t chunkBuf[512];
    uint32_t offset = startOffset;
    while (offset < p->tot_len && hs->streamActive && hs->streamRemaining > 0) {
        uint32_t toRead = p->tot_len - offset;
        if (toRead > sizeof(chunkBuf)) {
            toRead = sizeof(chunkBuf);
        }
        if (toRead > hs->streamRemaining) {
            toRead = hs->streamRemaining;
        }
        pbuf_copy_partial(p, chunkBuf, static_cast<u16_t>(toRead), static_cast<u16_t>(offset));
        if (!feedStreamBytes(pcb, hs, chunkBuf, toRead)) {
            return false;
        }
        offset += toRead;
    }
    return true;
}

static err_t http_recv(void *arg, tcp_pcb *pcb, pbuf *p, err_t err)
{
    httpState *hs = (httpState *)arg;
    //printf("http_recv: len %d, tot_len %d \n", p->len, p->tot_len);

    if ((err != ERR_OK) || (p == NULL) || (hs == NULL)) {
        /* error or closed by other side? */
        if (p != NULL) {
            /* Inform TCP that we have taken the data. */
            tcp_recved(pcb, p->tot_len);
            pbuf_free(p);
        }
        close_connection(pcb, hs);
        return ERR_OK;
    }

    if (hs->responseSent) {
        tcp_recved(pcb, p->tot_len);
        pbuf_free(p);
        return ERR_OK;
    }

    if (hs->streamActive) {
        hs->tries = 0;
        const bool ok = feedStreamFromPbuf(pcb, hs, p, 0);
        tcp_recved(pcb, p->tot_len);
        pbuf_free(p);
        if (ok && hs->streamActive && hs->streamRemaining == 0) {
            Response response = hs->streamHandler->onFinish(hs->streamHandler->handlerObject);
            sendFinalResponse(pcb, hs, response);
        }
        return ERR_OK;
    }

    constexpr uint32_t maxPayload = sizeof(hs->payload) - 1;
    uint32_t available = hs->payloadSize < maxPayload ? maxPayload - hs->payloadSize : 0;
    uint32_t toCopy = p->tot_len < available ? p->tot_len : available;
    if(toCopy > 0) {
        pbuf_copy_partial(p, hs->payload + hs->payloadSize, toCopy, 0);
        hs->payloadSize += toCopy;
    }
    hs->payload[hs->payloadSize] = 0;

    Request request;
    auto result = parseHeaders(hs->payload, hs->payloadSize, request);
    hs->parsed = result.end_at;
    printRequestLight(request);

    if(result.result == ParseResult::DONE) {
        const StreamRequestHandler* streamHandler =
            hs->webserver->findStreamHandler(request.uri, request.method);
        if (streamHandler != nullptr) {
            uint32_t contentLength = 0;
            bool hasContentLength = false;
            bool invalidLength = false;
            for (const auto& header : request.headers) {
                if (equalsIgnoreCase(header.name, "Content-Length")) {
                    hasContentLength = true;
                    auto parsedLength = to_uint32(header.value);
                    if (!parsedLength) {
                        invalidLength = true;
                    } else {
                        contentLength = *parsedLength;
                    }
                    break;
                }
            }

            if (!hasContentLength || invalidLength) {
                tcp_recved(pcb, p->tot_len);
                pbuf_free(p);
                Response resp;
                resp.code = hasContentLength ? ResponseCode::BAD_REQUEST : ResponseCode::LENGTH_REQUIRED;
                resp.headers.push_back({"Content-Type", "application/json"});
                resp.write(hasContentLength
                    ? "{\"status\":\"error\",\"msg\":\"invalid Content-Length\"}"
                    : "{\"status\":\"error\",\"msg\":\"Content-Length required\"}");
                sendFinalResponse(pcb, hs, resp);
                return ERR_OK;
            }

            auto startErr = streamHandler->onStart(streamHandler->handlerObject, request, contentLength);
            if (startErr.has_value()) {
                tcp_recved(pcb, p->tot_len);
                pbuf_free(p);
                sendFinalResponse(pcb, hs, *startErr);
                return ERR_OK;
            }

            hs->streamActive = true;
            hs->streamHandler = streamHandler;
            hs->streamRemaining = contentLength;
            hs->tries = 0;

            bool ok = true;
            if (hs->payloadSize > hs->parsed) {
                ok = feedStreamBytes(
                    pcb,
                    hs,
                    reinterpret_cast<const uint8_t*>(hs->payload + hs->parsed),
                    hs->payloadSize - hs->parsed);
            }
            if (ok && hs->streamActive && toCopy < p->tot_len) {
                ok = feedStreamFromPbuf(pcb, hs, p, toCopy);
            }

            tcp_recved(pcb, p->tot_len);
            pbuf_free(p);

            if (ok && hs->streamActive && hs->streamRemaining == 0) {
                Response response = hs->streamHandler->onFinish(hs->streamHandler->handlerObject);
                sendFinalResponse(pcb, hs, response);
            }
            return ERR_OK;
        }
    }

    tcp_recved(pcb, p->tot_len);
    pbuf_free(p);

    if(result.result == ParseResult::DONE && request.method == MethodType::POST) {
        result = parsePOST(hs->payload + hs->parsed, hs->payloadSize - hs->parsed, request);
    }

    if(result.result == ParseResult::DONE) {
        auto response = hs->webserver->prepareResponse(pcb, request);
        sendFinalResponse(pcb, hs, response);
    }

    return ERR_OK;
}

static void abortStreamIfActive(httpState* hs) {
    if (hs != NULL && hs->streamActive && hs->streamHandler != nullptr && hs->streamHandler->onAbort != nullptr) {
        hs->streamActive = false;
        hs->streamHandler->onAbort(hs->streamHandler->handlerObject);
        hs->streamHandler = nullptr;
    }
}

static void http_err(void *arg, err_t err)
{
    httpState *hs = (httpState *)arg;
    printf("http_err\n");

    if (hs != NULL) {
        abortStreamIfActive(hs);
        mem_free(hs);
    }
}

static err_t close_connection(tcp_pcb* pcb, httpState * hs, bool abort) {
    tcp_arg(pcb, NULL);
    tcp_recv(pcb, NULL);
    tcp_err(pcb, NULL);
    tcp_poll(pcb, NULL, 0);
    tcp_sent(pcb, NULL);
    if(!abort){
        tcp_close(pcb);
    }
    else{
        tcp_abort(pcb);
    }

    abortStreamIfActive(hs);
    if (hs != NULL) {
        mem_free(hs);
    }

    return ERR_OK;
}

static err_t http_poll(void *arg, tcp_pcb *pcb)
{
    httpState *hs = (httpState *)arg;
    printf("http_poll\n");

    if(hs == NULL) {
        return close_connection(pcb, hs);
    }

    const int maxTries = hs->streamActive ? 20 : 5;
    if(hs->tries >= maxTries){
        printf("Max tries. Closing\n");
        return close_connection(pcb, hs);
    }

    ++hs->tries;

    return ERR_OK;
}

static err_t http_sent(void *arg, tcp_pcb *pcb, u16_t len)
{
    httpState *hs = (httpState *)arg;

    if (hs == NULL || !hs->responseSent) {
        return ERR_OK;
    }

    close_connection(pcb, hs, false);

    return ERR_OK;
}

static err_t tcp_accept(void *arg, tcp_pcb *newpcb, err_t err)
{
    WebServer* server = reinterpret_cast<WebServer*>(arg);

    if ((err != ERR_OK) || (newpcb == NULL) || (arg == NULL)) {
        return ERR_VAL;
    }

    httpState* state = (httpState*)mem_malloc(sizeof(httpState));
    if(!state){
        printf("Failed to allocated state\n");
        return ERR_MEM;
    }

    state->socket = newpcb;
    state->webserver = server;
    state->tries = 0;
    state->parseResult = ParseResult::IN_PROGRESS;
    state->payloadSize = 0;
    state->parsed = 0;
    state->streamActive = false;
    state->responseSent = false;
    state->streamHandler = nullptr;
    state->streamRemaining = 0;
    tcp_arg(newpcb, state);

    tcp_recv(newpcb, http_recv);
    tcp_err(newpcb, http_err);
    tcp_poll(newpcb, http_poll, 4);
    tcp_sent(newpcb, http_sent);

    return ERR_OK;
}

Response default404Handler(void* obj, const Request& request) {
    Response response;
    response.headers.push_back(Headers::ContentType::text_html);
    response.write("404 - Page not found!");

    return response;
}

bool WebServer::init(uint16_t port)
{
    socket = tcp_new();
    if(!socket) {
        printf("Failed tcp_new\n");
        return false;
    }

    if(tcp_bind(socket, IP_ANY_TYPE, port) != ERR_OK){
        printf("Failed tcp_bind\n");
        return false;
    }

    socket =  tcp_listen(socket);
    if(!socket) {
        printf("Failed tcp_listen\n");
        return false;
    }

    tcp_arg(socket, this);
    tcp_accept(socket, tcp_accept);

    defaultHandler = {"/", default404Handler, nullptr};

    printf("Setup webserver on port %d\n", port);
    return true;
}

void WebServer::registerHandler(RequestHandler handler)
{
    handlers.push_back(handler);
}

void WebServer::registerStreamHandler(StreamRequestHandler handler)
{
    streamHandlers.push_back(handler);
}

void WebServer::registerDefaultHandler(RequestHandler handler)
{
    defaultHandler = handler;
}

Response &Response::write(const std::string &data)
{
    payload += data;

    return *this;
}

OptionalRef<const Parameter> Request::getParameter(const std::string &name) const
{
    for(auto& param: parameters){
        if(param.name == name){
            return {param};
        }
    }

    return {};
}
