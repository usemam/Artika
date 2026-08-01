#include <unity.h>
#include "command_dispatcher.h"

// --- Mock Radio Implementation ---

class MockRadio : public RadioInterface {
public:
    bool initialized = true;
    bool transmitSuccess = true;
    String transmitError = "no_ack";
    uint8_t transmitCallCount = 0;
    uint8_t lastPayload[32] = {0};
    uint8_t lastPayloadLen = 0;

    bool isInitialized() const override {
        return initialized;
    }

    TransmitResult transmit(const uint8_t* payload, uint8_t len) override {
        transmitCallCount++;
        if (len <= 32) {
            for (uint8_t i = 0; i < len; i++) {
                lastPayload[i] = payload[i];
            }
            lastPayloadLen = len;
        }

        TransmitResult result;
        result.success = transmitSuccess;
        result.retriesUsed = 0;
        result.errorReason = transmitSuccess ? "ok" : transmitError;
        return result;
    }

    void reset() {
        initialized = true;
        transmitSuccess = true;
        transmitError = "no_ack";
        transmitCallCount = 0;
        lastPayloadLen = 0;
    }
};

// --- Test fixtures ---

static MockRadio mockRadio;
static PayloadCodec codec;
static StateManager stateManager;

void setUp(void) {
    mockRadio.reset();
}

void tearDown(void) {}

// --- Radio Unavailable Tests (Requirement 4.4, 5.4, 6.4, 7.4, 8.4) ---

void test_execute_returns_error_when_radio_not_initialized(void) {
    mockRadio.initialized = false;
    CommandDispatcher dispatcher(mockRadio, codec, stateManager);

    FanCommand cmd = { CommandType::FAN_ON, 0 };
    CommandResult result = dispatcher.execute(cmd, CommandSource::MQTT);

    TEST_ASSERT_FALSE(result.success);
    TEST_ASSERT_TRUE(result.errorMessage.find("unavailable") != String::npos);
    TEST_ASSERT_EQUAL_UINT8(0, mockRadio.transmitCallCount);
}

void test_radio_unavailable_no_spi_attempt(void) {
    mockRadio.initialized = false;
    CommandDispatcher dispatcher(mockRadio, codec, stateManager);

    // Try multiple command types - none should attempt SPI
    FanCommand cmds[] = {
        { CommandType::FAN_ON, 0 },
        { CommandType::SPEED, 3 },
        { CommandType::BRIGHTNESS, 5 },
        { CommandType::TIMER, 4 },
        { CommandType::LIGHT_ON, 0 }
    };

    for (int i = 0; i < 5; i++) {
        CommandResult result = dispatcher.execute(cmds[i], CommandSource::REST);
        TEST_ASSERT_FALSE(result.success);
        TEST_ASSERT_EQUAL_UINT8(0, mockRadio.transmitCallCount);
    }
}

// --- Parameter Validation Tests (Requirement 4.5, 5.3, 8.3, 9.3) ---

void test_execute_rejects_invalid_speed_zero(void) {
    CommandDispatcher dispatcher(mockRadio, codec, stateManager);

    FanCommand cmd = { CommandType::SPEED, 0 };
    CommandResult result = dispatcher.execute(cmd, CommandSource::WEB_UI);

    TEST_ASSERT_FALSE(result.success);
    TEST_ASSERT_TRUE(result.errorMessage.length() > 0);
    TEST_ASSERT_EQUAL_UINT8(0, mockRadio.transmitCallCount);
}

void test_execute_rejects_invalid_speed_seven(void) {
    CommandDispatcher dispatcher(mockRadio, codec, stateManager);

    FanCommand cmd = { CommandType::SPEED, 7 };
    CommandResult result = dispatcher.execute(cmd, CommandSource::MQTT);

    TEST_ASSERT_FALSE(result.success);
    TEST_ASSERT_EQUAL_UINT8(0, mockRadio.transmitCallCount);
}

void test_execute_rejects_invalid_brightness_zero(void) {
    CommandDispatcher dispatcher(mockRadio, codec, stateManager);

    FanCommand cmd = { CommandType::BRIGHTNESS, 0 };
    CommandResult result = dispatcher.execute(cmd, CommandSource::REST);

    TEST_ASSERT_FALSE(result.success);
    TEST_ASSERT_EQUAL_UINT8(0, mockRadio.transmitCallCount);
}

