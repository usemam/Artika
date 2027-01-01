#include <unity.h>
#include <vector>
#include "remote_frame.h"

typedef std::vector<uint16_t> Pulses;

// The first 200 pulses of a `rawcap` of the REM-ART-1 light button (2026-12-31).
// One complete frame at index 146, then the start of its first repeat.
static const Pulses LIGHT_CAPTURE = {
    18075,32023,25,5857,601,351,76,5719,421,357,2128,173,98,73,5846,604,75,601,350,524,
    177,127,77,563,25,95,75,5745,506,349,351,51,5757,400,25,5793,346,383,1188,178,
    128,102,25,75,72,5711,25,26,631,351,25,78,26,5718,549,50,5750,409,473,200,
    100,74,555,51,26,5858,522,400,76,5749,376,24,5826,350,332,49,5741,427,2075,176,
    98,101,603,50,5733,531,402,204,3447,125,25,76,73,5711,682,50,5763,374,531,179,
    77,103,579,50,506,49,5728,427,474,176,1050,50,123,74,25,608,75,5763,376,25,
    351,25,5784,349,25,78,77,5693,49,49,476,350,358,536,200,74,102,580,51,2815,
    297,172,1272,2031,520,51611,422,1206,409,1232,1212,409,1213,410,1212,411,1213,436,1187,438,
    388,1236,410,1211,410,1211,408,1240,408,1217,1192,439,1209,414,1192,439,389,1242,383,1241,
    388,1218,1217,414,1211,413,409,1235,1215,399,1216,415,1220,396,426,12477,419,1231,391,1251
};
static const uint16_t FRAME_START = 146;
static const uint16_t FRAME_PULSES = 49;
static const uint32_t LIGHT_CODE = 0x3E0E37;

static Pulses noise() {
    return Pulses(LIGHT_CAPTURE.begin(), LIGHT_CAPTURE.begin() + FRAME_START - 1);
}

static void addFrame(Pulses& p, uint32_t code, uint8_t bits = 24) {
    for (int8_t i = bits - 1; i >= 0; i--) {
        bool one = i < 32 && ((code >> i) & 1);
        p.push_back(one ? 1210 : 410);
        p.push_back(one ? 410 : 1210);
    }
    p.push_back(410);
    p.push_back(12500);
}

static RemoteFrame find(const Pulses& p) {
    return findRemoteFrame(p.data(), p.size());
}

void setUp() {}
void tearDown() {}

void test_real_capture_finds_frame_after_noise() {
    RemoteFrame f = find(LIGHT_CAPTURE);
    TEST_ASSERT_EQUAL_HEX32(LIGHT_CODE, f.code);
    TEST_ASSERT_EQUAL(24, f.bitLength);
    TEST_ASSERT_EQUAL(FRAME_START, f.startIndex);
    TEST_ASSERT_EQUAL(FRAME_PULSES, f.pulseCount);
    TEST_ASSERT_EQUAL_UINT16_ARRAY(&LIGHT_CAPTURE[FRAME_START], f.pulses, FRAME_PULSES);
    TEST_ASSERT_EQUAL(1, f.copies);
    TEST_ASSERT_FALSE(f.isReliable());
}

void test_real_capture_with_repeat_is_reliable() {
    Pulses p = LIGHT_CAPTURE;
    p.resize(196);  // Up to and including the gap after the first frame
    p.insert(p.end(), LIGHT_CAPTURE.begin() + FRAME_START, LIGHT_CAPTURE.begin() + 196);
    RemoteFrame f = find(p);
    TEST_ASSERT_EQUAL(2, f.copies);
    TEST_ASSERT_TRUE(f.isReliable());
    TEST_ASSERT_EQUAL(FRAME_START, f.startIndex);
}

void test_noise_is_rejected() {
    RemoteFrame f = find(noise());
    TEST_ASSERT_EQUAL(0, f.copies);
    TEST_ASSERT_EQUAL(0, f.pulseCount);
    TEST_ASSERT_FALSE(f.isReliable());
    TEST_ASSERT_EQUAL(0, findRemoteFrame(nullptr, 0).copies);
}

// Runs of equal bits also look valid when read one pulse late
void test_alignment_at_odd_and_even_offsets() {
    for (uint16_t lead = 1; lead <= 2; lead++) {
        Pulses p(lead, 12500);
        addFrame(p, 0xFFF001);
        addFrame(p, 0xFFF001);
        RemoteFrame f = find(p);
        TEST_ASSERT_EQUAL_HEX32(0xFFF001, f.code);
        TEST_ASSERT_EQUAL(lead, f.startIndex);
        TEST_ASSERT_TRUE(f.isReliable());
    }
}

void test_most_repeated_code_wins() {
    Pulses p = {12500};
    addFrame(p, 0x123456);
    addFrame(p, LIGHT_CODE);
    addFrame(p, LIGHT_CODE);
    RemoteFrame f = find(p);
    TEST_ASSERT_EQUAL_HEX32(LIGHT_CODE, f.code);
    TEST_ASSERT_EQUAL(2, f.copies);
}

