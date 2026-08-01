#pragma once

#ifndef NATIVE_BUILD

#include <Arduino.h>
#include "command_dispatcher.h"
#include "state_manager.h"

/**
 * AlexaHandler — Exposes the fan and light as virtual Philips Hue devices
 * on the local network. Alexa discovers them without any cloud service or
 * Home Assistant.
 *
 * Supported voice commands:
 *   "Alexa, turn on the fan"
 *   "Alexa, turn off the fan"
 *   "Alexa, set fan to 50%" (maps percentage to speed 1-6)
 *   "Alexa, turn on the light"
 *   "Alexa, turn off the light"
 *   "Alexa, set light to 80%" (maps percentage to brightness 1-6)
 *
 * Discovery: Say "Alexa, discover devices" after booting.
 * Devices appear as "Artika Fan" and "Artika Light".
 */
class AlexaHandler {
public:
    AlexaHandler(CommandDispatcher& dispatcher, StateManager& state);

    /**
     * Initialize fauxmoESP and register virtual devices.
     * Call after WiFi is connected.
     */
    void begin();

    /**
     * Handle Alexa UDP discovery and TCP commands.
     * Must be called in the main loop().
     */
    void loop();

private:
    CommandDispatcher& dispatcher_;
    StateManager& state_;

    // Convert Alexa brightness percentage (0-255) to fan speed (1-6)
    uint8_t percentToSpeed(uint8_t value);

    // Convert Alexa brightness percentage (0-255) to light brightness (1-6)
    uint8_t percentToBrightness(uint8_t value);
};

#endif // NATIVE_BUILD