void test_execute_rejects_invalid_brightness_seven(void) {
    CommandDispatcher dispatcher(mockRadio, codec, stateManager);

    FanCommand cmd = { CommandType::BRIGHTNESS, 7 };
    CommandResult result = dispatcher.execute(cmd, CommandSource::REST);

    TEST_ASSERT_FALSE(result.success);
    TEST_ASSERT_EQUAL_UINT8(0, mockRadio.transmitCallCount);
}

void test_execute_rejects_invalid_timer_3h(void) {
    CommandDispatcher dispatcher(mockRadio, codec, stateManager);

    FanCommand cmd = { CommandType::TIMER, 3 };
    CommandResult result = dispatcher.execute(cmd, CommandSource::MQTT);

    TEST_ASSERT_FALSE(result.success);
    TEST_ASSERT_EQUAL_UINT8(0, mockRadio.transmitCallCount);
}

void test_execute_rejects_invalid_timer_5h(void) {
    CommandDispatcher dispatcher(mockRadio, codec, stateManager);

    FanCommand cmd = { CommandType::TIMER, 5 };
    CommandResult result = dispatcher.execute(cmd, CommandSource::WEB_UI);

    TEST_ASSERT_FALSE(result.success);
    TEST_ASSERT_EQUAL_UINT8(0, mockRadio.transmitCallCount);
}

// --- Successful Transmission Tests (Requirement 4.1, 4.2, 5.1, 6.1, 7.1, 7.2, 8.1) ---

void test_execute_fan_on_success(void) {
    CommandDispatcher dispatcher(mockRadio, codec, stateManager);

    FanCommand cmd = { CommandType::FAN_ON, 0 };
    CommandResult result = dispatcher.execute(cmd, CommandSource::MQTT);

    TEST_ASSERT_TRUE(result.success);
    TEST_ASSERT_EQUAL_UINT8(1, mockRadio.transmitCallCount);
    TEST_ASSERT_TRUE(result.newState.fanOn);
}

void test_execute_fan_off_success(void) {
    CommandDispatcher dispatcher(mockRadio, codec, stateManager);

    FanCommand cmd = { CommandType::FAN_OFF, 0 };
    CommandResult result = dispatcher.execute(cmd, CommandSource::REST);

    TEST_ASSERT_TRUE(result.success);
    TEST_ASSERT_EQUAL_UINT8(1, mockRadio.transmitCallCount);
    TEST_ASSERT_FALSE(result.newState.fanOn);
}

void test_execute_speed_success(void) {
    CommandDispatcher dispatcher(mockRadio, codec, stateManager);

    FanCommand cmd = { CommandType::SPEED, 4 };
    CommandResult result = dispatcher.execute(cmd, CommandSource::WEB_UI);

    TEST_ASSERT_TRUE(result.success);
    TEST_ASSERT_EQUAL_UINT8(4, result.newState.fanSpeed);
    TEST_ASSERT_TRUE(result.newState.fanOn);
}

void test_execute_brightness_success(void) {
    CommandDispatcher dispatcher(mockRadio, codec, stateManager);

    FanCommand cmd = { CommandType::BRIGHTNESS, 6 };
    CommandResult result = dispatcher.execute(cmd, CommandSource::SERIAL_CONSOLE);

    TEST_ASSERT_TRUE(result.success);
    TEST_ASSERT_EQUAL_UINT8(6, result.newState.brightness);
    TEST_ASSERT_TRUE(result.newState.lightOn);
}

void test_execute_timer_success(void) {
    CommandDispatcher dispatcher(mockRadio, codec, stateManager);

    FanCommand cmd = { CommandType::TIMER, 2 };
    CommandResult result = dispatcher.execute(cmd, CommandSource::MQTT);

    TEST_ASSERT_TRUE(result.success);
    TEST_ASSERT_EQUAL_UINT16(120, result.newState.timerMinutes);
}

void test_execute_light_on_success(void) {
    CommandDispatcher dispatcher(mockRadio, codec, stateManager);

    FanCommand cmd = { CommandType::LIGHT_ON, 0 };
    CommandResult result = dispatcher.execute(cmd, CommandSource::MQTT);

    TEST_ASSERT_TRUE(result.success);
    TEST_ASSERT_TRUE(result.newState.lightOn);
}

