#ifndef NATIVE_BUILD

#include "radio_controller.h"
#include <Arduino.h>
#include <SPI.h>
#include <driver/gpio.h>
#include <ELECHOUSE_CC1101_SRC_DRV.h>
#include <RCSwitch.h>

// RCSwitch instance for OOK encoding/decoding
static RCSwitch rcSwitch;

// --- Raw pulse capture (for protocols RCSwitch can't decode) ---
// Ring buffer that keeps the newest pulses. Receiver noise alone produces about 700
// pulses per second, so a buffer that stops when full misses most button presses.
#define RAW_BUFFER_SIZE 1024
static volatile uint32_t rawPulses[RAW_BUFFER_SIZE];
static volatile uint16_t rawHead = 0;  // Next write position
static volatile uint16_t rawPulseCount = 0;
static volatile uint32_t rawTotal = 0;  // Pulses ever captured, for takeNewPulses()
static uint32_t rawTaken = 0;
static volatile uint32_t rawLastMicros = 0;
static volatile bool rawCapturing = false;
static portMUX_TYPE rawMux = portMUX_INITIALIZER_UNLOCKED;

// ISR for raw pulse capture on GDO0
static void IRAM_ATTR rawPulseISR() {
    if (!rawCapturing) return;
    uint32_t now = micros();
    uint32_t duration = now - rawLastMicros;
    rawLastMicros = now;

    portENTER_CRITICAL_ISR(&rawMux);
    rawPulses[rawHead] = duration;
    rawTotal = rawTotal + 1;
    rawHead = (rawHead + 1) % RAW_BUFFER_SIZE;
    if (rawPulseCount < RAW_BUFFER_SIZE) rawPulseCount++;
    portEXIT_CRITICAL_ISR(&rawMux);
}

RadioController::RadioController()
    : initialized_(false)
    , gdo0Pin_(4)
    , currentChannel_(0)
    , frequency_(433.92)
    , listening_(false)
    , mutex_(xSemaphoreCreateRecursiveMutex())
{
}

RadioController::~RadioController() {
    if (listening_) {
        stopListening();
    }
}

// --- CC1101 detection (raw SPI, bounded waits) ---
// The library waits for MISO in endless loops, so the chip has to answer
// reliably here before any library call is made.
static constexpr uint8_t PIN_SCK  = 18;
static constexpr uint8_t PIN_MISO = 19;
static constexpr uint8_t PIN_MOSI = 23;
static constexpr uint8_t DETECT_ATTEMPTS = 5;
static constexpr uint8_t VERSION_READS = 5;  // All must match, so a flaky wire fails the attempt

// The CC1101 pulls MISO low when it is ready. Returns false on timeout.
static bool waitMisoLow() {
    uint32_t start = millis();
    while (digitalRead(PIN_MISO) == HIGH) {
        if (millis() - start >= 20) return false;
        delayMicroseconds(1);
    }
    return true;
}

// Manual reset, CC1101 datasheet section 19.1.2. Resetting the ESP32 does not
// reset the CC1101, and CSN floats meanwhile, so the chip can be left in the
// middle of an SPI transfer or in RX.
static bool resetCC1101(uint8_t csnPin) {
    SPI.end();
    digitalWrite(csnPin, HIGH);  // Set the level before enabling the output
    pinMode(csnPin, OUTPUT);
    digitalWrite(csnPin, HIGH);
    pinMode(PIN_SCK, OUTPUT);
    digitalWrite(PIN_SCK, HIGH);
    pinMode(PIN_MOSI, OUTPUT);
    digitalWrite(PIN_MOSI, LOW);
    delayMicroseconds(10);

    digitalWrite(csnPin, LOW);
    delayMicroseconds(10);
    digitalWrite(csnPin, HIGH);
    delayMicroseconds(50);  // Datasheet: at least 40 us

    SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI, csnPin);
    // With the pull-up, a disconnected MISO reads as "not ready" instead of a random level
    gpio_pullup_en((gpio_num_t)PIN_MISO);
    delayMicroseconds(10);

    digitalWrite(csnPin, LOW);
    bool ok = waitMisoLow();
    if (ok) {
        SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
        SPI.transfer(0x30);  // SRES strobe
        SPI.endTransaction();
        ok = waitMisoLow();  // Low again once the reset is complete
    }
    digitalWrite(csnPin, HIGH);
    return ok;
}

