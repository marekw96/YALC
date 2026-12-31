#include "MqttManager.hpp"

#define JSMN_STATIC
#define JSMN_STRICT
#include "jsmn.h"

#include "pico/cyw43_arch.h"
#include "pico/unique_id.h"
#include <array>
#include <eStringStream/stringstream.hpp>
#include "stringHelpers.hpp"
#include <cstring>
#include <optional>
#include <vector>
#include "InternetManager.hpp"
#include "converts.hpp"
#include "BuildInfo.hpp"
#include "EffectsManager.hpp"

namespace {
bool ends_with(std::string_view text, std::string_view needle){
    return text.size() >= needle.size() &&
           text.substr(text.size() - needle.size()) == needle;
}

std::vector<jsmntok_t> parseJson(std::string_view json)
{
    if (json.empty()) {
        return {};
    }

    jsmn_parser parser;
    jsmn_init(&parser);
    const int tokenCount = jsmn_parse(&parser, json.data(), json.size(), nullptr, 0);
    if (tokenCount <= 0) {
        return {};
    }

    std::vector<jsmntok_t> tokens(static_cast<size_t>(tokenCount));
    jsmn_init(&parser);
    const int parsed = jsmn_parse(&parser, json.data(), json.size(), tokens.data(), tokens.size());
    if (parsed < 0) {
        return {};
    }
    tokens.resize(static_cast<size_t>(parsed));
    return tokens;
}

std::string_view tokenView(std::string_view json, const jsmntok_t& tok)
{
    return json.substr(static_cast<size_t>(tok.start),
                       static_cast<size_t>(tok.end - tok.start));
}

size_t skipJsonToken(const std::vector<jsmntok_t>& tokens, size_t idx)
{
    const int end = tokens[idx].end;
    size_t next = idx + 1;
    while (next < tokens.size() && tokens[next].start < end) {
        ++next;
    }
    return next;
}

const jsmntok_t* findObjectToken(
    std::string_view json,
    const std::vector<jsmntok_t>& tokens,
    std::string_view key)
{
    if (tokens.empty() || tokens[0].type != JSMN_OBJECT) {
        return nullptr;
    }

    size_t idx = 1;
    for (int pair = 0; pair < tokens[0].size && idx + 1 < tokens.size(); ++pair) {
        const jsmntok_t& keyTok = tokens[idx];
        if (keyTok.type != JSMN_STRING || keyTok.size != 1) {
            return nullptr;
        }

        const size_t valIdx = idx + 1;
        if (tokenView(json, keyTok) == key) {
            return &tokens[valIdx];
        }

        idx = skipJsonToken(tokens, valIdx);
    }

    return nullptr;
}

std::optional<std::string_view> findObjectStringValue(
    std::string_view json,
    const std::vector<jsmntok_t>& tokens,
    std::string_view key)
{
    const jsmntok_t* tok = findObjectToken(json, tokens, key);
    if (tok != nullptr && tok->type == JSMN_STRING) {
        return tokenView(json, *tok);
    }
    return std::nullopt;
}

std::optional<uint16_t> findObjectUint16Value(
    std::string_view json,
    const std::vector<jsmntok_t>& tokens,
    std::string_view key)
{
    const jsmntok_t* tok = findObjectToken(json, tokens, key);
    if (tok != nullptr && tok->type == JSMN_PRIMITIVE) {
        return to_uint16(tokenView(json, *tok));
    }
    return std::nullopt;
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

bool MqttManager::start()
{
    if(!(ipaddr_aton(config.server.c_str(), &broker_ip)))
    {
        status = MqttStatus::INVALID_IP;
        printf("[MqttManager]start, cannot cast ip [%s] tp ip_addr\n", config.server.c_str());
        return false;
    }

    mqtt = mqtt_client_new();
    if(mqtt == NULL)
    {
        printf("[MqttManager]start failed to allocate mqtt_client\n");
        return false;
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
        status = MqttStatus::STARTED;
        return true;
    }
    else
    {
        printf("[MqttManager]start error mqtt_client_connect\n");
        return false;
    }
}

HaSendDiscoveryStatus MqttManager::sendHomeAssistantDiscovery()
{
    if(status == MqttStatus::CONNECTED)
    {
        auto discovery = prepareDiscoveryMessageLight();
        if(discovery.empty() || discovery.size() >= MQTT_OUTPUT_RINGBUF_SIZE)
            return HaSendDiscoveryStatus::BUFFER_TOO_SMALL;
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
            return publishAnimationsList();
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
        }
    }
    else if(getStatus() == MqttStatus::DISABLING)
    {
        disconnect();
        status = MqttStatus::DISCONNECTED;
    }
    else if(getStatus() == MqttStatus::TRIGGER_RECONNECT)
    {
        disconnect();
        status = MqttStatus::TRIGGERED_START;
    }
    else if(getStatus() == MqttStatus::CONNECTED)
    {
        if(!mqtt_client_is_connected(mqtt))
        {
            printf("[MqttManager]periodic mqtt is not connected, reconnecting!\n");
            status = MqttStatus::TRIGGER_RECONNECT;
        }
        else
        {
            for(const auto& cmd: receivedCommands)
            {
                printf("[MqttManager]periodic topic: %s payload %s\n", cmd.topic.c_str(), cmd.payload.c_str());
                if(ends_with(cmd.topic, "lamp/set")){
                    handleOnOff(cmd.payload);
                }
                else if(ends_with(cmd.topic, "eff/set")){
                    handleChangeEffect(cmd.payload);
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

        topic = std::string("yalc/") + config.device_name + "/eff/set";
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

        publishSelectedAnimation();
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
        if((status == MqttStatus::DISCONNECTED || status == MqttStatus::TIMEOUT) && config.enabled)
        {
            printf("[MqttManager]connection_callback try reconnect");
            status = MqttStatus::TRIGGER_RECONNECT;
        }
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
        std::string payload = std::string("{\"state\":\"ON\", \"brightness\":") + std::to_string(app.display->getBrightness()) + "}";
        auto err = mqtt_publish(mqtt, topic_online.c_str(), payload.c_str(), payload.size(), 1, 1, nullptr, nullptr);

        printf("[MqttManager]publishEnabled\n");
    }
}

HaSendDiscoveryStatus MqttManager::publishAnimationsList()
{
    if(status == MqttStatus::CONNECTED)
    {
        auto discovery = prepareAnimationsListMessage();
        if(discovery.empty() || discovery.size() >= MQTT_OUTPUT_RINGBUF_SIZE)
            return HaSendDiscoveryStatus::BUFFER_TOO_SMALL;

        auto topic = std::string("homeassistant/select/") + config.device_name + "/config";
        auto err = mqtt_publish(mqtt, topic.c_str(), discovery.c_str(), discovery.size(), 1, 1, nullptr, this);
        if(err != ERR_OK)
        {
            printf("[MqttManager]publishAnimantionsList failed to mqtt_publish\n");
            return HaSendDiscoveryStatus::FAILED_WHILE_SENDING;
        }
        else
        {
            printf("[MqttManager]publishAnimantionsList %s onto %s\n", discovery.c_str(), topic.c_str());
            return HaSendDiscoveryStatus::OK;
        }
    }
    else
    {
        return HaSendDiscoveryStatus::NOT_CONNECTED_TO_MQTT;
    }
}

void MqttManager::publishSelectedAnimation()
{
    if(getStatus() == MqttStatus::CONNECTED)
    {
        auto topic_online = std::string("yalc/") + config.device_name + "/eff/state";
        auto selectedAnimationId = app.effectsManager->getSelectedEffectId();
        const auto& animationInfo = app.effectsManager->getEffectDescription(selectedAnimationId);
        std::string payload = std::to_string(selectedAnimationId) + "." + animationInfo.name;
        auto err = mqtt_publish(mqtt, topic_online.c_str(), payload.c_str(), payload.size(), 1, 1, nullptr, nullptr);

        printf("[MqttManager]publishSelectedAnimation\n");
    }
}

void MqttManager::storeConfig()
{
    std::array<char, 512> buf{};
    ess::stringstream str{ess::buffer_writer{buf}};
    str << (config.enabled ? "on" : "off") << '\n';
    str << config.server << '\n';
    str << config.port << '\n';
    str << config.user << '\n';
    str << config.password << '\n';
    str << config.device_name << '\n';

    if (!str.good()) {
        printf("[MqttManager]storeConfig buffer too small\n");
        return;
    }

    app.storage->store("cfg/mqtt_cfg", str.str());
}

MqttConfig MqttManager::readStoredConfig()
{
    auto cfgStr = app.storage->read_string("cfg/mqtt_cfg");
    MqttConfig cfg;

    if(!cfgStr.empty())
    {
        std::string_view rest(cfgStr);
        std::string enabledStr;
        std::string portStr;

        if (!nextLine(rest, enabledStr) ||
            !nextLine(rest, cfg.server) ||
            !nextLine(rest, portStr) ||
            !nextLine(rest, cfg.user) ||
            !nextLine(rest, cfg.password) ||
            !nextLine(rest, cfg.device_name)) {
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
            printf("[MqttManager]readStoredConfig failed to enable %s\n", enabledStr.c_str());
            return {};
        }

        auto parsedPort = to_uint16(portStr);
        if (!parsedPort) {
            printf("[MqttManager]readStoredConfig failed to parse port %s\n", portStr.c_str());
            return {};
        }
        cfg.port = *parsedPort;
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

std::string MqttManager::prepareAnimationsListMessage() const
{
    std::array<char, MQTT_OUTPUT_RINGBUF_SIZE> buf{};
    ess::stringstream str{ess::buffer_writer{buf}};
    str << "{";
    str << "\"~\":\"yalc/" << config.device_name << "/eff\",";
    str << "\"name\":\"Animation\",";
    str << "\"uniq_id\":\"" << config.device_name << "_eff\",";
    str << "\"cmd_t\":\"~/set\",";
    str << "\"stat_t\":\"~/state\",";
    str << "\"avty_t\":\"yalc/" << config.device_name << "/status\",";
    str << "\"ops\":[";
    auto effects = app.effectsManager->getListOfEffects();
    for(auto id = 0u; id < effects.size(); ++id)
    {
        str << "\"" << effects[id].id << "." << effects[id].name << "\"";
        if(id < effects.size() -1)
            str << ",";
    }
    str << "],";
    str << "\"dev\":{";
        str << "\"ids\":[\"" << config.device_name << "\"]";
        str << "}";
    str << "}";

    if (!str.good()) {
        return {};
    }
    return str.str();
}

std::string MqttManager::prepareDiscoveryMessageLight() const
{
    std::array<char, MQTT_OUTPUT_RINGBUF_SIZE> buf{};
    ess::stringstream str{ess::buffer_writer{buf}};
    str << "{";
    str << "\"name\":\"Light\",";
    str << "\"uniq_id\":\"" << config.device_name << "_light\",";
    str << "\"schema\":\"json\",";
    str << "\"cmd_t\":\"yalc/" << config.device_name << "/lamp/set\",";
    str << "\"stat_t\":\"yalc/" << config.device_name << "/lamp/state\",";
    str << "\"avty_t\":\"yalc/" << config.device_name << "/status\",";
    str << "\"brightness\":true,";
    str << "\"bri_scl\":100,";
    str << "\"dev\":{";
        str << "\"ids\":[\"" << config.device_name << "\"],";
        str << "\"name\":\"YALC\",";
        str << "\"mf\":\"marekw96\",";
        str << "\"mdl\":\"RPi pico w\",";
        str << "\"sw\":\"" << BuildInfo::GIT_TAG << "\",";
        str << "\"cu\":\"http://" << app.internetManager->getIpAddress() << "\"";
        str << "}";
    str << "}";

    if (!str.good()) {
        return {};
    }
    return str.str();
}

void MqttManager::handleOnOff(std::string_view payload)
{
    const auto tokens = parseJson(payload);
    const auto state = findObjectStringValue(payload, tokens, "state");
    if (!state)
    {
        printf("[MqttManager]handleOnOff failed to parse state from payload\n");
        return;
    }

    if (*state == "OFF")
    {
        app.disableAnimation(app);
    }
    else if (*state == "ON")
    {
        const auto brightness = findObjectUint16Value(payload, tokens, "brightness");
        if (brightness && *brightness <= 100)
        {
            app.display->setBrightness(static_cast<uint8_t>(*brightness));
        }
        app.enableAnimation(app);
    }
}

void MqttManager::handleChangeEffect(std::string_view payload)
{
    auto dot = payload.find('.');
    if(dot == std::string_view::npos)
    {
        printf("[MqttManager]handleChangeEffect no dot in payload\n");
        return;
    }

    auto id_part = payload.substr(0, dot);
    auto id = to_uint32(id_part);
    if(!id)
    {
        printf("[MqttManager]handleChangeEffect no id in payload\n");
        return;
    }

    app.effectsManager->selectEffect(*id);
}

void MqttManager::disconnect()
{
    if(mqtt != nullptr)
    {
        mqtt_disconnect(mqtt);
        mqtt_client_free(mqtt);
        mqtt = nullptr;
    }
}