void test_execute_light_off_success(void) {
    CommandDispatcher dispatcher(mockRadio, codec, stateManager);

    FanCommand cmd = { CommandType::LIGHT_OFF, 0 };
    CommandResult result = dispatcher.execute(cmd, CommandSource::MQTT);

    TEST_ASSERT_TRUE(result.success);
    TEST_ASSERT_FALSE(result.newState.lightOn);
}

void test_execute_reverse_success(void) {
    CommandDispatcher dispatcher(mockRadio, codec, stateManager);

    FanCommand cmd = { CommandType::REVERSE, 0 };
    CommandResult result = dispatcher.execute(cmd, CommandSource::REST);

    TEST_ASSERT_TRUE(result.success);
    // Reverse toggles direction from default (true -> false)
    TEST_ASSERT_FALSE(result.newState.fanForward);
}

// --- Retry Logic Tests (Requirement 4.3, 5.2, 6.3, 7.3) ---

void test_execute_retries_on_no_ack(void) {
    // Fail first 3, succeed on 4th attempt
    static uint8_t attemptCount;
    attemptCount = 0;

    // Use a different approach: track failures then succeed
    mockRadio.transmitSuccess = false;
    mockRadio.transmitError = "no_ack";

    CommandDispatcher dispatcher(mockRadio, codec, stateManager);

    FanCommand cmd = { CommandType::FAN_ON, 0 };
    CommandResult result = dispatcher.execute(cmd, CommandSource::MQTT);

    // All 4 attempts fail (1 initial + 3 retries)
    TEST_ASSERT_FALSE(result.success);
    TEST_ASSERT_EQUAL_UINT8(4, mockRadio.transmitCallCount);
}

void test_execute_no_retry_on_spi_error(void) {
    mockRadio.transmitSuccess = false;
    mockRadio.transmitError = "spi_error";

    CommandDispatcher dispatcher(mockRadio, codec, stateManager);

    FanCommand cmd = { CommandType::FAN_ON, 0 };
    CommandResult result = dispatcher.execute(cmd, CommandSource::MQTT);

    // Should NOT retry on spi_error — only 1 attempt
    TEST_ASSERT_FALSE(result.success);
    TEST_ASSERT_EQUAL_UINT8(1, mockRadio.transmitCallCount);
}

void test_execute_single_attempt_on_success(void) {
    mockRadio.transmitSuccess = true;
    CommandDispatcher dispatcher(mockRadio, codec, stateManager);

    FanCommand cmd = { CommandType::SPEED, 3 };
    CommandResult result = dispatcher.execute(cmd, CommandSource::REST);

    TEST_ASSERT_TRUE(result.success);
    TEST_ASSERT_EQUAL_UINT8(1, mockRadio.transmitCallCount);
}

// --- State Change Callback Tests (Requirement 9.1, 9.2) ---

static DeviceState callbackState;
static CommandSource callbackSource;
static bool callbackCalled;

void stateChangeCallback(const DeviceState& state, CommandSource source) {
    callbackState = state;
    callbackSource = source;
    callbackCalled = true;
}

void test_callback_invoked_on_success(void) {
    callbackCalled = false;
    CommandDispatcher dispatcher(mockRadio, codec, stateManager);
    dispatcher.onStateChange(stateChangeCallback);

    FanCommand cmd = { CommandType::FAN_ON, 0 };
    dispatcher.execute(cmd, CommandSource::MQTT);

    TEST_ASSERT_TRUE(callbackCalled);
    TEST_ASSERT_EQUAL(CommandSource::MQTT, callbackSource);
    TEST_ASSERT_TRUE(callbackState.fanOn);
}

void test_callback_not_invoked_on_failure(void) {
    callbackCalled = false;
    mockRadio.transmitSuccess = false;
    mockRadio.transmitError = "no_ack";

    CommandDispatcher dispatcher(mockRadio, codec, stateManager);
    dispatcher.onStateChange(stateChangeCallback);

    FanCommand cmd = { CommandType::FAN_ON, 0 };
    dispatcher.execute(cmd, CommandSource::REST);

    TEST_ASSERT_FALSE(callbackCalled);
}

void test_callback_not_invoked_on_radio_unavailable(void) {
    callbackCalled = false;
    mockRadio.initialized = false;

    CommandDispatcher dispatcher(mockRadio, codec, stateManager);
    dispatcher.onStateChange(stateChangeCallback);

    FanCommand cmd = { CommandType::FAN_ON, 0 };
    dispatcher.execute(cmd, CommandSource::WEB_UI);

    TEST_ASSERT_FALSE(callbackCalled);
}

