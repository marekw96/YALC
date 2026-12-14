#include <stdio.h>
#include "pico/stdlib.h"

#include "Time.hpp"
#include "ws2812/ws2812.hpp"
#include "ws2812/LedString_ws2812.hpp"
#include "ws2812/LedStringCombined.hpp"
#include "../pythonAnimations/AnimationEngine.hpp"

#include "InternetManager.hpp"
#include "WebServer.hpp"
#include "lwip/init.h"
#include "pico/cyw43_arch.h"
#include "Application.hpp"
#include "EffectsManager.hpp"
#include "LedsConfiguration.hpp"
#include "InputManager.hpp"
#include "inputs/DigitalInput.hpp"
#include "inputs/NCInput.hpp"

#include "MqttManager.hpp"

#include "webpages/ConnectionSettings.hpp"
#include "webpages/EffectsPage.hpp"
#include "webpages/IndexPage.hpp"
#include "webpages/LedsConfigurationPage.hpp"
#include "webpages/RebootPage.hpp"
#include "webpages/MqttHaSettings.hpp"
#include "webpages/api/PowerApi.hpp"
#include "webpages/api/BrightnessApi.hpp"

#include "UDPSocket.hpp"
#include "Discover.hpp"
#include "WebSerialConfig.hpp"
#include "BuildInfo.hpp"

Application application;

void disableAnimationHandler(Application& app)
{
    printf("disableAnimationHandler\n");

    for(auto i = 0u; i < app.display->ledsCount(); ++i)
        app.display->setPixel(i, 0, 0, 0);
    app.display->forceUpdate();

    app.isAnimationEnabled = false;
    app.mqttManager->publishDisabled();
    saveApplicationState(app);
}

void enableAnimationHandler(Application& app)
{
    printf("enableAnimationHandler\n");

    app.isAnimationEnabled = true;
    app.mqttManager->publishEnabled();
    saveApplicationState(app);
}

void core_with_non_rt_stuff() {
    Time time;
    InternetManager internet(application);
    WebServer webServer;
    LedsConfiguration ledsConfiguration(application);
    InputManager inputManager(application);
    UDPSocket udpSocket;
    Discover::DeviceDescription description{.name = {'L', 'E','D', 'Y'}, .type = Discover::Type::LEDS};
    Discover::SocketFunctions socketBroadcastFunctions;
    MqttManager mqttManager(application);

    socketBroadcastFunctions.obj = &udpSocket;
    socketBroadcastFunctions.sendBroadcast = reinterpret_cast<Discover::SendUDPPacketFunctionType>(&UDPSocket::sendBroadcast);
    //Discover::Sender discoverMessanger(description, {}, socketBroadcastFunctions);

    application.internetManager = &internet;
    application.ledsConfiguration = &ledsConfiguration;
    application.inputManager = &inputManager;
    application.mqttManager = &mqttManager;

    internet.init();
    ledsConfiguration.init();

    if(internet.getPrefferedNetworkType() == NetworkType::STANDALONE) {
        internet.connectToSTA();
    }
    else{
        internet.enableAPMode();
    }
    webServer.init(80);

    ConnectionSettingsPage connectionSettingsPage(application);
    EffectsPage effectsPage(application);
    IndexPage indexPage(application);
    LedsConfigurationPage ledsConfigurationPage(application);
    RebootPage rebootPage(application);
    MqttHaSettingsPage mqttHaSettingsPage(application);
    PowerApi powerApi(application);
    BrightnessApi brightnessApi(application);

    webServer.registerHandler(connectionSettingsPage.getHandler());
    webServer.registerHandler(effectsPage.getHandler());
    webServer.registerHandler(ledsConfigurationPage.getHandler());
    webServer.registerHandler(rebootPage.getHandler());
    webServer.registerHandler(indexPage.getHandler());
    webServer.registerHandler(mqttHaSettingsPage.getHandler());
    webServer.registerHandler(powerApi.getHandler());
    webServer.registerHandler(brightnessApi.getHandler());

    DigitalInput digitalInput_7("DigitalPin 7", 7);
    NCInput NCInputDigital("N/C", InputType::DIGITAL);
    NCInput NCInputAnalog("N/C", InputType::ANALOG);
    inputManager.registerInput(NCInputAnalog.getHandler());
    inputManager.registerInput(NCInputDigital.getHandler());
    inputManager.registerInput(digitalInput_7.getHandler());

    LedString_ws2812 ledString1(0, ledsConfiguration.getPixelsFor(0), to_colorOrder(ledsConfiguration.getColorConfig(0)));
    LedString_ws2812 ledString2(1, ledsConfiguration.getPixelsFor(1), to_colorOrder(ledsConfiguration.getColorConfig(1)));
    LedStringCombined ledStrings(ledString1, ledString2, application);
    application.display = &ledStrings;

    AnimationEngine vm(ledStrings);
    application.animationEngine = &vm;

    application.disableAnimation = disableAnimationHandler;
    application.enableAnimation = enableAnimationHandler;

    mqttManager.init();

    ledStrings.init();

    auto code = application.effectsManager->getEffectCode(application.effectsManager->getSelectedEffectId());
    vm.changeAnimation(code);

    application.effectsManager->restartedEffects();

    auto current = time.current();
    while(true) {
        auto diff = time.current() - current;
        current = time.current();
        internet.periodic();

        if(application.isAnimationEnabled)
        {
            ledStrings.update();
            vm.periodic(diff);
            application.effectsManager->periodic(diff);
        }

        if(application.effectsManager->hasEffectChanged()) {
            printf("MAIN changing effect\n");
            code = application.effectsManager->getEffectCode(application.effectsManager->getSelectedEffectId());
            vm.changeAnimation(code);
            application.effectsManager->restartedEffects();
            printf("Main effect restarted\n");
        }

        const auto& effectDescription = application.effectsManager->getEffectDescription(application.effectsManager->getSelectedEffectId());
        for(const auto& inputConnection : effectDescription.inputs){
            auto value = application.inputManager->getValue(inputConnection.deviceInputName);
            vm.handleInput(inputConnection.description.name, value);
        }

        mqttManager.periodic();
    }

    internet.deinit();
}

