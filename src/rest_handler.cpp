#include "rest_handler.h"

// ─── Standalone validation functions (natively testable) ─────────────────────

ValidationResult validateFanRequest(const String& action, uint8_t value, bool hasValue) {
    ValidationResult result;
    result.valid = false;

    if (action == "on") {
        result.valid = true;
        result.command = {CommandType::FAN_ON, 0};
    } else if (action == "off") {
        result.valid = true;
        result.command = {CommandType::FAN_OFF, 0};
    } else if (action == "speed") {
        if (!hasValue) {
            result.errorMessage = "Missing 'value' field for speed action.";
            return result;
        }
        if (value < 1 || value > 6) {
            result.errorMessage = "Invalid speed value. Must be 1-6.";
            return result;
        }
        result.valid = true;
        result.command = {CommandType::SPEED, value};
    } else if (action == "reverse") {
        result.valid = true;
        result.command = {CommandType::REVERSE, 0};
    } else {
        result.errorMessage = "Invalid action. Must be 'on', 'off', 'speed', or 'reverse'.";
    }

    return result;
}

ValidationResult validateLightRequest(const String& action, uint8_t value, bool hasValue) {
    ValidationResult result;
    result.valid = false;

    if (action == "on") {
        result.valid = true;
        result.command = {CommandType::LIGHT_ON, 0};
    } else if (action == "off") {
        result.valid = true;
        result.command = {CommandType::LIGHT_OFF, 0};
    } else if (action == "brightness") {
        if (!hasValue) {
            result.errorMessage = "Missing 'value' field for brightness action.";
            return result;
        }
        if (value < 1 || value > 6) {
            result.errorMessage = "Invalid brightness value. Must be 1-6.";
            return result;
        }
        result.valid = true;
        result.command = {CommandType::BRIGHTNESS, value};
    } else {
        result.errorMessage = "Invalid action. Must be 'on', 'off', or 'brightness'.";
    }

    return result;
}

TimerValidationResult validateTimerRequest(const String& target, const String& action,
                                           uint16_t duration, bool hasDuration) {
    TimerValidationResult result;
    result.valid = false;

    // Validate target
    if (target != "fan" && target != "light") {
        result.errorMessage = "Invalid target. Must be 'fan' or 'light'.";
        return result;
    }
    result.target = target;

    // Validate action
    if (action == "set") {
        if (!hasDuration) {
            result.errorMessage = "Missing 'duration' field for set action.";
            return result;
        }
        if (duration != 60 && duration != 120 && duration != 240 && duration != 480) {
            result.errorMessage = "Invalid duration. Must be 60, 120, 240, or 480 minutes.";
            return result;
        }
        result.valid = true;
        result.command = {CommandType::TIMER, static_cast<uint8_t>(duration / 60)};
    } else if (action == "cancel") {
        result.valid = true;
        result.command = {CommandType::TIMER, 0};
    } else {
        result.errorMessage = "Invalid action. Must be 'set' or 'cancel'.";
    }

    return result;
}

// ─── ESP32-only implementation ───────────────────────────────────────────────

#ifndef NATIVE_BUILD

#include <ArduinoJson.h>
#include "artika_codes.h"
#include "artika_protocol.h"
#include "radio_controller.h"

// Pending TX — set by HTTP handlers, executed in loop() outside async context
extern volatile int8_t pendingTxCmd;
extern volatile uint8_t pendingTxDevice;
extern uint16_t pendingTxPulses[];
extern uint16_t pendingTxPulseCount;

RESTHandler::RESTHandler(CommandDispatcher& dispatcher, StateManager& state, ConfigStore& config)
    : dispatcher_(dispatcher), state_(state), config_(config) {}

