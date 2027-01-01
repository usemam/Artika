#ifndef NATIVE_BUILD

#include "artika_protocol.h"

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

        // Closing pulse. Without it the last bit has no measurable end
        digitalWrite(pin, HIGH);
        delayMicroseconds(ARTIKA_SHORT_PULSE);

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
