#include <unity.h>
#include "state_manager.h"

static StateManager sm;

void setUp(void) {
    // Reset mock NVS storage between tests
    sm.getPrefs().clear();
    sm.getPrefs().setSimulateFailure(false);
}

void tearDown(void) {
}

// --- getState() returns defaults ---

void test_default_state(void) {
    StateManager fresh;
    DeviceState state = fresh.getState();

    TEST_ASSERT_FALSE(state.fanOn);
    TEST_ASSERT_EQUAL_UINT8(0, state.fanSpeed);
    TEST_ASSERT_TRUE(state.fanForward);
    TEST_ASSERT_FALSE(state.lightOn);
    TEST_ASSERT_EQUAL_UINT8(0, state.brightness);
    TEST_ASSERT_EQUAL_UINT16(0, state.timerMinutes);
}

// --- persist() and load() round-trip ---
// Note: In native mock, Preferences storage is per-instance.
// We test round-trip on the same instance by persisting, then loading
// into the same object (simulating reboot where same NVS is reused).

void test_persist_and_load_fan_state(void) {
    FanCommand cmd = { CommandType::FAN_ON, 0 };
    sm.updateFromCommand(cmd, true);

    FanCommand speedCmd = { CommandType::SPEED, 4 };
    sm.updateFromCommand(speedCmd, true);

    sm.persist();

    // Simulate "reboot" by turning off fan in memory only
    FanCommand offCmd = { CommandType::FAN_OFF, 0 };
    sm.updateFromCommand(offCmd, true);
    TEST_ASSERT_FALSE(sm.getState().fanOn);

    // Load should restore from NVS
    sm.load();

    DeviceState loaded = sm.getState();
    TEST_ASSERT_TRUE(loaded.fanOn);
    TEST_ASSERT_EQUAL_UINT8(4, loaded.fanSpeed);
    TEST_ASSERT_TRUE(loaded.fanForward);
}

void test_persist_and_load_light_state(void) {
    FanCommand cmd = { CommandType::BRIGHTNESS, 5 };
    sm.updateFromCommand(cmd, true);

    sm.persist();

    // Simulate state loss
    FanCommand offCmd = { CommandType::LIGHT_OFF, 0 };
    sm.updateFromCommand(offCmd, true);
    TEST_ASSERT_FALSE(sm.getState().lightOn);

    sm.load();

    DeviceState loaded = sm.getState();
    TEST_ASSERT_TRUE(loaded.lightOn);
    TEST_ASSERT_EQUAL_UINT8(5, loaded.brightness);
}

void test_persist_and_load_direction(void) {
    FanCommand cmd = { CommandType::REVERSE, 0 };
    sm.updateFromCommand(cmd, true);

    sm.persist();

    // Reverse again (back to forward)
    sm.updateFromCommand(cmd, true);
    TEST_ASSERT_TRUE(sm.getState().fanForward);

    // Load restores reversed state
    sm.load();

    DeviceState loaded = sm.getState();
    TEST_ASSERT_FALSE(loaded.fanForward);
}

void test_persist_and_load_timer(void) {
    FanCommand cmd = { CommandType::TIMER, 4 };
    sm.updateFromCommand(cmd, true);

    sm.persist();

    // Clear timer in memory
    FanCommand timerCmd = { CommandType::TIMER, 1 };
    sm.updateFromCommand(timerCmd, true);
    TEST_ASSERT_EQUAL_UINT16(60, sm.getState().timerMinutes);

    sm.load();

    DeviceState loaded = sm.getState();
    TEST_ASSERT_EQUAL_UINT16(240, loaded.timerMinutes);  // 4 hours = 240 minutes
}

// --- load() with no persisted state keeps defaults ---

void test_load_without_persist_keeps_defaults(void) {
    StateManager fresh;
    fresh.load();

    DeviceState state = fresh.getState();
    TEST_ASSERT_FALSE(state.fanOn);
    TEST_ASSERT_EQUAL_UINT8(0, state.fanSpeed);
    TEST_ASSERT_TRUE(state.fanForward);
    TEST_ASSERT_FALSE(state.lightOn);
    TEST_ASSERT_EQUAL_UINT8(0, state.brightness);
    TEST_ASSERT_EQUAL_UINT16(0, state.timerMinutes);
}

// --- persist() full state round-trip ---

void test_persist_all_fields(void) {
    // Use a fresh local instance to avoid cross-test state contamination
    StateManager local;

    FanCommand cmd1 = { CommandType::SPEED, 6 };
    local.updateFromCommand(cmd1, true);

    FanCommand cmd2 = { CommandType::REVERSE, 0 };
    local.updateFromCommand(cmd2, true);

    FanCommand cmd3 = { CommandType::BRIGHTNESS, 3 };
    local.updateFromCommand(cmd3, true);

    FanCommand cmd4 = { CommandType::TIMER, 8 };
    local.updateFromCommand(cmd4, true);

    // Verify pre-persist state
    TEST_ASSERT_TRUE(local.getState().fanOn);
    TEST_ASSERT_FALSE(local.getState().fanForward);

    local.persist();

    // Wipe in-memory state
    FanCommand off1 = { CommandType::FAN_OFF, 0 };
    local.updateFromCommand(off1, true);
    FanCommand off2 = { CommandType::LIGHT_OFF, 0 };
    local.updateFromCommand(off2, true);
    FanCommand rev = { CommandType::REVERSE, 0 };
    local.updateFromCommand(rev, true);  // Toggle back to forward

    // Confirm wiped
    TEST_ASSERT_FALSE(local.getState().fanOn);
    TEST_ASSERT_TRUE(local.getState().fanForward);

    local.load();

    DeviceState loaded = local.getState();
    TEST_ASSERT_TRUE(loaded.fanOn);
    TEST_ASSERT_EQUAL_UINT8(6, loaded.fanSpeed);
    TEST_ASSERT_FALSE(loaded.fanForward);
    TEST_ASSERT_TRUE(loaded.lightOn);
    TEST_ASSERT_EQUAL_UINT8(3, loaded.brightness);
    TEST_ASSERT_EQUAL_UINT16(480, loaded.timerMinutes);  // 8 hours
}

// --- Entry point ---

int main(int argc, char** argv) {
    UNITY_BEGIN();

    RUN_TEST(test_default_state);
    RUN_TEST(test_persist_and_load_fan_state);
    RUN_TEST(test_persist_and_load_light_state);
    RUN_TEST(test_persist_and_load_direction);
    RUN_TEST(test_persist_and_load_timer);
    RUN_TEST(test_load_without_persist_keeps_defaults);
    RUN_TEST(test_persist_all_fields);

    UNITY_END();
    return 0;
}
