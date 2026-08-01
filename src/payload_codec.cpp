#include "payload_codec.h"

// Creates the default placeholder payload map with the TBD encoding scheme.
// These byte values will be replaced once reverse engineering is complete.
PayloadMap createDefaultPayloadMap() {
    PayloadMap map;
    map.count = 9;
    map.entries[0] = { CommandType::FAN_ON,     0x01 };
    map.entries[1] = { CommandType::FAN_OFF,    0x02 };
    map.entries[2] = { CommandType::SPEED,      0x03 };
    map.entries[3] = { CommandType::REVERSE,    0x04 };
    map.entries[4] = { CommandType::LIGHT_ON,   0x05 };
    map.entries[5] = { CommandType::LIGHT_OFF,  0x06 };
    map.entries[6] = { CommandType::BRIGHTNESS, 0x07 };
    map.entries[7] = { CommandType::TIMER,      0x08 };
    map.entries[8] = { CommandType::PAIR,       0x09 };
    return map;
}

PayloadCodec::PayloadCodec()
    : map_(createDefaultPayloadMap()) {
}

ParseResult PayloadCodec::parse(const uint8_t* payload, uint8_t len) const {
    ParseResult result;
    result.success = false;
    result.command = { CommandType::FAN_ON, 0 };

    // Minimum payload is 2 bytes: command type + parameter
    if (len < 2) {
        result.errorMessage = "Payload too short: expected at least 2 bytes";
        return result;
    }

    if (payload == nullptr) {
        result.errorMessage = "Null payload pointer";
        return result;
    }

    // Look up command type from the first byte
    CommandType type;
    if (!map_.getTypeForByte(payload[0], type)) {
        result.errorMessage = "Unrecognized command byte: 0x";
        // Convert byte to hex string
        uint8_t hi = (payload[0] >> 4) & 0x0F;
        uint8_t lo = payload[0] & 0x0F;
        result.errorMessage += (char)(hi < 10 ? '0' + hi : 'A' + hi - 10);
        result.errorMessage += (char)(lo < 10 ? '0' + lo : 'A' + lo - 10);
        return result;
    }

    // Extract parameter from byte 1
    result.success = true;
    result.command.type = type;
    result.command.parameter = payload[1];
    result.errorMessage = "";

    return result;
}

FormatResult PayloadCodec::format(const FanCommand& cmd) const {
    FormatResult result;
    result.success = false;
    result.length = 0;

    // Validate parameter ranges before encoding
    String errorMsg;
    if (!validateParameter(cmd, errorMsg)) {
        result.errorMessage = errorMsg;
        return result;
    }

    // Look up the byte identifier for this command type
    uint8_t cmdByte;
    if (!map_.getByteForType(cmd.type, cmdByte)) {
        result.errorMessage = "Unknown command type";
        return result;
    }

    // Encode: byte 0 = command type, byte 1 = parameter
    result.payload[0] = cmdByte;

    // For commands that don't use a parameter, set it to 0
    switch (cmd.type) {
        case CommandType::FAN_ON:
        case CommandType::FAN_OFF:
        case CommandType::REVERSE:
        case CommandType::LIGHT_ON:
        case CommandType::LIGHT_OFF:
        case CommandType::PAIR:
            result.payload[1] = 0;
            break;
        case CommandType::SPEED:
        case CommandType::BRIGHTNESS:
        case CommandType::TIMER:
            result.payload[1] = cmd.parameter;
            break;
    }

    result.length = 2;
    result.success = true;
    result.errorMessage = "";

    return result;
}

void PayloadCodec::setPayloadMap(const PayloadMap& map) {
    map_ = map;
}

bool PayloadCodec::validateParameter(const FanCommand& cmd, String& errorMsg) const {
    switch (cmd.type) {
        case CommandType::SPEED:
            if (cmd.parameter < 1 || cmd.parameter > 6) {
                errorMsg = "Invalid speed: must be 1-6, got ";
                errorMsg += (char)('0' + cmd.parameter);
                return false;
            }
            break;

        case CommandType::BRIGHTNESS:
            if (cmd.parameter < 1 || cmd.parameter > 6) {
                errorMsg = "Invalid brightness: must be 1-6, got ";
                errorMsg += (char)('0' + cmd.parameter);
                return false;
            }
            break;

        case CommandType::TIMER:
            // Timer parameter stores hours: 1, 2, 4, 8
            // (representing 60, 120, 240, 480 minutes respectively)
            // uint8_t cannot hold 480, so we store the hour value.
            if (cmd.parameter != 1 && cmd.parameter != 2 &&
                cmd.parameter != 4 && cmd.parameter != 8) {
                errorMsg = "Invalid timer duration: must be 1, 2, 4, or 8 hours";
                return false;
            }
            break;

        // Commands that ignore parameter — always valid
        case CommandType::FAN_ON:
        case CommandType::FAN_OFF:
        case CommandType::REVERSE:
        case CommandType::LIGHT_ON:
        case CommandType::LIGHT_OFF:
        case CommandType::PAIR:
            break;
    }

    return true;
}
