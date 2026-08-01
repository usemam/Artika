#include "state_manager.h"

DeviceState StateManager::getState() const {
    return state_;
}

void StateManager::updateFromCommand(const FanCommand& cmd, bool success) {
    if (!success) {
        return;  // State unchanged on failure
    }

    switch (cmd.type) {
        case CommandType::FAN_ON:
            state_.fanOn = true;
            break;
        case CommandType::FAN_OFF:
            state_.fanOn = false;
            break;
        case CommandType::SPEED:
            state_.fanSpeed = cmd.parameter;
            state_.fanOn = true;  // Setting speed implies fan is on
            break;
        case CommandType::REVERSE:
            state_.fanForward = !state_.fanForward;
            break;
        case CommandType::LIGHT_ON:
            state_.lightOn = true;
            break;
        case CommandType::LIGHT_OFF:
            state_.lightOn = false;
            break;
        case CommandType::BRIGHTNESS:
            state_.brightness = cmd.parameter;
            state_.lightOn = true;  // Setting brightness implies light is on
            break;
        case CommandType::TIMER:
            // Timer parameter is in hours (1, 2, 4, 8)
            state_.timerMinutes = static_cast<uint16_t>(cmd.parameter) * 60;
            break;
        case CommandType::PAIR:
            // Pairing doesn't change device state directly
            break;
    }
}

bool StateManager::ensureInitialized() {
    if (!initialized_) {
        initialized_ = prefs_.begin(NVS_NAMESPACE, false);
    }
    return initialized_;
}

void StateManager::persist() {
    if (!ensureInitialized()) {
        return;
    }

    prefs_.putUChar(KEY_FAN_ON, state_.fanOn ? 1 : 0);
    prefs_.putUChar(KEY_FAN_SPEED, state_.fanSpeed);
    prefs_.putUChar(KEY_FAN_FWD, state_.fanForward ? 1 : 0);
    prefs_.putUChar(KEY_LIGHT_ON, state_.lightOn ? 1 : 0);
    prefs_.putUChar(KEY_BRIGHTNESS, state_.brightness);
    prefs_.putUShort(KEY_TIMER_MIN, state_.timerMinutes);
}

void StateManager::load() {
    if (!ensureInitialized()) {
        return;
    }

    // Only load if state has been persisted before (check for key existence)
    if (!prefs_.isKey(KEY_FAN_ON)) {
        return;  // No persisted state, keep defaults
    }

    state_.fanOn = prefs_.getUChar(KEY_FAN_ON, 0) != 0;
    state_.fanSpeed = prefs_.getUChar(KEY_FAN_SPEED, 0);
    state_.fanForward = prefs_.getUChar(KEY_FAN_FWD, 1) != 0;
    state_.lightOn = prefs_.getUChar(KEY_LIGHT_ON, 0) != 0;
    state_.brightness = prefs_.getUChar(KEY_BRIGHTNESS, 0);
    state_.timerMinutes = prefs_.getUShort(KEY_TIMER_MIN, 0);
}