void RESTHandler::begin(AsyncWebServer& server) {
    // POST /api/fan
    server.on("/api/fan", HTTP_POST, [](AsyncWebServerRequest* request) {
        // Body handler will respond
    }, nullptr, [this](AsyncWebServerRequest* request, uint8_t* data, size_t len,
                       size_t index, size_t total) {
        if (index + len == total) {
            handleFanCommand(request, data, total);
        }
    });

    // POST /api/light
    server.on("/api/light", HTTP_POST, [](AsyncWebServerRequest* request) {
    }, nullptr, [this](AsyncWebServerRequest* request, uint8_t* data, size_t len,
                       size_t index, size_t total) {
        if (index + len == total) {
            handleLightCommand(request, data, total);
        }
    });

    // POST /api/timer
    server.on("/api/timer", HTTP_POST, [](AsyncWebServerRequest* request) {
    }, nullptr, [this](AsyncWebServerRequest* request, uint8_t* data, size_t len,
                       size_t index, size_t total) {
        if (index + len == total) {
            handleTimerCommand(request, data, total);
        }
    });

    // GET /api/status
    server.on("/api/status", HTTP_GET, [this](AsyncWebServerRequest* request) {
        handleStatus(request);
    });

    // POST /api/pair
    server.on("/api/pair", HTTP_POST, [](AsyncWebServerRequest* request) {
    }, nullptr, [this](AsyncWebServerRequest* request, uint8_t* data, size_t len,
                       size_t index, size_t total) {
        if (index + len == total) {
            handlePair(request, data, total);
        }
    });

    // POST /api/config
    server.on("/api/config", HTTP_POST, [](AsyncWebServerRequest* request) {
    }, nullptr, [this](AsyncWebServerRequest* request, uint8_t* data, size_t len,
                       size_t index, size_t total) {
        if (index + len == total) {
            handleConfigPost(request, data, total);
        }
    });

    // GET /api/config
    server.on("/api/config", HTTP_GET, [this](AsyncWebServerRequest* request) {
        handleConfigGet(request);
    });

    // POST /api/learn — start learning a button
    server.on("/api/learn", HTTP_POST, [](AsyncWebServerRequest* request) {
    }, nullptr, [this](AsyncWebServerRequest* request, uint8_t* data, size_t len,
                       size_t index, size_t total) {
        if (index + len == total) {
            handleLearnStart(request, data, total);
        }
    });

    // GET /api/learn/status — check learning state and get learned codes
    server.on("/api/learn/status", HTTP_GET, [this](AsyncWebServerRequest* request) {
        handleLearnStatus(request);
    });

    // POST /api/learn/test — test a learned code
    server.on("/api/learn/test", HTTP_POST, [](AsyncWebServerRequest* request) {
    }, nullptr, [this](AsyncWebServerRequest* request, uint8_t* data, size_t len,
                       size_t index, size_t total) {
        if (index + len == total) {
            handleLearnTest(request, data, total);
        }
    });

    // POST /api/learn/cancel — cancel learning
    server.on("/api/learn/cancel", HTTP_POST, [this](AsyncWebServerRequest* request) {
        learnState_ = 0;
        request->send(200, "application/json", "{\"success\":true}");
    });

    // POST /api/learn/delete — delete a stored code
    server.on("/api/learn/delete", HTTP_POST, [](AsyncWebServerRequest* request) {
    }, nullptr, [this](AsyncWebServerRequest* request, uint8_t* data, size_t len,
                       size_t index, size_t total) {
        if (index + len == total) {
            handleLearnDelete(request, data, total);
        }
    });

    // Catch-all for unknown routes — return 404
    server.onNotFound([this](AsyncWebServerRequest* request) {
        if (request->url().startsWith("/api/")) {
            sendError(request, 404, "Endpoint not found.");
        } else {
            request->send(404, "text/plain", "Not found");
        }
    });
}

// ─── POST /api/fan ───────────────────────────────────────────────────────────

void RESTHandler::handleFanCommand(AsyncWebServerRequest* request, uint8_t* data, size_t len) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, data, len);
    if (err) {
        sendError(request, 400, "Invalid JSON body.");
        return;
    }

    if (!doc["action"].is<const char*>()) {
        sendError(request, 400, "Missing 'action' field.");
        return;
    }

    String action = doc["action"].as<String>();
    bool hasValue = doc["value"].is<unsigned int>();
    uint8_t value = hasValue ? doc["value"].as<uint8_t>() : 0;
    uint8_t deviceId = doc["device"].is<unsigned int>() ? doc["device"].as<uint8_t>() : 0;
    if (deviceId >= NUM_ACTIVE_DEVICES) { sendError(request, 400, "Invalid device ID"); return; }

    // Send via pending TX (executed in main loop, outside async context)
    bool sent = false;
    if (action == "assume_on" || action == "assume_off") {
        // Correct the tracked state without transmitting
        artikaCodes.assumeFan(deviceId, action == "assume_on");
        sendDeviceState(request, deviceId);
        return;
    }
    if ((action == "on" && artikaCodes.getState(deviceId).fanOn) ||
        (action == "off" && !artikaCodes.getState(deviceId).fanOn)) {
        // Remote code is a toggle: already in the requested state, so don't send
        sendDeviceState(request, deviceId);
        return;
    }
    if (action == "on" || action == "off" || action == "toggle") {
        pendingTxDevice = deviceId;
        pendingTxCmd = CMD_FAN_ON;
        sent = artikaCodes.isLearned(deviceId, CMD_FAN_ON);
    } else if (action == "speed" && hasValue) {
        if (value == 1) { pendingTxCmd = CMD_SPEED_LOW; sent = artikaCodes.isLearned(deviceId, CMD_SPEED_LOW); }
        else if (value == 2) { pendingTxCmd = CMD_SPEED_MED; sent = artikaCodes.isLearned(deviceId, CMD_SPEED_MED); }
        else if (value == 3) { pendingTxCmd = CMD_SPEED_HIGH; sent = artikaCodes.isLearned(deviceId, CMD_SPEED_HIGH); }
        else { sendError(request, 400, "Speed must be 1-3 (low/med/high)"); return; }
        pendingTxDevice = deviceId;
    } else if (action == "reverse") {
        pendingTxCmd = CMD_REVERSE;
        pendingTxDevice = deviceId;
        sent = artikaCodes.isLearned(deviceId, CMD_REVERSE);
    } else {
        sendError(request, 400, "Invalid action. Use: on, off, toggle, speed, reverse, assume_on, assume_off");
        return;
    }

    if (!sent) {
        pendingTxCmd = -1;
        sendError(request, 503, "Command not learned yet. Use Setup page to learn codes first.");
        return;
    }

    // Return predicted state (toggle will flip in loop when TX executes)
    const DeviceFanState& st = artikaCodes.getState(deviceId);
    JsonDocument respDoc;
    JsonObject fan = respDoc["fan"].to<JsonObject>();
    // Predict the state after toggle
    if (action == "on" || action == "off" || action == "toggle") {
        fan["power"] = !st.fanOn ? "on" : "off";  // Will toggle
    } else {
        fan["power"] = st.fanOn ? "on" : "off";
    }
    fan["speed"] = (action == "speed") ? value : st.fanSpeed;
    fan["direction"] = (action == "reverse") ? (!st.fanForward ? "forward" : "reverse") : (st.fanForward ? "forward" : "reverse");

    String response;
    serializeJson(respDoc, response);
    request->send(200, "application/json", response);
}

