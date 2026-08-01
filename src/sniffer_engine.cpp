#include "sniffer_engine.h"

// ============================================================
// Standalone utility functions — always compiled (native + ESP32)
// ============================================================

void sortChannelsBySignalStrength(ChannelInfo* channels, uint8_t count) {
    if (!channels || count <= 1) return;

    // Simple insertion sort — only 15 elements max, no need for anything fancier.
    // Sort active channels by peakRSSI descending; inactive channels sink to the end.
    for (uint8_t i = 1; i < count; i++) {
        ChannelInfo key = channels[i];
        int8_t j = static_cast<int8_t>(i) - 1;

        while (j >= 0) {
            bool keyBetter = false;

            if (key.activityDetected && !channels[j].activityDetected) {
                // Active channels always come before inactive
                keyBetter = true;
            } else if (key.activityDetected && channels[j].activityDetected) {
                // Both active: higher RSSI wins
                keyBetter = (key.peakRSSI > channels[j].peakRSSI);
            }
            // If both inactive, maintain original order (stable sort behavior)

            if (keyBetter) {
                channels[j + 1] = channels[j];
                j--;
            } else {
                break;
            }
        }
        channels[j + 1] = key;
    }
}

String formatPacketCapture(const PacketCapture& pkt) {
    String output;

    // timestamp
#ifdef NATIVE_BUILD
    output += std::to_string(pkt.timestampUs);
#else
    output += String(pkt.timestampUs);
#endif
    output += "|";

    // channel
#ifdef NATIVE_BUILD
    output += std::to_string(pkt.channel);
#else
    output += String(pkt.channel);
#endif
    output += "|";

    // rssi
#ifdef NATIVE_BUILD
    output += std::to_string(static_cast<int>(pkt.rssi));
#else
    output += String(pkt.rssi);
#endif
    output += "|";

    // crc error flag (0 or 1)
#ifdef NATIVE_BUILD
    output += std::to_string(pkt.crcError ? 1 : 0);
#else
    output += String(pkt.crcError ? 1 : 0);
#endif
    output += "|";

    // hex payload
    for (uint8_t i = 0; i < pkt.length; i++) {
        uint8_t hi = (pkt.payload[i] >> 4) & 0x0F;
        uint8_t lo = pkt.payload[i] & 0x0F;
        char hexByte[3];
        hexByte[0] = (hi < 10) ? ('0' + hi) : ('A' + hi - 10);
        hexByte[1] = (lo < 10) ? ('0' + lo) : ('A' + lo - 10);
        hexByte[2] = '\0';
        output += hexByte;
    }

    return output;
}

String formatScanResult(const ScanResult& result) {
    String output;

    // Count active channels
    uint8_t activeCount = 0;
    for (uint8_t i = 0; i < 15; i++) {
        if (result.channels[i].activityDetected) {
            activeCount++;
        }
    }

    if (activeCount == 0) {
        output = "No RF activity detected. Scan duration: ";
#ifdef NATIVE_BUILD
        output += std::to_string(result.durationMs);
#else
        output += String(result.durationMs);
#endif
        output += "ms";
        return output;
    }

    output = "Channel scan results (" ;
#ifdef NATIVE_BUILD
    output += std::to_string(activeCount);
#else
    output += String(activeCount);
#endif
    output += " active, ";
#ifdef NATIVE_BUILD
    output += std::to_string(result.durationMs);
#else
    output += String(result.durationMs);
#endif
    output += "ms):\n";

    for (uint8_t i = 0; i < 15; i++) {
        if (!result.channels[i].activityDetected) continue;

        output += "  CH ";
#ifdef NATIVE_BUILD
        output += std::to_string(result.channels[i].channel);
#else
        output += String(result.channels[i].channel);
#endif
        output += " | ";
#ifdef NATIVE_BUILD
        output += std::to_string(result.channels[i].frequencyMHz);
#else
        output += String(result.channels[i].frequencyMHz);
#endif
        output += " MHz | Signal: ";

        // Simple signal strength indicator using bars
        // RPD threshold is -64 dBm; peakRSSI of -64 means signal detected
        int8_t rssi = result.channels[i].peakRSSI;
        if (rssi >= -50) {
            output += "==== (strong)";
        } else if (rssi >= -60) {
            output += "=== (good)";
        } else if (rssi >= -64) {
            output += "== (detected)";
        } else {
            output += "= (weak)";
        }

        output += " [";
#ifdef NATIVE_BUILD
        output += std::to_string(static_cast<int>(rssi));
#else
        output += String(rssi);
#endif
        output += " dBm]\n";
    }

    return output;
}

