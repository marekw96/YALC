#include "WebSerialConfig.hpp"

#include "Application.hpp"
#include "InternetManager.hpp"
#include "Storage.hpp"
#include "Time.hpp"

#include "hardware/watchdog.h"
#include "lwip/ip4_addr.h"
#include "lwip/netif.h"
#include "lwip/timeouts.h"
#include "pico/cyw43_arch.h"
#include "pico/stdio.h"
#include "pico/stdlib.h"

#define JSMN_STATIC
#define JSMN_STRICT
#include "jsmn.h"

#include <array>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr size_t MAX_LINE_LENGTH = 512;
constexpr uint64_t LED_BLINK_INTERVAL_MS = 500;
constexpr uint64_t LED_TEST_BLINK_INTERVAL_MS = 150;
constexpr uint32_t DEFAULT_WIFI_TEST_TIMEOUT_MS = 15000;
constexpr uint32_t MIN_WIFI_TEST_TIMEOUT_MS = 3000;
constexpr uint32_t MAX_WIFI_TEST_TIMEOUT_MS = 30000;
constexpr uint32_t WATCHDOG_REBOOT_DELAY_MS = 350;

struct AuthMapping {
    const char* name;
    NetworkAuth auth;
};

constexpr std::array<AuthMapping, 6> AUTH_MAPPINGS{{
    {"none", NetworkAuth::NONE},
    {"wpa", NetworkAuth::WPA},
    {"wpa2", NetworkAuth::WPA2_AES},
    {"wpa2_mixed", NetworkAuth::WPA2_MIXED},
    {"wpa3", NetworkAuth::WPA3_SAE_AES},
    {"wpa3_wpa2", NetworkAuth::WPA3_WPA2_AES},
}};

const char* authToString(NetworkAuth auth) {
    for (const auto& entry : AUTH_MAPPINGS) {
        if (entry.auth == auth) {
            return entry.name;
        }
    }
    return "none";
}

std::optional<NetworkAuth> parseAuthString(std::string_view name) {
    for (const auto& entry : AUTH_MAPPINGS) {
        if (name == entry.name) {
            return entry.auth;
        }
    }
    return std::nullopt;
}

const char* networkTypeToString(NetworkType type) {
    return type == NetworkType::STANDALONE ? "sta" : "ap";
}

std::optional<NetworkType> parseNetworkTypeString(std::string_view mode) {
    if (mode == "sta") {
        return NetworkType::STANDALONE;
    }
    if (mode == "ap") {
        return NetworkType::ACCESS_POINT;
    }
    return std::nullopt;
}

bool parseHex4(std::string_view sv, uint32_t& out) {
    if (sv.size() < 4) {
        return false;
    }
    uint32_t value = 0;
    for (size_t i = 0; i < 4; ++i) {
        const char c = sv[i];
        value <<= 4;
        if (c >= '0' && c <= '9') {
            value |= static_cast<uint32_t>(c - '0');
        } else if (c >= 'a' && c <= 'f') {
            value |= static_cast<uint32_t>(10 + (c - 'a'));
        } else if (c >= 'A' && c <= 'F') {
            value |= static_cast<uint32_t>(10 + (c - 'A'));
        } else {
            return false;
        }
    }
    out = value;
    return true;
}

