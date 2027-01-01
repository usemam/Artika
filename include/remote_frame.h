#pragma once

#include <stdint.h>

/**
 * Finds the remote's code inside a raw pulse capture.
 *
 * One frame on the air, as captured from REM-ART-1:
 *   gap (>= 8 ms) | N bits, two pulses each | one short pulse | gap (~12.5 ms)
 *   Bit 0 = short HIGH + long LOW, bit 1 = long HIGH + short LOW.
 * The remote repeats the frame while the button is held. Between presses the
 * receiver outputs random pulses, so a frame only counts when everything
 * between two gaps matches this layout.
 *
 * Has no Arduino dependency, so it can be tested on a PC (test/test_remote_frame).
 */

static constexpr uint8_t FRAME_MIN_BITS = 16;
static constexpr uint8_t FRAME_MAX_BITS = 31;  // 63 pulses, fits the 64-pulse code storage
static constexpr uint8_t FRAME_MAX_PULSES = FRAME_MAX_BITS * 2 + 1;
static constexpr uint8_t FRAME_MIN_COPIES = 2;

struct RemoteFrame {
    uint32_t code;
    uint8_t bitLength;
    uint8_t copies;       // Identical frames seen in the capture, 0 if none
    uint16_t startIndex;  // Position of the first copy in the capture
    uint16_t pulseCount;  // bitLength * 2 + 1
    uint16_t pulses[FRAME_MAX_PULSES];  // Starts with a HIGH pulse, excludes the gaps

    // A repeat proves the code was received intact. Don't save or replay without it.
    bool isReliable() const { return copies >= FRAME_MIN_COPIES; }
};

/** Returns the code with the most identical copies. */
RemoteFrame findRemoteFrame(const uint16_t* pulses, uint16_t count);

struct RemotePress {
    uint32_t code;
    uint8_t bitLength;
};

/**
 * Turns a continuous stream of pulses into button presses. A held button repeats
 * its frame about every 52 ms, which counts as one press.
 *
 * One clean frame is enough here, unlike when learning: the caller only acts on
 * codes that it already knows, and noise doesn't produce those.
 */
class RemotePressDetector {
public:
    // A code that was silent for this long has been released
    static constexpr uint32_t RELEASE_US = 300000;

    /** Add the next pulse. Returns true when it completes a new press. */
    bool feed(uint32_t pulseUs, RemotePress& press);

    /** Call when pulses were lost, so that a frame isn't joined across the hole. */
    void skip() { inFrame_ = false; }

private:
    struct Recent {
        uint32_t code = 0;
        uint8_t bitLength = 0;
        uint32_t silentUs = UINT32_MAX;
    };
    static constexpr uint8_t RECENT_CODES = 4;
    Recent recent_[RECENT_CODES];

    bool inFrame_ = false;
    bool haveFirst_ = false;
    uint16_t first_ = 0;  // First pulse of the current bit
    uint32_t code_ = 0;
    uint8_t bits_ = 0;

    void startFrame();
    bool isNewPress();
};