// ─── POST /api/light ─────────────────────────────────────────────────────────

void RESTHandler::handleLightCommand(AsyncWebServerRequest* request, uint8_t* data, size_t len) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, data, len);
    if (err) {
        sendError(request, 400, "Invalid JSON body.");
        return;
    }

    if (!doc["action"].is<const char*>()) {
        sendError(request, 400, "Missing 'action' field.");
        return;
    }

    String action = doc["action"].as<String>();
    uint8_t deviceId = doc["device"].is<unsigned int>() ? doc["device"].as<uint8_t>() : 0;
    if (deviceId >= NUM_ACTIVE_DEVICES) { sendError(request, 400, "Invalid device ID"); return; }

    // Send via pending TX (executed in main loop, outside async context)
    bool sent = false;
    if (action == "assume_on" || action == "assume_off") {
        // Correct the tracked state without transmitting
        artikaCodes.assumeLight(deviceId, action == "assume_on");
        sendDeviceState(request, deviceId);
        return;
    }
    if ((action == "on" && artikaCodes.getState(deviceId).lightOn) ||
        (action == "off" && !artikaCodes.getState(deviceId).lightOn)) {
        // Remote code is a toggle: already in the requested state, so don't send
        sendDeviceState(request, deviceId);
        return;
    }
    if (action == "on" || action == "off" || action == "toggle") {
        pendingTxDevice = deviceId;
        pendingTxCmd = CMD_LIGHT_ON;
        sent = artikaCodes.isLearned(deviceId, CMD_LIGHT_ON);
    } else if (action == "dimmer_up" || action == "brighter") {
        pendingTxCmd = CMD_DIMMER_UP;
        pendingTxDevice = deviceId;
        sent = artikaCodes.isLearned(deviceId, CMD_DIMMER_UP);
    } else if (action == "dimmer_down" || action == "dimmer") {
        pendingTxCmd = CMD_DIMMER_DOWN;
        pendingTxDevice = deviceId;
        sent = artikaCodes.isLearned(deviceId, CMD_DIMMER_DOWN);
    } else if (action == "cool") {
        pendingTxCmd = CMD_CCT_COOL;
        pendingTxDevice = deviceId;
        sent = artikaCodes.isLearned(deviceId, CMD_CCT_COOL);
    } else if (action == "warm") {
        pendingTxCmd = CMD_CCT_WARM;
        pendingTxDevice = deviceId;
        sent = artikaCodes.isLearned(deviceId, CMD_CCT_WARM);
    } else {
        sendError(request, 400, "Invalid action. Use: on, off, toggle, assume_on, assume_off, dimmer_up, dimmer_down, cool, warm");
        return;
    }

    if (!sent) {
        pendingTxCmd = -1;
        sendError(request, 503, "Command not learned yet. Use Setup page to learn codes first.");
        return;
    }

    // Return predicted state
    const DeviceFanState& st = artikaCodes.getState(deviceId);
    JsonDocument respDoc;
    JsonObject light = respDoc["light"].to<JsonObject>();
    if (action == "on" || action == "off" || action == "toggle") {
        light["power"] = !st.lightOn ? "on" : "off";  // Will toggle
    } else {
        light["power"] = st.lightOn ? "on" : "off";
    }

    String response;
    serializeJson(respDoc, response);
    request->send(200, "application/json", response);
}

// ─── POST /api/timer ─────────────────────────────────────────────────────────

