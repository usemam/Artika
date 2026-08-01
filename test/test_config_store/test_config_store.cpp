#include <unity.h>
#include "config_store.h"

static ConfigStore store;

void setUp(void) {
    store.getPrefs().clear();
    store.getPrefs().setSimulateFailure(false);
}

void tearDown(void) {
}

// --- begin() tests ---

void test_begin_succeeds(void) {
    TEST_ASSERT_TRUE(store.begin());
}

// --- saveRFConfig / loadRFConfig tests ---

void test_save_and_load_rf_config(void) {
    store.begin();

    RFConfig config;
    config.channel = 76;
    config.address[0] = 0xE7;
    config.address[1] = 0xE7;
    config.address[2] = 0xE7;
    config.address[3] = 0xE7;
    config.address[4] = 0xE7;
    config.addressLen = 5;
    config.dataRate = 1;
    config.crcMode = 2;
    config.payloadSize = 32;

    TEST_ASSERT_TRUE(store.saveRFConfig(config));

    RFConfig loaded;
    TEST_ASSERT_TRUE(store.loadRFConfig(loaded));

    TEST_ASSERT_EQUAL_UINT8(76, loaded.channel);
    TEST_ASSERT_EQUAL_UINT8(0xE7, loaded.address[0]);
    TEST_ASSERT_EQUAL_UINT8(0xE7, loaded.address[4]);
    TEST_ASSERT_EQUAL_UINT8(5, loaded.addressLen);
    TEST_ASSERT_EQUAL_UINT8(1, loaded.dataRate);
    TEST_ASSERT_EQUAL_UINT8(2, loaded.crcMode);
    TEST_ASSERT_EQUAL_UINT8(32, loaded.payloadSize);
}

void test_save_rf_config_rejects_invalid(void) {
    store.begin();

    RFConfig config;
    config.channel = 200;  // Invalid: > 125
    config.addressLen = 5;
    config.dataRate = 1;
    config.crcMode = 2;
    config.payloadSize = 32;

    TEST_ASSERT_FALSE(store.saveRFConfig(config));
}

void test_load_rf_config_fails_when_empty(void) {
    store.begin();

    RFConfig config;
    TEST_ASSERT_FALSE(store.loadRFConfig(config));
}

void test_save_rf_config_fails_without_begin(void) {
    // Don't call begin()
    ConfigStore uninitStore;

    RFConfig config;
    config.channel = 76;
    config.addressLen = 5;
    config.dataRate = 1;
    config.crcMode = 2;
    config.payloadSize = 32;

    TEST_ASSERT_FALSE(uninitStore.saveRFConfig(config));
}

void test_save_rf_config_fails_on_nvs_write_error(void) {
    store.begin();
    store.getPrefs().setSimulateFailure(true);

    RFConfig config;
    config.channel = 76;
    config.addressLen = 5;
    config.dataRate = 1;
    config.crcMode = 2;
    config.payloadSize = 32;

    TEST_ASSERT_FALSE(store.saveRFConfig(config));
}

void test_save_rf_boundary_min_values(void) {
    store.begin();

    RFConfig config;
    config.channel = 0;
    config.address[0] = 0x00;
    config.address[1] = 0x00;
    config.address[2] = 0x00;
    config.addressLen = 3;
    config.dataRate = 0;
    config.crcMode = 0;
    config.payloadSize = 1;

    TEST_ASSERT_TRUE(store.saveRFConfig(config));

    RFConfig loaded;
    TEST_ASSERT_TRUE(store.loadRFConfig(loaded));

    TEST_ASSERT_EQUAL_UINT8(0, loaded.channel);
    TEST_ASSERT_EQUAL_UINT8(3, loaded.addressLen);
    TEST_ASSERT_EQUAL_UINT8(0, loaded.dataRate);
    TEST_ASSERT_EQUAL_UINT8(0, loaded.crcMode);
    TEST_ASSERT_EQUAL_UINT8(1, loaded.payloadSize);
}