void delayStartup() {

    for(int i = 2; i >= 0; --i) {
        sleep_ms(1000);
        printf("wait %d...\n", i);
    }

}

void initStorage(Storage& storage) {
    application.storage = &storage;

    if(!application.storage->init(Storage::DO_NOT_FORMAT)) {
        printf("Failed to init storage \n");
        if(application.storage->init(Storage::FORMAT)) {
            printf("Formated ok!\n");
        }
        else{
            printf("Failed to format again!!");
            delayStartup();
            printf("Failed to format again!!");
        }
    }

    if(storage.read_uint32_t("cfg/init") != 1) {
        storage.makeDir("cfg");
        storage.store("cfg/wifi_mode", 0u);
        storage.store("cfg/ap_ssid", std::string("YALC"));
        storage.store("cfg/ap_passwd", std::string("12345678"));
        storage.store("cfg/leds", "0\n100");
        storage.store("cfg/init", 1);
    }
}

constexpr uint CONFIG_MODE_GPIO = 8;

int main() {
    stdio_init_all();

    gpio_init(CONFIG_MODE_GPIO);
    gpio_set_dir(CONFIG_MODE_GPIO, GPIO_IN);
    gpio_pull_down(CONFIG_MODE_GPIO);
    sleep_ms(20);
    const bool configMode = gpio_get(CONFIG_MODE_GPIO);

    if(configMode) {
        Storage storage;
        initStorage(storage);

        InternetManager internet(application);
        application.internetManager = &internet;
        internet.init();

        runWebSerialConfigMode(application, internet);
        return 0;
    }

    delayStartup();

    printf("=== YALC Firmware ===\n");
    printf("Build time: %s\n", BuildInfo::TIME);
    printf("Git tag:    %s\n", BuildInfo::GIT_TAG);
    printf("Git commit: %s\n", BuildInfo::GIT_COMMIT);
    printf("=====================\n");

    Storage storage;
    initStorage(storage);

    EffectsManager effectsManager(application);
    application.effectsManager = &effectsManager;

    readApplicationState(application);

    if(!application.effectsManager->init()) {
        printf("Failed to init effectsManager but keep going... \n");
    }

    application.effectsManager->selectEffect(storage.read_uint32_t("cfg/eff_selected"));
    core_with_non_rt_stuff();

    return 0;
}
