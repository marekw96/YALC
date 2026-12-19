#pragma once

#include "Application.hpp"
#include <string>
#include <string_view>
#include "lwip/apps/mqtt.h"

struct MqttConfig{
    bool enabled = false;
    std::string server;
    uint16_t port = 0;
    std::string user;
    std::string password;
    std::string device_name;
};

enum MqttStatus {
    NOT_STARTED,
    CONNECTED,
    REFUSED_PROTOCOL_VERSION,
    REFUSED_IDENTIFIER,
    REFUSED_SERVER,
    REFUSED_USERNAME_PASS,
    REFUSED_NOT_AUTHORIZED,
    DISCONNECTED,
    TIMEOUT,
    INVALID_IP,
    TRIGGERED_START,
    STARTED,
    DISABLING,
    TRIGGER_RECONNECT
};

enum HaSendDiscoveryStatus {
    OK,
    NOT_CONNECTED_TO_MQTT,
    FAILED_WHILE_SENDING,
    BUFFER_TOO_SMALL
};

static inline const char* to_str(MqttStatus status)
{
    switch(status){
        case MqttStatus::NOT_STARTED:
            return "NOT_STARTED";
        case MqttStatus::CONNECTED:
            return "CONNECTED";
        case MqttStatus::REFUSED_PROTOCOL_VERSION:
            return "REFUSED_PROTOCOL_VERSION";
        case MqttStatus::REFUSED_IDENTIFIER:
            return "REFUSED_IDENTIFIER";
        case MqttStatus::REFUSED_SERVER:
            return "REFUSED_SERVER";
        case MqttStatus::REFUSED_USERNAME_PASS:
            return "REFUSED_USERNAME_PASS";
        case MqttStatus::REFUSED_NOT_AUTHORIZED:
            return "REFUSED_NOT_AUTHORIZED";
        case MqttStatus::DISCONNECTED:
            return "DISCONNECTED";
        case MqttStatus::TIMEOUT:
            return "TIMEOUT";
        case MqttStatus::INVALID_IP:
            return "INVALID_IP";
        case MqttStatus::TRIGGERED_START:
            return "TRIGGERED_START";
        case MqttStatus::STARTED:
            return "STARTED";
        case MqttStatus::DISABLING:
            return "DISABLING";
        case MqttStatus::TRIGGER_RECONNECT:
            return "TRIGGER_RECONNECT";
        default:
            return "?";
    }
}

struct ReceivedCommand
{
    std::string topic;
    std::string payload;
};

class MqttManager{
public:
    MqttManager(Application& app);
    const MqttConfig& getConfig() const;
    void init();
    void updateConfig(const MqttConfig& newConfig);
    MqttStatus getStatus() const;
    bool start();
    HaSendDiscoveryStatus sendHomeAssistantDiscovery();
    void periodic();

    void connection_callback(mqtt_connection_status_t status);
    void incoming_publish_callback(const char* topic, uint32_t total);
    void incoming_data_callback(const uint8_t* data, uint16_t length, uint8_t flags);

    void publishDisabled();
    void publishEnabled();
    HaSendDiscoveryStatus publishAnimationsList();
    void publishSelectedAnimation();

private:
    Application& app;
    MqttConfig config;
    MqttStatus status = MqttStatus::NOT_STARTED;

    std::string will_topic;
    mqtt_client_t* mqtt;
    ip_addr_t broker_ip;
    ReceivedCommand currentIncomingCommand;
    std::vector<ReceivedCommand> receivedCommands;

    void storeConfig();
    MqttConfig readStoredConfig();
    std::string prepareDiscoveryMessageLight() const;
    std::string prepareAnimationsListMessage() const;
    void handleOnOff(std::string_view payload);
    void handleChangeEffect(std::string_view payload);
    void disconnect();
};