void test_callback_not_invoked_on_validation_error(void) {
    callbackCalled = false;
    CommandDispatcher dispatcher(mockRadio, codec, stateManager);
    dispatcher.onStateChange(stateChangeCallback);

    FanCommand cmd = { CommandType::SPEED, 0 };  // Invalid
    dispatcher.execute(cmd, CommandSource::SERIAL_CONSOLE);

    TEST_ASSERT_FALSE(callbackCalled);
}

// --- Payload Correctness Tests ---

void test_execute_transmits_correct_payload_fan_on(void) {
    CommandDispatcher dispatcher(mockRadio, codec, stateManager);

    FanCommand cmd = { CommandType::FAN_ON, 0 };
    dispatcher.execute(cmd, CommandSource::MQTT);

    TEST_ASSERT_EQUAL_UINT8(2, mockRadio.lastPayloadLen);
    TEST_ASSERT_EQUAL_UINT8(0x01, mockRadio.lastPayload[0]);  // FAN_ON byte
    TEST_ASSERT_EQUAL_UINT8(0x00, mockRadio.lastPayload[1]);  // No param
}

void test_execute_transmits_correct_payload_speed(void) {
    CommandDispatcher dispatcher(mockRadio, codec, stateManager);

    FanCommand cmd = { CommandType::SPEED, 5 };
    dispatcher.execute(cmd, CommandSource::REST);

    TEST_ASSERT_EQUAL_UINT8(2, mockRadio.lastPayloadLen);
    TEST_ASSERT_EQUAL_UINT8(0x03, mockRadio.lastPayload[0]);  // SPEED byte
    TEST_ASSERT_EQUAL_UINT8(5, mockRadio.lastPayload[1]);     // Speed value
}

// --- All CommandSource types work ---

void test_execute_accepts_all_sources(void) {
    CommandDispatcher dispatcher(mockRadio, codec, stateManager);
    FanCommand cmd = { CommandType::FAN_ON, 0 };

    CommandSource sources[] = {
        CommandSource::MQTT,
        CommandSource::REST,
        CommandSource::WEB_UI,
        CommandSource::SERIAL_CONSOLE
    };

    for (int i = 0; i < 4; i++) {
        mockRadio.reset();
        CommandResult result = dispatcher.execute(cmd, sources[i]);
        TEST_ASSERT_TRUE(result.success);
    }
}

// --- Entry point ---

int main(int argc, char** argv) {
    UNITY_BEGIN();

    // Radio unavailable tests
    RUN_TEST(test_execute_returns_error_when_radio_not_initialized);
    RUN_TEST(test_radio_unavailable_no_spi_attempt);

    // Parameter validation tests
    RUN_TEST(test_execute_rejects_invalid_speed_zero);
    RUN_TEST(test_execute_rejects_invalid_speed_seven);
    RUN_TEST(test_execute_rejects_invalid_brightness_zero);
    RUN_TEST(test_execute_rejects_invalid_brightness_seven);
    RUN_TEST(test_execute_rejects_invalid_timer_3h);
    RUN_TEST(test_execute_rejects_invalid_timer_5h);

    // Successful transmission tests
    RUN_TEST(test_execute_fan_on_success);
    RUN_TEST(test_execute_fan_off_success);
    RUN_TEST(test_execute_speed_success);
    RUN_TEST(test_execute_brightness_success);
    RUN_TEST(test_execute_timer_success);
    RUN_TEST(test_execute_light_on_success);
    RUN_TEST(test_execute_light_off_success);
    RUN_TEST(test_execute_reverse_success);

    // Retry logic tests
    RUN_TEST(test_execute_retries_on_no_ack);
    RUN_TEST(test_execute_no_retry_on_spi_error);
    RUN_TEST(test_execute_single_attempt_on_success);

    // Callback tests
    RUN_TEST(test_callback_invoked_on_success);
    RUN_TEST(test_callback_not_invoked_on_failure);
    RUN_TEST(test_callback_not_invoked_on_radio_unavailable);
    RUN_TEST(test_callback_not_invoked_on_validation_error);

    // Payload correctness tests
    RUN_TEST(test_execute_transmits_correct_payload_fan_on);
    RUN_TEST(test_execute_transmits_correct_payload_speed);

    // All sources work
    RUN_TEST(test_execute_accepts_all_sources);

    UNITY_END();
    return 0;
}
