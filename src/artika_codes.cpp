#ifndef NATIVE_BUILD

#include "artika_codes.h"
#include "radio_controller.h"
#include <Preferences.h>

// Global instance
ArtikaCodeSender artikaCodes;

// NVS storage
static Preferences codePrefs;
static const char* NVS_NS = "artika_codes";
static const char* NVS_STATE_NS = "fan_state";

extern RadioController radioController;  // Defined in main.cpp

ArtikaCodeSender::ArtikaCodeSender() {
    memset(codes_, 0, sizeof(codes_));
}

void ArtikaCodeSender::loadFromNVS() {
    loadStates();
    for (uint8_t d = 0; d < NUM_ACTIVE_DEVICES; d++) {
        loadDeviceFromNVS(d);
    }
}

void ArtikaCodeSender::loadDeviceFromNVS(uint8_t deviceId) {
    if (deviceId >= MAX_DEVICES) return;
    if (!codePrefs.begin(NVS_NS, true)) return;  // Read-only

    for (uint8_t i = 0; i < CMD_MAX; i++) {
        char key[20];
        snprintf(key, sizeof(key), "d%d_cmd%d_code", deviceId, i);

        if (!codePrefs.isKey(key)) {
            // Backward compat: try old key format for device 0
            if (deviceId == 0) {
                snprintf(key, sizeof(key), "cmd%d_code", i);
                if (!codePrefs.isKey(key)) continue;
            } else {
                continue;
            }
        }

        codes_[deviceId][i].code = codePrefs.getULong(key, 0);

        // Use same prefix for remaining keys
        char prefix[12];
        if (deviceId == 0 && !codePrefs.isKey(key)) {
            // old format fallback already handled above
        }
        // Try new format first, then old for device 0
        char bitsKey[20], plenKey[20], rawKey[20];
        snprintf(bitsKey, sizeof(bitsKey), "d%d_cmd%d_bits", deviceId, i);
        snprintf(plenKey, sizeof(plenKey), "d%d_cmd%d_plen", deviceId, i);
        snprintf(rawKey, sizeof(rawKey), "d%d_cmd%d_raw", deviceId, i);

        if (!codePrefs.isKey(bitsKey) && deviceId == 0) {
            snprintf(bitsKey, sizeof(bitsKey), "cmd%d_bits", i);
            snprintf(plenKey, sizeof(plenKey), "cmd%d_plen", i);
            snprintf(rawKey, sizeof(rawKey), "cmd%d_raw", i);
        }

        codes_[deviceId][i].bitLength = codePrefs.getUChar(bitsKey, 0);
        codes_[deviceId][i].rawPulseCount = codePrefs.getUShort(plenKey, 0);

        if (codes_[deviceId][i].rawPulseCount > 0 &&
            codes_[deviceId][i].rawPulseCount <= CODE_MAX_PULSES) {
            codePrefs.getBytes(rawKey, codes_[deviceId][i].rawPulses,
                               codes_[deviceId][i].rawPulseCount * sizeof(uint16_t));
        }

        codes_[deviceId][i].learned = true;
        Serial.printf("[Codes] Loaded d%d cmd%d: 0x%06lX (%d bits, %d pulses)\n",
                      deviceId, i, codes_[deviceId][i].code,
                      codes_[deviceId][i].bitLength, codes_[deviceId][i].rawPulseCount);
    }

    codePrefs.end();
}

void ArtikaCodeSender::saveToNVS() {
    for (uint8_t d = 0; d < NUM_ACTIVE_DEVICES; d++) {
        saveDeviceToNVS(d);
    }
}

void ArtikaCodeSender::saveDeviceToNVS(uint8_t deviceId) {
    if (deviceId >= MAX_DEVICES) return;
    if (!codePrefs.begin(NVS_NS, false)) return;  // Read-write

    for (uint8_t i = 0; i < CMD_MAX; i++) {
        if (!codes_[deviceId][i].learned) continue;

        char key[20];
        snprintf(key, sizeof(key), "d%d_cmd%d_code", deviceId, i);
        codePrefs.putULong(key, codes_[deviceId][i].code);

        snprintf(key, sizeof(key), "d%d_cmd%d_bits", deviceId, i);
        codePrefs.putUChar(key, codes_[deviceId][i].bitLength);

        snprintf(key, sizeof(key), "d%d_cmd%d_plen", deviceId, i);
        codePrefs.putUShort(key, codes_[deviceId][i].rawPulseCount);

        if (codes_[deviceId][i].rawPulseCount > 0) {
            snprintf(key, sizeof(key), "d%d_cmd%d_raw", deviceId, i);
            codePrefs.putBytes(key, codes_[deviceId][i].rawPulses,
                               codes_[deviceId][i].rawPulseCount * sizeof(uint16_t));
        }
    }

    codePrefs.end();
    Serial.printf("[Codes] Saved device %d to NVS\n", deviceId);
}

