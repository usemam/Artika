#include "mqtt_client.h"

#ifdef NATIVE_BUILD
    #include <cstring>
    #include <cstdlib>
    // ArduinoJson for native builds
    #include <ArduinoJson.h>
#else
    #include <ArduinoJson.h>
    #include <Arduino.h>
#endif

// ============================================================
// Pure logic functions — testable natively
// ============================================================

uint32_t calculateBackoff(uint8_t failureCount) {
    // Treat 0 as 1 (minimum 1 failure)
    if (failureCount == 0) {
        failureCount = 1;
    }

    // delay = min(1000 * 2^(N-1), 60000)
    // Use bit shift for power of 2 to avoid floating point
    uint8_t exponent = failureCount - 1;

    // Clamp exponent to avoid overflow (2^6 = 64, 1000*64 = 64000 > 60000)
    if (exponent >= 6) {
        return 60000;
    }

    uint32_t delay = 1000UL * (1UL << exponent);
    if (delay > 60000) {
        delay = 60000;
    }
    return delay;
}

MQTTValidationResult validateFanCommand(const char* json) {
    MQTTValidationResult result;
    result.valid = false;
    result.command = {};

    if (json == nullptr || json[0] == '\0') {
        result.errorMessage = "Empty payload";
        return result;
    }

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, json);

    if (err) {
        result.errorMessage = "Invalid JSON: ";
        result.errorMessage += err.c_str();
        return result;
    }

    if (!doc["action"].is<const char*>()) {
        result.errorMessage = "Missing required field: action";
        return result;
    }

    const char* action = doc["action"];

    if (strcmp(action, "on") == 0) {
        result.command.type = CommandType::FAN_ON;
        result.command.parameter = 0;
        result.valid = true;
    } else if (strcmp(action, "off") == 0) {
        result.command.type = CommandType::FAN_OFF;
        result.command.parameter = 0;
        result.valid = true;
    } else if (strcmp(action, "reverse") == 0) {
        result.command.type = CommandType::REVERSE;
        result.command.parameter = 0;
        result.valid = true;
    } else if (strcmp(action, "speed") == 0) {
        if (!doc["value"].is<int>()) {
            result.errorMessage = "Speed command requires 'value' field";
            return result;
        }
        int value = doc["value"];
        if (value < 1 || value > 6) {
            result.errorMessage = "Speed value must be 1-6";
            return result;
        }
        result.command.type = CommandType::SPEED;
        result.command.parameter = static_cast<uint8_t>(value);
        result.valid = true;
    } else {
        result.errorMessage = "Unknown fan action: ";
        result.errorMessage += action;
    }

    return result;
}

MQTTValidationResult validateLightCommand(const char* json) {
    MQTTValidationResult result;
    result.valid = false;
    result.command = {};

    if (json == nullptr || json[0] == '\0') {
        result.errorMessage = "Empty payload";
        return result;
    }

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, json);

    if (err) {
        result.errorMessage = "Invalid JSON: ";
        result.errorMessage += err.c_str();
        return result;
    }

    if (!doc["action"].is<const char*>()) {
        result.errorMessage = "Missing required field: action";
        return result;
    }

    const char* action = doc["action"];

    if (strcmp(action, "on") == 0) {
        result.command.type = CommandType::LIGHT_ON;
        result.command.parameter = 0;
        result.valid = true;
    } else if (strcmp(action, "off") == 0) {
        result.command.type = CommandType::LIGHT_OFF;
        result.command.parameter = 0;
        result.valid = true;
    } else if (strcmp(action, "brightness") == 0) {
        if (!doc["value"].is<int>()) {
            result.errorMessage = "Brightness command requires 'value' field";
            return result;
        }
        int value = doc["value"];
        if (value < 1 || value > 6) {
            result.errorMessage = "Brightness value must be 1-6";
            return result;
        }
        result.command.type = CommandType::BRIGHTNESS;
        result.command.parameter = static_cast<uint8_t>(value);
        result.valid = true;
    } else {
        result.errorMessage = "Unknown light action: ";
        result.errorMessage += action;
    }

    return result;
}