// ============================================================
// SnifferEngine — ESP32 hardware implementation
// ============================================================
#ifndef NATIVE_BUILD

#include <Arduino.h>

// Define the static channel list
constexpr uint8_t SnifferEngine::CHANNEL_LIST[SCAN_CHANNELS];

SnifferEngine::SnifferEngine(RadioController& radio)
    : radio_(radio)
    , capturing_(false)
    , captureChannel_(0)
    , head_(0)
    , count_(0)
    , overflowCount_(0)
{
    memset(buffer_, 0, sizeof(buffer_));
}

ScanResult SnifferEngine::scanAllChannels(uint16_t dwellMs) {
    ScanResult result = {};
    result.activeCount = 0;
    result.durationMs = 0;

    // For CC1101: scan common 433 MHz sub-frequencies
    // The Artika remote likely operates at exactly 433.92 MHz
    if (dwellMs < 500) dwellMs = 500;

    // Frequencies to check (in MHz * 100 for integer math)
    // Focus on common OOK remote frequencies
    static const float FREQ_LIST[] = {
        300.00, 303.88, 310.00, 315.00, 318.00,
        390.00, 418.00, 433.42, 433.92, 434.42,
        868.00, 868.30, 868.35, 915.00, 916.00
    };
    static const uint8_t NUM_FREQS = sizeof(FREQ_LIST) / sizeof(FREQ_LIST[0]);

    uint32_t scanStart = millis();

    Serial.println(F("[Scan] Scanning common RF frequencies..."));

    for (uint8_t i = 0; i < NUM_FREQS && i < 15; i++) {
        result.channels[i].channel = i;
        result.channels[i].frequencyMHz = (uint16_t)FREQ_LIST[i];
        result.channels[i].peakRSSI = -100;
        result.channels[i].activityDetected = false;

        radio_.setFrequency(FREQ_LIST[i]);
        radio_.startListening();

        // Dwell and check for signal via RSSI
        uint32_t dwellStart = millis();
        int8_t maxRssi = -128;
        while ((millis() - dwellStart) < dwellMs) {
            int8_t rssi = radio_.getRSSI();
            if (rssi > maxRssi) maxRssi = rssi;
            if (rssi > -70) {
                result.channels[i].activityDetected = true;
            }
            // Also check if RCSwitch decoded anything
            if (radio_.available()) {
                result.channels[i].activityDetected = true;
                radio_.read();  // consume it
            }
            delay(1);
        }

        radio_.stopListening();

        result.channels[i].peakRSSI = maxRssi;
        if (result.channels[i].activityDetected) {
            result.activeCount++;
            Serial.printf("  FOUND: %.2f MHz (RSSI: %d dBm)\n", FREQ_LIST[i], maxRssi);
        }
    }

    result.durationMs = millis() - scanStart;

    // Sort results by signal strength descending
    sortChannelsBySignalStrength(result.channels, NUM_FREQS < 15 ? NUM_FREQS : 15);

    if (result.activeCount == 0) {
        Serial.printf("No RF activity detected. Scan duration: %lums\n", result.durationMs);
        Serial.println(F("Tip: Press remote buttons continuously during scan!"));
    }

    // Restore default frequency
    radio_.setFrequency(433.92);

    return result;
}

// ============================================================
// Full sweep: listen on 433.92 MHz for OOK codes
// ============================================================

