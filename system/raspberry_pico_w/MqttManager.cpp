#include "MqttManager.hpp"
#include "MqttManager.hpp"

#include "pico/cyw43_arch.h"
#include "pico/unique_id.h"
#include <sstream>
#include <cstring>
#include <charconv>
#include "InternetManager.hpp"

namespace {
bool ends_with(std::string_view text, std::string_view needle){
    return text.size() >= needle.size() &&
           text.substr(text.size() - needle.size()) == needle;
}

bool contains(std::string_view text, std::string_view needle){
    return text.find(needle) != std::string_view::npos;
}

std::string getDeviceId() {
    char id[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1]; // 16 znaków hex + '\0'
    pico_get_unique_board_id_string(id, sizeof(id));
    return std::string(id); // np. "E6614103E7234A29"
}

std::string generateUniqueDeviceName()
{
    return std::string("yalc_") + getDeviceId();
}

}

void mqtt_callback(mqtt_client_t* client, void* arg, mqtt_connection_status_t status)
{
    MqttManager* manager = reinterpret_cast<MqttManager*>(arg);
    return manager->connection_callback(status);
}

void mqtt_incoming_publish_callback(void* arg, const char* topic, uint32_t total_length)
{
    MqttManager* manager = reinterpret_cast<MqttManager*>(arg);
    return manager->incoming_publish_callback(topic, total_length);
}

void mqtt_incoming_data_callback(void* arg, const uint8_t* data, uint16_t length, uint8_t flags)
{
    MqttManager* manager = reinterpret_cast<MqttManager*>(arg);
    return manager->incoming_data_callback(data, length, flags);
}

MqttManager::MqttManager(Application &app)
    :app(app)
{
    mqtt = nullptr;
}

const MqttConfig &MqttManager::getConfig() const
{
    return config;
}

void MqttManager::init()
{
    config = readStoredConfig();

    if(config.enabled)
        status = MqttStatus::TRIGGERED_START;
}

void MqttManager::updateConfig(const MqttConfig& newConfig)
{
    if(newConfig.enabled != config.enabled)
    {
        if(newConfig.enabled)
        {
            status = MqttStatus::TRIGGERED_START;
        }
        else
        {
            status = MqttStatus::DISABLING;
        }
    }
    config = newConfig;

    storeConfig();
}

MqttStatus MqttManager::getStatus() const
{
    return status;
}

void MqttManager::start()
{
    if(!(ipaddr_aton(config.server.c_str(), &broker_ip)))
    {
        status = MqttStatus::INVALID_IP;
        printf("[MqttManager]start, cannot cast ip [%s] tp ip_addr\n", config.server.c_str());
        return;
    }

    mqtt = mqtt_client_new();
    if(mqtt == NULL)
    {
        printf("[MqttManager]start failed to allocate mqtt_client\n");
        return;
    }

    struct mqtt_connect_client_info_t ci;
    std::memset(&ci, 0, sizeof(ci));
    ci.client_id = config.device_name.c_str();
    ci.client_user = config.user.c_str();
    ci.client_pass = config.password.c_str();
    ci.keep_alive = 60;

    will_topic = "yalc/";
    will_topic += config.device_name;
    will_topic += "/status";

    ci.will_topic = will_topic.c_str();
    ci.will_msg = "offline";
    ci.will_qos = 1;
    ci.will_retain = 1;

    cyw43_arch_lwip_begin();
    auto err = mqtt_client_connect(mqtt, &broker_ip, config.port, mqtt_callback, this, &ci);
    cyw43_arch_lwip_end();

    if(err == ERR_OK)
    {
        printf("[MqttManager]start triggered connecting\n");
    }
    else
    {
        printf("[MqttManager]start error mqtt_client_connect\n");
    }
}

HaSendDiscoveryStatus MqttManager::sendHomeAssistantDiscovery()
{
    if(status == MqttStatus::CONNECTED)
    {
        auto discovery = prepareDiscoveryMessageLight();
        auto topic = std::string("homeassistant/light/") + config.device_name + "/config";
        auto err = mqtt_publish(mqtt, topic.c_str(), discovery.c_str(), discovery.size(), 1, 1, nullptr, this);
        if(err != ERR_OK)
        {
            printf("[MqttManager]sendHomeAssistantDiscovery failed to mqtt_publish\n");
            return HaSendDiscoveryStatus::FAILED_WHILE_SENDING;
        }
        else
        {
            printf("[MqttManager]sendHomeAssistantDiscovery %s onto %s\n", discovery.c_str(), topic.c_str());
            return HaSendDiscoveryStatus::OK;
        }
    }
    else
    {
        return HaSendDiscoveryStatus::NOT_CONNECTED_TO_MQTT;
    }
}