void test_save_rf_boundary_max_values(void) {
    store.begin();

    RFConfig config;
    config.channel = 125;
    config.address[0] = 0xFF;
    config.address[1] = 0xFF;
    config.address[2] = 0xFF;
    config.address[3] = 0xFF;
    config.address[4] = 0xFF;
    config.addressLen = 5;
    config.dataRate = 2;
    config.crcMode = 2;
    config.payloadSize = 32;

    TEST_ASSERT_TRUE(store.saveRFConfig(config));

    RFConfig loaded;
    TEST_ASSERT_TRUE(store.loadRFConfig(loaded));

    TEST_ASSERT_EQUAL_UINT8(125, loaded.channel);
    TEST_ASSERT_EQUAL_UINT8(5, loaded.addressLen);
    TEST_ASSERT_EQUAL_UINT8(2, loaded.dataRate);
    TEST_ASSERT_EQUAL_UINT8(2, loaded.crcMode);
    TEST_ASSERT_EQUAL_UINT8(32, loaded.payloadSize);
}

// --- hasValidRFConfig tests ---

void test_has_valid_rf_config_true(void) {
    store.begin();

    RFConfig config;
    config.channel = 76;
    config.address[0] = 0xE7;
    config.address[1] = 0xE7;
    config.address[2] = 0xE7;
    config.address[3] = 0xE7;
    config.address[4] = 0xE7;
    config.addressLen = 5;
    config.dataRate = 1;
    config.crcMode = 2;
    config.payloadSize = 32;

    store.saveRFConfig(config);
    TEST_ASSERT_TRUE(store.hasValidRFConfig());
}

void test_has_valid_rf_config_false_when_empty(void) {
    store.begin();
    TEST_ASSERT_FALSE(store.hasValidRFConfig());
}

// --- validateRFConfig tests ---

void test_validate_rf_config_valid(void) {
    store.begin();

    RFConfig config;
    config.channel = 76;
    config.addressLen = 5;
    config.dataRate = 1;
    config.crcMode = 2;
    config.payloadSize = 32;

    TEST_ASSERT_TRUE(store.validateRFConfig(config));
}

void test_validate_rf_config_invalid_channel(void) {
    store.begin();

    RFConfig config;
    config.channel = 126;
    config.addressLen = 5;
    config.dataRate = 1;
    config.crcMode = 2;
    config.payloadSize = 32;

    TEST_ASSERT_FALSE(store.validateRFConfig(config));
}

void test_validate_rf_config_invalid_addr_len(void) {
    store.begin();

    RFConfig config;
    config.channel = 76;
    config.addressLen = 2;
    config.dataRate = 1;
    config.crcMode = 2;
    config.payloadSize = 32;

    TEST_ASSERT_FALSE(store.validateRFConfig(config));
}

void test_validate_rf_config_invalid_data_rate(void) {
    store.begin();

    RFConfig config;
    config.channel = 76;
    config.addressLen = 5;
    config.dataRate = 3;
    config.crcMode = 2;
    config.payloadSize = 32;

    TEST_ASSERT_FALSE(store.validateRFConfig(config));
}

void test_validate_rf_config_invalid_crc(void) {
    store.begin();

    RFConfig config;
    config.channel = 76;
    config.addressLen = 5;
    config.dataRate = 1;
    config.crcMode = 3;
    config.payloadSize = 32;

    TEST_ASSERT_FALSE(store.validateRFConfig(config));
}

void test_validate_rf_config_invalid_payload_size(void) {
    store.begin();

    RFConfig config;
    config.channel = 76;
    config.addressLen = 5;
    config.dataRate = 1;
    config.crcMode = 2;
    config.payloadSize = 0;

    TEST_ASSERT_FALSE(store.validateRFConfig(config));

    config.payloadSize = 33;
    TEST_ASSERT_FALSE(store.validateRFConfig(config));
}

// --- WiFi config tests ---

void test_save_and_load_wifi_config(void) {
    store.begin();

    WiFiConfig config;
    strncpy(config.ssid, "MyNetwork", sizeof(config.ssid));
    strncpy(config.password, "MyPassword123", sizeof(config.password));

    TEST_ASSERT_TRUE(store.saveWiFiConfig(config));

    WiFiConfig loaded;
    TEST_ASSERT_TRUE(store.loadWiFiConfig(loaded));

    TEST_ASSERT_EQUAL_STRING("MyNetwork", loaded.ssid);
    TEST_ASSERT_EQUAL_STRING("MyPassword123", loaded.password);
}

void test_load_wifi_config_fails_when_empty(void) {
    store.begin();

    WiFiConfig config;
    TEST_ASSERT_FALSE(store.loadWiFiConfig(config));
}