void SnifferEngine::scanFull(uint16_t dwellMs) {
    if (dwellMs < 100) dwellMs = 100;

    Serial.println(F(""));
    Serial.println(F("╔══════════════════════════════════════════╗"));
    Serial.println(F("║     ARTIKA REMOTE SIGNAL CAPTURE        ║"));
    Serial.println(F("╚══════════════════════════════════════════╝"));
    Serial.println(F(""));
    Serial.println(F("  Frequency: 433.92 MHz (ASK/OOK)"));
    Serial.println(F("  Duration:  30 seconds"));
    Serial.println(F(""));
    Serial.println(F("  ► Press buttons on the Artika remote NOW!"));
    Serial.println(F("  ► Each button press should show a code below."));
    Serial.println(F("  ► Type 'stop' to end early."));
    Serial.println(F(""));
    Serial.println(F("  Waiting for signals..."));
    Serial.println(F("  ─────────────────────────────────────────"));

    radio_.setFrequency(433.92);
    radio_.startListening();

    uint32_t startMs = millis();
    uint32_t duration = 30000;
    uint8_t packetsFound = 0;
    uint32_t lastStatusMs = 0;

    while ((millis() - startMs) < duration) {
        if (radio_.available()) {
            PacketCapture pkt = radio_.read();

            if (pkt.length > 0) {
                packetsFound++;

                // Convert payload back to code for display
                unsigned long code = 0;
                for (uint8_t i = 0; i < pkt.length && i < 4; i++) {
                    code = (code << 8) | pkt.payload[i];
                }

                Serial.printf("  ✓ [%d] Code: %lu | Hex: 0x%06lX | %d bits | Protocol: %d\n",
                              packetsFound, code, code, pkt.length * 8, pkt.channel);

                // Store in buffer
                if (count_ < MAX_PACKETS) {
                    buffer_[head_] = pkt;
                    head_++;
                    count_++;
                } else {
                    overflowCount_++;
                    buffer_[head_ % MAX_PACKETS] = pkt;
                    head_ = (head_ + 1) % MAX_PACKETS;
                }
            }
        }

        // Show countdown every 5 seconds
        uint32_t elapsed = millis() - startMs;
        if ((elapsed - lastStatusMs) >= 5000) {
            lastStatusMs = elapsed;
            uint8_t remaining = (duration - elapsed) / 1000;
            if (packetsFound == 0) {
                Serial.printf("  ... %ds remaining (no signals yet)\n", remaining);
            }
        }

        if (Serial.available()) {
            char c = Serial.peek();
            if (c == 's' || c == 'S') {
                while (Serial.available()) Serial.read();
                break;
            }
        }

        delay(1);
    }

    radio_.stopListening();

    Serial.println(F("  ─────────────────────────────────────────"));
    Serial.println(F(""));

    if (packetsFound == 0) {
        Serial.println(F("  ✗ No codes captured."));
        Serial.println(F(""));
        Serial.println(F("  Troubleshooting:"));
        Serial.println(F("  • Make sure the remote battery is good"));
        Serial.println(F("  • Press buttons close to the CC1101 antenna"));
        Serial.println(F("  • Try holding buttons for 1-2 seconds each"));
        Serial.println(F("  • The remote must be in range (< 5 meters)"));
    } else {
        Serial.println(F("  ✓ Capture complete!"));
        Serial.printf("    Found %d codes.\n", packetsFound);
        Serial.println(F(""));
        Serial.println(F("  Next steps:"));
        Serial.println(F("  • Type 'replay 0' to test if code #1 controls the fan"));
        Serial.println(F("  • Type 'replay 1' to test code #2, etc."));
        Serial.println(F("  • Press each remote button separately to identify them"));
    }
    Serial.println(F(""));
}

// ============================================================
// Packet capture implementation (Requirement 2)
// ============================================================

void SnifferEngine::startCapture(uint8_t channel, uint8_t dataRate, uint8_t crcMode) {
    // Stop any existing capture first
    if (capturing_) {
        stopCapture();
    }

    // Configure radio for reception on the specified channel
    radio_.setChannel(channel);
    radio_.setDataRate(dataRate);
    radio_.setCRCMode(crcMode);

    // Store capture channel for packet metadata
    captureChannel_ = channel;

    // Reset buffer state
    head_ = 0;
    count_ = 0;
    overflowCount_ = 0;
    memset(buffer_, 0, sizeof(buffer_));

    // Start listening for packets
    radio_.startListening();
    capturing_ = true;

    Serial.print("Capture started on channel ");
    Serial.print(channel);
    Serial.print(" (");
    Serial.print(2400 + channel);
    Serial.println(" MHz)");
}

void SnifferEngine::stopCapture() {
    if (capturing_) {
        radio_.stopListening();
        capturing_ = false;

        Serial.print("Capture stopped. ");
        Serial.print(count_);
        Serial.print(" packets captured, ");
        Serial.print(overflowCount_);
        Serial.println(" overflows.");
    }
}

