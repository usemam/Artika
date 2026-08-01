#pragma once

#include "models.h"

#ifdef NATIVE_BUILD
    #include <map>
    #include <string>
    #include <vector>
    #include <cstring>

    // Mock Preferences class for native testing
    class Preferences {
    public:
        bool begin(const char* name, bool readOnly = false) {
            namespace_ = name;
            readOnly_ = readOnly;
            opened_ = true;
            return true;
        }

        void end() {
            opened_ = false;
        }

        size_t putUChar(const char* key, uint8_t value) {
            if (readOnly_ || simulateFailure_) return 0;
            store_[makeKey(key)] = std::vector<uint8_t>{value};
            return 1;
        }

        uint8_t getUChar(const char* key, uint8_t defaultValue = 0) const {
            auto it = store_.find(makeKey(key));
            if (it == store_.end() || it->second.empty()) return defaultValue;
            return it->second[0];
        }

        size_t putUShort(const char* key, uint16_t value) {
            if (readOnly_ || simulateFailure_) return 0;
            std::vector<uint8_t> data(2);
            data[0] = value & 0xFF;
            data[1] = (value >> 8) & 0xFF;
            store_[makeKey(key)] = data;
            return 2;
        }

        uint16_t getUShort(const char* key, uint16_t defaultValue = 0) const {
            auto it = store_.find(makeKey(key));
            if (it == store_.end() || it->second.size() < 2) return defaultValue;
            return it->second[0] | (it->second[1] << 8);
        }

        size_t putBytes(const char* key, const void* value, size_t len) {
            if (readOnly_ || simulateFailure_) return 0;
            const uint8_t* data = static_cast<const uint8_t*>(value);
            store_[makeKey(key)] = std::vector<uint8_t>(data, data + len);
            return len;
        }

        size_t getBytes(const char* key, void* buf, size_t maxLen) const {
            auto it = store_.find(makeKey(key));
            if (it == store_.end()) return 0;
            size_t copyLen = std::min(maxLen, it->second.size());
            std::memcpy(buf, it->second.data(), copyLen);
            return copyLen;
        }

        size_t putString(const char* key, const char* value) {
            if (readOnly_ || simulateFailure_) return 0;
            size_t len = std::strlen(value) + 1;
            store_[makeKey(key)] = std::vector<uint8_t>(value, value + len);
            return len;
        }

        size_t getString(const char* key, char* value, size_t maxLen) const {
            auto it = store_.find(makeKey(key));
            if (it == store_.end() || it->second.empty()) {
                if (maxLen > 0) value[0] = '\0';
                return 0;
            }
            size_t copyLen = std::min(maxLen - 1, it->second.size());
            std::memcpy(value, it->second.data(), copyLen);
            value[copyLen] = '\0';
            return copyLen;
        }

        bool isKey(const char* key) const {
            return store_.find(makeKey(key)) != store_.end();
        }

        // Test helpers
        void clear() { store_.clear(); }
        void setSimulateFailure(bool fail) { simulateFailure_ = fail; }

    private:
        std::string makeKey(const char* key) const {
            return namespace_ + "/" + key;
        }

        std::map<std::string, std::vector<uint8_t>> store_;
        std::string namespace_;
        bool readOnly_ = false;
        bool opened_ = false;
        bool simulateFailure_ = false;
    };
#else
    #include <Preferences.h>
#endif

/**
 * ConfigStore - NVS persistence wrapper for all device configuration.
 *
 * Uses the ESP32 Preferences library (NVS key-value store) to persist
 * RF, WiFi, and MQTT configuration. Individual NVS keys are used per
 * field to enable granular validation on load.
 *
 * Requirements: 14.1, 14.2, 14.3, 14.4, 14.5
 */
class ConfigStore {
public:
    /**
     * Initialize the NVS storage.
     * Must be called before any other method.
     * @return true if NVS was opened successfully
     */
    bool begin();

    // RF settings (Requirement 14)
    bool saveRFConfig(const RFConfig& config);
    bool loadRFConfig(RFConfig& config);
    bool hasValidRFConfig();

    // WiFi settings
    bool saveWiFiConfig(const WiFiConfig& config);
    bool loadWiFiConfig(WiFiConfig& config);

    // MQTT settings
    bool saveMQTTConfig(const MQTTConfig& config);
    bool loadMQTTConfig(MQTTConfig& config);

    // Validation
    bool validateRFConfig(const RFConfig& config) const;

#ifdef NATIVE_BUILD
    // Test access to underlying Preferences mock
    Preferences& getPrefs() { return prefs_; }
#endif

private:
    Preferences prefs_;
    bool initialized_ = false;

    // NVS namespace
    static constexpr const char* NVS_NAMESPACE = "artika_cfg";

    // RF config keys
    static constexpr const char* KEY_RF_CHANNEL = "rf_channel";
    static constexpr const char* KEY_RF_ADDR = "rf_addr";
    static constexpr const char* KEY_RF_ADDR_LEN = "rf_addrLen";
    static constexpr const char* KEY_RF_DATA_RATE = "rf_dataRate";
    static constexpr const char* KEY_RF_CRC_MODE = "rf_crcMode";
    static constexpr const char* KEY_RF_PAYLOAD_SIZE = "rf_payloadSize";

    // WiFi config keys
    static constexpr const char* KEY_WIFI_SSID = "wifi_ssid";
    static constexpr const char* KEY_WIFI_PASS = "wifi_pass";

    // MQTT config keys
    static constexpr const char* KEY_MQTT_HOST = "mqtt_host";
    static constexpr const char* KEY_MQTT_PORT = "mqtt_port";
    static constexpr const char* KEY_MQTT_USER = "mqtt_user";
    static constexpr const char* KEY_MQTT_PASS = "mqtt_pass";
    static constexpr const char* KEY_MQTT_CLIENT = "mqtt_client";
};
