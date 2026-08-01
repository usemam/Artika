#pragma once

#include "models.h"

// ============================================================
// Standalone utility functions (testable natively, no hardware)
// ============================================================

/**
 * Sort an array of ChannelInfo entries so that active channels
 * appear first, ordered by peakRSSI descending. Inactive channels
 * follow in their original order.
 */
void sortChannelsBySignalStrength(ChannelInfo* channels, uint8_t count);

/**
 * Format a ScanResult into serial-friendly text lines.
 * Returns a String with the full output (one line per active channel,
 * or a "no activity" message with total scan duration).
 */
String formatScanResult(const ScanResult& result);

/**
 * Format a PacketCapture into the serial output line format:
 * timestamp|channel|rssi|crc_flag|hex_payload
 * e.g., "123456789|76|-64|0|E7E7E7E7E7AABB"
 */
String formatPacketCapture(const PacketCapture& pkt);

// ============================================================
// SnifferEngine class — ESP32 only
// ============================================================
#ifndef NATIVE_BUILD

#include "radio_controller.h"

class SnifferEngine {
public:
    explicit SnifferEngine(RadioController& radio);

    // Channel scanning (Requirement 1)
    ScanResult scanAllChannels(uint16_t dwellMs = 500);

    // Full sweep: scan ALL 126 channels at all 3 data rates (250k, 1M, 2M)
    // Dwell time per channel is shorter (100ms) to keep total time reasonable (~38s per rate)
    // Prints results for each data rate as it goes
    void scanFull(uint16_t dwellMs = 100);

    // Packet capture (Requirement 2)
    void startCapture(uint8_t channel, uint8_t dataRate = 1, uint8_t crcMode = 2);
    void stopCapture();
    void pollCapture();  // Call from main loop to check for available packets
    size_t getCapturedCount() const;
    PacketCapture getPacket(size_t index) const;

    // Packet replay (Requirement 3) — stub, implemented in task 5.3
    ReplayResult replay(size_t packetIndex, uint8_t count = 1, uint16_t delayMs = 50);
    ReplayResult replayRaw(const uint8_t* payload, uint8_t len,
                           uint8_t count = 1, uint16_t delayMs = 50);

private:
    RadioController& radio_;
    bool capturing_ = false;
    uint8_t captureChannel_ = 0;

    static constexpr size_t MAX_PACKETS = 256;
    PacketCapture buffer_[MAX_PACKETS];
    size_t head_ = 0;
    size_t count_ = 0;
    uint32_t overflowCount_ = 0;

    // Channel list: nRF24 channels corresponding to 2405-2475 MHz at 5 MHz spacing
    // Channel number = frequency - 2400, so 5, 10, 15, ..., 75
    static constexpr uint8_t SCAN_CHANNELS = 15;
    static constexpr uint8_t CHANNEL_LIST[SCAN_CHANNELS] = {
        5, 10, 15, 20, 25, 30, 35, 40, 45, 50, 55, 60, 65, 70, 75
    };
};

#endif // NATIVE_BUILD
