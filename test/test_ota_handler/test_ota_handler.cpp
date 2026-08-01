#include <unity.h>
#include "ota_handler.h"

void setUp(void) {}
void tearDown(void) {}

// ─── validateOTABinary() tests ───────────────────────────────────────────────

void test_validate_valid_firmware(void) {
    // Valid ESP32 binary: starts with 0xE9, size within limit
    uint8_t header[] = { 0xE9, 0x02, 0x01, 0x00 };
    size_t totalSize = 512 * 1024;  // 512 KB

    OTAStatus result = validateOTABinary(header, sizeof(header), totalSize);

    TEST_ASSERT_EQUAL(OTAStatus::OK, result);
}

void test_validate_valid_firmware_at_max_size(void) {
    // Exactly at the max size limit (1920 KB)
    uint8_t header[] = { 0xE9, 0x00, 0x00, 0x00 };
    size_t totalSize = 1920 * 1024;

    OTAStatus result = validateOTABinary(header, sizeof(header), totalSize);

    TEST_ASSERT_EQUAL(OTAStatus::OK, result);
}

void test_validate_invalid_magic_byte(void) {
    // First byte is not 0xE9
    uint8_t header[] = { 0x00, 0x02, 0x01, 0x00 };
    size_t totalSize = 100 * 1024;

    OTAStatus result = validateOTABinary(header, sizeof(header), totalSize);

    TEST_ASSERT_EQUAL(OTAStatus::ERROR_INVALID_MAGIC, result);
}

void test_validate_wrong_magic_0xFF(void) {
    uint8_t header[] = { 0xFF, 0xFF, 0xFF, 0xFF };
    size_t totalSize = 100 * 1024;

    OTAStatus result = validateOTABinary(header, sizeof(header), totalSize);

    TEST_ASSERT_EQUAL(OTAStatus::ERROR_INVALID_MAGIC, result);
}

void test_validate_too_large(void) {
    // Valid magic but exceeds 1920 KB
    uint8_t header[] = { 0xE9, 0x02, 0x01, 0x00 };
    size_t totalSize = (1920 * 1024) + 1;  // One byte over limit

    OTAStatus result = validateOTABinary(header, sizeof(header), totalSize);

    TEST_ASSERT_EQUAL(OTAStatus::ERROR_TOO_LARGE, result);
}

void test_validate_way_too_large(void) {
    uint8_t header[] = { 0xE9, 0x02, 0x01, 0x00 };
    size_t totalSize = 4 * 1024 * 1024;  // 4 MB

    OTAStatus result = validateOTABinary(header, sizeof(header), totalSize);

    TEST_ASSERT_EQUAL(OTAStatus::ERROR_TOO_LARGE, result);
}

void test_validate_null_header(void) {
    OTAStatus result = validateOTABinary(nullptr, 0, 100 * 1024);

    TEST_ASSERT_EQUAL(OTAStatus::ERROR_INVALID_MAGIC, result);
}

void test_validate_empty_header(void) {
    uint8_t header[] = { 0xE9 };

    OTAStatus result = validateOTABinary(header, 0, 100 * 1024);

    TEST_ASSERT_EQUAL(OTAStatus::ERROR_INVALID_MAGIC, result);
}

void test_validate_single_byte_valid(void) {
    // Only 1 byte in header but it's the magic byte
    uint8_t header[] = { 0xE9 };

    OTAStatus result = validateOTABinary(header, 1, 100 * 1024);

    TEST_ASSERT_EQUAL(OTAStatus::OK, result);
}

void test_validate_zero_size(void) {
    // Zero-size firmware with valid magic — still valid per our checks
    uint8_t header[] = { 0xE9, 0x00, 0x00, 0x00 };

    OTAStatus result = validateOTABinary(header, sizeof(header), 0);

    TEST_ASSERT_EQUAL(OTAStatus::OK, result);
}

void test_validate_size_check_before_magic(void) {
    // Even with wrong magic, too-large should be caught first
    uint8_t header[] = { 0x00, 0x00, 0x00, 0x00 };
    size_t totalSize = (1920 * 1024) + 100;

    OTAStatus result = validateOTABinary(header, sizeof(header), totalSize);

    TEST_ASSERT_EQUAL(OTAStatus::ERROR_TOO_LARGE, result);
}

int main(int argc, char** argv) {
    UNITY_BEGIN();

    RUN_TEST(test_validate_valid_firmware);
    RUN_TEST(test_validate_valid_firmware_at_max_size);
    RUN_TEST(test_validate_invalid_magic_byte);
    RUN_TEST(test_validate_wrong_magic_0xFF);
    RUN_TEST(test_validate_too_large);
    RUN_TEST(test_validate_way_too_large);
    RUN_TEST(test_validate_null_header);
    RUN_TEST(test_validate_empty_header);
    RUN_TEST(test_validate_single_byte_valid);
    RUN_TEST(test_validate_zero_size);
    RUN_TEST(test_validate_size_check_before_magic);

    UNITY_END();
    return 0;
}
