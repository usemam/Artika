#pragma once

#include "models.h"
#include "payload_codec.h"
#include "state_manager.h"
#include <stdint.h>

// Callback type for state change notifications
#ifdef NATIVE_BUILD
    #include <functional>
    using StateChangeCallback = std::function<void(const DeviceState&, CommandSource)>;
#else
    using StateChangeCallback = void(*)(const DeviceState&, CommandSource);
#endif

/**
 * RadioInterface — Abstract interface for RF transmission.
 * Allows the CommandDispatcher to be tested natively with mock radios.
 */
class RadioInterface {
public:
    virtual ~RadioInterface() = default;
    virtual bool isInitialized() const = 0;
    virtual TransmitResult transmit(const uint8_t* payload, uint8_t len) = 0;
};

#ifndef NATIVE_BUILD
#include "radio_controller.h"

/**
 * RadioControllerAdapter — Wraps the ESP32-only RadioController
 * to implement RadioInterface.
 */
class RadioControllerAdapter : public RadioInterface {
public:
    explicit RadioControllerAdapter(RadioController& rc) : rc_(rc) {}
    bool isInitialized() const override { return rc_.isInitialized(); }
    TransmitResult transmit(const uint8_t* payload, uint8_t len) override {
        return rc_.transmit(payload, len);
    }
private:
    RadioController& rc_;
};
#endif // NATIVE_BUILD

/**
 * CommandDispatcher — Central routing and validation layer.
 * All interfaces (MQTT, REST, Web UI, Serial) funnel commands through here.
 *
 * Behavior:
 * 1. Check radio availability — return error immediately if not initialized
 * 2. Format command via PayloadCodec — return error if format fails (invalid params)
 * 3. Transmit payload via RadioInterface
 * 4. On no_ack: retry up to maxRetries_ additional times (maxRetries_+1 total attempts)
 * 5. On success: update state optimistically, invoke state change callback
 * 6. On failure: return CommandResult with success=false
 */
class CommandDispatcher {
public:
    CommandDispatcher(RadioInterface& radio, PayloadCodec& codec, StateManager& state);

    // Execute a fan/light command from any source
    CommandResult execute(const FanCommand& cmd, CommandSource source);

    // Register state change callback for state publish after command execution
    void onStateChange(StateChangeCallback cb);

private:
    RadioInterface& radio_;
    PayloadCodec& codec_;
    StateManager& state_;
    StateChangeCallback callback_ = nullptr;
    uint8_t maxRetries_ = 3;
    uint16_t ackTimeoutMs_ = 10;
};
