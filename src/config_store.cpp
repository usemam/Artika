#include "config_store.h"
#include <string.h>

bool ConfigStore::begin() {
    initialized_ = prefs_.begin(NVS_NAMESPACE, false);
    return initialized_;
}

bool ConfigStore::validateRFConfig(const RFConfig& config) const {
    // Check each field against valid ranges per Requirement 14.4
    if (config.channel > 125) return false;
    if (config.addressLen < 3 || config.addressLen > 5) return false;
    if (config.dataRate > 2) return false;
    if (config.crcMode > 2) return false;
    if (config.payloadSize < 1 || config.payloadSize > 32) return false;
    return true;
}

bool ConfigStore::saveRFConfig(const RFConfig& config) {
    if (!initialized_) return false;

    // Validate before saving (Requirement 14.4)
    if (!validateRFConfig(config)) return false;

    // Write each field individually. If any write fails,
    // NVS retains the previous data (Requirement 14.5).
    // We check each write and return false on first failure.
    if (prefs_.putUChar(KEY_RF_CHANNEL, config.channel) == 0) return false;
    if (prefs_.putBytes(KEY_RF_ADDR, config.address, sizeof(config.address)) == 0) return false;
    if (prefs_.putUChar(KEY_RF_ADDR_LEN, config.addressLen) == 0) return false;
    if (prefs_.putUChar(KEY_RF_DATA_RATE, config.dataRate) == 0) return false;
    if (prefs_.putUChar(KEY_RF_CRC_MODE, config.crcMode) == 0) return false;
    if (prefs_.putUChar(KEY_RF_PAYLOAD_SIZE, config.payloadSize) == 0) return false;

    return true;
}

bool ConfigStore::loadRFConfig(RFConfig& config) {
    if (!initialized_) return false;

    // Check if RF config exists in NVS
    if (!prefs_.isKey(KEY_RF_CHANNEL)) return false;

    RFConfig loaded;
    loaded.channel = prefs_.getUChar(KEY_RF_CHANNEL, 0);
    loaded.addressLen = prefs_.getUChar(KEY_RF_ADDR_LEN, 5);
    loaded.dataRate = prefs_.getUChar(KEY_RF_DATA_RATE, 1);
    loaded.crcMode = prefs_.getUChar(KEY_RF_CRC_MODE, 2);
    loaded.payloadSize = prefs_.getUChar(KEY_RF_PAYLOAD_SIZE, 32);

    // Load address bytes
    size_t addrBytes = prefs_.getBytes(KEY_RF_ADDR, loaded.address, sizeof(loaded.address));
    if (addrBytes == 0) return false;

    // Validate loaded config (Requirement 14.4)
    if (!validateRFConfig(loaded)) return false;

    config = loaded;
    return true;
}

bool ConfigStore::hasValidRFConfig() {
    if (!initialized_) return false;

    if (!prefs_.isKey(KEY_RF_CHANNEL)) return false;

    RFConfig loaded;
    loaded.channel = prefs_.getUChar(KEY_RF_CHANNEL, 0);
    loaded.addressLen = prefs_.getUChar(KEY_RF_ADDR_LEN, 5);
    loaded.dataRate = prefs_.getUChar(KEY_RF_DATA_RATE, 1);
    loaded.crcMode = prefs_.getUChar(KEY_RF_CRC_MODE, 2);
    loaded.payloadSize = prefs_.getUChar(KEY_RF_PAYLOAD_SIZE, 32);

    size_t addrBytes = prefs_.getBytes(KEY_RF_ADDR, loaded.address, sizeof(loaded.address));
    if (addrBytes == 0) return false;

    return validateRFConfig(loaded);
}

bool ConfigStore::saveWiFiConfig(const WiFiConfig& config) {
    if (!initialized_) return false;

    if (prefs_.putString(KEY_WIFI_SSID, config.ssid) == 0) return false;
    if (prefs_.putString(KEY_WIFI_PASS, config.password) == 0) return false;

    return true;
}

bool ConfigStore::loadWiFiConfig(WiFiConfig& config) {
    if (!initialized_) return false;

    if (!prefs_.isKey(KEY_WIFI_SSID)) return false;

    WiFiConfig loaded;
    prefs_.getString(KEY_WIFI_SSID, loaded.ssid, sizeof(loaded.ssid));
    prefs_.getString(KEY_WIFI_PASS, loaded.password, sizeof(loaded.password));

    config = loaded;
    return true;
}

bool ConfigStore::saveMQTTConfig(const MQTTConfig& config) {
    if (!initialized_) return false;

    if (prefs_.putString(KEY_MQTT_HOST, config.host) == 0) return false;
    if (prefs_.putUShort(KEY_MQTT_PORT, config.port) == 0) return false;
    if (prefs_.putString(KEY_MQTT_USER, config.username) == 0) return false;
    if (prefs_.putString(KEY_MQTT_PASS, config.password) == 0) return false;
    if (prefs_.putString(KEY_MQTT_CLIENT, config.clientId) == 0) return false;

    return true;
}

bool ConfigStore::loadMQTTConfig(MQTTConfig& config) {
    if (!initialized_) return false;

    if (!prefs_.isKey(KEY_MQTT_HOST)) return false;

    MQTTConfig loaded;
    prefs_.getString(KEY_MQTT_HOST, loaded.host, sizeof(loaded.host));
    loaded.port = prefs_.getUShort(KEY_MQTT_PORT, 1883);
    prefs_.getString(KEY_MQTT_USER, loaded.username, sizeof(loaded.username));
    prefs_.getString(KEY_MQTT_PASS, loaded.password, sizeof(loaded.password));
    prefs_.getString(KEY_MQTT_CLIENT, loaded.clientId, sizeof(loaded.clientId));

    config = loaded;
    return true;
}
