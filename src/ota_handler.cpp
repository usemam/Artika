#include "ota_handler.h"

// ─── Standalone validation function (natively testable) ──────────────────────

OTAStatus validateOTABinary(const uint8_t* header, size_t headerLen, size_t totalSize) {
    // Check size first — even without header data we can reject oversized uploads
    if (totalSize > OTA_MAX_FIRMWARE_SIZE) {
        return OTAStatus::ERROR_TOO_LARGE;
    }

    // Need at least 1 byte to check magic
    if (header == nullptr || headerLen == 0) {
        return OTAStatus::ERROR_INVALID_MAGIC;
    }

    // ESP32 firmware images start with magic byte 0xE9
    if (header[0] != ESP32_IMAGE_MAGIC) {
        return OTAStatus::ERROR_INVALID_MAGIC;
    }

    return OTAStatus::OK;
}

// ─── ESP32-only implementation ───────────────────────────────────────────────

#ifndef NATIVE_BUILD

#include <Update.h>
#include <esp_ota_ops.h>
#include <ArduinoJson.h>

void OTAHandler::begin(AsyncWebServer& server) {
    // POST /api/ota — firmware upload via multipart/form-data
    server.on("/api/ota", HTTP_POST,
        // Request handler — called after upload completes
        [this](AsyncWebServerRequest* request) {
            JsonDocument doc;

            if (updateFailed_) {
                doc["error"] = true;
                String reason;
                switch (lastError_) {
                    case OTAStatus::ERROR_INVALID_MAGIC:
                        reason = "Invalid firmware: wrong magic bytes. Not an ESP32 binary.";
                        break;
                    case OTAStatus::ERROR_TOO_LARGE:
                        reason = "Firmware too large. Maximum size is 1920 KB.";
                        break;
                    case OTAStatus::ERROR_CHECKSUM_MISMATCH:
                        reason = "Firmware checksum mismatch.";
                        break;
                    case OTAStatus::ERROR_CONCURRENT_UPDATE:
                        reason = "Another update is already in progress.";
                        break;
                    case OTAStatus::ERROR_WRITE_FAILED:
                        reason = "Failed to write firmware to flash.";
                        break;
                    case OTAStatus::ERROR_BEGIN_FAILED:
                        reason = "Failed to begin OTA update.";
                        break;
                    case OTAStatus::ERROR_FINISH_FAILED:
                        reason = "Failed to finalize OTA update.";
                        break;
                    default:
                        reason = "Unknown OTA error.";
                        break;
                }
                doc["message"] = reason;

                String response;
                serializeJson(doc, response);
                request->send(400, "application/json", response);

                // Reset state
                updateInProgress_ = false;
                updateFailed_ = false;
                lastError_ = OTAStatus::OK;
            } else {
                doc["success"] = true;
                doc["message"] = "Firmware updated successfully. Rebooting...";

                String response;
                serializeJson(doc, response);
                request->send(200, "application/json", response);

                // Schedule reboot after response is sent
                delay(500);
                reboot();
            }
        },
        // Upload handler — called for each chunk of the multipart upload
        [this](AsyncWebServerRequest* request, const String& filename,
               size_t index, uint8_t* data, size_t len, bool final) {
            OTAStatus status = handleUpload(data, len, index, index + len + (final ? 0 : 1));

            // On first chunk, if total size is available from content-length header
            if (index == 0 && status == OTAStatus::OK) {
                // Validation passed on first chunk, Update.begin() started
            }

            if (status != OTAStatus::OK) {
                updateFailed_ = true;
                lastError_ = status;
            }

            if (final && !updateFailed_) {
                if (!Update.end(true)) {
                    updateFailed_ = true;
                    lastError_ = OTAStatus::ERROR_FINISH_FAILED;
                }
                updateInProgress_ = false;
            }

            if (final && updateFailed_) {
                Update.abort();
                updateInProgress_ = false;
            }
        }
    );
}

OTAStatus OTAHandler::handleUpload(uint8_t* data, size_t len, size_t index, size_t total) {
    // First chunk — validate and begin update
    if (index == 0) {
        // Reject concurrent uploads
        if (updateInProgress_) {
            return OTAStatus::ERROR_CONCURRENT_UPDATE;
        }

        // Reset state
        updateFailed_ = false;
        lastError_ = OTAStatus::OK;

        // Validate binary header and size
        OTAStatus validation = validateOTABinary(data, len, total);
        if (validation != OTAStatus::OK) {
            return validation;
        }

        // Begin OTA update — write to inactive partition
        updateInProgress_ = true;
        if (!Update.begin(total, U_FLASH)) {
            updateInProgress_ = false;
            return OTAStatus::ERROR_BEGIN_FAILED;
        }
    }

    // Write chunk to flash
    if (updateInProgress_ && len > 0) {
        if (Update.write(data, len) != len) {
            Update.abort();
            updateInProgress_ = false;
            return OTAStatus::ERROR_WRITE_FAILED;
        }
    }

    return OTAStatus::OK;
}

bool OTAHandler::validateBinary(const uint8_t* header, size_t totalSize) {
    return validateOTABinary(header, 4, totalSize) == OTAStatus::OK;
}

void OTAHandler::reboot() {
    ESP.restart();
}

bool OTAHandler::isRolledBack() const {
    const esp_partition_t* boot = esp_ota_get_boot_partition();
    const esp_partition_t* running = esp_ota_get_running_partition();

    if (boot == nullptr || running == nullptr) {
        return false;
    }

    // If the boot partition differs from the running partition,
    // it indicates the system rolled back after a failed update
    return boot != running;
}

void OTAHandler::markBootSuccessful() {
    esp_ota_mark_app_valid_cancel_rollback();
}

#endif // NATIVE_BUILD
