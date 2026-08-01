#pragma once

#include <stdint.h>
#include <stddef.h>

#ifdef NATIVE_BUILD
    #include <string>
    using String = std::string;
#else
    #include <Arduino.h>
#endif

// ─── OTA status codes (platform-independent) ────────────────────────────────

enum class OTAStatus : uint8_t {
    OK,
    ERROR_INVALID_MAGIC,
    ERROR_TOO_LARGE,
    ERROR_CHECKSUM_MISMATCH,
    ERROR_CONCURRENT_UPDATE,
    ERROR_WRITE_FAILED,
    ERROR_BEGIN_FAILED,
    ERROR_FINISH_FAILED
};

// ─── Standalone validation function (natively testable) ──────────────────────

/**
 * ESP32 firmware image magic byte at offset 0.
 */
static constexpr uint8_t ESP32_IMAGE_MAGIC = 0xE9;

/**
 * Maximum allowed firmware binary size: 1920 KB.
 */
static constexpr size_t OTA_MAX_FIRMWARE_SIZE = 1920 * 1024;

/**
 * Validate a firmware binary header and total size.
 * Checks:
 *   - First byte matches ESP32 magic (0xE9)
 *   - Total size does not exceed 1920 KB
 *
 * @param header     Pointer to the first bytes of the firmware binary (at least 4 bytes)
 * @param headerLen  Number of bytes available in header buffer
 * @param totalSize  Total firmware binary size in bytes
 * @return OTAStatus::OK if valid, otherwise the specific error code
 */
OTAStatus validateOTABinary(const uint8_t* header, size_t headerLen, size_t totalSize);

// ─── ESP32-only OTA handler class ───────────────────────────────────────────

#ifndef NATIVE_BUILD

#include <ESPAsyncWebServer.h>

/**
 * OTAHandler — Manages firmware upload, validation, partition switching,
 * and rollback detection.
 *
 * Endpoint:
 *   POST /api/ota — multipart/form-data firmware upload
 *
 * Requirements: 16.1, 16.2, 16.3, 16.4, 16.5, 16.6
 */
class OTAHandler {
public:
    /**
     * Register the OTA upload endpoint on the given server.
     * Must be called before server.begin().
     */
    void begin(AsyncWebServer& server);

    /**
     * Handle a chunk of firmware upload data.
     * Called by the ESPAsyncWebServer upload callback for each chunk.
     *
     * @param data   Pointer to the chunk data
     * @param len    Length of this chunk
     * @param index  Byte offset of this chunk in the total upload
     * @param total  Total upload size
     * @return OTAStatus indicating success or error
     */
    OTAStatus handleUpload(uint8_t* data, size_t len, size_t index, size_t total);

    /**
     * Validate the binary header. Delegates to the standalone validateOTABinary().
     */
    bool validateBinary(const uint8_t* header, size_t totalSize);

    /**
     * Mark update complete and reboot into the new firmware.
     */
    void reboot();

    /**
     * Detect if the device has rolled back to the previous partition
     * after a failed update.
     */
    bool isRolledBack() const;

    /**
     * Mark the current boot as successful, cancelling automatic rollback.
     * Call this after confirming the new firmware works correctly.
     */
    void markBootSuccessful();

private:
    static constexpr size_t MAX_FIRMWARE_SIZE = OTA_MAX_FIRMWARE_SIZE;
    bool updateInProgress_ = false;
    bool updateFailed_ = false;
    OTAStatus lastError_ = OTAStatus::OK;
};

#endif // NATIVE_BUILD
