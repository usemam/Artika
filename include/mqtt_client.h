#pragma once

#include "models.h"
#include <stdint.h>

// ============================================================
// Pure logic functions — testable natively without ESP32/PubSubClient
// ============================================================

/**
 * Calculate exponential backoff delay for MQTT reconnection.
 * Formula: min(1000 * 2^(failureCount-1), 60000) ms
 *
 * @param failureCount Number of consecutive failures (1-based, 0 treated as 1)
 * @return Backoff delay in milliseconds (1000..60000)
 */
uint32_t calculateBackoff(uint8_t failureCount);

/**
 * Validation result for MQTT command messages.
 */
struct MQTTValidationResult {
    bool valid;
    FanCommand command;
    String errorMessage;
};

/**
 * Validate and parse a fan command JSON payload.
 * Expected format: {"action":"on"|"off"|"speed"|"reverse","value":N}
 * - "on"/"off"/"reverse" do not require value
 * - "speed" requires value 1-6
 *
 * @param json Null-terminated JSON string
 * @return Validation result with parsed command or error message
 */
MQTTValidationResult validateFanCommand(const char* json);

/**
 * Validate and parse a light command JSON payload.
 * Expected format: {"action":"on"|"off"|"brightness","value":N}
 * - "on"/"off" do not require value
 * - "brightness" requires value 1-6
 *
 * @param json Null-terminated JSON string
 * @return Validation result with parsed command or error message
 */
MQTTValidationResult validateLightCommand(const char* json);

/**
 * Validate and parse a timer command JSON payload.
 * Expected format: {"target":"fan"|"light","action":"set"|"cancel","duration":N}
 * - "cancel" does not require duration
 * - "set" requires duration > 0
 *
 * @param json Null-terminated JSON string
 * @return Validation result with parsed command or error message
 */
MQTTValidationResult validateTimerCommand(const char* json);

// ============================================================
// ESP32-specific MQTT Client (guarded for native builds)
// ============================================================

#ifndef NATIVE_BUILD

#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

// Callback type for routed commands from MQTT
using MQTTCommandCallback = void(*)(const FanCommand& cmd, CommandSource source);

/**
 * MQTTClient — Handles broker connection, command subscription,
 * state publishing, and Home Assistant auto-discovery.
 *
 * Requirements: 10.1, 10.2, 10.3, 10.4, 10.5, 10.6, 10.7
 */
class MQTTClient {
public:
    MQTTClient();

    /**
     * Initialize and connect to the MQTT broker.
     * Sets up LWT on artika-bridge/status with "offline" payload.
     * @param config MQTT broker configuration
     */
    void begin(const MQTTConfig& config);

    /**
     * Main loop — call from Arduino loop().
     * Handles PubSubClient loop and reconnection with exponential backoff.
     */
    void loop();

    /**
     * Check if connected to broker.
     */
    bool isConnected() const;

    /**
     * Publish Home Assistant auto-discovery messages for fan and light entities.
     */
    void publishDiscovery();

    /**
     * Publish current device state as JSON to fan/state and light/state topics.
     * @param state Current device state
     */
    void publishState(const DeviceState& state);

    /**
     * Register callback for incoming parsed commands.
     * Commands are routed to the CommandDispatcher via this callback.
     * @param cb Callback function receiving parsed FanCommand and source
     */
    void onCommand(MQTTCommandCallback cb);

private:
    // Reconnect with exponential backoff
    void reconnect();

    // PubSubClient message callback (static to work with C callback)
    static void mqttCallback(char* topic, byte* payload, unsigned int length);

    // Process incoming message (instance method called from static callback)
    void handleMessage(const char* topic, const char* payload, unsigned int length);

    // Publish error to state topic
    void publishError(const char* topic, const char* errorMsg);

    // Singleton instance pointer (needed for static callback)
    static MQTTClient* instance_;

    WiFiClient wifiClient_;
    PubSubClient client_;
    MQTTConfig config_;
    MQTTCommandCallback commandCallback_ = nullptr;

    // Reconnection state
    uint8_t failureCount_ = 0;
    uint32_t lastReconnectAttempt_ = 0;
    bool wasConnected_ = false;

    // Topic constants
    static constexpr const char* TOPIC_FAN_COMMAND = "artika-bridge/fan/command";
    static constexpr const char* TOPIC_FAN_STATE = "artika-bridge/fan/state";
    static constexpr const char* TOPIC_LIGHT_COMMAND = "artika-bridge/light/command";
    static constexpr const char* TOPIC_LIGHT_STATE = "artika-bridge/light/state";
    static constexpr const char* TOPIC_TIMER_COMMAND = "artika-bridge/timer/command";
    static constexpr const char* TOPIC_STATUS = "artika-bridge/status";
    static constexpr const char* TOPIC_HA_FAN_CONFIG = "homeassistant/fan/artika-bridge/config";
    static constexpr const char* TOPIC_HA_LIGHT_CONFIG = "homeassistant/light/artika-bridge/config";
};

#endif // NATIVE_BUILD
