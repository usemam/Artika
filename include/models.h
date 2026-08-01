#pragma once

#include <stdint.h>
#include <stdbool.h>

#ifdef NATIVE_BUILD
    #include <string>
    using String = std::string;
#else
    #include <Arduino.h>
#endif

// Command source enumeration
enum class CommandSource : uint8_t {
    MQTT,
    REST,
    WEB_UI,
    SERIAL_CONSOLE
};

// Fan command types
enum class CommandType : uint8_t {
    FAN_ON,
    FAN_OFF,
    SPEED,
    REVERSE,
    LIGHT_ON,
    LIGHT_OFF,
    BRIGHTNESS,
    TIMER,
    PAIR
};

// Structured fan command
struct FanCommand {
    CommandType type;
    uint8_t parameter;  // speed 1-6, brightness 1-6, timer minutes
};

// Device state
struct DeviceState {
    bool fanOn = false;
    uint8_t fanSpeed = 0;       // 1-6
    bool fanForward = true;     // true = downdraft
    bool lightOn = false;
    uint8_t brightness = 0;     // 1-6
    uint16_t timerMinutes = 0;  // 0 = no timer
    bool radioAvailable = false;
    uint32_t lastCommandMs = 0;
};

// RF configuration
struct RFConfig {
    uint8_t channel = 0;           // 0-125
    uint8_t address[5] = {0};     // Pipe address
    uint8_t addressLen = 5;        // 3-5 bytes
    uint8_t dataRate = 1;          // 0=250K, 1=1M, 2=2M
    uint8_t crcMode = 2;           // 0=OFF, 1=8-bit, 2=16-bit
    uint8_t payloadSize = 32;      // 1-32 bytes

    bool isValid() const {
        return channel <= 125 &&
               addressLen >= 3 && addressLen <= 5 &&
               dataRate <= 2 &&
               crcMode <= 2 &&
               payloadSize >= 1 && payloadSize <= 32;
    }
};

// WiFi configuration
struct WiFiConfig {
    char ssid[33] = {0};
    char password[65] = {0};
};

// MQTT configuration
struct MQTTConfig {
    char host[65] = {0};
    uint16_t port = 1883;
    char username[33] = {0};
    char password[65] = {0};
    char clientId[33] = {0};
};

// Packet capture entry
struct PacketCapture {
    uint8_t payload[32];
    uint8_t length;
    uint8_t channel;
    int8_t rssi;
    uint32_t timestampUs;
    bool crcError;
};

// Channel scan result entry
struct ChannelInfo {
    uint8_t channel;       // 0-125
    uint16_t frequencyMHz; // 2400 + channel
    int8_t peakRSSI;
    bool activityDetected;
};

// Full scan result
struct ScanResult {
    ChannelInfo channels[15];  // 15 channels at 5 MHz spacing
    uint8_t activeCount;
    uint32_t durationMs;
};

// Command execution result
struct CommandResult {
    bool success;
    String errorMessage;
    DeviceState newState;
};

// Transmission result
struct TransmitResult {
    bool success;
    uint8_t retriesUsed;
    String errorReason;  // "ok", "no_ack", "spi_error", "not_initialized"
};

// Parse result
struct ParseResult {
    bool success;
    FanCommand command;
    String errorMessage;
};

// Format result
struct FormatResult {
    bool success;
    uint8_t payload[32];
    uint8_t length;
    String errorMessage;
};

// Replay result
struct ReplayResult {
    bool success;
    uint8_t packetsSent;
    uint8_t packetsFailed;
    String errorReason;
};
