#pragma once

#ifndef NATIVE_BUILD

#include <stdint.h>
#include <Arduino.h>
#include "radio_controller.h"
#include "config_store.h"

/**
 * PairingResult — Outcome of a pairing attempt sequence.
 */
struct PairingResult {
    bool success;
    uint8_t attemptsUsed;
    String errorMessage;
};

/**
 * PairingHandler — Manages the RF pairing sequence with the fan receiver.
 *
 * Pairing can be triggered via Serial, REST API, MQTT, or Web UI.
 * The handler sends a PAIR command payload via the radio and listens
 * for a response containing address/channel information.
 *
 * On success: persists paired address and channel to NVS via ConfigStore.
 * On failure: reports failure with attempt count.
 * Re-pairing: overwrites previous address/channel on success without factory reset.
 *
 * Timeout per attempt: 30 seconds
 * Max attempts: 3
 * Retry delay: 2 seconds between attempts
 *
 * Requirements: 13.1, 13.2, 13.3, 13.4, 13.5
 */
class PairingHandler {
public:
    PairingHandler(RadioController& radio, ConfigStore& config);

    /**
     * Initiate pairing — blocks for up to 30s per attempt, 3 attempts max.
     * Returns result indicating success/failure with attempt count.
     */
    PairingResult pair();

    /**
     * Check if the device is currently paired (valid RF config in NVS).
     */
    bool isPaired() const;

private:
    RadioController& radio_;
    ConfigStore& config_;

    static constexpr uint32_t ATTEMPT_TIMEOUT_MS = 30000;
    static constexpr uint8_t MAX_ATTEMPTS = 3;
    static constexpr uint32_t RETRY_DELAY_MS = 2000;

    // Placeholder PAIR command payload (will be updated after protocol RE)
    static constexpr uint8_t PAIR_PAYLOAD_LEN = 4;
    static constexpr uint8_t PAIR_PAYLOAD[PAIR_PAYLOAD_LEN] = {0xAA, 0x55, 0x01, 0x00};

    /**
     * Execute a single pairing attempt.
     * Sends the PAIR payload, then listens for a response within ATTEMPT_TIMEOUT_MS.
     * @return true if a valid response was received and config saved.
     */
    bool executeAttempt();

    /**
     * Parse a received pairing response and persist config.
     * Placeholder: extracts address and channel from the response packet.
     * @param capture The received packet.
     * @return true if parsing and NVS save succeeded.
     */
    bool processPairingResponse(const PacketCapture& capture);
};

#endif // NATIVE_BUILD
