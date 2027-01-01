#include "remote_frame.h"

static bool isShort(uint16_t us) { return us >= 200 && us <= 650; }
static bool isLong(uint16_t us)  { return us >= 900 && us <= 1500; }
static bool isGap(uint16_t us)   { return us >= 8000; }

// Decodes the frame that starts at `start` and must end at a gap.
// Returns its bit length, or 0 if it is not a complete frame.
static uint8_t decodeAt(const uint16_t* pulses, uint16_t count, uint16_t start, uint32_t& code) {
    code = 0;
    uint8_t bits = 0;
    uint16_t i = start;
    while (i + 1 < count && bits <= FRAME_MAX_BITS) {
        uint16_t first = pulses[i];
        uint16_t second = pulses[i + 1];

        if (isShort(first) && isGap(second)) {  // Closing pulse
            return (bits >= FRAME_MIN_BITS && bits <= FRAME_MAX_BITS) ? bits : 0;
        }
        if (isShort(first) && isLong(second)) {
            code = code << 1;
        } else if (isLong(first) && isShort(second)) {
            code = (code << 1) | 1;
        } else {
            return 0;
        }
        bits++;
        i += 2;
    }
    return 0;
}

RemoteFrame findRemoteFrame(const uint16_t* pulses, uint16_t count) {
    RemoteFrame best = {};
    if (!pulses) return best;

    for (uint16_t gap = 0; gap < count; gap++) {
        if (!isGap(pulses[gap])) continue;

        uint32_t code;
        uint8_t bits = decodeAt(pulses, count, gap + 1, code);
        if (bits == 0) continue;

        uint8_t copies = 1;
        for (uint16_t other = gap + 1; other < count && copies < 255; other++) {
            if (!isGap(pulses[other])) continue;
            uint32_t otherCode;
            if (decodeAt(pulses, count, other + 1, otherCode) == bits && otherCode == code) copies++;
        }

        if (copies > best.copies) {
            best.code = code;
            best.bitLength = bits;
            best.copies = copies;
            best.startIndex = gap + 1;
        }
    }

    best.pulseCount = best.copies ? best.bitLength * 2 + 1 : 0;
    for (uint16_t i = 0; i < best.pulseCount; i++) {
        best.pulses[i] = pulses[best.startIndex + i];
    }
    return best;
}

void RemotePressDetector::startFrame() {
    inFrame_ = true;
    haveFirst_ = false;
    code_ = 0;
    bits_ = 0;
}

bool RemotePressDetector::isNewPress() {
    Recent* oldest = &recent_[0];
    for (Recent& r : recent_) {
        if (r.code == code_ && r.bitLength == bits_) {
            bool released = r.silentUs >= RELEASE_US;
            r.silentUs = 0;
            return released;
        }
        if (r.silentUs > oldest->silentUs) oldest = &r;
    }
    oldest->code = code_;
    oldest->bitLength = bits_;
    oldest->silentUs = 0;
    return true;
}

bool RemotePressDetector::feed(uint32_t pulseUs, RemotePress& press) {
    for (Recent& r : recent_) {
        r.silentUs = pulseUs > UINT32_MAX - r.silentUs ? UINT32_MAX : r.silentUs + pulseUs;
    }

    uint16_t us = pulseUs > UINT16_MAX ? UINT16_MAX : (uint16_t)pulseUs;

    if (isGap(us)) {
        // Closing pulse, then the gap. This gap also starts the next frame.
        bool complete = inFrame_ && haveFirst_ && isShort(first_) && bits_ >= FRAME_MIN_BITS;
        bool pressed = complete && isNewPress();
        if (pressed) press = {code_, bits_};
        startFrame();
        return pressed;
    }
    if (!inFrame_) return false;

    if (!haveFirst_) {
        first_ = us;
        haveFirst_ = true;
        return false;
    }
    haveFirst_ = false;

    if (isShort(first_) && isLong(us)) {
        code_ = code_ << 1;
    } else if (isLong(first_) && isShort(us)) {
        code_ = (code_ << 1) | 1;
    } else {
        inFrame_ = false;
        return false;
    }
    if (++bits_ > FRAME_MAX_BITS) inFrame_ = false;
    return false;
}
