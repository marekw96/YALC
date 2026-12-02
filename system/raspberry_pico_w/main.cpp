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

#include "UDPSocket.hpp"
#include "Discover.hpp"

Application application;

void disableAnimationHandler(Application& app)
{
    printf("disableAnimationHandler\n");

    for(auto i = 0u; i < app.display->ledsCount(); ++i)
        app.display->setPixel(i, 0, 0, 0);
    app.display->forceUpdate();

    app.isAnimationEnabled = false;
    app.mqttManager->publishDisabled();
}

void enableAnimationHandler(Application& app)
{
    printf("enableAnimationHandler\n");

    app.isAnimationEnabled = true;
    app.mqttManager->publishEnabled();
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

    webServer.registerHandler(connectionSettingsPage.getHandler());
    webServer.registerHandler(effectsPage.getHandler());
    webServer.registerHandler(ledsConfigurationPage.getHandler());
    webServer.registerHandler(rebootPage.getHandler());
    webServer.registerHandler(indexPage.getHandler());
    webServer.registerHandler(mqttHaSettingsPage.getHandler());

    DigitalInput digitalInput_7("DigitalPin 7", 7);
    NCInput NCInputDigital("N/C", InputType::DIGITAL);
    NCInput NCInputAnalog("N/C", InputType::ANALOG);
    inputManager.registerInput(NCInputAnalog.getHandler());
    inputManager.registerInput(NCInputDigital.getHandler());
    inputManager.registerInput(digitalInput_7.getHandler());

    LedString_ws2812 ledString1(0, ledsConfiguration.getPixelsFor(0), to_colorOrder(ledsConfiguration.getColorConfig(0)));
    LedString_ws2812 ledString2(1, ledsConfiguration.getPixelsFor(1), to_colorOrder(ledsConfiguration.getColorConfig(1)));
    LedStringCombined ledStrings(ledString1, ledString2);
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

        if(internet.getStatus() == ConnectionStatus::CONNECTED){
            static bool done = false;
            if(!done){
                mqttManager.start();
                done = true;
            }

            if(mqttManager.getStatus() == MqttStatus::CONNECTED){
                static bool send_ha = false;
                if(!send_ha){
                    mqttManager.sendHomeAssistantDiscovery();
                    send_ha = true;
                }
            }
        }
        mqttManager.periodic();
    }

    internet.deinit();
}

void delayStartup() {

    for(int i = 5; i >= 0; --i) {
        sleep_ms(1000);
        printf("wait %d...\n", i);
    }

}

int main() {
    stdio_init_all();

    delayStartup();

    Storage storage;
    application.storage = &storage;

    EffectsManager effectsManager(application);
    application.effectsManager = &effectsManager;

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

    if(!application.effectsManager->init()) {
        printf("Failed to init effectsManager but keep going... \n");
    }

    application.effectsManager->selectEffect(0);//storage.read_uint32_t("cfg/eff_selected"));
    core_with_non_rt_stuff();

    return 0;
}