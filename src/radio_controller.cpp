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
#define RAW_BUFFER_SIZE 512
static volatile uint16_t rawPulses[RAW_BUFFER_SIZE];
static volatile uint16_t rawPulseCount = 0;
static volatile uint32_t rawLastMicros = 0;
static volatile bool rawCapturing = false;

// ISR for raw pulse capture on GDO0
static void IRAM_ATTR rawPulseISR() {
    if (!rawCapturing) return;
    uint32_t now = micros();
    uint32_t duration = now - rawLastMicros;
    rawLastMicros = now;

    if (rawPulseCount < RAW_BUFFER_SIZE && duration < 65535) {
        rawPulses[rawPulseCount++] = (uint16_t)duration;
    }
}

RadioController::RadioController()
    : initialized_(false)
    , gdo0Pin_(4)
    , currentChannel_(0)
    , frequency_(433.92)
    , listening_(false)
{
}

RadioController::~RadioController() {
    if (listening_) {
        stopListening();
    }
}

bool RadioController::begin(uint8_t gdo0Pin, uint8_t csnPin) {
    gdo0Pin_ = gdo0Pin;

    // Explicitly start SPI bus on ESP32 VSPI pins
    SPI.begin(18, 19, 23, csnPin);  // SCK, MISO, MOSI, SS

    // Set CC1101 SPI pins for the library
    ELECHOUSE_cc1101.setSpiPin(18, 19, 23, csnPin);  // SCK, MISO, MOSI, CSN

    // Give the CC1101 time to power up
    delay(100);

    // Verify CC1101 by reading VERSION register directly via raw SPI
    // (the library's getCC1101() has a bug that fails on some ESP32 boards)
    pinMode(csnPin, OUTPUT);
    digitalWrite(csnPin, LOW);
    delayMicroseconds(10);

    // Wait for MISO ready
    uint32_t waitStart = millis();
    while (digitalRead(19) == HIGH && (millis() - waitStart) < 100) {
        delayMicroseconds(1);
    }

    SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
    SPI.transfer(0x31 | 0xC0);  // Read VERSION register (burst)
    uint8_t version = SPI.transfer(0x00);
    SPI.endTransaction();
    digitalWrite(csnPin, HIGH);

    if (version != 0x14 && version != 0x04) {
        Serial.printf("[Radio] CC1101 not found! VERSION=0x%02X (expected 0x14)\n", version);
        initialized_ = false;
        return false;
    }

    Serial.printf("[Radio] CC1101 detected (VERSION=0x%02X)\n", version);

    // Now call the library's Init (skip its broken getCC1101 check)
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

    // Stop RCSwitch
    rcSwitch.disableReceive();

    // Reset buffer
    rawPulseCount = 0;
    rawLastMicros = micros();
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
    esp_err_t err = gpio_install_isr_service(ESP_INTR_FLAG_IRAM);
    gpio_set_direction(pin, GPIO_MODE_INPUT);
    gpio_set_intr_type(pin, GPIO_INTR_ANYEDGE);
    gpio_isr_handler_remove(pin);
    gpio_isr_handler_add(pin, (gpio_isr_t)rawPulseISR, NULL);
    gpio_intr_enable(pin);
}

void RadioController::stopRawCapture() {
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
    return rawPulses[index];
}

void RadioController::resetRawCapture() {
    rawPulseCount = 0;
}

#endif // NATIVE_BUILD
