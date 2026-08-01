#include <unity.h>
#include "payload_codec.h"

void setUp(void) {}
void tearDown(void) {}

// --- parse() tests ---

void test_parse_fan_on(void) {
    PayloadCodec codec;
    uint8_t payload[] = { 0x01, 0x00 };

    ParseResult result = codec.parse(payload, 2);

    TEST_ASSERT_TRUE(result.success);
    TEST_ASSERT_EQUAL(CommandType::FAN_ON, result.command.type);
    TEST_ASSERT_EQUAL_UINT8(0, result.command.parameter);
}

void test_parse_speed(void) {
    PayloadCodec codec;
    uint8_t payload[] = { 0x03, 0x04 };  // SPEED, level 4

    ParseResult result = codec.parse(payload, 2);

    TEST_ASSERT_TRUE(result.success);
    TEST_ASSERT_EQUAL(CommandType::SPEED, result.command.type);
    TEST_ASSERT_EQUAL_UINT8(4, result.command.parameter);
}

void test_parse_brightness(void) {
    PayloadCodec codec;
    uint8_t payload[] = { 0x07, 0x06 };  // BRIGHTNESS, level 6

    ParseResult result = codec.parse(payload, 2);

    TEST_ASSERT_TRUE(result.success);
    TEST_ASSERT_EQUAL(CommandType::BRIGHTNESS, result.command.type);
    TEST_ASSERT_EQUAL_UINT8(6, result.command.parameter);
}

void test_parse_timer(void) {
    PayloadCodec codec;
    uint8_t payload[] = { 0x08, 0x04 };  // TIMER, 4 hours

    ParseResult result = codec.parse(payload, 2);

    TEST_ASSERT_TRUE(result.success);
    TEST_ASSERT_EQUAL(CommandType::TIMER, result.command.type);
    TEST_ASSERT_EQUAL_UINT8(4, result.command.parameter);
}

void test_parse_pair(void) {
    PayloadCodec codec;
    uint8_t payload[] = { 0x09, 0x00 };  // PAIR

    ParseResult result = codec.parse(payload, 2);

    TEST_ASSERT_TRUE(result.success);
    TEST_ASSERT_EQUAL(CommandType::PAIR, result.command.type);
    TEST_ASSERT_EQUAL_UINT8(0, result.command.parameter);
}

void test_parse_error_too_short(void) {
    PayloadCodec codec;
    uint8_t payload[] = { 0x01 };

    ParseResult result = codec.parse(payload, 1);

    TEST_ASSERT_FALSE(result.success);
    TEST_ASSERT_TRUE(result.errorMessage.length() > 0);
}

void test_parse_error_empty(void) {
    PayloadCodec codec;

    ParseResult result = codec.parse(nullptr, 0);

    TEST_ASSERT_FALSE(result.success);
}

void test_parse_error_unrecognized_byte(void) {
    PayloadCodec codec;
    uint8_t payload[] = { 0xFF, 0x00 };

    ParseResult result = codec.parse(payload, 2);

    TEST_ASSERT_FALSE(result.success);
    TEST_ASSERT_TRUE(result.errorMessage.length() > 0);
}

// --- format() tests ---

void test_format_fan_on(void) {
    PayloadCodec codec;
    FanCommand cmd = { CommandType::FAN_ON, 0 };

    FormatResult result = codec.format(cmd);

    TEST_ASSERT_TRUE(result.success);
    TEST_ASSERT_EQUAL_UINT8(2, result.length);
    TEST_ASSERT_EQUAL_UINT8(0x01, result.payload[0]);
    TEST_ASSERT_EQUAL_UINT8(0x00, result.payload[1]);
}

void test_format_fan_off(void) {
    PayloadCodec codec;
    FanCommand cmd = { CommandType::FAN_OFF, 0 };

    FormatResult result = codec.format(cmd);

    TEST_ASSERT_TRUE(result.success);
    TEST_ASSERT_EQUAL_UINT8(0x02, result.payload[0]);
    TEST_ASSERT_EQUAL_UINT8(0x00, result.payload[1]);
}

void test_format_speed_valid(void) {
    PayloadCodec codec;
    FanCommand cmd = { CommandType::SPEED, 3 };

    FormatResult result = codec.format(cmd);

    TEST_ASSERT_TRUE(result.success);
    TEST_ASSERT_EQUAL_UINT8(2, result.length);
    TEST_ASSERT_EQUAL_UINT8(0x03, result.payload[0]);
    TEST_ASSERT_EQUAL_UINT8(3, result.payload[1]);
}

