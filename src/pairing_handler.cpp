#ifndef NATIVE_BUILD

#include "pairing_handler.h"
#include <Arduino.h>

// Define the static constexpr payload
constexpr uint8_t PairingHandler::PAIR_PAYLOAD[];

PairingHandler::PairingHandler(RadioController& radio, ConfigStore& config)
    : radio_(radio)
    , config_(config)
{
}

PairingResult PairingHandler::pair() {
    PairingResult result;
    result.success = false;
    result.attemptsUsed = 0;
    result.errorMessage = "";

    if (!radio_.isInitialized()) {
        result.errorMessage = "Radio not initialized";
        return result;
    }

    for (uint8_t attempt = 1; attempt <= MAX_ATTEMPTS; attempt++) {
        result.attemptsUsed = attempt;

        Serial.printf("Pairing attempt %u/%u...\n", attempt, MAX_ATTEMPTS);

        if (executeAttempt()) {
            result.success = true;
            result.errorMessage = "";
            Serial.println("Pairing successful!");
            return result;
        }

        // Wait between retries (skip delay after last attempt)
        if (attempt < MAX_ATTEMPTS) {
            delay(RETRY_DELAY_MS);
        }
    }

    result.errorMessage = "Pairing failed after " + String(MAX_ATTEMPTS) + " attempts";
    Serial.println(result.errorMessage);
    return result;
}

bool PairingHandler::isPaired() const {
    return config_.hasValidRFConfig();
}

bool PairingHandler::executeAttempt() {
    // Send the PAIR payload via the radio
    radio_.stopListening();
    TransmitResult txResult = radio_.transmit(PAIR_PAYLOAD, PAIR_PAYLOAD_LEN);

    if (!txResult.success) {
        // Transmission failed, but still try listening in case the fan responds
        // to the partial transmission (some protocols are broadcast-based)
    }

    // Switch to RX mode and listen for a pairing response
    radio_.startListening();

    uint32_t startMs = millis();

    while ((millis() - startMs) < ATTEMPT_TIMEOUT_MS) {
        if (radio_.available()) {
            PacketCapture capture = radio_.read();

            if (capture.length > 0) {
                // Received a response — try to process it
                radio_.stopListening();
                return processPairingResponse(capture);
            }
        }

        // Small yield to avoid starving the watchdog
        delay(1);
    }

    // Timed out waiting for response
    radio_.stopListening();
    return false;
}

bool PairingHandler::processPairingResponse(const PacketCapture& capture) {
    // Placeholder pairing response parsing.
    // The actual protocol will be updated once reverse engineering is complete.
    //
    // Expected response format (placeholder):
    //   Byte 0: 0xAA (sync marker)
    //   Byte 1: 0x55 (sync marker)
    //   Byte 2: 0x02 (pairing response indicator)
    //   Byte 3: channel number (0-125)
    //   Bytes 4-8: 5-byte address
    //
    // Minimum valid response: 9 bytes

    if (capture.length < 9) {
        return false;
    }

    // Verify sync markers and response type
    if (capture.payload[0] != 0xAA || capture.payload[1] != 0x55) {
        return false;
    }

    if (capture.payload[2] != 0x02) {
        return false;  // Not a pairing response
    }

    // Extract channel and address from response
    uint8_t pairedChannel = capture.payload[3];
    if (pairedChannel > 125) {
        return false;  // Invalid channel
    }

    uint8_t pairedAddress[5];
    for (uint8_t i = 0; i < 5; i++) {
        pairedAddress[i] = capture.payload[4 + i];
    }

    // Build RF config with paired parameters
    RFConfig rfConfig;
    rfConfig.channel = pairedChannel;
    memcpy(rfConfig.address, pairedAddress, 5);
    rfConfig.addressLen = 5;
    // Preserve current data rate, CRC, and payload size defaults
    rfConfig.dataRate = 1;      // 1 Mbps (default)
    rfConfig.crcMode = 2;       // 16-bit CRC (default)
    rfConfig.payloadSize = 32;  // Full payload (default)

    // Persist to NVS — overwrites any previous pairing (supports re-pairing)
    if (!config_.saveRFConfig(rfConfig)) {
        return false;
    }

    // Apply the new config to the radio immediately
    radio_.setChannel(rfConfig.channel);
    radio_.setAddress(rfConfig.address, rfConfig.addressLen);

    Serial.printf("Paired on channel %u, address: %02X:%02X:%02X:%02X:%02X\n",
                  rfConfig.channel,
                  rfConfig.address[0], rfConfig.address[1], rfConfig.address[2],
                  rfConfig.address[3], rfConfig.address[4]);

    return true;
}

#endif // NATIVE_BUILD
