#ifndef NATIVE_BUILD

#include "artika_protocol.h"

bool ArtikaProtocol::isShort(uint16_t duration) {
    return duration >= 200 && duration <= 650;
}

bool ArtikaProtocol::isLong(uint16_t duration) {
    return duration >= 900 && duration <= 1500;
}

bool ArtikaProtocol::isSync(uint16_t duration) {
    return duration >= 8000;
}

ArtikaCode ArtikaProtocol::decode(const uint16_t* pulses, uint16_t pulseCount) {
    ArtikaCode result = {0, 0, false};

    if (!pulses || pulseCount < 10) return result;

    // Strategy: scan through pulses looking for the longest run of
    // consecutive valid short/long pairs. This filters out the initial noise.
    uint16_t bestStart = 0;
    uint8_t bestLength = 0;

    for (uint16_t i = 0; i + 1 < pulseCount; i += 2) {
        // Check if this position starts a valid sequence
        uint8_t validBits = 0;
        for (uint16_t j = i; j + 1 < pulseCount; j += 2) {
            uint16_t first = pulses[j];
            uint16_t second = pulses[j + 1];

            if ((isShort(first) && isLong(second)) ||
                (isLong(first) && isShort(second))) {
                validBits++;
            } else {
                break;
            }
        }

        if (validBits > bestLength) {
            bestLength = validBits;
            bestStart = i;
        }
    }

    if (bestLength < 8) {
        // Try odd offset too (sometimes alignment is off by one)
        for (uint16_t i = 1; i + 1 < pulseCount; i += 2) {
            uint8_t validBits = 0;
            for (uint16_t j = i; j + 1 < pulseCount; j += 2) {
                uint16_t first = pulses[j];
                uint16_t second = pulses[j + 1];

                if ((isShort(first) && isLong(second)) ||
                    (isLong(first) && isShort(second))) {
                    validBits++;
                } else {
                    break;
                }
            }

            if (validBits > bestLength) {
                bestLength = validBits;
                bestStart = i;
            }
        }
    }

    if (bestLength < 8) return result;  // No valid sequence found

    // Decode the best sequence
    uint32_t code = 0;
    uint8_t bitCount = 0;

    for (uint16_t i = bestStart; i + 1 < pulseCount && bitCount < ARTIKA_MAX_BITS; i += 2) {
        uint16_t first = pulses[i];
        uint16_t second = pulses[i + 1];

        if (isShort(first) && isLong(second)) {
            code = (code << 1) | 0;
            bitCount++;
        } else if (isLong(first) && isShort(second)) {
            code = (code << 1) | 1;
            bitCount++;
        } else {
            break;
        }
    }

    if (bitCount >= 8) {
        result.code = code;
        result.bitLength = bitCount;
        result.valid = true;
    }

    return result;
}

void ArtikaProtocol::transmit(uint8_t pin, uint32_t code, uint8_t bitLength, uint8_t repeats) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);

    for (uint8_t r = 0; r < repeats; r++) {
        // Transmit each bit using PWM encoding
        for (int8_t i = bitLength - 1; i >= 0; i--) {
            if ((code >> i) & 1) {
                // Bit 1: Long HIGH, Short LOW
                digitalWrite(pin, HIGH);
                delayMicroseconds(ARTIKA_LONG_PULSE);
                digitalWrite(pin, LOW);
                delayMicroseconds(ARTIKA_SHORT_PULSE);
            } else {
                // Bit 0: Short HIGH, Long LOW
                digitalWrite(pin, HIGH);
                delayMicroseconds(ARTIKA_SHORT_PULSE);
                digitalWrite(pin, LOW);
                delayMicroseconds(ARTIKA_LONG_PULSE);
            }
        }

        // Sync gap between repeats
        digitalWrite(pin, LOW);
        delayMicroseconds(ARTIKA_SYNC_GAP);
    }

    digitalWrite(pin, LOW);
}

void ArtikaProtocol::transmitRaw(uint8_t pin, const uint16_t* pulses, uint16_t pulseCount, uint8_t repeats) {
    pinMode(pin, OUTPUT);

    for (uint8_t r = 0; r < repeats; r++) {
        for (uint16_t i = 0; i < pulseCount; i++) {
            // Alternate HIGH/LOW starting with HIGH
            digitalWrite(pin, (i % 2 == 0) ? HIGH : LOW);
            delayMicroseconds(pulses[i]);
        }

        // End LOW + sync gap
        digitalWrite(pin, LOW);
        delayMicroseconds(ARTIKA_SYNC_GAP);
    }

    digitalWrite(pin, LOW);
}

#endif // NATIVE_BUILD
