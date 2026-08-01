#include <unity.h>
#include "mqtt_client.h"

void setUp(void) {}
void tearDown(void) {}

// ============================================================
// calculateBackoff Tests (Property 8: MQTT Reconnection Backoff)
// ============================================================

void test_backoff_failure_count_0_returns_1000(void) {
    // 0 is treated as 1: min(1000 * 2^0, 60000) = 1000
    TEST_ASSERT_EQUAL_UINT32(1000, calculateBackoff(0));
}

void test_backoff_failure_count_1_returns_1000(void) {
    // min(1000 * 2^0, 60000) = 1000
    TEST_ASSERT_EQUAL_UINT32(1000, calculateBackoff(1));
}

void test_backoff_failure_count_2_returns_2000(void) {
    // min(1000 * 2^1, 60000) = 2000
    TEST_ASSERT_EQUAL_UINT32(2000, calculateBackoff(2));
}

void test_backoff_failure_count_3_returns_4000(void) {
    // min(1000 * 2^2, 60000) = 4000
    TEST_ASSERT_EQUAL_UINT32(4000, calculateBackoff(3));
}

void test_backoff_failure_count_4_returns_8000(void) {
    // min(1000 * 2^3, 60000) = 8000
    TEST_ASSERT_EQUAL_UINT32(8000, calculateBackoff(4));
}

void test_backoff_failure_count_5_returns_16000(void) {
    // min(1000 * 2^4, 60000) = 16000
    TEST_ASSERT_EQUAL_UINT32(16000, calculateBackoff(5));
}

void test_backoff_failure_count_6_returns_32000(void) {
    // min(1000 * 2^5, 60000) = 32000
    TEST_ASSERT_EQUAL_UINT32(32000, calculateBackoff(6));
}

void test_backoff_failure_count_7_capped_at_60000(void) {
    // min(1000 * 2^6, 60000) = min(64000, 60000) = 60000
    TEST_ASSERT_EQUAL_UINT32(60000, calculateBackoff(7));
}

void test_backoff_failure_count_8_capped_at_60000(void) {
    // min(1000 * 2^7, 60000) = 60000
    TEST_ASSERT_EQUAL_UINT32(60000, calculateBackoff(8));
}

void test_backoff_failure_count_max_capped_at_60000(void) {
    // Any large value should cap at 60000
    TEST_ASSERT_EQUAL_UINT32(60000, calculateBackoff(255));
}

// ============================================================
// validateFanCommand Tests (Property 9: MQTT Invalid Message Discard)
// ============================================================

void test_fan_command_on(void) {
    MQTTValidationResult r = validateFanCommand("{\"action\":\"on\"}");
    TEST_ASSERT_TRUE(r.valid);
    TEST_ASSERT_EQUAL(CommandType::FAN_ON, r.command.type);
}

void test_fan_command_off(void) {
    MQTTValidationResult r = validateFanCommand("{\"action\":\"off\"}");
    TEST_ASSERT_TRUE(r.valid);
    TEST_ASSERT_EQUAL(CommandType::FAN_OFF, r.command.type);
}

void test_fan_command_reverse(void) {
    MQTTValidationResult r = validateFanCommand("{\"action\":\"reverse\"}");
    TEST_ASSERT_TRUE(r.valid);
    TEST_ASSERT_EQUAL(CommandType::REVERSE, r.command.type);
}

void test_fan_command_speed_valid(void) {
    MQTTValidationResult r = validateFanCommand("{\"action\":\"speed\",\"value\":3}");
    TEST_ASSERT_TRUE(r.valid);
    TEST_ASSERT_EQUAL(CommandType::SPEED, r.command.type);
    TEST_ASSERT_EQUAL_UINT8(3, r.command.parameter);
}

void test_fan_command_speed_min(void) {
    MQTTValidationResult r = validateFanCommand("{\"action\":\"speed\",\"value\":1}");
    TEST_ASSERT_TRUE(r.valid);
    TEST_ASSERT_EQUAL_UINT8(1, r.command.parameter);
}