// Reads the VERSION register. Returns false if the chip never signals ready.
static bool readVersion(uint8_t csnPin, uint8_t& version) {
    digitalWrite(csnPin, LOW);
    bool ok = waitMisoLow();
    if (ok) {
        SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
        SPI.transfer(0x31 | 0xC0);  // VERSION status register (burst bit required)
        version = SPI.transfer(0x00);
        SPI.endTransaction();
    }
    digitalWrite(csnPin, HIGH);
    delayMicroseconds(10);
    return ok;
}

// One attempt: reset, then several VERSION reads that must all be valid.
// Logs the reason when it fails.
static bool detectCC1101(uint8_t csnPin, uint8_t attempt, uint8_t& version) {
    if (!resetCC1101(csnPin)) {
        Serial.printf("[Radio] Attempt %u/%u: no ready signal on MISO during reset\n",
                      attempt, DETECT_ATTEMPTS);
        return false;
    }
    for (uint8_t i = 1; i <= VERSION_READS; i++) {
        if (!readVersion(csnPin, version)) {
            Serial.printf("[Radio] Attempt %u/%u: no ready signal on MISO at read %u/%u\n",
                          attempt, DETECT_ATTEMPTS, i, VERSION_READS);
            return false;
        }
        if (version != 0x14 && version != 0x04) {
            Serial.printf("[Radio] Attempt %u/%u: VERSION=0x%02X at read %u/%u (expected 0x14)\n",
                          attempt, DETECT_ATTEMPTS, version, i, VERSION_READS);
            return false;
        }
    }
    return true;
}

bool RadioController::begin(uint8_t gdo0Pin, uint8_t csnPin) {
    // `diag` calls this again at runtime
    Lock lock(*this);
    stopRawCapture();
    bool wasListening = listening_;
    if (wasListening) {
        rcSwitch.disableReceive();
        listening_ = false;
    }
    initialized_ = false;
    gdo0Pin_ = gdo0Pin;

    // Set CC1101 SPI pins for the library
    ELECHOUSE_cc1101.setSpiPin(PIN_SCK, PIN_MISO, PIN_MOSI, csnPin);

    // Give the CC1101 time to power up
    delay(100);

    uint8_t version = 0;
    uint8_t attempt = 1;
    while (!detectCC1101(csnPin, attempt, version)) {
        if (attempt == DETECT_ATTEMPTS) {
            Serial.printf("[Radio] CC1101 not found after %u attempts\n", DETECT_ATTEMPTS);
            return false;
        }
        attempt++;
        delay(50);
    }

    Serial.printf("[Radio] CC1101 detected (VERSION=0x%02X) on attempt %u/%u\n",
                  version, attempt, DETECT_ATTEMPTS);
    if (attempt > 1) {
        Serial.println(F("[Radio] WARNING: earlier attempts failed. If this repeats, check the wires for a loose contact."));
    }

    // Now call the library's Init (skip its broken getCC1101 check)
    // Release the bus first: the library sets the pins with pinMode(), which disconnects
    // SCK and MOSI from an SPI bus that is already open, so its first writes would be lost.
    SPI.end();
    ELECHOUSE_cc1101.Init();

    // Configure for 433.92 MHz ASK/OOK (confirmed from FCC report for REM-ARTC-2)
    ELECHOUSE_cc1101.setMHZ(frequency_);
    ELECHOUSE_cc1101.setModulation(2);      // 2 = ASK/OOK (confirmed per FCC filing)
    ELECHOUSE_cc1101.setDcFilterOff(0);     // DC filter on
    ELECHOUSE_cc1101.setSyncMode(0);        // No sync word (raw OOK)
    ELECHOUSE_cc1101.setPktFormat(3);       // Async serial mode (for RCSwitch)
    ELECHOUSE_cc1101.setLengthConfig(2);    // Infinite packet length
    ELECHOUSE_cc1101.setCrc(0);             // CRC disabled (OOK doesn't use it)
    ELECHOUSE_cc1101.setPA(12);             // Max TX power (12 dBm)
    ELECHOUSE_cc1101.setRxBW(325);          // Wide RX bandwidth to catch OOK signal

    // Configure RCSwitch for OOK encoding/decoding
    rcSwitch.enableTransmit(gdo0Pin_);
    rcSwitch.setRepeatTransmit(10);

    initialized_ = true;
    Serial.printf("[Radio] CC1101 initialized at %.2f MHz (ASK/OOK per FCC report)\n", frequency_);
    if (wasListening) startListening();
    return true;
}