bool ArtikaCodeSender::send(uint8_t deviceId, ArtikaCommand cmd) {
    if (deviceId >= MAX_DEVICES || cmd >= CMD_MAX) return false;
    if (!codes_[deviceId][cmd].learned) {
        Serial.printf("[Codes] d%d cmd %d not learned\n", deviceId, cmd);
        return false;
    }

    Serial.printf("[Codes] Sending d%d cmd %d: code=0x%06lX, pulses=%d\n",
                  deviceId, cmd, codes_[deviceId][cmd].code,
                  codes_[deviceId][cmd].rawPulseCount);

    RadioController::Lock lock(radioController);
    configureTx();

    if (codes_[deviceId][cmd].rawPulseCount > 0) {
        ArtikaProtocol::transmitRaw(txPin_, codes_[deviceId][cmd].rawPulses,
                                     codes_[deviceId][cmd].rawPulseCount, 5);
    } else {
        ArtikaProtocol::transmit(txPin_, codes_[deviceId][cmd].code,
                                  codes_[deviceId][cmd].bitLength, 10);
    }

    restoreRx();

    applyToState(deviceId, cmd);
    return true;
}

void ArtikaCodeSender::applyToState(uint8_t deviceId, ArtikaCommand cmd) {
    switch (cmd) {
        case CMD_FAN_ON:
        case CMD_FAN_OFF:
            states_[deviceId].fanOn = !states_[deviceId].fanOn;  // Toggle
            break;
        case CMD_LIGHT_ON:
        case CMD_LIGHT_OFF:
            states_[deviceId].lightOn = !states_[deviceId].lightOn;  // Toggle
            break;
        case CMD_SPEED_LOW:
        case CMD_SPEED1:
            states_[deviceId].fanSpeed = 1;
            states_[deviceId].fanOn = true;
            break;
        case CMD_SPEED_MED:
        case CMD_SPEED2:
            states_[deviceId].fanSpeed = 2;
            states_[deviceId].fanOn = true;
            break;
        case CMD_SPEED_HIGH:
        case CMD_SPEED3:
            states_[deviceId].fanSpeed = 3;
            states_[deviceId].fanOn = true;
            break;
        case CMD_REVERSE:
            states_[deviceId].fanForward = !states_[deviceId].fanForward;
            break;
        default:
            break;
    }
}

bool ArtikaCodeSender::noteCode(uint32_t code, uint8_t bitLength) {
    bool known = false;
    for (uint8_t d = 0; d < NUM_ACTIVE_DEVICES; d++) {
        for (uint8_t i = 0; i < CMD_MAX; i++) {
            const StoredCode& c = codes_[d][i];
            if (!c.learned || c.code != code || c.bitLength != bitLength) continue;
            applyToState(d, (ArtikaCommand)i);
            Serial.printf("[Codes] Noted %s cmd %d: light %s, fan %s\n", DEVICE_NAMES[d], i,
                          states_[d].lightOn ? "on" : "off", states_[d].fanOn ? "on" : "off");
            known = true;
            break;  // On and off share one code, so apply it once
        }
    }
    if (!known) {
        unknownCode_ = code;
        unknownBits_ = bitLength;
        unknownAtMs_ = millis();
    }
    return known;
}

// --- Saving tracked state ---

static uint8_t packState(const DeviceFanState& s) {
    return (s.fanOn ? 1 : 0) | (s.lightOn ? 2 : 0) | (s.fanForward ? 4 : 0) | ((s.fanSpeed & 3) << 3);
}

static DeviceFanState unpackState(uint8_t v) {
    DeviceFanState s;
    s.fanOn = v & 1;
    s.lightOn = v & 2;
    s.fanForward = v & 4;
    s.fanSpeed = (v >> 3) & 3;
    return s;
}

void ArtikaCodeSender::loadStates() {
    Preferences prefs;
    bool open = prefs.begin(NVS_STATE_NS, true);  // Fails until something was saved
    for (uint8_t d = 0; d < NUM_ACTIVE_DEVICES; d++) {
        char key[4];
        snprintf(key, sizeof(key), "d%d", d);
        uint8_t initial = packState(DeviceFanState());
        savedStates_[d] = open ? prefs.getUChar(key, initial) : initial;
        states_[d] = unpackState(savedStates_[d]);
        Serial.printf("[Codes] Restored %s: light %s, fan %s\n", DEVICE_NAMES[d],
                      states_[d].lightOn ? "on" : "off", states_[d].fanOn ? "on" : "off");
    }
    if (open) prefs.end();
}

