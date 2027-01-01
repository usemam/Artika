#pragma once

#ifndef NATIVE_BUILD

#include <Arduino.h>
#include <stdint.h>

/**
 * ArtikaProtocol — Transmits codes for the Artika ceiling fan remote.
 *
 * Protocol characteristics (from signal capture):
 *   - Frequency: 433.92 MHz ASK/OOK
 *   - Encoding: PWM (Pulse Width Modulation)
 *   - Bit 0: Short pulse (~410μs) + Long gap (~1210μs)
 *   - Bit 1: Long pulse (~1210μs) + Short gap (~410μs)
 *   - Closing short pulse after the last bit
 *   - Sync: ~12500μs gap between repetitions
 *   - Code length: ~24 bits
 *   - Repeats: transmitted 3-5 times per button press
 *
 * Receiving is in remote_frame.h.
 */

// Timing constants (microseconds)
static constexpr uint16_t ARTIKA_SHORT_PULSE = 410;
static constexpr uint16_t ARTIKA_LONG_PULSE = 1210;
static constexpr uint16_t ARTIKA_SYNC_GAP = 12500;
static constexpr uint16_t ARTIKA_TOLERANCE = 200;  // ±200μs tolerance for decoding

class ArtikaProtocol {
public:
    /**
     * Transmit an Artika code via the CC1101.
     * Generates the correct pulse timings on the given GPIO pin.
     * @param pin GPIO pin connected to CC1101 GDO0 (in TX mode)
     * @param code The code to transmit
     * @param bitLength Number of bits
     * @param repeats Number of times to repeat (default 5)
     */
    static void transmit(uint8_t pin, uint32_t code, uint8_t bitLength, uint8_t repeats = 5);

    /**
     * Transmit raw pulse timings directly.
     * @param pin GPIO pin
     * @param pulses Array of pulse durations
     * @param pulseCount Number of pulses
     * @param repeats Number of times to repeat
     */
    static void transmitRaw(uint8_t pin, const uint16_t* pulses, uint16_t pulseCount, uint8_t repeats = 5);
};

#endif // NATIVE_BUILD