void RESTHandler::handleTimerCommand(AsyncWebServerRequest* request, uint8_t* data, size_t len) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, data, len);
    if (err) {
        sendError(request, 400, "Invalid JSON body.");
        return;
    }

    if (!doc["target"].is<const char*>() || !doc["action"].is<const char*>()) {
        sendError(request, 400, "Missing 'target' or 'action' field.");
        return;
    }

    String target = doc["target"].as<String>();
    String action = doc["action"].as<String>();
    bool hasDuration = doc["duration"].is<unsigned int>();
    uint16_t duration = hasDuration ? doc["duration"].as<uint16_t>() : 0;

    TimerValidationResult validation = validateTimerRequest(target, action, duration, hasDuration);
    if (!validation.valid) {
        sendError(request, 400, validation.errorMessage);
        return;
    }

    DeviceState currentState = state_.getState();
    if (!currentState.radioAvailable) {
        sendError(request, 503, "Radio not available.");
        return;
    }

    CommandResult result = dispatcher_.execute(validation.command, CommandSource::REST);
    if (!result.success) {
        if (result.errorMessage.indexOf("no_ack") >= 0 ||
            result.errorMessage.indexOf("timeout") >= 0) {
            sendError(request, 504, "Device timeout: " + result.errorMessage);
        } else {
            sendError(request, 503, result.errorMessage);
        }
        return;
    }

    sendStateResponse(request, result.newState);
}

// ─── GET /api/status ─────────────────────────────────────────────────────────

void RESTHandler::handleStatus(AsyncWebServerRequest* request) {
    DeviceState s = state_.getState();

    // Fan/light state lives in artikaCodes, per device: /api/status?device=N
    uint8_t deviceId = 0;
    if (request->hasParam("device")) {
        int d = request->getParam("device")->value().toInt();
        if (d < 0 || d >= NUM_ACTIVE_DEVICES) { sendError(request, 400, "Invalid device ID"); return; }
        deviceId = (uint8_t)d;
    }
    const DeviceFanState& st = artikaCodes.getState(deviceId);

    JsonDocument doc;

    doc["device"] = deviceId;

    // Fan state
    JsonObject fan = doc["fan"].to<JsonObject>();
    fan["power"] = st.fanOn ? "on" : "off";
    fan["speed"] = st.fanSpeed;
    fan["direction"] = st.fanForward ? "forward" : "reverse";

    // Light state
    JsonObject light = doc["light"].to<JsonObject>();
    light["power"] = st.lightOn ? "on" : "off";
    light["brightness"] = s.brightness;

    // Timer state
    JsonObject timer = doc["timer"].to<JsonObject>();
    timer["active"] = (s.timerMinutes > 0);
    timer["remaining_minutes"] = s.timerMinutes;

    // Radio state
    JsonObject radio = doc["radio"].to<JsonObject>();
    radio["available"] = s.radioAvailable;

    // Uptime
    doc["uptime_seconds"] = millis() / 1000;

    String response;
    serializeJson(doc, response);
    request->send(200, "application/json", response);
}

// ─── POST /api/pair ──────────────────────────────────────────────────────────

void RESTHandler::handlePair(AsyncWebServerRequest* request, uint8_t* data, size_t len) {
    DeviceState currentState = state_.getState();
    if (!currentState.radioAvailable) {
        sendError(request, 503, "Radio not available.");
        return;
    }

    // Execute PAIR command
    FanCommand pairCmd = {CommandType::PAIR, 0};
    CommandResult result = dispatcher_.execute(pairCmd, CommandSource::REST);
    if (!result.success) {
        if (result.errorMessage.indexOf("no_ack") >= 0 ||
            result.errorMessage.indexOf("timeout") >= 0) {
            sendError(request, 504, "Device timeout: " + result.errorMessage);
        } else {
            sendError(request, 503, result.errorMessage);
        }
        return;
    }

    JsonDocument doc;
    doc["success"] = true;
    doc["message"] = "Pairing sequence initiated.";

    String response;
    serializeJson(doc, response);
    request->send(200, "application/json", response);
}

// ─── GET /api/config ─────────────────────────────────────────────────────────

void RESTHandler::handleConfigGet(AsyncWebServerRequest* request) {
    JsonDocument doc;

    // WiFi config (redact password)
    WiFiConfig wifi;
    if (config_.loadWiFiConfig(wifi)) {
        JsonObject wifiObj = doc["wifi"].to<JsonObject>();
        wifiObj["ssid"] = wifi.ssid;
        wifiObj["password"] = "********";  // Redacted
    }

    // MQTT config (redact password)
    MQTTConfig mqtt;
    if (config_.loadMQTTConfig(mqtt)) {
        JsonObject mqttObj = doc["mqtt"].to<JsonObject>();
        mqttObj["host"] = mqtt.host;
        mqttObj["port"] = mqtt.port;
        mqttObj["username"] = mqtt.username;
        mqttObj["password"] = "********";  // Redacted
        mqttObj["clientId"] = mqtt.clientId;
    }

    // RF config
    RFConfig rf;
    if (config_.loadRFConfig(rf)) {
        JsonObject rfObj = doc["rf"].to<JsonObject>();
        rfObj["channel"] = rf.channel;
        rfObj["addressLen"] = rf.addressLen;
        rfObj["dataRate"] = rf.dataRate;
        rfObj["crcMode"] = rf.crcMode;
        rfObj["payloadSize"] = rf.payloadSize;

        // Encode address as hex string
        String addrHex;
        for (uint8_t i = 0; i < rf.addressLen; i++) {
            if (rf.address[i] < 0x10) addrHex += "0";
            addrHex += String(rf.address[i], HEX);
        }
        rfObj["address"] = addrHex;
    }

    String response;
    serializeJson(doc, response);
    request->send(200, "application/json", response);
}

