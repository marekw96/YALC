#pragma once

struct Application;
class InternetManager;

/**
 * Runs the blocking USB CDC WebSerial configuration mode loop.
 * Handles NDJSON configuration commands and blinks the onboard CYW43 LED.
 */
void runWebSerialConfigMode(Application& app, InternetManager& internet);