void test_fan_command_speed_max(void) {
    MQTTValidationResult r = validateFanCommand("{\"action\":\"speed\",\"value\":6}");
    TEST_ASSERT_TRUE(r.valid);
    TEST_ASSERT_EQUAL_UINT8(6, r.command.parameter);
}

void test_fan_command_speed_too_low(void) {
    MQTTValidationResult r = validateFanCommand("{\"action\":\"speed\",\"value\":0}");
    TEST_ASSERT_FALSE(r.valid);
    TEST_ASSERT_TRUE(r.errorMessage.length() > 0);
}

void test_fan_command_speed_too_high(void) {
    MQTTValidationResult r = validateFanCommand("{\"action\":\"speed\",\"value\":7}");
    TEST_ASSERT_FALSE(r.valid);
    TEST_ASSERT_TRUE(r.errorMessage.length() > 0);
}

void test_fan_command_speed_missing_value(void) {
    MQTTValidationResult r = validateFanCommand("{\"action\":\"speed\"}");
    TEST_ASSERT_FALSE(r.valid);
    TEST_ASSERT_TRUE(r.errorMessage.length() > 0);
}

void test_fan_command_invalid_action(void) {
    MQTTValidationResult r = validateFanCommand("{\"action\":\"wobble\"}");
    TEST_ASSERT_FALSE(r.valid);
    TEST_ASSERT_TRUE(r.errorMessage.length() > 0);
}

void test_fan_command_missing_action(void) {
    MQTTValidationResult r = validateFanCommand("{\"value\":3}");
    TEST_ASSERT_FALSE(r.valid);
}

void test_fan_command_invalid_json(void) {
    MQTTValidationResult r = validateFanCommand("not json at all");
    TEST_ASSERT_FALSE(r.valid);
}

void test_fan_command_empty_payload(void) {
    MQTTValidationResult r = validateFanCommand("");
    TEST_ASSERT_FALSE(r.valid);
}

void test_fan_command_null_payload(void) {
    MQTTValidationResult r = validateFanCommand(nullptr);
    TEST_ASSERT_FALSE(r.valid);
}

// ============================================================
// validateLightCommand Tests
// ============================================================

void test_light_command_on(void) {
    MQTTValidationResult r = validateLightCommand("{\"action\":\"on\"}");
    TEST_ASSERT_TRUE(r.valid);
    TEST_ASSERT_EQUAL(CommandType::LIGHT_ON, r.command.type);
}

void test_light_command_off(void) {
    MQTTValidationResult r = validateLightCommand("{\"action\":\"off\"}");
    TEST_ASSERT_TRUE(r.valid);
    TEST_ASSERT_EQUAL(CommandType::LIGHT_OFF, r.command.type);
}

void test_light_command_brightness_valid(void) {
    MQTTValidationResult r = validateLightCommand("{\"action\":\"brightness\",\"value\":4}");
    TEST_ASSERT_TRUE(r.valid);
    TEST_ASSERT_EQUAL(CommandType::BRIGHTNESS, r.command.type);
    TEST_ASSERT_EQUAL_UINT8(4, r.command.parameter);
}

void test_light_command_brightness_min(void) {
    MQTTValidationResult r = validateLightCommand("{\"action\":\"brightness\",\"value\":1}");
    TEST_ASSERT_TRUE(r.valid);
    TEST_ASSERT_EQUAL_UINT8(1, r.command.parameter);
}

void test_light_command_brightness_max(void) {
    MQTTValidationResult r = validateLightCommand("{\"action\":\"brightness\",\"value\":6}");
    TEST_ASSERT_TRUE(r.valid);
    TEST_ASSERT_EQUAL_UINT8(6, r.command.parameter);
}

void test_light_command_brightness_too_low(void) {
    MQTTValidationResult r = validateLightCommand("{\"action\":\"brightness\",\"value\":0}");
    TEST_ASSERT_FALSE(r.valid);
}