// ─── POST /api/config ────────────────────────────────────────────────────────

void RESTHandler::handleConfigPost(AsyncWebServerRequest* request, uint8_t* data, size_t len) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, data, len);
    if (err) {
        sendError(request, 400, "Invalid JSON body.");
        return;
    }

    bool anyUpdated = false;

    // Update WiFi config if present
    if (doc["wifi"].is<JsonObject>()) {
        JsonObject wifiObj = doc["wifi"];
        WiFiConfig wifi;

        if (wifiObj["ssid"].is<const char*>()) {
            strncpy(wifi.ssid, wifiObj["ssid"].as<const char*>(), sizeof(wifi.ssid) - 1);
        }
        if (wifiObj["password"].is<const char*>()) {
            strncpy(wifi.password, wifiObj["password"].as<const char*>(), sizeof(wifi.password) - 1);
        }

        if (strlen(wifi.ssid) == 0) {
            sendError(request, 400, "WiFi SSID cannot be empty.");
            return;
        }

        config_.saveWiFiConfig(wifi);
        anyUpdated = true;
    }

    // Update MQTT config if present
    if (doc["mqtt"].is<JsonObject>()) {
        JsonObject mqttObj = doc["mqtt"];
        MQTTConfig mqtt;

        if (mqttObj["host"].is<const char*>()) {
            strncpy(mqtt.host, mqttObj["host"].as<const char*>(), sizeof(mqtt.host) - 1);
        }
        if (mqttObj["port"].is<unsigned int>()) {
            mqtt.port = mqttObj["port"].as<uint16_t>();
        }
        if (mqttObj["username"].is<const char*>()) {
            strncpy(mqtt.username, mqttObj["username"].as<const char*>(), sizeof(mqtt.username) - 1);
        }
        if (mqttObj["password"].is<const char*>()) {
            strncpy(mqtt.password, mqttObj["password"].as<const char*>(), sizeof(mqtt.password) - 1);
        }
        if (mqttObj["clientId"].is<const char*>()) {
            strncpy(mqtt.clientId, mqttObj["clientId"].as<const char*>(), sizeof(mqtt.clientId) - 1);
        }

        if (strlen(mqtt.host) == 0) {
            sendError(request, 400, "MQTT host cannot be empty.");
            return;
        }

        config_.saveMQTTConfig(mqtt);
        anyUpdated = true;
    }

    // Update RF config if present
    if (doc["rf"].is<JsonObject>()) {
        JsonObject rfObj = doc["rf"];
        RFConfig rf;

        if (rfObj["channel"].is<unsigned int>()) {
            rf.channel = rfObj["channel"].as<uint8_t>();
        }
        if (rfObj["addressLen"].is<unsigned int>()) {
            rf.addressLen = rfObj["addressLen"].as<uint8_t>();
        }
        if (rfObj["dataRate"].is<unsigned int>()) {
            rf.dataRate = rfObj["dataRate"].as<uint8_t>();
        }
        if (rfObj["crcMode"].is<unsigned int>()) {
            rf.crcMode = rfObj["crcMode"].as<uint8_t>();
        }
        if (rfObj["payloadSize"].is<unsigned int>()) {
            rf.payloadSize = rfObj["payloadSize"].as<uint8_t>();
        }
        if (rfObj["address"].is<const char*>()) {
            // Parse hex string into address bytes
            String addrHex = rfObj["address"].as<String>();
            uint8_t addrIdx = 0;
            for (size_t i = 0; i + 1 < addrHex.length() && addrIdx < 5; i += 2) {
                char high = addrHex.charAt(i);
                char low = addrHex.charAt(i + 1);
                auto hexVal = [](char c) -> uint8_t {
                    if (c >= '0' && c <= '9') return c - '0';
                    if (c >= 'a' && c <= 'f') return 10 + c - 'a';
                    if (c >= 'A' && c <= 'F') return 10 + c - 'A';
                    return 0;
                };
                rf.address[addrIdx++] = (hexVal(high) << 4) | hexVal(low);
            }
        }

        if (!rf.isValid()) {
            sendError(request, 400, "Invalid RF configuration values.");
            return;
        }

        config_.saveRFConfig(rf);
        anyUpdated = true;
    }

    if (!anyUpdated) {
        sendError(request, 400, "No valid configuration sections provided. Use 'wifi', 'mqtt', or 'rf'.");
        return;
    }

    JsonDocument respDoc;
    respDoc["success"] = true;
    respDoc["message"] = "Configuration updated. Restart to apply changes.";

    String response;
    serializeJson(respDoc, response);
    request->send(200, "application/json", response);
}

