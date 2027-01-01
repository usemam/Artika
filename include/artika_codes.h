#pragma once

#ifndef NATIVE_BUILD

#include <Arduino.h>
#include <stdint.h>
#include <ELECHOUSE_CC1101_SRC_DRV.h>
#include "artika_protocol.h"

/**
 * ArtikaCodeSender — Sends Artika fan codes via CC1101.
 * 
 * Stores learned codes for multiple devices and provides a simple interface
 * for the REST API, Web UI, and Alexa to send commands.
 * 
 * Codes are stored as both decoded values (for identification)
 * and raw pulse timings (for reliable transmission).
 */

// Maximum number of supported devices (rooms)
#define MAX_DEVICES 4

// Device name table
#define NUM_ACTIVE_DEVICES 2
static const char* const DEVICE_NAMES[NUM_ACTIVE_DEVICES] = {"Bedroom", "Dining Room"};

// Command slots — matches actual Artika remote buttons
enum ArtikaCommand : uint8_t {
    CMD_FAN_ON = 0,       // Fan ON/OFF toggle
    CMD_FAN_OFF,          // Same as FAN_ON (toggle)
    CMD_LIGHT_ON,         // Light ON/OFF toggle
    CMD_LIGHT_OFF,        // Same as LIGHT_ON (toggle)
    CMD_SPEED_LOW,        // Fan speed LOW
    CMD_SPEED_MED,        // Fan speed MED
    CMD_SPEED_HIGH,       // Fan speed HIGH
    CMD_REVERSE,          // Fan direction FWR/REV toggle
    CMD_DIMMER_UP,        // Brightness increase
    CMD_DIMMER_DOWN,      // Brightness decrease
    CMD_CCT_COOL,         // Color temperature COOL
    CMD_CCT_WARM,         // Color temperature WARM
    CMD_TIMER_1H,         // Timer 1 hour
    CMD_TIMER_4H,         // Timer 4 hours
    CMD_SPEED1,           // Alias for LOW
    CMD_SPEED2,           // Alias for MED
    CMD_SPEED3,           // Alias for HIGH
    CMD_MAX
};

// Max raw pulses stored per code
#define CODE_MAX_PULSES 64

struct StoredCode {
    uint32_t code;
    uint8_t bitLength;
    uint16_t rawPulses[CODE_MAX_PULSES];
    uint16_t rawPulseCount;
    bool learned;
};

// Per-device state: what the fan should be doing, since it can't report back.
// Saved to NVS, so it survives a restart.
struct DeviceFanState {
    bool fanOn = false;
    bool lightOn = false;
    uint8_t fanSpeed = 0;   // 1=low, 2=med, 3=high, 0=unknown
    bool fanForward = true;
};

class ArtikaCodeSender {
public:
    ArtikaCodeSender();

    /**
     * Load learned codes from NVS for all devices. Call on boot.
     */
    void loadFromNVS();

    /**
     * Save all learned codes to NVS for all devices.
     */
    void saveToNVS();

    /**
     * Send a command for a specific device.
     * @param deviceId Device index (0 = Bedroom, 1 = Dining Room)
     * @param cmd Command slot
     * @return true if code was learned and transmitted
     */
    bool send(uint8_t deviceId, ArtikaCommand cmd);

    /**
     * Send a command for device 0 (backward compat).
     */
    bool send(ArtikaCommand cmd) { return send(0, cmd); }

    /**
     * Send a raw 24-bit code using standard Artika timing.
     */
    bool sendCode(uint32_t code, uint8_t bits = 24);

    /**
     * Store a learned code (with raw pulses) into a command slot for a device.
     */
    void store(uint8_t deviceId, ArtikaCommand cmd, uint32_t code, uint8_t bitLength,
               const uint16_t* rawPulses, uint16_t rawPulseCount);

    /**
     * Store for device 0 (backward compat).
     */
    void store(ArtikaCommand cmd, uint32_t code, uint8_t bitLength,
               const uint16_t* rawPulses, uint16_t rawPulseCount) {
        store(0, cmd, code, bitLength, rawPulses, rawPulseCount);
    }

    /**
     * Check if a command has been learned for a specific device.
     */
    bool isLearned(uint8_t deviceId, ArtikaCommand cmd) const;

    /**
     * Check for device 0 (backward compat).
     */
    bool isLearned(ArtikaCommand cmd) const { return isLearned(0, cmd); }

    /**
     * Get stored code value for a specific device.
     */
    uint32_t getCode(uint8_t deviceId, ArtikaCommand cmd) const;

    /**
     * Get for device 0 (backward compat).
     */
    uint32_t getCode(ArtikaCommand cmd) const { return getCode(0, cmd); }

    /**
     * Clear (delete) a stored code for a specific device.
     */
    void clear(uint8_t deviceId, ArtikaCommand cmd);

    /**
     * Get the tracked state for a device.
     */
    const DeviceFanState& getState(uint8_t deviceId) const;

    /**
     * Update tracked state for a code that went out without send(): a press on the
     * original remote, or a serial command.
     * @return true if the code is learned for any device
     */
    bool noteCode(uint32_t code, uint8_t bitLength);

    /** Save tracked state to NVS if it changed. Call from the main loop. */
    void saveStatesIfChanged();

    /** Correct tracked state without transmitting. */
    void assumeFan(uint8_t deviceId, bool on) { if (deviceId < MAX_DEVICES) states_[deviceId].fanOn = on; }
    void assumeLight(uint8_t deviceId, bool on) { if (deviceId < MAX_DEVICES) states_[deviceId].lightOn = on; }

    /**
     * Set the GDO0 pin used for TX.
     */
    void setPin(uint8_t pin) { txPin_ = pin; }

private:
    StoredCode codes_[MAX_DEVICES][CMD_MAX];
    DeviceFanState states_[MAX_DEVICES];
    uint8_t savedStates_[MAX_DEVICES] = {};  // As packed in NVS
    uint8_t txPin_ = 4;

    // Last code noteCode() didn't know. If it is being learned right now, that
    // press also switched the fan, so store() applies it.
    uint32_t unknownCode_ = 0;
    uint8_t unknownBits_ = 0;
    uint32_t unknownAtMs_ = 0;

    void applyToState(uint8_t deviceId, ArtikaCommand cmd);
    void loadStates();
    void configureTx();
    void restoreRx();
    void saveDeviceToNVS(uint8_t deviceId);
    void loadDeviceFromNVS(uint8_t deviceId);
};

// Global instance
extern ArtikaCodeSender artikaCodes;

#endif // NATIVE_BUILD
