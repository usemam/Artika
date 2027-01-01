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

// The web server doesn't give the size of an uploaded file before all of it has arrived,
// so Update is started with an unknown size and the limit is checked along the way.
//
// Every upload keeps its own OTAStatus in request->_tempObject, which the web server
// frees. Without one, the request had no file in it.

// The reply is sent only after the request handler returns, so the reboot has to wait.
static constexpr uint32_t REBOOT_DELAY_MS = 1500;

static const char* errorMessage(OTAStatus status) {
    switch (status) {
        case OTAStatus::ERROR_INVALID_MAGIC:
            return "Invalid firmware: wrong magic bytes. Not an ESP32 binary.";
        case OTAStatus::ERROR_TOO_LARGE:
            return "Firmware too large. Maximum size is 1920 KB.";
        case OTAStatus::ERROR_CHECKSUM_MISMATCH:
            return "Firmware checksum mismatch.";
        case OTAStatus::ERROR_CONCURRENT_UPDATE:
            return "Another update is already in progress.";
        case OTAStatus::ERROR_WRITE_FAILED:
            return "Failed to write firmware to flash.";
        case OTAStatus::ERROR_BEGIN_FAILED:
            return "Failed to begin OTA update.";
        case OTAStatus::ERROR_FINISH_FAILED:
            return "Firmware file is incomplete or damaged.";
        default:
            return "Unknown OTA error.";
    }
}

void OTAHandler::begin(AsyncWebServer& server) {
    // POST /api/ota — firmware upload via multipart/form-data
    server.on("/api/ota", HTTP_POST,
        // Request handler — called after upload completes
        [](AsyncWebServerRequest* request) {
            const OTAStatus* status = static_cast<OTAStatus*>(request->_tempObject);
            bool ok = status != nullptr && *status == OTAStatus::OK;

            JsonDocument doc;
            if (ok) {
                doc["success"] = true;
                doc["message"] = "Firmware updated successfully. Rebooting...";
            } else {
                doc["error"] = true;
                doc["message"] = status == nullptr ? "No firmware file in the request."
                                                   : errorMessage(*status);
            }

            String response;
            serializeJson(doc, response);
            request->send(ok ? 200 : 400, "application/json", response);
        },
        // Upload handler — called for each chunk of the multipart upload
        [this](AsyncWebServerRequest* request, const String& filename,
               size_t index, uint8_t* data, size_t len, bool final) {
            OTAStatus* status = static_cast<OTAStatus*>(request->_tempObject);
            if (status == nullptr) {
                status = static_cast<OTAStatus*>(malloc(sizeof(OTAStatus)));
                if (status == nullptr) return;
                request->_tempObject = status;
                *status = OTAStatus::OK;
            }

            // Keep the first error and ignore the rest of a failed upload
            if (*status != OTAStatus::OK) return;

            *status = handleUpload(request, data, len, index, final);
            if (*status != OTAStatus::OK) {
                Serial.printf("[OTA] Failed at byte %u: %s (%s)\n", (unsigned)index,
                              errorMessage(*status), Update.errorString());
                cancel(request);
            }
        }
    );
}

OTAStatus OTAHandler::handleUpload(AsyncWebServerRequest* request, uint8_t* data, size_t len,
                                   size_t index, bool final) {
    if (index == 0 && uploader_ != request) {
        if (uploader_ != nullptr || rebootPending_) {
            return OTAStatus::ERROR_CONCURRENT_UPDATE;
        }

        OTAStatus validation = validateOTABinary(data, len, len);
        if (validation != OTAStatus::OK) {
            return validation;
        }

        // Write to the inactive partition
        if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) {
            return OTAStatus::ERROR_BEGIN_FAILED;
        }
        uploader_ = request;
        // If the connection drops, let the next upload start
        request->onDisconnect([this, request]() { cancel(request); });
        Serial.println(F("[OTA] Receiving firmware..."));
    }

    // A second file in the same request, after the first one finished
    if (uploader_ != request) {
        return OTAStatus::ERROR_CONCURRENT_UPDATE;
    }

    if (index + len > OTA_MAX_FIRMWARE_SIZE) {
        return OTAStatus::ERROR_TOO_LARGE;
    }
    if (len > 0 && Update.write(data, len) != len) {
        return OTAStatus::ERROR_WRITE_FAILED;
    }

    if (final) {
        // Also checks the image's SHA-256, then selects it for the next boot
        if (!Update.end(true)) {
            return OTAStatus::ERROR_FINISH_FAILED;
        }
        uploader_ = nullptr;
        rebootRequestedMs_ = millis();
        rebootPending_ = true;
        Serial.printf("[OTA] Received %u bytes, rebooting\n", (unsigned)(index + len));
    }

    return OTAStatus::OK;
}

void OTAHandler::cancel(AsyncWebServerRequest* request) {
    if (uploader_ != request) return;
    Update.abort();
    uploader_ = nullptr;
}

void OTAHandler::loop() {
    if (rebootPending_ && millis() - rebootRequestedMs_ >= REBOOT_DELAY_MS) {
        reboot();
    }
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