void RESTHandler::sendDeviceState(AsyncWebServerRequest* request, uint8_t deviceId) {
    const DeviceFanState& st = artikaCodes.getState(deviceId);
    JsonDocument doc;
    doc["device"] = deviceId;
    doc["fan"]["power"] = st.fanOn ? "on" : "off";
    doc["fan"]["speed"] = st.fanSpeed;
    doc["fan"]["direction"] = st.fanForward ? "forward" : "reverse";
    doc["light"]["power"] = st.lightOn ? "on" : "off";

    String response;
    serializeJson(doc, response);
    request->send(200, "application/json", response);
}

// ─── Helpers ─────────────────────────────────────────────────────────────────

void RESTHandler::sendError(AsyncWebServerRequest* request, int code, const String& message) {
    JsonDocument doc;
    doc["error"] = true;
    doc["code"] = code;
    doc["message"] = message;

    String response;
    serializeJson(doc, response);
    request->send(code, "application/json", response);
}

void RESTHandler::sendStateResponse(AsyncWebServerRequest* request, const DeviceState& s) {
    JsonDocument doc;

    JsonObject fan = doc["fan"].to<JsonObject>();
    fan["power"] = s.fanOn ? "on" : "off";
    fan["speed"] = s.fanSpeed;
    fan["direction"] = s.fanForward ? "forward" : "reverse";

    JsonObject light = doc["light"].to<JsonObject>();
    light["power"] = s.lightOn ? "on" : "off";
    light["brightness"] = s.brightness;

    JsonObject timer = doc["timer"].to<JsonObject>();
    timer["active"] = (s.timerMinutes > 0);
    timer["remaining_minutes"] = s.timerMinutes;

    String response;
    serializeJson(doc, response);
    request->send(200, "application/json", response);
}

// ─── Learning API handlers ───────────────────────────────────────────────────

// Forward declare the radio controller (defined in main.cpp)
extern RadioController radioController;

// Pending TX variables are defined here (declared extern above for other handlers)
volatile int8_t pendingTxCmd = -1;
volatile uint8_t pendingTxDevice = 0;
uint16_t pendingTxPulses[256];
uint16_t pendingTxPulseCount = 0;

void RESTHandler::handleLearnStart(AsyncWebServerRequest* request, uint8_t* data, size_t len) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, data, len);
    if (err || !doc["command"].is<const char*>()) {
        sendError(request, 400, "Missing 'command' field");
        return;
    }

    learnTarget_ = doc["command"].as<String>();
    learnDeviceId_ = doc["device"].is<unsigned int>() ? doc["device"].as<uint8_t>() : 0;
    if (learnDeviceId_ >= NUM_ACTIVE_DEVICES) learnDeviceId_ = 0;
    learnState_ = 1;  // Learning

    // Start raw capture on radio
    radioController.startRawCapture();

    // Respond immediately (UI will poll for result)
    JsonDocument resp;
    resp["success"] = true;
    resp["message"] = "Learning started";
    resp["device"] = learnDeviceId_;
    String response;
    serializeJson(resp, response);
    request->send(200, "application/json", response);
}

