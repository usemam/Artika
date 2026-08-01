#include <unity.h>
#include "models.h"

void setUp(void) {
    // No setup required
}

void tearDown(void) {
    // No teardown required
}

// Test that a valid RFConfig passes isValid()
void test_rfconfig_valid(void) {
    RFConfig config;
    config.channel = 76;
    config.addressLen = 5;
    config.address[0] = 0xE7;
    config.address[1] = 0xE7;
    config.address[2] = 0xE7;
    config.address[3] = 0xE7;
    config.address[4] = 0xE7;
    config.dataRate = 1;   // 1 Mbps
    config.crcMode = 2;    // 16-bit CRC
    config.payloadSize = 32;

    TEST_ASSERT_TRUE(config.isValid());
}

// Test that channel > 125 is invalid
void test_rfconfig_invalid_channel(void) {
    RFConfig config;
    config.channel = 126;
    config.addressLen = 5;
    config.dataRate = 1;
    config.crcMode = 2;
    config.payloadSize = 32;

    TEST_ASSERT_FALSE(config.isValid());
}

// Test that addressLen < 3 is invalid
void test_rfconfig_invalid_address_len_low(void) {
    RFConfig config;
    config.channel = 76;
    config.addressLen = 2;
    config.dataRate = 1;
    config.crcMode = 2;
    config.payloadSize = 32;

    TEST_ASSERT_FALSE(config.isValid());
}

// Test that addressLen > 5 is invalid
void test_rfconfig_invalid_address_len_high(void) {
    RFConfig config;
    config.channel = 76;
    config.addressLen = 6;
    config.dataRate = 1;
    config.crcMode = 2;
    config.payloadSize = 32;

    TEST_ASSERT_FALSE(config.isValid());
}

// Test that payloadSize = 0 is invalid
void test_rfconfig_invalid_payload_size_zero(void) {
    RFConfig config;
    config.channel = 76;
    config.addressLen = 5;
    config.dataRate = 1;
    config.crcMode = 2;
    config.payloadSize = 0;

    TEST_ASSERT_FALSE(config.isValid());
}

// Test that payloadSize > 32 is invalid
void test_rfconfig_invalid_payload_size_high(void) {
    RFConfig config;
    config.channel = 76;
    config.addressLen = 5;
    config.dataRate = 1;
    config.crcMode = 2;
    config.payloadSize = 33;

    TEST_ASSERT_FALSE(config.isValid());
}

// Test boundary values that should be valid
void test_rfconfig_valid_boundaries(void) {
    RFConfig config;

    // Minimum valid values
    config.channel = 0;
    config.addressLen = 3;
    config.dataRate = 0;
    config.crcMode = 0;
    config.payloadSize = 1;
    TEST_ASSERT_TRUE(config.isValid());

    // Maximum valid values
    config.channel = 125;
    config.addressLen = 5;
    config.dataRate = 2;
    config.crcMode = 2;
    config.payloadSize = 32;
    TEST_ASSERT_TRUE(config.isValid());
}

// Test invalid dataRate
void test_rfconfig_invalid_data_rate(void) {
    RFConfig config;
    config.channel = 76;
    config.addressLen = 5;
    config.dataRate = 3;  // Invalid: must be 0, 1, or 2
    config.crcMode = 2;
    config.payloadSize = 32;

    TEST_ASSERT_FALSE(config.isValid());
}

// Test invalid crcMode
void test_rfconfig_invalid_crc_mode(void) {
    RFConfig config;
    config.channel = 76;
    config.addressLen = 5;
    config.dataRate = 1;
    config.crcMode = 3;  // Invalid: must be 0, 1, or 2
    config.payloadSize = 32;

    TEST_ASSERT_FALSE(config.isValid());
}

int main(int argc, char **argv) {
    UNITY_BEGIN();

    RUN_TEST(test_rfconfig_valid);
    RUN_TEST(test_rfconfig_invalid_channel);
    RUN_TEST(test_rfconfig_invalid_address_len_low);
    RUN_TEST(test_rfconfig_invalid_address_len_high);
    RUN_TEST(test_rfconfig_invalid_payload_size_zero);
    RUN_TEST(test_rfconfig_invalid_payload_size_high);
    RUN_TEST(test_rfconfig_valid_boundaries);
    RUN_TEST(test_rfconfig_invalid_data_rate);
    RUN_TEST(test_rfconfig_invalid_crc_mode);

    UNITY_END();
    return 0;
}
