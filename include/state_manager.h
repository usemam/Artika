#pragma once

#include "models.h"

#ifdef NATIVE_BUILD
    #include <map>
    #include <string>
    #include <vector>
    #include <cstring>
    // Reuse the mock Preferences from config_store.h
    #include "config_store.h"
#else
    #include <Preferences.h>
#endif

/**
 * StateManager — Maintains current known state of the fan and light.
 * Uses optimistic updates (assumes success on TX confirmation since the
 * Artika receiver has no back-channel).
 *
 * Persists state to NVS so it survives reboots (Requirements 4.1, 4.2, 10.3, 10.7, 11.2).
 */
class StateManager {
public:
    StateManager() = default;

    // Get current device state
    DeviceState getState() const;

    // Update state based on command execution result
    void updateFromCommand(const FanCommand& cmd, bool success);

    // Persistence (NVS)
    // persist() saves current state to NVS
    void persist();
    // load() restores state from NVS on boot
    void load();

#ifdef NATIVE_BUILD
    // Test access to underlying Preferences mock
    Preferences& getPrefs() { return prefs_; }
#endif

private:
    DeviceState state_;
    Preferences prefs_;
    bool initialized_ = false;

    // NVS namespace for device state (separate from config)
    static constexpr const char* NVS_NAMESPACE = "artika_state";

    // NVS keys
    static constexpr const char* KEY_FAN_ON = "fan_on";
    static constexpr const char* KEY_FAN_SPEED = "fan_speed";
    static constexpr const char* KEY_FAN_FWD = "fan_fwd";
    static constexpr const char* KEY_LIGHT_ON = "light_on";
    static constexpr const char* KEY_BRIGHTNESS = "brightness";
    static constexpr const char* KEY_TIMER_MIN = "timer_min";

    // Ensure NVS namespace is opened
    bool ensureInitialized();
};