void RESTHandler::handleLearnStatus(AsyncWebServerRequest* request) {
    JsonDocument doc;

    // Parse optional device query param for learned list
    uint8_t queryDevice = 0;
    if (request->hasParam("device")) {
        queryDevice = request->getParam("device")->value().toInt();
        if (queryDevice >= NUM_ACTIVE_DEVICES) queryDevice = 0;
    }

    // If currently learning, check if capture completed
    if (learnState_ == 1) {
        uint16_t pulseCount = radioController.getRawPulseCount();
        static uint32_t learnStartMs = millis();
        static uint16_t prevPulseCount = 0;
        static uint8_t stableChecks = 0;

        if (pulseCount > 20 && pulseCount == prevPulseCount) {
            stableChecks++;
            if (stableChecks > 2) {
                // Signal captured — try to decode
                radioController.stopRawCapture();

                uint16_t pulses[512];
                uint16_t count = (pulseCount < 512) ? pulseCount : 512;
                for (uint16_t i = 0; i < count; i++) {
                    pulses[i] = radioController.getRawPulse(i);
                }

                ArtikaCode decoded = ArtikaProtocol::decode(pulses, count);

                if (decoded.valid) {
                    learnedCode_ = decoded.code;
                    learnState_ = 2;  // Done

                    // Find clean signal and store
                    uint16_t startIdx = 0;
                    for (uint16_t i = 0; i + 3 < count; i++) {
                        bool aOk = (pulses[i] >= 300 && pulses[i] <= 600) || (pulses[i] >= 900 && pulses[i] <= 1400);
                        bool bOk = (pulses[i+1] >= 300 && pulses[i+1] <= 600) || (pulses[i+1] >= 900 && pulses[i+1] <= 1400);
                        bool cOk = (pulses[i+2] >= 300 && pulses[i+2] <= 600) || (pulses[i+2] >= 900 && pulses[i+2] <= 1400);
                        bool dOk = (pulses[i+3] >= 300 && pulses[i+3] <= 600) || (pulses[i+3] >= 900 && pulses[i+3] <= 1400);
                        if (aOk && bOk && cOk && dOk) { startIdx = i; break; }
                    }
                    uint16_t endIdx = count;
                    for (uint16_t i = startIdx; i < count; i++) {
                        if (pulses[i] > 8000) { endIdx = i; break; }
                    }
                    uint16_t sigLen = endIdx - startIdx;
                    if (sigLen > CODE_MAX_PULSES) sigLen = CODE_MAX_PULSES;

                    // Map command name to ArtikaCommand
                    ArtikaCommand acmd = CMD_MAX;
                    ArtikaCommand acmd2 = CMD_MAX;
                    if (learnTarget_ == "fan") { acmd = CMD_FAN_ON; acmd2 = CMD_FAN_OFF; }
                    else if (learnTarget_ == "light") { acmd = CMD_LIGHT_ON; acmd2 = CMD_LIGHT_OFF; }
                    else if (learnTarget_ == "low") { acmd = CMD_SPEED_LOW; acmd2 = CMD_SPEED1; }
                    else if (learnTarget_ == "med") { acmd = CMD_SPEED_MED; acmd2 = CMD_SPEED2; }
                    else if (learnTarget_ == "high") { acmd = CMD_SPEED_HIGH; acmd2 = CMD_SPEED3; }
                    else if (learnTarget_ == "reverse") acmd = CMD_REVERSE;
                    else if (learnTarget_ == "dimmer_up") acmd = CMD_DIMMER_UP;
                    else if (learnTarget_ == "dimmer_down") acmd = CMD_DIMMER_DOWN;
                    else if (learnTarget_ == "cct_cool") acmd = CMD_CCT_COOL;
                    else if (learnTarget_ == "cct_warm") acmd = CMD_CCT_WARM;
                    else if (learnTarget_ == "timer_1h") acmd = CMD_TIMER_1H;
                    else if (learnTarget_ == "timer_4h") acmd = CMD_TIMER_4H;

                    if (acmd != CMD_MAX) {
                        artikaCodes.store(learnDeviceId_, acmd, decoded.code, decoded.bitLength,
                                          &pulses[startIdx], sigLen);
                    }
                    if (acmd2 != CMD_MAX) {
                        artikaCodes.store(learnDeviceId_, acmd2, decoded.code, decoded.bitLength,
                                          &pulses[startIdx], sigLen);
                    }

                    // Store clean pulses in persistent buffer for Test button
                    lastLearnedPulseCount_ = (sigLen > 256) ? 256 : sigLen;
                    memcpy(lastLearnedPulses_, &pulses[startIdx],
                           lastLearnedPulseCount_ * sizeof(uint16_t));
                } else {
                    learnState_ = 3;  // Failed
                }
                stableChecks = 0;
                prevPulseCount = 0;
            }
        } else {
            stableChecks = 0;
            prevPulseCount = pulseCount;
        }

        // Timeout after 12 seconds
        if (millis() - learnStartMs > 12000 && learnState_ == 1) {
            radioController.stopRawCapture();
            learnState_ = 3;  // Failed
            stableChecks = 0;
            prevPulseCount = 0;
        }

        // Reset start time on new learn request
        if (prevPulseCount == 0 && pulseCount == 0) {
            learnStartMs = millis();
        }
    }

    // Build response
    if (learnState_ == 0) {
        doc["state"] = "idle";
    } else if (learnState_ == 1) {
        doc["state"] = "learning";
        doc["pulses"] = radioController.getRawPulseCount();
    } else if (learnState_ == 2) {
        doc["state"] = "done";
        doc["code"] = learnedCode_;
        doc["command"] = learnTarget_;
        doc["device"] = learnDeviceId_;
        learnState_ = 0;  // Reset for next learn
    } else if (learnState_ == 3) {
        doc["state"] = "failed";
        learnState_ = 0;  // Reset
    }

    // Include list of all learned commands for the queried device
    JsonArray learned = doc["learned"].to<JsonArray>();
    if (artikaCodes.isLearned(queryDevice, CMD_FAN_ON)) learned.add("fan");
    if (artikaCodes.isLearned(queryDevice, CMD_LIGHT_ON)) learned.add("light");
    if (artikaCodes.isLearned(queryDevice, CMD_SPEED_LOW)) learned.add("low");
    if (artikaCodes.isLearned(queryDevice, CMD_SPEED_MED)) learned.add("med");
    if (artikaCodes.isLearned(queryDevice, CMD_SPEED_HIGH)) learned.add("high");
    if (artikaCodes.isLearned(queryDevice, CMD_REVERSE)) learned.add("reverse");
    if (artikaCodes.isLearned(queryDevice, CMD_DIMMER_UP)) learned.add("dimmer_up");
    if (artikaCodes.isLearned(queryDevice, CMD_DIMMER_DOWN)) learned.add("dimmer_down");
    if (artikaCodes.isLearned(queryDevice, CMD_CCT_COOL)) learned.add("cct_cool");
    if (artikaCodes.isLearned(queryDevice, CMD_CCT_WARM)) learned.add("cct_warm");
    if (artikaCodes.isLearned(queryDevice, CMD_TIMER_1H)) learned.add("timer_1h");
    if (artikaCodes.isLearned(queryDevice, CMD_TIMER_4H)) learned.add("timer_4h");

    String response;
    serializeJson(doc, response);
    request->send(200, "application/json", response);
}

