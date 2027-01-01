#pragma once

#ifndef NATIVE_BUILD

#include <stdint.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "models.h"
#include "remote_frame.h"

/**
 * RadioController — Wraps the CC1101 transceiver for 433 MHz OOK communication.
 *
 * Uses SmartRC-CC1101-Driver-Lib for CC1101 register configuration and
 * RCSwitch for OOK encoding/decoding (common for ceiling fan remotes).
 *
 * SPI Wiring (ESP32 VSPI):
 *   MOSI  → GPIO 23
 *   MISO  → GPIO 19
 *   SCK   → GPIO 18
 *   CSN   → GPIO 27
 *   GDO0  → GPIO 4  (TX/RX data pin)
 *   GDO2  → not connected
 */
class RadioController {
public:
    RadioController();
    ~RadioController();

    // Initialization
    bool begin(uint8_t gdo0Pin = 4, uint8_t csnPin = 5);
    bool isInitialized() const;

    // Configuration
    void setFrequency(float mhz);               // e.g., 433.92
    void setModulation(uint8_t mod);             // 0=2-FSK, 1=GFSK, 2=ASK/OOK, 3=4-FSK, 4=MSK
    void setBandwidth(float bw);                 // RX filter bandwidth in kHz
    void setDataRate(uint8_t rate);              // kept for interface compat (ignored for OOK)
    void setChannel(uint8_t channel);            // CC1101 channel number
    void setAddress(const uint8_t* addr, uint8_t len); // kept for interface compat
    void setCRCMode(uint8_t crc);                // kept for interface compat
    void setPayloadSize(uint8_t size);           // kept for interface compat
    void setAutoRetry(uint8_t delay, uint8_t count); // kept for interface compat

    // Transmission — OOK using RCSwitch protocol
    TransmitResult transmit(const uint8_t* payload, uint8_t len);
    TransmitResult transmitBurst(const uint8_t* payload, uint8_t len,
                                  uint8_t count, uint16_t delayMs);

    // Transmit a raw code (for RCSwitch-style remotes)
    TransmitResult transmitCode(unsigned long code, uint8_t bitLength = 24,
                                 uint8_t protocol = 1, uint8_t repeats = 10);

    // Reception (sniffer mode)
    void startListening();
    void stopListening();
    bool available();
    PacketCapture read();

    // Get the last received RCSwitch code
    unsigned long getReceivedCode() const;
    uint8_t getReceivedBitLength() const;
    uint8_t getReceivedProtocol() const;

    // Diagnostics
    bool testRPD();          // RSSI above threshold
    int8_t getRSSI() const;  // Current RSSI in dBm
    uint8_t getChannel() const;

    // Raw pulse capture (bypasses RCSwitch for unknown protocols)
    void startRawCapture();
    void stopRawCapture();
    uint16_t getRawPulseCount() const;
    uint16_t getRawPulse(uint16_t index) const;  // 0 = oldest
    RemoteFrame findRawFrame() const;  // Looks for a remote's code; also works during capture
    void resetRawCapture();
    bool isRawCapturing() const;

    // Copies pulses that arrived since the last call, oldest first. Independent of
    // resetRawCapture(). `lost` is set if some were overwritten before being read.
    uint16_t takeNewPulses(uint32_t* out, uint16_t max, bool& lost);

    // Held while changing between RX and TX: commands can come from the main loop
    // and from the network task.
    class Lock {
    public:
        explicit Lock(RadioController& radio) : mutex_(radio.mutex_) { xSemaphoreTakeRecursive(mutex_, portMAX_DELAY); }
        ~Lock() { xSemaphoreGiveRecursive(mutex_); }
        Lock(const Lock&) = delete;
        Lock& operator=(const Lock&) = delete;
    private:
        SemaphoreHandle_t mutex_;
    };

private:
    bool initialized_;
    uint8_t gdo0Pin_;
    uint8_t currentChannel_;
    float frequency_;
    bool listening_;
    SemaphoreHandle_t mutex_;

    // Verify the CC1101 module responds over SPI
    bool verifySPI();
};

#endif // NATIVE_BUILD
