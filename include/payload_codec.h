#pragma once

#include "models.h"
#include <stdint.h>

// Maximum number of command types supported in the payload map
static constexpr uint8_t MAX_COMMAND_TYPES = 9;

// Payload map entry: maps a CommandType to a specific byte identifier
struct PayloadMapEntry {
    CommandType type;
    uint8_t byteId;    // The byte value that identifies this command type in the payload
};

// PayloadMap holds the mapping from CommandType to byte identifiers.
// Default uses a placeholder encoding discovered during reverse engineering.
struct PayloadMap {
    PayloadMapEntry entries[MAX_COMMAND_TYPES];
    uint8_t count = 0;

    // Look up the byte ID for a given command type. Returns true if found.
    bool getByteForType(CommandType type, uint8_t& outByte) const {
        for (uint8_t i = 0; i < count; i++) {
            if (entries[i].type == type) {
                outByte = entries[i].byteId;
                return true;
            }
        }
        return false;
    }

    // Look up the command type for a given byte. Returns true if found.
    bool getTypeForByte(uint8_t byte, CommandType& outType) const {
        for (uint8_t i = 0; i < count; i++) {
            if (entries[i].byteId == byte) {
                outType = entries[i].type;
                return true;
            }
        }
        return false;
    }
};

// Creates the default placeholder payload map.
// Placeholder scheme:
//   0x01=FAN_ON, 0x02=FAN_OFF, 0x03=SPEED, 0x04=REVERSE,
//   0x05=LIGHT_ON, 0x06=LIGHT_OFF, 0x07=BRIGHTNESS, 0x08=TIMER, 0x09=PAIR
PayloadMap createDefaultPayloadMap();

/**
 * PayloadCodec — Encodes/decodes between FanCommand objects and raw RF byte arrays.
 *
 * This is the core protocol layer. The actual byte mapping is configurable via
 * setPayloadMap() and will be updated once reverse engineering is complete.
 * Until then, a placeholder encoding is used.
 *
 * Payload format (placeholder):
 *   Byte 0: Command type identifier (from PayloadMap)
 *   Byte 1: Parameter value (speed 1-6, brightness 1-6, timer minutes, or 0 for no-param commands)
 */
class PayloadCodec {
public:
    PayloadCodec();

    // Parse raw bytes into structured command (Requirement 17.1, 17.4)
    // Returns error if payload is too short or doesn't match a known command byte.
    ParseResult parse(const uint8_t* payload, uint8_t len) const;

    // Format structured command into raw bytes (Requirement 17.2, 17.5)
    // Validates parameter ranges before encoding.
    // Returns error for invalid parameters without producing a payload.
    FormatResult format(const FanCommand& cmd) const;

    // Configure the byte mapping (Requirement 17.1)
    // Called once reverse engineering discovers the actual protocol bytes.
    void setPayloadMap(const PayloadMap& map);

private:
    PayloadMap map_;

    // Validate that a command's parameter is within the allowed range
    bool validateParameter(const FanCommand& cmd, String& errorMsg) const;
};