void MqttManager::periodic()
{
    if(getStatus() == MqttStatus::TRIGGERED_START)
    {
        if(app.internetManager->getStatus() == ConnectionStatus::CONNECTED)
        {
            start();
            status = MqttStatus::STARTED;
        }
    }
    else if(getStatus() == MqttStatus::DISABLING)
    {
        disconnect();
        status = MqttStatus::DISCONNECTED;
    }
    else if(getStatus() == MqttStatus::CONNECTED)
    {
        if(!mqtt_client_is_connected(mqtt))
        {
            printf("[MqttManager]periodic mqtt is not connected, reconnecting!\n");
            disconnect();
            start();
        }
        else
        {
            for(const auto& cmd: receivedCommands)
            {
                printf("[MqttManager]periodic topic: %s payload %s\n", cmd.topic.c_str(), cmd.payload.c_str());
                if(ends_with(cmd.topic, "lamp/set")){
                    handleOnOff(cmd.payload);
                }
            }

            receivedCommands.clear();
        }
    }
}

void MqttManager::connection_callback(mqtt_connection_status_t newStatus)
{
    auto oldStatus = status;
    if (newStatus == MQTT_CONNECT_ACCEPTED){
        status = MqttStatus::CONNECTED;

        mqtt_set_inpub_callback(mqtt, mqtt_incoming_publish_callback, mqtt_incoming_data_callback, this);

        auto topic = std::string("yalc/") + config.device_name + "/lamp/set";
        mqtt_subscribe(mqtt, topic.c_str(), 1, nullptr, nullptr);

        auto topic_online = std::string("yalc/") + config.device_name + "/status";
        auto err = mqtt_publish(mqtt, topic_online.c_str(), "online", strlen("online"), 1, 1, nullptr, nullptr);
        if(err != ERR_OK)
        {
            printf("[MqttManager]connection_callback publish online failed\n");
        }

        if(app.isAnimationEnabled)
            publishEnabled();
        else
            publishDisabled();
    }
    else {
        switch(newStatus){
            case MQTT_CONNECT_DISCONNECTED:
                status = MqttStatus::DISCONNECTED;
                break;
            case MQTT_CONNECT_REFUSED_IDENTIFIER:
                status = MqttStatus::REFUSED_IDENTIFIER;
                break;
            case MQTT_CONNECT_REFUSED_NOT_AUTHORIZED_:
                status = MqttStatus::REFUSED_NOT_AUTHORIZED;
                break;
            case MQTT_CONNECT_REFUSED_PROTOCOL_VERSION:
                status = MqttStatus::REFUSED_PROTOCOL_VERSION;
                break;
            case MQTT_CONNECT_REFUSED_SERVER:
                status = MqttStatus::REFUSED_SERVER;
                break;
            case MQTT_CONNECT_REFUSED_USERNAME_PASS:
                status = MqttStatus::REFUSED_USERNAME_PASS;
                break;
            case MQTT_CONNECT_TIMEOUT:
                status = MqttStatus::TIMEOUT;
                break;
        }
    }

    if(status != oldStatus)
    {
        printf("[MqttManager]connection_callback %s -> %s\n", to_str(oldStatus), to_str(status));
    }
}

void MqttManager::incoming_publish_callback(const char *topic, uint32_t total)
{
    // printf("[MqttManager] incoming_publish_callback topic: %s, total: %u\n", topic, total);
    currentIncomingCommand.topic = topic;
}

void MqttManager::incoming_data_callback(const uint8_t *data, uint16_t length, uint8_t flags)
{
    // printf("[MqttManager] incoming_data_callback length: %u, flags: %u\n", length, flags);
    const char* data_str = reinterpret_cast<const char*>(data);
    currentIncomingCommand.payload.append(data_str, length);

    if(flags & MQTT_DATA_FLAG_LAST) {
        receivedCommands.emplace_back(std::move(currentIncomingCommand));
        currentIncomingCommand.topic = "";
    }
}