void test_different_codes_are_not_reliable() {
    Pulses p = {12500};
    addFrame(p, 0x123456);
    addFrame(p, LIGHT_CODE);
    TEST_ASSERT_FALSE(find(p).isReliable());
}

void test_damaged_and_cut_off_frames_are_skipped() {
    Pulses damaged = {12500};
    addFrame(damaged, LIGHT_CODE);
    damaged[10] = 75;
    TEST_ASSERT_EQUAL(0, find(damaged).copies);

    Pulses cutOff = {12500};
    addFrame(cutOff, LIGHT_CODE);
    cutOff.pop_back();
    TEST_ASSERT_EQUAL(0, find(cutOff).copies);
}

void test_length_limits() {
    struct { uint8_t bits; uint8_t copies; } cases[] = {{15, 0}, {16, 1}, {31, 1}, {32, 0}, {40, 0}};
    for (auto& c : cases) {
        Pulses p = {12500};
        addFrame(p, 0x1234, c.bits);
        TEST_ASSERT_EQUAL(c.copies, find(p).copies);
    }
}

static std::vector<RemotePress> presses(RemotePressDetector& d, const Pulses& p) {
    std::vector<RemotePress> out;
    RemotePress press;
    for (uint16_t us : p) {
        if (d.feed(us, press)) out.push_back(press);
    }
    return out;
}

static void addSilence(Pulses& p, uint32_t ms) {
    for (uint32_t i = 0; i < ms / 50; i++) p.push_back(50000);
}

void test_press_found_in_real_capture() {
    RemotePressDetector d;
    auto found = presses(d, LIGHT_CAPTURE);
    TEST_ASSERT_EQUAL(1, found.size());
    TEST_ASSERT_EQUAL_HEX32(LIGHT_CODE, found[0].code);
    TEST_ASSERT_EQUAL(24, found[0].bitLength);
}

void test_held_button_is_one_press() {
    RemotePressDetector d;
    Pulses p = {12500};
    for (int i = 0; i < 40; i++) addFrame(p, LIGHT_CODE);  // About 2 seconds
    TEST_ASSERT_EQUAL(1, presses(d, p).size());
}

void test_damaged_frames_while_held_do_not_split_the_press() {
    RemotePressDetector d;
    Pulses p = {12500};
    for (int i = 0; i < 20; i++) {
        size_t start = p.size();
        addFrame(p, LIGHT_CODE);
        if (i % 5 != 0) p[start + 10] = 75;  // Only every fifth frame is clean
    }
    TEST_ASSERT_EQUAL(1, presses(d, p).size());
}

void test_separate_presses_are_counted() {
    RemotePressDetector d;
    Pulses p = {12500};
    for (int i = 0; i < 3; i++) {
        for (int f = 0; f < 4; f++) addFrame(p, LIGHT_CODE);
        addSilence(p, 400);
    }
    TEST_ASSERT_EQUAL(3, presses(d, p).size());
}

void test_other_code_during_hold_does_not_split_the_press() {
    RemotePressDetector d;
    Pulses p = {12500};
    addFrame(p, LIGHT_CODE);
    addFrame(p, 0x123456);
    addFrame(p, LIGHT_CODE);
    TEST_ASSERT_EQUAL(2, presses(d, p).size());
}

void test_press_ignores_noise_and_lost_pulses() {
    RemotePressDetector d;
    TEST_ASSERT_EQUAL(0, presses(d, noise()).size());

    Pulses p = {12500};
    addFrame(p, LIGHT_CODE);
    TEST_ASSERT_EQUAL(0, presses(d, Pulses(p.begin(), p.begin() + 21)).size());
    d.skip();
    TEST_ASSERT_EQUAL(0, presses(d, Pulses(p.begin() + 21, p.end())).size());
}

void test_press_length_limits() {
    struct { uint8_t bits; uint8_t count; } cases[] = {{15, 0}, {16, 1}, {31, 1}, {32, 0}, {40, 0}};
    for (auto& c : cases) {
        RemotePressDetector d;
        Pulses p = {12500};
        addFrame(p, 0x1234, c.bits);
        TEST_ASSERT_EQUAL(c.count, presses(d, p).size());
    }
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_real_capture_finds_frame_after_noise);
    RUN_TEST(test_real_capture_with_repeat_is_reliable);
    RUN_TEST(test_noise_is_rejected);
    RUN_TEST(test_alignment_at_odd_and_even_offsets);
    RUN_TEST(test_most_repeated_code_wins);
    RUN_TEST(test_different_codes_are_not_reliable);
    RUN_TEST(test_damaged_and_cut_off_frames_are_skipped);
    RUN_TEST(test_length_limits);
    RUN_TEST(test_press_found_in_real_capture);
    RUN_TEST(test_held_button_is_one_press);
    RUN_TEST(test_damaged_frames_while_held_do_not_split_the_press);
    RUN_TEST(test_separate_presses_are_counted);
    RUN_TEST(test_other_code_during_hold_does_not_split_the_press);
    RUN_TEST(test_press_ignores_noise_and_lost_pulses);
    RUN_TEST(test_press_length_limits);
    return UNITY_END();
}