void RESTHandler::handleLearnTest(AsyncWebServerRequest* request, uint8_t* data, size_t len) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, data, len);
    if (err || !doc["command"].is<const char*>()) {
        sendError(request, 400, "Missing 'command' field");
        return;
    }

    String cmd = doc["command"].as<String>();
    uint8_t deviceId = doc["device"].is<unsigned int>() ? doc["device"].as<uint8_t>() : 0;
    if (deviceId >= NUM_ACTIVE_DEVICES) deviceId = 0;

    // Map command name to ArtikaCommand (same mapping as learn)
    ArtikaCommand acmd = CMD_MAX;
    if (cmd == "fan") acmd = CMD_FAN_ON;
    else if (cmd == "light") acmd = CMD_LIGHT_ON;
    else if (cmd == "low") acmd = CMD_SPEED_LOW;
    else if (cmd == "med") acmd = CMD_SPEED_MED;
    else if (cmd == "high") acmd = CMD_SPEED_HIGH;
    else if (cmd == "reverse") acmd = CMD_REVERSE;
    else if (cmd == "dimmer_up") acmd = CMD_DIMMER_UP;
    else if (cmd == "dimmer_down") acmd = CMD_DIMMER_DOWN;
    else if (cmd == "cct_cool") acmd = CMD_CCT_COOL;
    else if (cmd == "cct_warm") acmd = CMD_CCT_WARM;
    else if (cmd == "timer_1h") acmd = CMD_TIMER_1H;
    else if (cmd == "timer_4h") acmd = CMD_TIMER_4H;

    if (acmd == CMD_MAX || !artikaCodes.isLearned(deviceId, acmd)) {
        sendError(request, 400, "Command not learned yet");
        return;
    }

    // Use same path as Control page (which works!)
    pendingTxCmd = (int8_t)acmd;
    pendingTxDevice = deviceId;

    JsonDocument resp;
    resp["success"] = true;
    String response;
    serializeJson(resp, response);
    request->send(200, "application/json", response);
}

void RESTHandler::handleLearnDelete(AsyncWebServerRequest* request, uint8_t* data, size_t len) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, data, len);
    if (err || !doc["command"].is<const char*>()) {
        sendError(request, 400, "Missing 'command' field");
        return;
    }

    String cmd = doc["command"].as<String>();
    uint8_t deviceId = doc["device"].is<unsigned int>() ? doc["device"].as<uint8_t>() : 0;
    if (deviceId >= NUM_ACTIVE_DEVICES) deviceId = 0;

    // Map command name to ArtikaCommand(s) — same as learn
    ArtikaCommand acmd = CMD_MAX;
    ArtikaCommand acmd2 = CMD_MAX;
    if (cmd == "fan") { acmd = CMD_FAN_ON; acmd2 = CMD_FAN_OFF; }
    else if (cmd == "light") { acmd = CMD_LIGHT_ON; acmd2 = CMD_LIGHT_OFF; }
    else if (cmd == "low") { acmd = CMD_SPEED_LOW; acmd2 = CMD_SPEED1; }
    else if (cmd == "med") { acmd = CMD_SPEED_MED; acmd2 = CMD_SPEED2; }
    else if (cmd == "high") { acmd = CMD_SPEED_HIGH; acmd2 = CMD_SPEED3; }
    else if (cmd == "reverse") acmd = CMD_REVERSE;
    else if (cmd == "dimmer_up") acmd = CMD_DIMMER_UP;
    else if (cmd == "dimmer_down") acmd = CMD_DIMMER_DOWN;
    else if (cmd == "cct_cool") acmd = CMD_CCT_COOL;
    else if (cmd == "cct_warm") acmd = CMD_CCT_WARM;
    else if (cmd == "timer_1h") acmd = CMD_TIMER_1H;
    else if (cmd == "timer_4h") acmd = CMD_TIMER_4H;

    if (acmd == CMD_MAX) {
        sendError(request, 400, "Unknown command");
        return;
    }

    // Clear the stored code(s) from artikaCodes
    artikaCodes.clear(deviceId, acmd);
    if (acmd2 != CMD_MAX) artikaCodes.clear(deviceId, acmd2);

    JsonDocument resp;
    resp["success"] = true;
    String response;
    serializeJson(resp, response);
    request->send(200, "application/json", response);
}

#endif // NATIVE_BUILD