bool RadioController::isInitialized() const {
    return initialized_;
}

bool RadioController::verifySPI() {
    return ELECHOUSE_cc1101.getCC1101();
}

void RadioController::setFrequency(float mhz) {
    frequency_ = mhz;
    if (initialized_) {
        ELECHOUSE_cc1101.setMHZ(mhz);
    }
}

void RadioController::setModulation(uint8_t mod) {
    if (initialized_) {
        ELECHOUSE_cc1101.setModulation(mod);
    }
}

void RadioController::setBandwidth(float bw) {
    if (initialized_) {
        ELECHOUSE_cc1101.setRxBW(bw);
    }
}

void RadioController::setChannel(uint8_t channel) {
    currentChannel_ = channel;
    if (initialized_) {
        ELECHOUSE_cc1101.setChannel(channel);
    }
}

void RadioController::setDataRate(uint8_t rate) {
    // For OOK, data rate is controlled by RCSwitch pulse timing
    // This is kept for interface compatibility
    (void)rate;
}

void RadioController::setAddress(const uint8_t* addr, uint8_t len) {
    // CC1101 in OOK mode doesn't use pipe addresses like nRF24
    // Kept for interface compatibility
    (void)addr;
    (void)len;
}

void RadioController::setCRCMode(uint8_t crc) {
    if (initialized_) {
        ELECHOUSE_cc1101.setCrc(crc > 0 ? 1 : 0);
    }
}

void RadioController::setPayloadSize(uint8_t size) {
    // OOK mode uses variable-length packets via RCSwitch
    (void)size;
}

void RadioController::setAutoRetry(uint8_t delay, uint8_t count) {
    // OOK remotes just repeat — set the repeat count
    if (count > 0) {
        rcSwitch.setRepeatTransmit(count);
    }
    (void)delay;
}

TransmitResult RadioController::transmit(const uint8_t* payload, uint8_t len) {
    TransmitResult result;
    result.success = false;
    result.retriesUsed = 0;

    if (!initialized_) {
        result.errorReason = "not_initialized";
        return result;
    }

    if (!payload || len == 0 || len > 4) {
        result.errorReason = "spi_error";
        return result;
    }

    // Stop listening before transmitting
    if (listening_) {
        stopListening();
    }

    // Convert payload bytes to code for RCSwitch OOK transmission
    unsigned long code = 0;
    uint8_t bitLen = len * 8;
    for (uint8_t i = 0; i < len; i++) {
        code = (code << 8) | payload[i];
    }

    ELECHOUSE_cc1101.SetTx();
    rcSwitch.send(code, bitLen);
    ELECHOUSE_cc1101.setSidle();

    result.success = true;
    result.errorReason = "ok";
    return result;
}

TransmitResult RadioController::transmitBurst(const uint8_t* payload, uint8_t len,
                                               uint8_t count, uint16_t delayMs) {
    TransmitResult result;
    result.success = false;
    result.retriesUsed = 0;

    if (!initialized_) {
        result.errorReason = "not_initialized";
        return result;
    }

    if (!payload || len == 0 || len > 4) {
        result.errorReason = "spi_error";
        return result;
    }

    if (delayMs < 1) delayMs = 1;
    if (delayMs > 5000) delayMs = 5000;
    if (count < 1) count = 1;

    if (listening_) {
        stopListening();
    }

    // Convert payload to code
    unsigned long code = 0;
    uint8_t bitLen = len * 8;
    for (uint8_t i = 0; i < len; i++) {
        code = (code << 8) | payload[i];
    }

    ELECHOUSE_cc1101.SetTx();

    for (uint8_t i = 0; i < count; i++) {
        rcSwitch.send(code, bitLen);
        if (i < count - 1) {
            delay(delayMs);
        }
    }

    ELECHOUSE_cc1101.setSidle();

    result.success = true;
    result.retriesUsed = 0;
    result.errorReason = "ok";
    return result;
}