void test_format_speed_invalid_zero(void) {
    PayloadCodec codec;
    FanCommand cmd = { CommandType::SPEED, 0 };

    FormatResult result = codec.format(cmd);

    TEST_ASSERT_FALSE(result.success);
    TEST_ASSERT_EQUAL_UINT8(0, result.length);
    TEST_ASSERT_TRUE(result.errorMessage.length() > 0);
}

void test_format_speed_invalid_high(void) {
    PayloadCodec codec;
    FanCommand cmd = { CommandType::SPEED, 7 };

    FormatResult result = codec.format(cmd);

    TEST_ASSERT_FALSE(result.success);
    TEST_ASSERT_EQUAL_UINT8(0, result.length);
}

void test_format_brightness_valid(void) {
    PayloadCodec codec;
    FanCommand cmd = { CommandType::BRIGHTNESS, 5 };

    FormatResult result = codec.format(cmd);

    TEST_ASSERT_TRUE(result.success);
    TEST_ASSERT_EQUAL_UINT8(0x07, result.payload[0]);
    TEST_ASSERT_EQUAL_UINT8(5, result.payload[1]);
}

void test_format_brightness_invalid(void) {
    PayloadCodec codec;
    FanCommand cmd = { CommandType::BRIGHTNESS, 0 };

    FormatResult result = codec.format(cmd);

    TEST_ASSERT_FALSE(result.success);
}

void test_format_timer_valid_1h(void) {
    PayloadCodec codec;
    FanCommand cmd = { CommandType::TIMER, 1 };

    FormatResult result = codec.format(cmd);

    TEST_ASSERT_TRUE(result.success);
    TEST_ASSERT_EQUAL_UINT8(0x08, result.payload[0]);
    TEST_ASSERT_EQUAL_UINT8(1, result.payload[1]);
}

void test_format_timer_valid_8h(void) {
    PayloadCodec codec;
    FanCommand cmd = { CommandType::TIMER, 8 };

    FormatResult result = codec.format(cmd);

    TEST_ASSERT_TRUE(result.success);
    TEST_ASSERT_EQUAL_UINT8(0x08, result.payload[0]);
    TEST_ASSERT_EQUAL_UINT8(8, result.payload[1]);
}

void test_format_timer_invalid(void) {
    PayloadCodec codec;
    FanCommand cmd = { CommandType::TIMER, 3 };  // not 1, 2, 4, or 8

    FormatResult result = codec.format(cmd);

    TEST_ASSERT_FALSE(result.success);
    TEST_ASSERT_TRUE(result.errorMessage.length() > 0);
}

void test_format_reverse_ignores_parameter(void) {
    PayloadCodec codec;
    // Even if parameter is non-zero, format should set it to 0
    FanCommand cmd = { CommandType::REVERSE, 99 };

    FormatResult result = codec.format(cmd);

    TEST_ASSERT_TRUE(result.success);
    TEST_ASSERT_EQUAL_UINT8(0x04, result.payload[0]);
    TEST_ASSERT_EQUAL_UINT8(0x00, result.payload[1]);  // param forced to 0
}

// --- Round-trip tests ---

void test_roundtrip_fan_on(void) {
    PayloadCodec codec;
    FanCommand cmd = { CommandType::FAN_ON, 0 };

    FormatResult fmt = codec.format(cmd);
    TEST_ASSERT_TRUE(fmt.success);

    ParseResult parsed = codec.parse(fmt.payload, fmt.length);
    TEST_ASSERT_TRUE(parsed.success);
    TEST_ASSERT_EQUAL(cmd.type, parsed.command.type);
    TEST_ASSERT_EQUAL_UINT8(0, parsed.command.parameter);  // param forced to 0
}

void test_roundtrip_speed(void) {
    PayloadCodec codec;

    for (uint8_t speed = 1; speed <= 6; speed++) {
        FanCommand cmd = { CommandType::SPEED, speed };
        FormatResult fmt = codec.format(cmd);
        TEST_ASSERT_TRUE(fmt.success);

        ParseResult parsed = codec.parse(fmt.payload, fmt.length);
        TEST_ASSERT_TRUE(parsed.success);
        TEST_ASSERT_EQUAL(cmd.type, parsed.command.type);
        TEST_ASSERT_EQUAL_UINT8(cmd.parameter, parsed.command.parameter);
    }
}