void test_light_command_brightness_too_high(void) {
    MQTTValidationResult r = validateLightCommand("{\"action\":\"brightness\",\"value\":7}");
    TEST_ASSERT_FALSE(r.valid);
}

void test_light_command_brightness_missing_value(void) {
    MQTTValidationResult r = validateLightCommand("{\"action\":\"brightness\"}");
    TEST_ASSERT_FALSE(r.valid);
}

void test_light_command_invalid_action(void) {
    MQTTValidationResult r = validateLightCommand("{\"action\":\"dim\"}");
    TEST_ASSERT_FALSE(r.valid);
}

void test_light_command_invalid_json(void) {
    MQTTValidationResult r = validateLightCommand("{broken");
    TEST_ASSERT_FALSE(r.valid);
}

void test_light_command_empty_payload(void) {
    MQTTValidationResult r = validateLightCommand("");
    TEST_ASSERT_FALSE(r.valid);
}

// ============================================================
// validateTimerCommand Tests
// ============================================================

void test_timer_command_set_valid(void) {
    MQTTValidationResult r = validateTimerCommand("{\"target\":\"fan\",\"action\":\"set\",\"duration\":60}");
    TEST_ASSERT_TRUE(r.valid);
    TEST_ASSERT_EQUAL(CommandType::TIMER, r.command.type);
    TEST_ASSERT_EQUAL_UINT8(1, r.command.parameter);  // 60 min = 1 hour
}

void test_timer_command_set_2h(void) {
    MQTTValidationResult r = validateTimerCommand("{\"target\":\"fan\",\"action\":\"set\",\"duration\":120}");
    TEST_ASSERT_TRUE(r.valid);
    TEST_ASSERT_EQUAL_UINT8(2, r.command.parameter);  // 120 min = 2 hours
}

void test_timer_command_set_4h(void) {
    MQTTValidationResult r = validateTimerCommand("{\"target\":\"light\",\"action\":\"set\",\"duration\":240}");
    TEST_ASSERT_TRUE(r.valid);
    TEST_ASSERT_EQUAL_UINT8(4, r.command.parameter);  // 240 min = 4 hours
}

void test_timer_command_set_8h(void) {
    MQTTValidationResult r = validateTimerCommand("{\"target\":\"light\",\"action\":\"set\",\"duration\":480}");
    TEST_ASSERT_TRUE(r.valid);
    TEST_ASSERT_EQUAL_UINT8(8, r.command.parameter);  // 480 min = 8 hours
}

void test_timer_command_cancel(void) {
    MQTTValidationResult r = validateTimerCommand("{\"target\":\"fan\",\"action\":\"cancel\"}");
    TEST_ASSERT_TRUE(r.valid);
    TEST_ASSERT_EQUAL(CommandType::TIMER, r.command.type);
    TEST_ASSERT_EQUAL_UINT8(0, r.command.parameter);  // 0 = cancel
}

void test_timer_command_missing_target(void) {
    MQTTValidationResult r = validateTimerCommand("{\"action\":\"set\",\"duration\":60}");
    TEST_ASSERT_FALSE(r.valid);
}

void test_timer_command_missing_action(void) {
    MQTTValidationResult r = validateTimerCommand("{\"target\":\"fan\",\"duration\":60}");
    TEST_ASSERT_FALSE(r.valid);
}

void test_timer_command_invalid_target(void) {
    MQTTValidationResult r = validateTimerCommand("{\"target\":\"motor\",\"action\":\"set\",\"duration\":60}");
    TEST_ASSERT_FALSE(r.valid);
}

void test_timer_command_invalid_action(void) {
    MQTTValidationResult r = validateTimerCommand("{\"target\":\"fan\",\"action\":\"pause\"}");
    TEST_ASSERT_FALSE(r.valid);
}

void test_timer_command_set_missing_duration(void) {
    MQTTValidationResult r = validateTimerCommand("{\"target\":\"fan\",\"action\":\"set\"}");
    TEST_ASSERT_FALSE(r.valid);
}