TransmitResult RadioController::transmitCode(unsigned long code, uint8_t bitLength,
                                              uint8_t protocol, uint8_t repeats) {
    TransmitResult result;
    result.success = false;
    result.retriesUsed = 0;

    if (!initialized_) {
        result.errorReason = "not_initialized";
        return result;
    }

    if (listening_) {
        stopListening();
    }

    rcSwitch.setProtocol(protocol);
    rcSwitch.setRepeatTransmit(repeats);

    ELECHOUSE_cc1101.SetTx();
    rcSwitch.send(code, bitLength);
    ELECHOUSE_cc1101.setSidle();

    result.success = true;
    result.errorReason = "ok";
    return result;
}

void RadioController::startListening() {
    if (!initialized_) return;

    Lock lock(*this);
    stopRawCapture();  // Both use the interrupt on GDO0

    // Set CC1101 to RX mode (OOK/ASK, async serial on GDO0)
    ELECHOUSE_cc1101.SetRx();
    rcSwitch.enableReceive(digitalPinToInterrupt(gdo0Pin_));
    listening_ = true;
}

void RadioController::stopListening() {
    if (!initialized_) return;

    rcSwitch.disableReceive();
    ELECHOUSE_cc1101.setSidle();
    listening_ = false;
}

bool RadioController::available() {
    if (!initialized_ || !listening_) return false;
    return rcSwitch.available();
}

PacketCapture RadioController::read() {
    PacketCapture capture = {};
    capture.length = 0;
    capture.channel = currentChannel_;
    capture.rssi = 0;
    capture.timestampUs = 0;
    capture.crcError = false;

    if (!initialized_) return capture;

    if (rcSwitch.available()) {
        unsigned long value = rcSwitch.getReceivedValue();
        uint8_t bitLen = rcSwitch.getReceivedBitlength();

        // Pack the received code into payload bytes
        uint8_t byteLen = (bitLen + 7) / 8;
        if (byteLen > 32) byteLen = 32;

        for (uint8_t i = 0; i < byteLen; i++) {
            capture.payload[byteLen - 1 - i] = (value >> (i * 8)) & 0xFF;
        }
        capture.length = byteLen;
        capture.channel = rcSwitch.getReceivedProtocol();
        capture.timestampUs = micros();
        capture.rssi = getRSSI();
        capture.crcError = false;

        rcSwitch.resetAvailable();
    }

    return capture;
}

unsigned long RadioController::getReceivedCode() const {
    return rcSwitch.getReceivedValue();
}

uint8_t RadioController::getReceivedBitLength() const {
    return rcSwitch.getReceivedBitlength();
}

uint8_t RadioController::getReceivedProtocol() const {
    return rcSwitch.getReceivedProtocol();
}

bool RadioController::testRPD() {
    if (!initialized_) return false;
    // CC1101 has real RSSI — check if above -70 dBm (reasonable threshold)
    return getRSSI() > -70;
}

int8_t RadioController::getRSSI() const {
    if (!initialized_) return -128;
    int rssi = ELECHOUSE_cc1101.getRssi();
    if (rssi > 127) rssi = 127;
    if (rssi < -128) rssi = -128;
    return (int8_t)rssi;
}

uint8_t RadioController::getChannel() const {
    return currentChannel_;
}

// --- Raw pulse capture methods ---