void ArtikaCodeSender::saveStatesIfChanged() {
    for (uint8_t d = 0; d < NUM_ACTIVE_DEVICES; d++) {
        uint8_t packed = packState(states_[d]);
        if (packed == savedStates_[d]) continue;
        savedStates_[d] = packed;

        Preferences prefs;
        if (!prefs.begin(NVS_STATE_NS, false)) return;
        char key[4];
        snprintf(key, sizeof(key), "d%d", d);
        prefs.putUChar(key, packed);
        prefs.end();
    }
}

const DeviceFanState& ArtikaCodeSender::getState(uint8_t deviceId) const {
    static DeviceFanState empty;
    if (deviceId >= MAX_DEVICES) return empty;
    return states_[deviceId];
}

bool ArtikaCodeSender::sendCode(uint32_t code, uint8_t bits) {
    RadioController::Lock lock(radioController);
    configureTx();
    ArtikaProtocol::transmit(txPin_, code, bits, 10);
    restoreRx();
    return true;
}

void ArtikaCodeSender::store(uint8_t deviceId, ArtikaCommand cmd, uint32_t code,
                              uint8_t bitLength, const uint16_t* rawPulses,
                              uint16_t rawPulseCount) {
    if (deviceId >= MAX_DEVICES || cmd >= CMD_MAX) return;

    codes_[deviceId][cmd].code = code;
    codes_[deviceId][cmd].bitLength = bitLength;
    codes_[deviceId][cmd].learned = true;

    uint16_t count = (rawPulseCount > CODE_MAX_PULSES) ? CODE_MAX_PULSES : rawPulseCount;
    codes_[deviceId][cmd].rawPulseCount = count;
    if (rawPulses && count > 0) {
        memcpy(codes_[deviceId][cmd].rawPulses, rawPulses, count * sizeof(uint16_t));
    }

    // Auto-save this device to NVS after storing
    saveDeviceToNVS(deviceId);

    if (unknownBits_ == bitLength && unknownCode_ == code && millis() - unknownAtMs_ < 15000) {
        unknownBits_ = 0;  // On and off share one code, so apply it once
        applyToState(deviceId, cmd);
    }
}

bool ArtikaCodeSender::isLearned(uint8_t deviceId, ArtikaCommand cmd) const {
    if (deviceId >= MAX_DEVICES || cmd >= CMD_MAX) return false;
    return codes_[deviceId][cmd].learned;
}

uint32_t ArtikaCodeSender::getCode(uint8_t deviceId, ArtikaCommand cmd) const {
    if (deviceId >= MAX_DEVICES || cmd >= CMD_MAX) return 0;
    return codes_[deviceId][cmd].code;
}

void ArtikaCodeSender::clear(uint8_t deviceId, ArtikaCommand cmd) {
    if (deviceId >= MAX_DEVICES || cmd >= CMD_MAX) return;

    // Zero out the stored code
    memset(&codes_[deviceId][cmd], 0, sizeof(StoredCode));

    // Remove from NVS
    Preferences prefs;
    if (!prefs.begin("artika_codes", false)) return;

    char key[20];
    snprintf(key, sizeof(key), "d%d_cmd%d_code", deviceId, (int)cmd);
    prefs.remove(key);
    snprintf(key, sizeof(key), "d%d_cmd%d_bits", deviceId, (int)cmd);
    prefs.remove(key);
    snprintf(key, sizeof(key), "d%d_cmd%d_plen", deviceId, (int)cmd);
    prefs.remove(key);
    snprintf(key, sizeof(key), "d%d_cmd%d_raw", deviceId, (int)cmd);
    prefs.remove(key);

    prefs.end();
    Serial.printf("[Codes] Deleted d%d cmd%d\n", deviceId, (int)cmd);
}

void ArtikaCodeSender::configureTx() {
    radioController.stopRawCapture();  // The main loop starts it again
    // Exact same sequence as working sendraw command
    ELECHOUSE_cc1101.setSidle();
    ELECHOUSE_cc1101.setModulation(2);      // ASK/OOK
    ELECHOUSE_cc1101.setPktFormat(3);       // Async serial mode
    ELECHOUSE_cc1101.SetTx();
    delay(5);
}

void ArtikaCodeSender::restoreRx() {
    ELECHOUSE_cc1101.setSidle();
    ELECHOUSE_cc1101.SetRx();
}

#endif // NATIVE_BUILD