void MqttManager::publishDisabled()
{
    if(getStatus() == MqttStatus::CONNECTED)
    {
        auto topic_online = std::string("yalc/") + config.device_name + "/lamp/state";
        std::string payload = "{\"state\":\"OFF\"}";
        auto err = mqtt_publish(mqtt, topic_online.c_str(), payload.c_str(), payload.size(), 1, 1, nullptr, nullptr);

        printf("[MqttManager]publishDisabled\n");
    }
}
void MqttManager::publishEnabled()
{
    if(getStatus() == MqttStatus::CONNECTED)
    {
        auto topic_online = std::string("yalc/") + config.device_name + "/lamp/state";
        std::string payload = "{\"state\":\"ON\", \"brightness\":100}";
        auto err = mqtt_publish(mqtt, topic_online.c_str(), payload.c_str(), payload.size(), 1, 1, nullptr, nullptr);

        printf("[MqttManager]publishEnabled\n");
    }
}

void MqttManager::storeConfig()
{
    std::stringstream str;
    str << (config.enabled ? "on" : "off") << '\n';
    str << config.server << '\n';
    str << config.port << '\n';
    str << config.user << '\n';
    str << config.password << '\n';
    str << config.device_name << '\n';

    app.storage->store("cfg/mqtt_cfg", str.str());
}

MqttConfig MqttManager::readStoredConfig()
{
    auto cfgStr = app.storage->read_string("cfg/mqtt_cfg");
    MqttConfig cfg;

    if(!cfgStr.empty())
    {
        std::istringstream iss(cfgStr);
        std::string enabledStr;
        std::string portStr;

        if (!std::getline(iss, enabledStr) ||
            !std::getline(iss, cfg.server) ||
            !std::getline(iss, portStr) ||
            !std::getline(iss, cfg.user) ||
            !std::getline(iss, cfg.password) ||
            !std::getline(iss, cfg.device_name)) {
                printf("[MqttManager]readStoredConfig failed to read\n");
                return {};
        }

        if (enabledStr == "on")
        {
            cfg.enabled = true;
        }
        else if (enabledStr == "off")
        {
            cfg.enabled = false;
        }
        else
        {
            printf("[MqttManager]readStoredConfig failed to enable %s\n", enabledStr);
            return {};
        }

        auto [ptr, ec] = std::from_chars(portStr.data(), portStr.data() + portStr.size(), cfg.port);
        if (ec != std::errc{} || ptr != portStr.data() + portStr.size()) {
            printf("[MqttManager]readStoredConfig failed to parse port %s\n", portStr);
            return {};
        }
    }
    else
    {
        cfg.enabled = false;
        cfg.device_name = generateUniqueDeviceName();
        cfg.server = "192.168.0.1";
        cfg.port = 1883;
        cfg.user = "";
        cfg.password = "";
    }

    return cfg;
}

std::string MqttManager::prepareDiscoveryMessageLight() const
{
    std::stringstream str;
    str << "{";
    str << "\"name\": \"Light\",";
    str << "\"unique_id\": \"" << config.device_name << "_light\",";
    str << "\"schema\": \"json\",";
    str << "\"command_topic\": \"yalc/" << config.device_name << "/lamp/set\",";
    str << "\"state_topic\": \"yalc/" << config.device_name << "/lamp/state\",";
    str << "\"availability_topic\": \"yalc/" << config.device_name << "/status\",";
    str << "\"brightness\": true,";
    str << "\"brightness_scale\": 100,";
    str << "\"device\":{";
        str << "\"identifiers\": [\"" << config.device_name << "\"],";
        str << "\"name\": \"YALC\",";
        str << "\"manufacturer\": \"marekw96\",";
        str << "\"model\": \"RPi pico w\",";
        str << "\"sw_version\": \"0.0.1\"";
        str << "}";
    str << "}";
    return str.str();
}

void MqttManager::handleOnOff(std::string_view payload)
{
    if(contains(payload, "\"OFF\""))
    {
        app.disableAnimation(app);
    }
    else if(contains(payload, "\"ON\""))
    {
        app.enableAnimation(app);
    }
}

void MqttManager::disconnect()
{
    mqtt_disconnect(mqtt);
    mqtt_client_free(mqtt);
}
