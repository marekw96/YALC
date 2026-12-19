#pragma once

#include "InternetManager.hpp"
#include "Time.hpp"

#include <string>
#include <string_view>
#include <vector>

struct Application;
struct jsmntok;

/**
 * Non-blocking USB CDC WebSerial configuration handler.
 * Call periodic() from the main loop to process NDJSON commands
 * and advance asynchronous operations such as Wi-Fi connection tests.
 */
class WebSerialConfig {
public:
    WebSerialConfig(Application& app, InternetManager& internet);
    void periodic();

private:
    struct WifiTestState {
        bool active = false;
        NetworkType savedMode = NetworkType::ACCESS_POINT;
        std::string testedSsid;
        TimePoint start{0};
        uint32_t timeoutMs = 0;
    };

    Application& app;
    InternetManager& internet;
    std::string lineBuffer;
    bool discardUntilNewline = false;
    WifiTestState wifiTest;

    void pollSerialInput();
    void pollWifiTest();
    void processLine(std::string_view line);
    void handlePing();
    void handleGetWifi();
    void handleSetWifi(std::string_view json, const std::vector<jsmntok>& tokens);
    void handleTestWifi(std::string_view json, const std::vector<jsmntok>& tokens);
    void handleReboot();
    void restoreAfterFailedTest(NetworkType savedMode);
};