void RadioController::startRawCapture() {
    if (!initialized_) return;

    Lock lock(*this);

    // Stop RCSwitch. Only if it is receiving: otherwise it detaches an invalid pin and logs errors
    if (listening_) {
        rcSwitch.disableReceive();
        listening_ = false;
    }

    resetRawCapture();
    // rawLastMicros keeps its value, so the first pulse spans the pause in capturing
    rawCapturing = true;

    // CRITICAL: Fully reconfigure CC1101 for OOK async serial output on GDO0
    // This ensures GDO0 outputs demodulated data even if registers were corrupted
    ELECHOUSE_cc1101.setSidle();
    ELECHOUSE_cc1101.setMHZ(433.92);
    ELECHOUSE_cc1101.setModulation(2);      // ASK/OOK
    ELECHOUSE_cc1101.setSyncMode(0);        // No sync word
    ELECHOUSE_cc1101.setPktFormat(3);       // Async serial on GDO0
    ELECHOUSE_cc1101.setLengthConfig(2);    // Infinite length
    ELECHOUSE_cc1101.setCrc(0);             // No CRC
    ELECHOUSE_cc1101.setRxBW(325);          // Wide bandwidth
    ELECHOUSE_cc1101.SetRx();
    delay(10);  // Let RX settle

    // Configure GPIO4 for interrupt capture
    gpio_num_t pin = (gpio_num_t)gdo0Pin_;
    static bool isrServiceInstalled = false;
    if (!isrServiceInstalled) {
        // Not ESP_INTR_FLAG_IRAM: the handler calls micros(), which the Arduino core keeps
        // in flash, so an interrupt during a flash write (firmware update, NVS) would
        // crash the board. Without the flag, interrupts wait until the write is done.
        gpio_install_isr_service(0);
        isrServiceInstalled = true;
    }
    gpio_set_direction(pin, GPIO_MODE_INPUT);
    gpio_set_intr_type(pin, GPIO_INTR_ANYEDGE);
    gpio_isr_handler_remove(pin);
    gpio_isr_handler_add(pin, (gpio_isr_t)rawPulseISR, NULL);
    gpio_intr_enable(pin);
}

void RadioController::stopRawCapture() {
    Lock lock(*this);
    if (!rawCapturing) return;
    rawCapturing = false;
    gpio_num_t pin = (gpio_num_t)gdo0Pin_;
    gpio_intr_disable(pin);
    gpio_isr_handler_remove(pin);
    ELECHOUSE_cc1101.setSidle();
}

uint16_t RadioController::getRawPulseCount() const {
    return rawPulseCount;
}

uint16_t RadioController::getRawPulse(uint16_t index) const {
    if (index >= rawPulseCount) return 0;
    // Clamp long silences instead of dropping them, which would lose the gap before a frame
    uint32_t us = rawPulses[(rawHead + RAW_BUFFER_SIZE - rawPulseCount + index) % RAW_BUFFER_SIZE];
    return us > 65535 ? 65535 : (uint16_t)us;
}

bool RadioController::isRawCapturing() const {
    return rawCapturing;
}

uint16_t RadioController::takeNewPulses(uint32_t* out, uint16_t max, bool& lost) {
    lost = false;
    portENTER_CRITICAL(&rawMux);
    uint32_t waiting = rawTotal - rawTaken;
    if (waiting > RAW_BUFFER_SIZE) {
        lost = true;
        waiting = RAW_BUFFER_SIZE;
        rawTaken = rawTotal - RAW_BUFFER_SIZE;
    }
    uint16_t count = waiting < max ? waiting : max;
    for (uint16_t i = 0; i < count; i++) {
        out[i] = rawPulses[(rawHead + RAW_BUFFER_SIZE - waiting + i) % RAW_BUFFER_SIZE];
    }
    rawTaken += count;
    portEXIT_CRITICAL(&rawMux);
    return count;
}

void RadioController::resetRawCapture() {
    portENTER_CRITICAL(&rawMux);
    rawPulseCount = 0;
    portEXIT_CRITICAL(&rawMux);
}

RemoteFrame RadioController::findRawFrame() const {
    // Copy first, because the interrupt may still be adding pulses
    static uint16_t snapshot[RAW_BUFFER_SIZE];
    portENTER_CRITICAL(&rawMux);
    uint16_t count = rawPulseCount;
    for (uint16_t i = 0; i < count; i++) {
        snapshot[i] = getRawPulse(i);
    }
    portEXIT_CRITICAL(&rawMux);
    return findRemoteFrame(snapshot, count);
}

#endif // NATIVE_BUILD