void appendUtf8(std::string& out, uint32_t cp) {
    if (cp <= 0x7Fu) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        out.push_back(static_cast<char>(0xC0u | ((cp >> 6) & 0x1Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        out.push_back(static_cast<char>(0xE0u | ((cp >> 12) & 0x0Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else {
        out.push_back(static_cast<char>(0xF0u | ((cp >> 18) & 0x07u)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}

bool unescapeJsonString(std::string_view raw, std::string& out) {
    out.clear();
    out.reserve(raw.size());

    for (size_t i = 0; i < raw.size(); ++i) {
        const char c = raw[i];
        if (c != '\\') {
            out.push_back(c);
            continue;
        }

        if (i + 1 >= raw.size()) {
            return false;
        }

        const char esc = raw[++i];
        switch (esc) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                if (i + 4 >= raw.size()) {
                    return false;
                }
                uint32_t codeUnit = 0;
                if (!parseHex4(raw.substr(i + 1, 4), codeUnit)) {
                    return false;
                }
                i += 4;

                if (codeUnit >= 0xD800u && codeUnit <= 0xDBFFu) {
                    if (i + 6 >= raw.size() || raw[i + 1] != '\\' || raw[i + 2] != 'u') {
                        return false;
                    }
                    uint32_t low = 0;
                    if (!parseHex4(raw.substr(i + 3, 4), low) || low < 0xDC00u || low > 0xDFFFu) {
                        return false;
                    }
                    i += 6;
                    codeUnit = 0x10000u + (((codeUnit - 0xD800u) << 10) | (low - 0xDC00u));
                } else if (codeUnit >= 0xDC00u && codeUnit <= 0xDFFFu) {
                    return false;
                }

                // Reject embedded NUL bytes since Wi-Fi credentials are passed as C-strings.
                if (codeUnit == 0) {
                    return false;
                }

                appendUtf8(out, codeUnit);
                break;
            }
            default:
                return false;
        }
    }

    return true;
}

std::string escapeJson(std::string_view input) {
    std::string out;
    out.reserve(input.size() + 8);

    for (unsigned char c : input) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20u) {
                    char buf[7];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }

    return out;
}

void sendJsonLine(std::string_view jsonLine) {
    // Write directly via pico_stdio; std::fwrite is not wrapped by pico_stdio and buffers in newlib.
    stdio_put_string(jsonLine.data(), static_cast<int>(jsonLine.size()), true, false);
    stdio_flush();
}

void sendError(std::string_view msg) {
    std::string resp = "{\"status\":\"error\",\"msg\":\"";
    resp += escapeJson(msg);
    resp += "\"}";
    sendJsonLine(resp);
}

std::string_view tokenView(std::string_view json, const jsmntok_t& tok) {
    return json.substr(static_cast<size_t>(tok.start),
                       static_cast<size_t>(tok.end - tok.start));
}

size_t skipJsonToken(const std::vector<jsmntok_t>& tokens, size_t idx) {
    const int end = tokens[idx].end;
    size_t next = idx + 1;
    while (next < tokens.size() && tokens[next].start < end) {
        ++next;
    }
    return next;
}

bool isWhitespace(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

bool parseJsonObject(std::string_view json, std::vector<jsmntok_t>& outTokens) {
    outTokens.clear();
    if (json.empty()) {
        return false;
    }

    jsmn_parser parser;
    jsmn_init(&parser);
    const int tokenCount = jsmn_parse(&parser, json.data(), json.size(), nullptr, 0);
    if (tokenCount <= 0) {
        return false;
    }

    outTokens.resize(static_cast<size_t>(tokenCount));
    jsmn_init(&parser);
    const int parsed = jsmn_parse(&parser, json.data(), json.size(), outTokens.data(), outTokens.size());
    if (parsed <= 0) {
        outTokens.clear();
        return false;
    }
    outTokens.resize(static_cast<size_t>(parsed));

    if (outTokens[0].type != JSMN_OBJECT || skipJsonToken(outTokens, 0) != outTokens.size()) {
        outTokens.clear();
        return false;
    }

    for (size_t i = static_cast<size_t>(outTokens[0].end); i < json.size(); ++i) {
        if (!isWhitespace(json[i])) {
            outTokens.clear();
            return false;
        }
    }

    return true;
}

enum class FieldLookupResult {
    MISSING,
    FOUND,
    INVALID
};

FieldLookupResult findObjectStringField(
    std::string_view json,
    const std::vector<jsmntok_t>& tokens,
    std::string_view targetKey,
    std::string& outValue)
{
    if (tokens.empty() || tokens[0].type != JSMN_OBJECT) {
        return FieldLookupResult::INVALID;
    }

    size_t idx = 1;
    for (int pair = 0; pair < tokens[0].size; ++pair) {
        if (idx + 1 >= tokens.size()) {
            return FieldLookupResult::INVALID;
        }

        const jsmntok_t& keyTok = tokens[idx];
        if (keyTok.type != JSMN_STRING || keyTok.size != 1) {
            return FieldLookupResult::INVALID;
        }

        std::string decodedKey;
        if (!unescapeJsonString(tokenView(json, keyTok), decodedKey)) {
            return FieldLookupResult::INVALID;
        }

        const size_t valIdx = idx + 1;
        if (decodedKey == targetKey) {
            const jsmntok_t& valTok = tokens[valIdx];
            if (valTok.type != JSMN_STRING) {
                return FieldLookupResult::INVALID;
            }
            if (!unescapeJsonString(tokenView(json, valTok), outValue)) {
                return FieldLookupResult::INVALID;
            }
            return FieldLookupResult::FOUND;
        }

        idx = skipJsonToken(tokens, valIdx);
    }

    return FieldLookupResult::MISSING;
}

FieldLookupResult findObjectStringFieldWithAlias(
    std::string_view json,
    const std::vector<jsmntok_t>& tokens,
    std::string_view primaryKey,
    std::string_view aliasKey,
    std::string& outValue)
{
    const auto primary = findObjectStringField(json, tokens, primaryKey, outValue);
    if (primary != FieldLookupResult::MISSING) {
        return primary;
    }
    return findObjectStringField(json, tokens, aliasKey, outValue);
}

FieldLookupResult findObjectUIntField(
    std::string_view json,
    const std::vector<jsmntok_t>& tokens,
    std::string_view targetKey,
    uint32_t& outValue)
{
    if (tokens.empty() || tokens[0].type != JSMN_OBJECT) {
        return FieldLookupResult::INVALID;
    }

    size_t idx = 1;
    for (int pair = 0; pair < tokens[0].size; ++pair) {
        if (idx + 1 >= tokens.size()) {
            return FieldLookupResult::INVALID;
        }

        const jsmntok_t& keyTok = tokens[idx];
        if (keyTok.type != JSMN_STRING || keyTok.size != 1) {
            return FieldLookupResult::INVALID;
        }

        std::string decodedKey;
        if (!unescapeJsonString(tokenView(json, keyTok), decodedKey)) {
            return FieldLookupResult::INVALID;
        }

        const size_t valIdx = idx + 1;
        if (decodedKey == targetKey) {
            const jsmntok_t& valTok = tokens[valIdx];
            if (valTok.type != JSMN_PRIMITIVE) {
                return FieldLookupResult::INVALID;
            }
            const std::string_view raw = tokenView(json, valTok);
            if (raw.empty()) {
                return FieldLookupResult::INVALID;
            }
            uint32_t parsed = 0;
            for (char c : raw) {
                if (c < '0' || c > '9') {
                    return FieldLookupResult::INVALID;
                }
                const uint32_t digit = static_cast<uint32_t>(c - '0');
                if (parsed > (UINT32_MAX - digit) / 10u) {
                    return FieldLookupResult::INVALID;
                }
                parsed = parsed * 10u + digit;
            }
            outValue = parsed;
            return FieldLookupResult::FOUND;
        }

        idx = skipJsonToken(tokens, valIdx);
    }

    return FieldLookupResult::MISSING;
}

void handlePing() {
    sendJsonLine("{\"status\":\"ok\",\"mode\":\"config\",\"device\":\"YALC\"}");
}

void handleGetWifi(Application& app, InternetManager& internet) {
    const std::string staPasswd = app.storage->read_string("cfg/sta_passwd");
    const bool staHasPasswd = !staPasswd.empty();
    const bool apHasPasswd = !internet.getAPPassword().empty();

    std::string resp = "{\"status\":\"ok\",\"wifi_mode\":\"";
    resp += networkTypeToString(internet.getPrefferedNetworkType());
    resp += "\",\"sta_ssid\":\"";
    resp += escapeJson(internet.getSTAName());
    resp += "\",\"sta_auth\":\"";
    resp += authToString(internet.getAuth());
    resp += "\",\"sta_has_passwd\":";
    resp += staHasPasswd ? "true" : "false";
    resp += ",\"ap_ssid\":\"";
    resp += escapeJson(internet.getAPName());
    resp += "\",\"ap_auth\":\"";
    resp += authToString(internet.getAPPAuth());
    resp += "\",\"ap_has_passwd\":";
    resp += apHasPasswd ? "true" : "false";
    resp += "}";

    sendJsonLine(resp);
}

void handleSetWifi(std::string_view json, const std::vector<jsmntok_t>& tokens, Application& app, InternetManager& internet) {
    std::string wifiModeStr;
    const auto wifiModeRes = findObjectStringField(json, tokens, "wifi_mode", wifiModeStr);
    if (wifiModeRes == FieldLookupResult::INVALID) {
        sendError("invalid wifi_mode field");
        return;
    }

    std::string staSsid;
    const auto staSsidRes = findObjectStringFieldWithAlias(json, tokens, "sta_ssid", "ssid", staSsid);
    if (staSsidRes == FieldLookupResult::INVALID) {
        sendError("invalid sta_ssid field");
        return;
    }

    std::string staPasswd;
    const auto staPasswdRes = findObjectStringFieldWithAlias(json, tokens, "sta_passwd", "pass", staPasswd);
    if (staPasswdRes == FieldLookupResult::INVALID) {
        sendError("invalid sta_passwd field");
        return;
    }

    std::string staAuthStr;
    const auto staAuthRes = findObjectStringField(json, tokens, "sta_auth", staAuthStr);
    if (staAuthRes == FieldLookupResult::INVALID) {
        sendError("invalid sta_auth field");
        return;
    }

    std::string apSsid;
    const auto apSsidRes = findObjectStringField(json, tokens, "ap_ssid", apSsid);
    if (apSsidRes == FieldLookupResult::INVALID) {
        sendError("invalid ap_ssid field");
        return;
    }

    std::string apPasswd;
    const auto apPasswdRes = findObjectStringField(json, tokens, "ap_passwd", apPasswd);
    if (apPasswdRes == FieldLookupResult::INVALID) {
        sendError("invalid ap_passwd field");
        return;
    }

    std::string apAuthStr;
    const auto apAuthRes = findObjectStringField(json, tokens, "ap_auth", apAuthStr);
    if (apAuthRes == FieldLookupResult::INVALID) {
        sendError("invalid ap_auth field");
        return;
    }

    const bool hasWifiMode = (wifiModeRes == FieldLookupResult::FOUND);
    const bool hasStaSsid = (staSsidRes == FieldLookupResult::FOUND);
    const bool hasApSsid = (apSsidRes == FieldLookupResult::FOUND);

    if (!hasStaSsid && (staPasswdRes == FieldLookupResult::FOUND || staAuthRes == FieldLookupResult::FOUND)) {
        sendError("sta_ssid is required when setting STA parameters");
        return;
    }
    if (!hasApSsid && (apPasswdRes == FieldLookupResult::FOUND || apAuthRes == FieldLookupResult::FOUND)) {
        sendError("ap_ssid is required when setting AP parameters");
        return;
    }
    if (!hasWifiMode && !hasStaSsid && !hasApSsid) {
        sendError("no wifi settings provided");
        return;
    }

    // Validate all provided sections before persisting any changes.
    std::optional<NetworkType> targetMode;
    if (hasWifiMode) {
        targetMode = parseNetworkTypeString(wifiModeStr);
        if (!targetMode) {
            sendError("invalid wifi_mode");
            return;
        }
    } else if (hasStaSsid) {
        targetMode = NetworkType::STANDALONE;
    }

    NetworkAuth staAuth = NetworkAuth::NONE;
    if (hasStaSsid) {
        if (staSsid.empty() || staSsid.size() > 32) {
            sendError("sta_ssid must be 1..32 bytes");
            return;
        }

        if (staAuthRes == FieldLookupResult::FOUND) {
            const auto parsed = parseAuthString(staAuthStr);
            if (!parsed) {
                sendError("invalid sta_auth");
                return;
            }
            staAuth = *parsed;
        } else if (staPasswdRes == FieldLookupResult::FOUND) {
            staAuth = staPasswd.empty() ? NetworkAuth::NONE : NetworkAuth::WPA2_AES;
        } else {
            staAuth = internet.getAuth();
        }

        if (staPasswdRes == FieldLookupResult::MISSING && staAuth != NetworkAuth::NONE) {
            staPasswd = app.storage->read_string("cfg/sta_passwd");
        }

        const size_t maxStaPassLen = (staAuth == NetworkAuth::WPA3_SAE_AES) ? 128u : 64u;
        if (staPasswd.size() > maxStaPassLen) {
            sendError("sta_passwd exceeds maximum length");
            return;
        }
    }

    NetworkAuth apAuth = NetworkAuth::NONE;
    if (hasApSsid) {
        if (apSsid.empty() || apSsid.size() > 32) {
            sendError("ap_ssid must be 1..32 bytes");
            return;
        }

        if (apAuthRes == FieldLookupResult::FOUND) {
            const auto parsed = parseAuthString(apAuthStr);
            if (!parsed) {
                sendError("invalid ap_auth");
                return;
            }
            apAuth = *parsed;
        } else if (apPasswdRes == FieldLookupResult::FOUND) {
            apAuth = apPasswd.empty() ? NetworkAuth::NONE : NetworkAuth::WPA2_AES;
        } else {
            apAuth = internet.getAPPAuth();
        }

        if (apPasswdRes == FieldLookupResult::MISSING && apAuth != NetworkAuth::NONE) {
            apPasswd = internet.getAPPassword();
        }

        if (apAuth == NetworkAuth::NONE) {
            if (!apPasswd.empty()) {
                sendError("ap_passwd must be empty when ap_auth is none");
                return;
            }
        } else if (apPasswd.size() < 8 || apPasswd.size() > 64) {
            sendError("ap_passwd must be 8..64 bytes for encrypted AP");
            return;
        }
    }

    if (hasStaSsid) {
        internet.storeSTANetowrkData(staSsid, staPasswd, staAuth);
    }
    if (hasApSsid) {
        internet.storeAPData(apSsid, apPasswd, apAuth);
    }
    if (targetMode) {
        internet.changeNetworkType(*targetMode);
        internet.setPrefferedNetworkType(*targetMode);
    }

    sendJsonLine("{\"status\":\"ok\",\"msg\":\"saved\"}");
}

void handleTestWifi(std::string_view json, const std::vector<jsmntok_t>& tokens, InternetManager& internet) {
    if (internet.getSTAName().empty()) {
        sendError("no STA SSID saved");
        return;
    }

    uint32_t timeoutMs = DEFAULT_WIFI_TEST_TIMEOUT_MS;
    const auto timeoutRes = findObjectUIntField(json, tokens, "timeout_ms", timeoutMs);
    if (timeoutRes == FieldLookupResult::INVALID) {
        sendError("invalid timeout_ms field");
        return;
    }
    if (timeoutRes == FieldLookupResult::FOUND) {
        if (timeoutMs < MIN_WIFI_TEST_TIMEOUT_MS) {
            timeoutMs = MIN_WIFI_TEST_TIMEOUT_MS;
        } else if (timeoutMs > MAX_WIFI_TEST_TIMEOUT_MS) {
            timeoutMs = MAX_WIFI_TEST_TIMEOUT_MS;
        }
    }

    const NetworkType savedMode = internet.getPrefferedNetworkType();
    const std::string testedSsid = internet.getSTAName();

    internet.disconnectSTAForTest();

    if (!internet.connectToSTA()) {
        internet.disconnectSTAForTest();
        internet.setPrefferedNetworkType(savedMode);
        sendError("failed to start STA connection");
        return;
    }

    Time time;
    const TimePoint start = time.current();
    TimePoint lastBlink = start;
    bool ledState = true;
    cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, ledState);

    while (true) {
        cyw43_arch_poll();
        sys_check_timeouts();
        sys_check_timeouts();

        TimePoint now = time.current();
        if ((now - lastBlink).asMiliseconds() >= LED_TEST_BLINK_INTERVAL_MS) {
            ledState = !ledState;
            cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, ledState);
            lastBlink = now;
        }

        const int status = internet.pollSTALink();
        if (status == CYW43_LINK_UP) {
            const std::string ip = (netif_default != nullptr)
                ? ip4addr_ntoa(netif_ip4_addr(netif_default))
                : "";
            internet.setPrefferedNetworkType(savedMode);

            std::string resp = "{\"status\":\"ok\",\"msg\":\"connected\",\"ssid\":\"";
            resp += escapeJson(testedSsid);
            resp += "\",\"ip\":\"";
            resp += escapeJson(ip);
            resp += "\"}";
            sendJsonLine(resp);
            return;
        }

        if (status < 0) {
            internet.disconnectSTAForTest();
            internet.setPrefferedNetworkType(savedMode);
            if (status == CYW43_LINK_BADAUTH) {
                sendError("bad auth (wrong password or security mode)");
            } else if (status == CYW43_LINK_NONET) {
                sendError("network not found (SSID out of range)");
            } else {
                sendError("connection failed");
            }
            return;
        }

        if ((now - start).asMiliseconds() >= timeoutMs) {
            internet.disconnectSTAForTest();
            internet.setPrefferedNetworkType(savedMode);
            sendError("timeout waiting for Wi-Fi connection or DHCP IP");
            return;
        }

        sleep_ms(10);
    }
}

void handleReboot() {
    sendJsonLine("{\"status\":\"ok\",\"msg\":\"rebooting\"}");
    stdio_flush();
    sleep_ms(50);
    watchdog_reboot(0, SRAM_END, WATCHDOG_REBOOT_DELAY_MS);
    while (true) {
        cyw43_arch_poll();
        sys_check_timeouts();
        sleep_ms(10);
    }
}

void processLine(std::string_view line, Application& app, InternetManager& internet) {
    bool allWhitespace = true;
    for (char c : line) {
        if (!isWhitespace(c)) {
            allWhitespace = false;
            break;
        }
    }
    if (allWhitespace) {
        return;
    }

    std::vector<jsmntok_t> tokens;
    if (!parseJsonObject(line, tokens)) {
        sendError("invalid json");
        return;
    }

    std::string cmd;
    if (findObjectStringField(line, tokens, "cmd", cmd) != FieldLookupResult::FOUND) {
        sendError("missing or invalid cmd");
        return;
    }

    if (cmd == "ping") {
        handlePing();
    } else if (cmd == "get_wifi") {
        handleGetWifi(app, internet);
    } else if (cmd == "set_wifi") {
        handleSetWifi(line, tokens, app, internet);
    } else if (cmd == "test_wifi") {
        handleTestWifi(line, tokens, internet);
    } else if (cmd == "reboot") {
        handleReboot();
    } else {
        sendError("unknown command");
    }
}

} // namespace

void runWebSerialConfigMode(Application& app, InternetManager& internet) {
    Time time;
    TimePoint lastBlink = time.current();
    bool ledState = true;
    cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, ledState);

    std::string lineBuffer;
    lineBuffer.reserve(MAX_LINE_LENGTH);
    bool discardUntilNewline = false;

    while (true) {
        cyw43_arch_poll();
        sys_check_timeouts();

        TimePoint now = time.current();
        if ((now - lastBlink).asMiliseconds() >= LED_BLINK_INTERVAL_MS) {
            ledState = !ledState;
            cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, ledState);
            lastBlink = now;
        }

        int ch = PICO_ERROR_TIMEOUT;
        while ((ch = getchar_timeout_us(0)) != PICO_ERROR_TIMEOUT) {
            const char c = static_cast<char>(ch);
            if (c == '\r') {
                continue;
            }
            if (c == '\n') {
                if (discardUntilNewline) {
                    discardUntilNewline = false;
                    lineBuffer.clear();
                    continue;
                }
                processLine(lineBuffer, app, internet);
                lineBuffer.clear();
                continue;
            }

            if (discardUntilNewline) {
                continue;
            }

            if (lineBuffer.size() >= MAX_LINE_LENGTH) {
                lineBuffer.clear();
                discardUntilNewline = true;
                sendError("line too long");
                continue;
            }

            lineBuffer.push_back(c);
        }

        sleep_ms(1);
    }
}