void test_save_wifi_config_fails_on_nvs_error(void) {
    store.begin();
    store.getPrefs().setSimulateFailure(true);

    WiFiConfig config;
    strncpy(config.ssid, "TestSSID", sizeof(config.ssid));
    strncpy(config.password, "TestPass", sizeof(config.password));

    TEST_ASSERT_FALSE(store.saveWiFiConfig(config));
}

// --- MQTT config tests ---

void test_save_and_load_mqtt_config(void) {
    store.begin();

    MQTTConfig config;
    strncpy(config.host, "192.168.1.100", sizeof(config.host));
    config.port = 1883;
    strncpy(config.username, "mqttuser", sizeof(config.username));
    strncpy(config.password, "mqttpass", sizeof(config.password));
    strncpy(config.clientId, "artika-bridge", sizeof(config.clientId));

    TEST_ASSERT_TRUE(store.saveMQTTConfig(config));

    MQTTConfig loaded;
    TEST_ASSERT_TRUE(store.loadMQTTConfig(loaded));

    TEST_ASSERT_EQUAL_STRING("192.168.1.100", loaded.host);
    TEST_ASSERT_EQUAL_UINT16(1883, loaded.port);
    TEST_ASSERT_EQUAL_STRING("mqttuser", loaded.username);
    TEST_ASSERT_EQUAL_STRING("mqttpass", loaded.password);
    TEST_ASSERT_EQUAL_STRING("artika-bridge", loaded.clientId);
}

void test_load_mqtt_config_fails_when_empty(void) {
    store.begin();

    MQTTConfig config;
    TEST_ASSERT_FALSE(store.loadMQTTConfig(config));
}

void test_save_mqtt_config_fails_on_nvs_error(void) {
    store.begin();
    store.getPrefs().setSimulateFailure(true);

    MQTTConfig config;
    strncpy(config.host, "broker.local", sizeof(config.host));
    config.port = 1883;

    TEST_ASSERT_FALSE(store.saveMQTTConfig(config));
}

void test_mqtt_custom_port(void) {
    store.begin();

    MQTTConfig config;
    strncpy(config.host, "broker.local", sizeof(config.host));
    config.port = 8883;  // TLS port
    strncpy(config.username, "user", sizeof(config.username));
    strncpy(config.password, "pass", sizeof(config.password));
    strncpy(config.clientId, "client1", sizeof(config.clientId));

    TEST_ASSERT_TRUE(store.saveMQTTConfig(config));

    MQTTConfig loaded;
    TEST_ASSERT_TRUE(store.loadMQTTConfig(loaded));
    TEST_ASSERT_EQUAL_UINT16(8883, loaded.port);
}

int main(int argc, char **argv) {
    UNITY_BEGIN();

    // begin
    RUN_TEST(test_begin_succeeds);

    // RF config
    RUN_TEST(test_save_and_load_rf_config);
    RUN_TEST(test_save_rf_config_rejects_invalid);
    RUN_TEST(test_load_rf_config_fails_when_empty);
    RUN_TEST(test_save_rf_config_fails_without_begin);
    RUN_TEST(test_save_rf_config_fails_on_nvs_write_error);
    RUN_TEST(test_save_rf_boundary_min_values);
    RUN_TEST(test_save_rf_boundary_max_values);

    // hasValidRFConfig
    RUN_TEST(test_has_valid_rf_config_true);
    RUN_TEST(test_has_valid_rf_config_false_when_empty);

    // validateRFConfig
    RUN_TEST(test_validate_rf_config_valid);
    RUN_TEST(test_validate_rf_config_invalid_channel);
    RUN_TEST(test_validate_rf_config_invalid_addr_len);
    RUN_TEST(test_validate_rf_config_invalid_data_rate);
    RUN_TEST(test_validate_rf_config_invalid_crc);
    RUN_TEST(test_validate_rf_config_invalid_payload_size);

    // WiFi config
    RUN_TEST(test_save_and_load_wifi_config);
    RUN_TEST(test_load_wifi_config_fails_when_empty);
    RUN_TEST(test_save_wifi_config_fails_on_nvs_error);

    // MQTT config
    RUN_TEST(test_save_and_load_mqtt_config);
    RUN_TEST(test_load_mqtt_config_fails_when_empty);
    RUN_TEST(test_save_mqtt_config_fails_on_nvs_error);
    RUN_TEST(test_mqtt_custom_port);

    UNITY_END();
    return 0;
}