void test_roundtrip_brightness(void) {
    PayloadCodec codec;

    for (uint8_t brightness = 1; brightness <= 6; brightness++) {
        FanCommand cmd = { CommandType::BRIGHTNESS, brightness };
        FormatResult fmt = codec.format(cmd);
        TEST_ASSERT_TRUE(fmt.success);

        ParseResult parsed = codec.parse(fmt.payload, fmt.length);
        TEST_ASSERT_TRUE(parsed.success);
        TEST_ASSERT_EQUAL(cmd.type, parsed.command.type);
        TEST_ASSERT_EQUAL_UINT8(cmd.parameter, parsed.command.parameter);
    }
}

void test_roundtrip_timer(void) {
    PayloadCodec codec;
    uint8_t validTimers[] = { 1, 2, 4, 8 };

    for (int i = 0; i < 4; i++) {
        FanCommand cmd = { CommandType::TIMER, validTimers[i] };
        FormatResult fmt = codec.format(cmd);
        TEST_ASSERT_TRUE(fmt.success);

        ParseResult parsed = codec.parse(fmt.payload, fmt.length);
        TEST_ASSERT_TRUE(parsed.success);
        TEST_ASSERT_EQUAL(cmd.type, parsed.command.type);
        TEST_ASSERT_EQUAL_UINT8(cmd.parameter, parsed.command.parameter);
    }
}

// --- setPayloadMap() tests ---

void test_custom_payload_map(void) {
    PayloadCodec codec;

    // Create a custom map where FAN_ON is 0xAA
    PayloadMap customMap;
    customMap.count = 1;
    customMap.entries[0] = { CommandType::FAN_ON, 0xAA };

    codec.setPayloadMap(customMap);

    // Format should now use 0xAA
    FanCommand cmd = { CommandType::FAN_ON, 0 };
    FormatResult fmt = codec.format(cmd);
    TEST_ASSERT_TRUE(fmt.success);
    TEST_ASSERT_EQUAL_UINT8(0xAA, fmt.payload[0]);

    // Parse should recognize 0xAA as FAN_ON
    ParseResult parsed = codec.parse(fmt.payload, fmt.length);
    TEST_ASSERT_TRUE(parsed.success);
    TEST_ASSERT_EQUAL(CommandType::FAN_ON, parsed.command.type);

    // Old byte 0x01 should no longer be recognized
    uint8_t oldPayload[] = { 0x01, 0x00 };
    ParseResult oldParsed = codec.parse(oldPayload, 2);
    TEST_ASSERT_FALSE(oldParsed.success);
}

int main(int argc, char** argv) {
    UNITY_BEGIN();

    // parse() tests
    RUN_TEST(test_parse_fan_on);
    RUN_TEST(test_parse_speed);
    RUN_TEST(test_parse_brightness);
    RUN_TEST(test_parse_timer);
    RUN_TEST(test_parse_pair);
    RUN_TEST(test_parse_error_too_short);
    RUN_TEST(test_parse_error_empty);
    RUN_TEST(test_parse_error_unrecognized_byte);

    // format() tests
    RUN_TEST(test_format_fan_on);
    RUN_TEST(test_format_fan_off);
    RUN_TEST(test_format_speed_valid);
    RUN_TEST(test_format_speed_invalid_zero);
    RUN_TEST(test_format_speed_invalid_high);
    RUN_TEST(test_format_brightness_valid);
    RUN_TEST(test_format_brightness_invalid);
    RUN_TEST(test_format_timer_valid_1h);
    RUN_TEST(test_format_timer_valid_8h);
    RUN_TEST(test_format_timer_invalid);
    RUN_TEST(test_format_reverse_ignores_parameter);

    // Round-trip tests
    RUN_TEST(test_roundtrip_fan_on);
    RUN_TEST(test_roundtrip_speed);
    RUN_TEST(test_roundtrip_brightness);
    RUN_TEST(test_roundtrip_timer);

    // setPayloadMap() tests
    RUN_TEST(test_custom_payload_map);

    UNITY_END();
    return 0;
}