void SnifferEngine::pollCapture() {
    if (!capturing_) return;

    while (radio_.available()) {
        // Read packet from radio
        PacketCapture pkt = radio_.read();

        // Supplement with metadata
        pkt.timestampUs = micros();
        pkt.channel = captureChannel_;
        // RSSI: nRF24L01 only provides RPD (binary -64 dBm threshold)
        // radio_.read() may set rssi, but if not, use RPD
        if (pkt.rssi == 0) {
            pkt.rssi = radio_.testRPD() ? -64 : -100;
        }

        // Store in circular buffer
        if (count_ < MAX_PACKETS) {
            // Buffer not full yet — append at head_
            buffer_[head_] = pkt;
            head_++;
            count_++;
        } else {
            // Buffer full — overwrite oldest (head_ points to oldest)
            overflowCount_++;
            Serial.print("WARNING: Buffer overflow (");
            Serial.print(overflowCount_);
            Serial.println(" packets discarded)");

            buffer_[head_] = pkt;
            head_ = (head_ + 1) % MAX_PACKETS;
        }

        // Output packet over serial
        String line = formatPacketCapture(pkt);
        Serial.println(line);
    }
}

size_t SnifferEngine::getCapturedCount() const {
    return count_;
}

PacketCapture SnifferEngine::getPacket(size_t index) const {
    PacketCapture empty = {};
    if (index >= count_) return empty;

    // Circular buffer: compute actual index
    if (count_ < MAX_PACKETS) {
        return buffer_[index];
    }
    size_t actualIndex = (head_ + index) % MAX_PACKETS;
    return buffer_[actualIndex];
}

// ============================================================
// Packet replay — transmit captured packets via CC1101
// ============================================================

ReplayResult SnifferEngine::replay(size_t packetIndex, uint8_t count, uint16_t delayMs) {
    ReplayResult result = {};
    result.success = false;
    result.packetsSent = 0;
    result.packetsFailed = 0;

    // Validate index
    if (count_ == 0) {
        result.errorReason = "no_packet_selected";
        return result;
    }
    if (packetIndex >= count_) {
        result.errorReason = "no_packet_selected";
        return result;
    }

    // Get the packet from buffer
    PacketCapture pkt = getPacket(packetIndex);
    if (pkt.length == 0) {
        result.errorReason = "no_packet_selected";
        return result;
    }

    // Clamp parameters
    if (count < 1) count = 1;
    if (delayMs < 1) delayMs = 1;
    if (delayMs > 5000) delayMs = 5000;

    // Transmit
    if (count == 1) {
        TransmitResult tx = radio_.transmit(pkt.payload, pkt.length);
        if (tx.success) {
            result.success = true;
            result.packetsSent = 1;
            result.errorReason = "ok";
        } else {
            result.packetsFailed = 1;
            result.errorReason = tx.errorReason;
        }
    } else {
        TransmitResult tx = radio_.transmitBurst(pkt.payload, pkt.length, count, delayMs);
        if (tx.success) {
            result.success = true;
            result.packetsSent = count;
            result.errorReason = "ok";
        } else {
            result.packetsFailed = count;
            result.errorReason = tx.errorReason;
        }
    }

    return result;
}

ReplayResult SnifferEngine::replayRaw(const uint8_t* payload, uint8_t len,
                                       uint8_t count, uint16_t delayMs) {
    ReplayResult result = {};
    result.success = false;
    result.packetsSent = 0;
    result.packetsFailed = 0;

    if (!payload || len == 0 || len > 32) {
        result.errorReason = "no_packet_selected";
        return result;
    }

    if (count < 1) count = 1;
    if (delayMs < 1) delayMs = 1;
    if (delayMs > 5000) delayMs = 5000;

    if (count == 1) {
        TransmitResult tx = radio_.transmit(payload, len);
        if (tx.success) {
            result.success = true;
            result.packetsSent = 1;
            result.errorReason = "ok";
        } else {
            result.packetsFailed = 1;
            result.errorReason = tx.errorReason;
        }
    } else {
        TransmitResult tx = radio_.transmitBurst(payload, len, count, delayMs);
        if (tx.success) {
            result.success = true;
            result.packetsSent = count;
            result.errorReason = "ok";
        } else {
            result.packetsFailed = count;
            result.errorReason = tx.errorReason;
        }
    }

    return result;
}

#endif // NATIVE_BUILD