MQTTValidationResult validateTimerCommand(const char* json) {
    MQTTValidationResult result;
    result.valid = false;
    result.command = {};

    if (json == nullptr || json[0] == '\0') {
        result.errorMessage = "Empty payload";
        return result;
    }

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, json);

    if (err) {
        result.errorMessage = "Invalid JSON: ";
        result.errorMessage += err.c_str();
        return result;
    }

    if (!doc["target"].is<const char*>()) {
        result.errorMessage = "Missing required field: target";
        return result;
    }

    if (!doc["action"].is<const char*>()) {
        result.errorMessage = "Missing required field: action";
        return result;
    }

    const char* target = doc["target"];
    const char* action = doc["action"];

    // Validate target
    if (strcmp(target, "fan") != 0 && strcmp(target, "light") != 0) {
        result.errorMessage = "Target must be 'fan' or 'light'";
        return result;
    }

    if (strcmp(action, "cancel") == 0) {
        // Cancel timer — parameter 0 means cancel
        result.command.type = CommandType::TIMER;
        result.command.parameter = 0;
        result.valid = true;
    } else if (strcmp(action, "set") == 0) {
        if (!doc["duration"].is<int>()) {
            result.errorMessage = "Timer set command requires 'duration' field";
            return result;
        }
        int duration = doc["duration"];
        if (duration <= 0) {
            result.errorMessage = "Timer duration must be greater than 0";
            return result;
        }
        result.command.type = CommandType::TIMER;
        // Store duration in minutes, capped to uint8_t range for parameter
        // Timer durations are in minutes (60, 120, 240, 480)
        // Convert to hours for the parameter (1, 2, 4, 8)
        uint8_t hours = static_cast<uint8_t>(duration / 60);
        if (hours == 0) hours = 1;  // Minimum 1 hour
        result.command.parameter = hours;
        result.valid = true;
    } else {
        result.errorMessage = "Timer action must be 'set' or 'cancel'";
    }

    return result;
}

// ============================================================
// ESP32-specific MQTT Client implementation
// ============================================================

#ifndef NATIVE_BUILD

// Static instance pointer for callback routing
MQTTClient* MQTTClient::instance_ = nullptr;

MQTTClient::MQTTClient() : client_(wifiClient_) {
    instance_ = this;
}

void MQTTClient::begin(const MQTTConfig& config) {
    config_ = config;

    client_.setServer(config_.host, config_.port);
    client_.setCallback(mqttCallback);

    // Set buffer size large enough for discovery payloads
    client_.setBufferSize(512);

    // Attempt initial connection
    reconnect();
}

void MQTTClient::loop() {
    if (client_.connected()) {
        client_.loop();
        wasConnected_ = true;
        failureCount_ = 0;
    } else {
        // Lost connection or never connected
        if (wasConnected_) {
            // Connection was lost — reset failure count for new backoff sequence
            wasConnected_ = false;
            failureCount_ = 0;
        }

        uint32_t now = millis();
        uint32_t backoff = calculateBackoff(failureCount_ + 1);

        if (now - lastReconnectAttempt_ >= backoff) {
            lastReconnectAttempt_ = now;
            reconnect();
        }
    }
}

bool MQTTClient::isConnected() const {
    return const_cast<PubSubClient&>(client_).connected();
}

void MQTTClient::reconnect() {
    // Attempt connection with LWT
    bool connected = false;

    if (config_.username[0] != '\0') {
        connected = client_.connect(
            config_.clientId,
            config_.username,
            config_.password,
            TOPIC_STATUS,
            0,      // QoS
            true,   // retain
            "offline"
        );
    } else {
        connected = client_.connect(
            config_.clientId,
            nullptr,
            nullptr,
            TOPIC_STATUS,
            0,      // QoS
            true,   // retain
            "offline"
        );
    }

    if (connected) {
        failureCount_ = 0;

        // Publish online status
        client_.publish(TOPIC_STATUS, "online", true);

        // Subscribe to command topics
        client_.subscribe(TOPIC_FAN_COMMAND);
        client_.subscribe(TOPIC_LIGHT_COMMAND);
        client_.subscribe(TOPIC_TIMER_COMMAND);

        // Re-publish discovery on reconnection
        publishDiscovery();
    } else {
        failureCount_++;
        // Cap failure count to prevent overflow in backoff calculation
        if (failureCount_ > 20) {
            failureCount_ = 20;
        }
    }
}

