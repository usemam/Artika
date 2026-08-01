#include <unity.h>
#include "sniffer_engine.h"
#include <cstring>

void setUp(void) {
    // No setup required
}

void tearDown(void) {
    // No teardown required
}

// Test formatPacketCapture with a simple packet
void test_format_packet_capture_basic(void) {
    PacketCapture pkt = {};
    pkt.timestampUs = 123456789;
    pkt.channel = 76;
    pkt.rssi = -64;
    pkt.crcError = false;
    pkt.payload[0] = 0xE7;
    pkt.payload[1] = 0xE7;
    pkt.payload[2] = 0xE7;
    pkt.payload[3] = 0xE7;
    pkt.payload[4] = 0xE7;
    pkt.payload[5] = 0xAA;
    pkt.payload[6] = 0xBB;
    pkt.length = 7;

    String result = formatPacketCapture(pkt);

    TEST_ASSERT_EQUAL_STRING("123456789|76|-64|0|E7E7E7E7E7AABB", result.c_str());
}

// Test formatPacketCapture with CRC error flag set
void test_format_packet_capture_crc_error(void) {
    PacketCapture pkt = {};
    pkt.timestampUs = 999000;
    pkt.channel = 25;
    pkt.rssi = -100;
    pkt.crcError = true;
    pkt.payload[0] = 0x01;
    pkt.payload[1] = 0xFF;
    pkt.length = 2;

    String result = formatPacketCapture(pkt);

    TEST_ASSERT_EQUAL_STRING("999000|25|-100|1|01FF", result.c_str());
}

// Test formatPacketCapture with zero-length payload
void test_format_packet_capture_empty_payload(void) {
    PacketCapture pkt = {};
    pkt.timestampUs = 0;
    pkt.channel = 0;
    pkt.rssi = -100;
    pkt.crcError = false;
    pkt.length = 0;

    String result = formatPacketCapture(pkt);

    TEST_ASSERT_EQUAL_STRING("0|0|-100|0|", result.c_str());
}

// Test formatPacketCapture with max payload (32 bytes)
void test_format_packet_capture_max_payload(void) {
    PacketCapture pkt = {};
    pkt.timestampUs = 4000000000UL;
    pkt.channel = 125;
    pkt.rssi = -64;
    pkt.crcError = false;
    pkt.length = 32;
    for (uint8_t i = 0; i < 32; i++) {
        pkt.payload[i] = i;
    }

    String result = formatPacketCapture(pkt);

    // Should start with "4000000000|125|-64|0|" followed by 32 hex pairs
    TEST_ASSERT_TRUE(result.find("4000000000|125|-64|0|") == 0);
    // First byte 0x00, second 0x01, etc.
    TEST_ASSERT_TRUE(result.find("000102030405") != std::string::npos);
    // Total hex chars should be 64 (32 bytes * 2)
    std::string hexPart = result.substr(result.rfind('|') + 1);
    TEST_ASSERT_EQUAL(64, hexPart.length());
}

// Test formatPacketCapture with hex edge cases (0x0A, 0x0F, 0xF0)
void test_format_packet_capture_hex_cases(void) {
    PacketCapture pkt = {};
    pkt.timestampUs = 1000;
    pkt.channel = 50;
    pkt.rssi = -64;
    pkt.crcError = false;
    pkt.payload[0] = 0x0A;
    pkt.payload[1] = 0x0F;
    pkt.payload[2] = 0xF0;
    pkt.payload[3] = 0xFF;
    pkt.payload[4] = 0x00;
    pkt.length = 5;

    String result = formatPacketCapture(pkt);

    TEST_ASSERT_EQUAL_STRING("1000|50|-64|0|0A0FF0FF00", result.c_str());
}

// Test that format uses pipe delimiter consistently (5 fields = 4 pipes)
void test_format_packet_capture_delimiter_count(void) {
    PacketCapture pkt = {};
    pkt.timestampUs = 42;
    pkt.channel = 10;
    pkt.rssi = -64;
    pkt.crcError = false;
    pkt.payload[0] = 0xAB;
    pkt.length = 1;

    String result = formatPacketCapture(pkt);

    // Count pipe characters — should be exactly 4
    int pipeCount = 0;
    for (char c : result) {
        if (c == '|') pipeCount++;
    }
    TEST_ASSERT_EQUAL(4, pipeCount);
}

int main(int argc, char **argv) {
    UNITY_BEGIN();

    RUN_TEST(test_format_packet_capture_basic);
    RUN_TEST(test_format_packet_capture_crc_error);
    RUN_TEST(test_format_packet_capture_empty_payload);
    RUN_TEST(test_format_packet_capture_max_payload);
    RUN_TEST(test_format_packet_capture_hex_cases);
    RUN_TEST(test_format_packet_capture_delimiter_count);

    UNITY_END();
    return 0;
}