void test_timer_command_set_zero_duration(void) {
    MQTTValidationResult r = validateTimerCommand("{\"target\":\"fan\",\"action\":\"set\",\"duration\":0}");
    TEST_ASSERT_FALSE(r.valid);
}

void test_timer_command_set_negative_duration(void) {
    MQTTValidationResult r = validateTimerCommand("{\"target\":\"fan\",\"action\":\"set\",\"duration\":-1}");
    TEST_ASSERT_FALSE(r.valid);
}

void test_timer_command_invalid_json(void) {
    MQTTValidationResult r = validateTimerCommand("{{garbage}}");
    TEST_ASSERT_FALSE(r.valid);
}

void test_timer_command_empty_payload(void) {
    MQTTValidationResult r = validateTimerCommand("");
    TEST_ASSERT_FALSE(r.valid);
}

// ============================================================
// Entry point
// ============================================================

int main(int argc, char** argv) {
    UNITY_BEGIN();

    // Backoff tests
    RUN_TEST(test_backoff_failure_count_0_returns_1000);
    RUN_TEST(test_backoff_failure_count_1_returns_1000);
    RUN_TEST(test_backoff_failure_count_2_returns_2000);
    RUN_TEST(test_backoff_failure_count_3_returns_4000);
    RUN_TEST(test_backoff_failure_count_4_returns_8000);
    RUN_TEST(test_backoff_failure_count_5_returns_16000);
    RUN_TEST(test_backoff_failure_count_6_returns_32000);
    RUN_TEST(test_backoff_failure_count_7_capped_at_60000);
    RUN_TEST(test_backoff_failure_count_8_capped_at_60000);
    RUN_TEST(test_backoff_failure_count_max_capped_at_60000);

    // Fan command validation tests
    RUN_TEST(test_fan_command_on);
    RUN_TEST(test_fan_command_off);
    RUN_TEST(test_fan_command_reverse);
    RUN_TEST(test_fan_command_speed_valid);
    RUN_TEST(test_fan_command_speed_min);
    RUN_TEST(test_fan_command_speed_max);
    RUN_TEST(test_fan_command_speed_too_low);
    RUN_TEST(test_fan_command_speed_too_high);
    RUN_TEST(test_fan_command_speed_missing_value);
    RUN_TEST(test_fan_command_invalid_action);
    RUN_TEST(test_fan_command_missing_action);
    RUN_TEST(test_fan_command_invalid_json);
    RUN_TEST(test_fan_command_empty_payload);
    RUN_TEST(test_fan_command_null_payload);

    // Light command validation tests
    RUN_TEST(test_light_command_on);
    RUN_TEST(test_light_command_off);
    RUN_TEST(test_light_command_brightness_valid);
    RUN_TEST(test_light_command_brightness_min);
    RUN_TEST(test_light_command_brightness_max);
    RUN_TEST(test_light_command_brightness_too_low);
    RUN_TEST(test_light_command_brightness_too_high);
    RUN_TEST(test_light_command_brightness_missing_value);
    RUN_TEST(test_light_command_invalid_action);
    RUN_TEST(test_light_command_invalid_json);
    RUN_TEST(test_light_command_empty_payload);

    // Timer command validation tests
    RUN_TEST(test_timer_command_set_valid);
    RUN_TEST(test_timer_command_set_2h);
    RUN_TEST(test_timer_command_set_4h);
    RUN_TEST(test_timer_command_set_8h);
    RUN_TEST(test_timer_command_cancel);
    RUN_TEST(test_timer_command_missing_target);
    RUN_TEST(test_timer_command_missing_action);
    RUN_TEST(test_timer_command_invalid_target);
    RUN_TEST(test_timer_command_invalid_action);
    RUN_TEST(test_timer_command_set_missing_duration);
    RUN_TEST(test_timer_command_set_zero_duration);
    RUN_TEST(test_timer_command_set_negative_duration);
    RUN_TEST(test_timer_command_invalid_json);
    RUN_TEST(test_timer_command_empty_payload);

    UNITY_END();
    return 0;
}