void MQTTClient::publishDiscovery() {
    if (!client_.connected()) return;

    // Fan discovery payload
    {
        JsonDocument doc;
        doc["name"] = "Artika Fan";
        doc["unique_id"] = "artika_bridge_fan";
        doc["command_topic"] = TOPIC_FAN_COMMAND;
        doc["state_topic"] = TOPIC_FAN_STATE;
        doc["state_value_template"] = "{{ value_json.state }}";
        doc["speed_command_topic"] = TOPIC_FAN_COMMAND;
        doc["speed_state_topic"] = TOPIC_FAN_STATE;
        doc["speed_value_template"] = "{{ value_json.speed }}";

        JsonArray presetModes = doc["preset_modes"].to<JsonArray>();
        presetModes.add("1");
        presetModes.add("2");
        presetModes.add("3");
        presetModes.add("4");
        presetModes.add("5");
        presetModes.add("6");

        doc["payload_on"] = "{\"action\":\"on\"}";
        doc["payload_off"] = "{\"action\":\"off\"}";
        doc["availability_topic"] = TOPIC_STATUS;

        JsonObject device = doc["device"].to<JsonObject>();
        device["identifiers"][0] = "artika_bridge";
        device["name"] = "Artika Bridge";
        device["model"] = "DIY Bond Bridge";
        device["manufacturer"] = "DIY";

        char buffer[512];
        size_t len = serializeJson(doc, buffer, sizeof(buffer));
        client_.publish(TOPIC_HA_FAN_CONFIG, buffer, true);
    }

    // Light discovery payload
    {
        JsonDocument doc;
        doc["name"] = "Artika Light";
        doc["unique_id"] = "artika_bridge_light";
        doc["command_topic"] = TOPIC_LIGHT_COMMAND;
        doc["state_topic"] = TOPIC_LIGHT_STATE;
        doc["state_value_template"] = "{{ value_json.state }}";
        doc["brightness_command_topic"] = TOPIC_LIGHT_COMMAND;
        doc["brightness_state_topic"] = TOPIC_LIGHT_STATE;
        doc["brightness_value_template"] = "{{ value_json.brightness }}";
        doc["brightness_scale"] = 6;
        doc["payload_on"] = "{\"action\":\"on\"}";
        doc["payload_off"] = "{\"action\":\"off\"}";
        doc["availability_topic"] = TOPIC_STATUS;

        JsonObject device = doc["device"].to<JsonObject>();
        device["identifiers"][0] = "artika_bridge";
        device["name"] = "Artika Bridge";
        device["model"] = "DIY Bond Bridge";
        device["manufacturer"] = "DIY";

        char buffer[512];
        size_t len = serializeJson(doc, buffer, sizeof(buffer));
        client_.publish(TOPIC_HA_LIGHT_CONFIG, buffer, true);
    }
}

void MQTTClient::publishState(const DeviceState& state) {
    if (!client_.connected()) return;

    // Publish fan state
    {
        JsonDocument doc;
        doc["state"] = state.fanOn ? "ON" : "OFF";
        doc["speed"] = state.fanSpeed;
        doc["direction"] = state.fanForward ? "forward" : "reverse";

        char buffer[128];
        serializeJson(doc, buffer, sizeof(buffer));
        client_.publish(TOPIC_FAN_STATE, buffer, true);
    }

    // Publish light state
    {
        JsonDocument doc;
        doc["state"] = state.lightOn ? "ON" : "OFF";
        doc["brightness"] = state.brightness;

        char buffer[128];
        serializeJson(doc, buffer, sizeof(buffer));
        client_.publish(TOPIC_LIGHT_STATE, buffer, true);
    }
}

void MQTTClient::onCommand(MQTTCommandCallback cb) {
    commandCallback_ = cb;
}

void MQTTClient::mqttCallback(char* topic, byte* payload, unsigned int length) {
    if (instance_ == nullptr) return;

    // Null-terminate the payload
    char message[256];
    unsigned int copyLen = (length < sizeof(message) - 1) ? length : sizeof(message) - 1;
    memcpy(message, payload, copyLen);
    message[copyLen] = '\0';

    instance_->handleMessage(topic, message, length);
}

void MQTTClient::handleMessage(const char* topic, const char* payload, unsigned int length) {
    MQTTValidationResult result;

    if (strcmp(topic, TOPIC_FAN_COMMAND) == 0) {
        result = validateFanCommand(payload);
        if (!result.valid) {
            publishError(TOPIC_FAN_STATE, result.errorMessage.c_str());
            return;
        }
    } else if (strcmp(topic, TOPIC_LIGHT_COMMAND) == 0) {
        result = validateLightCommand(payload);
        if (!result.valid) {
            publishError(TOPIC_LIGHT_STATE, result.errorMessage.c_str());
            return;
        }
    } else if (strcmp(topic, TOPIC_TIMER_COMMAND) == 0) {
        result = validateTimerCommand(payload);
        if (!result.valid) {
            publishError(TOPIC_FAN_STATE, result.errorMessage.c_str());
            return;
        }
    } else {
        // Unknown topic — ignore
        return;
    }

    // Route valid command to dispatcher
    if (commandCallback_ != nullptr) {
        commandCallback_(result.command, CommandSource::MQTT);
    }
}

void MQTTClient::publishError(const char* topic, const char* errorMsg) {
    if (!client_.connected()) return;

    JsonDocument doc;
    doc["error"] = true;
    doc["message"] = errorMsg;

    char buffer[256];
    serializeJson(doc, buffer, sizeof(buffer));
    client_.publish(topic, buffer, false);
}

#endif // NATIVE_BUILD
