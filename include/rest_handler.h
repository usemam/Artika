#pragma once

#include "models.h"

#ifndef NATIVE_BUILD
#include <ESPAsyncWebServer.h>
#include "command_dispatcher.h"
#include "state_manager.h"
#include "config_store.h"
#endif

// ─── Validation structures (natively testable) ───────────────────────────────

/**
 * Validation result returned by standalone validation functions.
 * These are platform-independent and can be tested natively.
 */
struct ValidationResult {
    bool valid;
    String errorMessage;
    FanCommand command;  // Populated only when valid == true
};

struct TimerValidationResult {
    bool valid;
    String errorMessage;
    FanCommand command;
    String target;  // "fan" or "light"
};

/**
 * Validate a fan command request.
 * @param action  The action string: "on", "off", "speed", "reverse"
 * @param value   The numeric value (used for "speed" action, 1-6)
 * @param hasValue Whether the value field was present in the JSON
 * @return ValidationResult with command populated if valid
 */
ValidationResult validateFanRequest(const String& action, uint8_t value, bool hasValue);

/**
 * Validate a light command request.
 * @param action  The action string: "on", "off", "brightness"
 * @param value   The numeric value (used for "brightness" action, 1-6)
 * @param hasValue Whether the value field was present in the JSON
 * @return ValidationResult with command populated if valid
 */
ValidationResult validateLightRequest(const String& action, uint8_t value, bool hasValue);

/**
 * Validate a timer command request.
 * @param target   The target string: "fan" or "light"
 * @param action   The action string: "set" or "cancel"
 * @param duration The duration in minutes (used for "set" action)
 * @param hasDuration Whether the duration field was present in the JSON
 * @return TimerValidationResult with command populated if valid
 */
TimerValidationResult validateTimerRequest(const String& target, const String& action,
                                           uint16_t duration, bool hasDuration);

// ─── ESP32-only REST handler class ──────────────────────────────────────────

#ifndef NATIVE_BUILD

/**
 * RESTHandler — Registers HTTP routes on ESPAsyncWebServer and dispatches
 * commands through the CommandDispatcher.
 *
 * Endpoints:
 *   POST /api/fan     — Fan commands (power, speed, direction)
 *   POST /api/light   — Light commands (power, brightness)
 *   POST /api/timer   — Timer commands
 *   GET  /api/status  — Current device state
 *   POST /api/pair    — Initiate pairing
 *   POST /api/config  — Update WiFi/MQTT/RF configuration
 *   GET  /api/config  — Read current configuration (passwords redacted)
 *
 * Requirements: 11.1, 11.2, 11.3, 11.4, 11.5, 11.6, 11.7
 */
class RESTHandler {
public:
    RESTHandler(CommandDispatcher& dispatcher, StateManager& state, ConfigStore& config);

    /**
     * Register all REST API routes on the given server.
     * Must be called before server.begin().
     */
    void begin(AsyncWebServer& server);

    /** True while the Setup page waits for a button press (12 s at most). */
    bool isLearning() const { return learnState_ == 1 && millis() - learnStartMs_ <= 12000; }

private:
    CommandDispatcher& dispatcher_;
    StateManager& state_;
    ConfigStore& config_;

    // Route handlers
    void handleFanCommand(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    void handleLightCommand(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    void handleTimerCommand(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    void handleStatus(AsyncWebServerRequest* request);
    void handlePair(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    void handleConfigGet(AsyncWebServerRequest* request);
    void handleConfigPost(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    void handleLearnStart(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    void handleLearnStatus(AsyncWebServerRequest* request);
    void handleLearnTest(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    void handleLearnDelete(AsyncWebServerRequest* request, uint8_t* data, size_t len);

    // Learn state
    volatile uint8_t learnState_ = 0;  // 0=idle, 1=learning, 2=done, 3=failed
    String learnTarget_;
    uint8_t learnDeviceId_ = 0;        // Which device we're learning for
    uint32_t learnedCode_ = 0;
    uint32_t learnStartMs_ = 0;

    // Helper: send JSON error response
    void sendError(AsyncWebServerRequest* request, int code, const String& message);
    void sendDeviceState(AsyncWebServerRequest* request, uint8_t deviceId);

    // Helper: send device state as JSON response
    void sendStateResponse(AsyncWebServerRequest* request, const DeviceState& state);
};

#endif // NATIVE_BUILD
