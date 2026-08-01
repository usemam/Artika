#ifndef NATIVE_BUILD

#include "serial_console.h"
#include <cstring>
#include <SPI.h>
#include <ELECHOUSE_CC1101_SRC_DRV.h>
#include "artika_protocol.h"
#include "artika_codes.h"

// Store learned codes — both decoded AND raw pulses
#define MAX_LEARNED_CODES 16
#define MAX_RAW_PULSES_PER_CODE 64
static struct {
    uint32_t code;
    uint8_t bitLength;
    char label[20];
    bool used;
    uint16_t rawPulses[MAX_RAW_PULSES_PER_CODE];
    uint16_t rawPulseCount;
} learnedCodes[MAX_LEARNED_CODES] = {};

SerialConsole::SerialConsole(SnifferEngine& sniffer,
                             PairingHandler& pairing,
                             StateManager& state,
                             WiFiManager& wifi,
                             RadioController& radio)
    : sniffer_(sniffer)
    , pairing_(pairing)
    , state_(state)
    , wifi_(wifi)
    , radio_(radio)
{
    memset(buffer_, 0, BUFFER_SIZE);
}

void SerialConsole::loop() {
    while (Serial.available()) {
        char c = (char)Serial.read();

        // End of line — process the buffered command
        if (c == '\n' || c == '\r') {
            if (bufferPos_ > 0) {
                buffer_[bufferPos_] = '\0';
                processCommand(buffer_);
                bufferPos_ = 0;
            }
            continue;
        }

        // Accumulate characters (ignore overflow)
        if (bufferPos_ < BUFFER_SIZE - 1) {
            buffer_[bufferPos_++] = c;
        }
    }
}

void SerialConsole::processCommand(const char* line) {
    // Skip leading whitespace
    while (*line == ' ' || *line == '\t') line++;

    // Empty line — ignore
    if (*line == '\0') return;

    // Extract command (first token)
    char cmd[32] = {0};
    const char* args = nullptr;
    const char* space = strchr(line, ' ');

    if (space) {
        size_t cmdLen = space - line;
        if (cmdLen >= sizeof(cmd)) cmdLen = sizeof(cmd) - 1;
        strncpy(cmd, line, cmdLen);
        cmd[cmdLen] = '\0';
        // Skip spaces after command to find args
        args = space + 1;
        while (*args == ' ') args++;
    } else {
        strncpy(cmd, line, sizeof(cmd) - 1);
    }

    // Dispatch
    if (strcmp(cmd, "scan") == 0) {
        cmdScan();
    } else if (strcmp(cmd, "scanall") == 0) {
        cmdScanAll();
    } else if (strcmp(cmd, "capture") == 0) {
        cmdCapture(args);
    } else if (strcmp(cmd, "stop") == 0) {
        cmdStop();
    } else if (strcmp(cmd, "replay") == 0) {
        cmdReplay(args);
    } else if (strcmp(cmd, "pair") == 0) {
        cmdPair();
    } else if (strcmp(cmd, "status") == 0) {
        cmdStatus();
    } else if (strcmp(cmd, "rssi") == 0) {
        cmdRSSI();
    } else if (strcmp(cmd, "rawcap") == 0) {
        cmdRawCapture();
    } else if (strcmp(cmd, "learn") == 0) {
        cmdLearn(args);
    } else if (strcmp(cmd, "send") == 0) {
        cmdSend(args);
    } else if (strcmp(cmd, "codes") == 0) {
        cmdCodes();
    } else if (strcmp(cmd, "sendraw") == 0) {
        cmdSendRaw();
    } else if (strcmp(cmd, "diag") == 0) {
        cmdDiag();
    } else if (strcmp(cmd, "help") == 0) {
        cmdHelp();
    } else {
        Serial.printf("ERROR: Unknown command '%s'. Type 'help' for available commands.\n", cmd);
    }
}

void SerialConsole::cmdScan() {
    Serial.println(F("[Scan] Starting channel scan..."));
    ScanResult result = sniffer_.scanAllChannels(500);
    Serial.print(formatScanResult(result));
}

void SerialConsole::cmdScanAll() {
    sniffer_.scanFull(100);
}

void SerialConsole::cmdCapture(const char* args) {
    if (!args || *args == '\0') {
        Serial.println(F("ERROR: Usage: capture <channel>"));
        return;
    }

    int channel = atoi(args);
    if (channel < 0 || channel > 125) {
        Serial.println(F("ERROR: Channel must be 0-125"));
        return;
    }

    Serial.printf("[Capture] Starting capture on channel %d\n", channel);
    sniffer_.startCapture((uint8_t)channel);
}

void SerialConsole::cmdStop() {
    sniffer_.stopCapture();
    Serial.println(F("[Capture] Stopped"));
}

void SerialConsole::cmdReplay(const char* args) {
    if (!args || *args == '\0') {
        // Show usage with current buffer contents
        size_t captured = sniffer_.getCapturedCount();
        Serial.println(F(""));
        Serial.println(F("  Usage: replay <number> [repeats]"));
        Serial.println(F(""));
        if (captured == 0) {
            Serial.println(F("  No codes captured yet. Run 'scanall' first."));
        } else {
            Serial.printf("  You have %d captured codes:\n", (int)captured);
            for (size_t i = 0; i < captured && i < 10; i++) {
                PacketCapture pkt = sniffer_.getPacket(i);
                unsigned long code = 0;
                for (uint8_t j = 0; j < pkt.length && j < 4; j++) {
                    code = (code << 8) | pkt.payload[j];
                }
                Serial.printf("    %d → Code: %lu (0x%06lX)\n", (int)i, code, code);
            }
            if (captured > 10) Serial.printf("    ... and %d more\n", (int)(captured - 10));
            Serial.println(F(""));
            Serial.println(F("  Example: replay 0       (send code #0 once)"));
            Serial.println(F("           replay 0 5     (send code #0 five times)"));
        }
        Serial.println(F(""));
        return;
    }

    // Parse arguments
    int index = 0;
    uint8_t count = 10;  // Default 10 repeats for reliability
    uint16_t delayMs = 50;

    char argBuf[64] = {0};
    strncpy(argBuf, args, sizeof(argBuf) - 1);

    char* token = strtok(argBuf, " ");
    if (token) {
        index = atoi(token);
        token = strtok(nullptr, " ");
        if (token) {
            count = (uint8_t)atoi(token);
            token = strtok(nullptr, " ");
            if (token) {
                delayMs = (uint16_t)atoi(token);
            }
        }
    }

    if (index < 0 || (size_t)index >= sniffer_.getCapturedCount()) {
        Serial.printf("  ✗ Invalid index %d. You have %d captured codes (0-%d).\n",
                      index, (int)sniffer_.getCapturedCount(),
                      (int)sniffer_.getCapturedCount() - 1);
        return;
    }

    // Show what we're sending
    PacketCapture pkt = sniffer_.getPacket((size_t)index);
    unsigned long code = 0;
    for (uint8_t j = 0; j < pkt.length && j < 4; j++) {
        code = (code << 8) | pkt.payload[j];
    }
    Serial.printf("  ► Sending code %lu (0x%06lX) × %d times...\n", code, code, count);

    ReplayResult result = sniffer_.replay((size_t)index, count, delayMs);

    if (result.success) {
        Serial.println(F("  ✓ Sent! Did the fan respond?"));
        Serial.println(F("    If yes: note which button produced this code."));
        Serial.println(F("    If no:  try 'replay' with a different index."));
    } else {
        Serial.printf("  ✗ Failed: %s\n", result.errorReason.c_str());
    }
    Serial.println(F(""));
}

void SerialConsole::cmdPair() {
    Serial.println(F("[Pair] Starting pairing sequence (30s timeout per attempt)..."));
    PairingResult result = pairing_.pair();

    if (result.success) {
        Serial.printf("[Pair] SUCCESS after %d attempt(s)\n", result.attemptsUsed);
    } else {
        Serial.printf("[Pair] FAILED after %d attempt(s): %s\n",
                      result.attemptsUsed, result.errorMessage.c_str());
    }
}

void SerialConsole::cmdStatus() {
    DeviceState st = state_.getState();

    Serial.println(F("=== Artika Bridge Status ==="));

    // Fan status
    Serial.printf("Fan: %s", st.fanOn ? "ON" : "OFF");
    if (st.fanOn) {
        Serial.printf(", Speed: %d, Direction: %s",
                      st.fanSpeed, st.fanForward ? "Forward" : "Reverse");
    }
    Serial.println();

    // Light status
    Serial.printf("Light: %s", st.lightOn ? "ON" : "OFF");
    if (st.lightOn) {
        Serial.printf(", Brightness: %d", st.brightness);
    }
    Serial.println();

    // Timer
    if (st.timerMinutes > 0) {
        Serial.printf("Timer: %d minutes\n", st.timerMinutes);
    } else {
        Serial.println(F("Timer: Off"));
    }

    // Radio status
    if (radio_.isInitialized()) {
        Serial.printf("Radio: Available (Channel %d)\n", radio_.getChannel());
    } else {
        Serial.println(F("Radio: Not initialized"));
    }

    // WiFi status
    if (wifi_.isConnected()) {
        Serial.printf("WiFi: Connected (%s)\n", wifi_.getIPAddress().c_str());
    } else if (wifi_.isAPMode()) {
        Serial.printf("WiFi: AP Mode (%s)\n", wifi_.getIPAddress().c_str());
    } else {
        Serial.println(F("WiFi: Disconnected"));
    }

    // Uptime
    Serial.printf("Uptime: %lus\n", millis() / 1000);
}

void SerialConsole::cmdDiag() {
    Serial.println(F("=== CC1101 DIAGNOSTICS ==="));

    // Check if radio is initialized
    Serial.printf("Radio initialized: %s\n", radio_.isInitialized() ? "YES" : "NO");

    // Basic GPIO test — toggle SPI pins to verify physical connectivity
    Serial.println(F("\n--- SPI Pin Test ---"));
    Serial.println(F("Testing GPIO output on SPI pins..."));
    Serial.printf("  CSN pin (GPIO15): ");
    pinMode(15, OUTPUT);
    digitalWrite(15, LOW);
    delay(1);
    digitalWrite(15, HIGH);
    Serial.println(F("toggled OK"));

    Serial.printf("  SCK pin (GPIO18): ");
    pinMode(18, OUTPUT);
    digitalWrite(18, LOW);
    delay(1);
    digitalWrite(18, HIGH);
    Serial.println(F("toggled OK"));

    Serial.printf("  MOSI pin (GPIO23): ");
    pinMode(23, OUTPUT);
    digitalWrite(23, LOW);
    delay(1);
    digitalWrite(23, HIGH);
    Serial.println(F("toggled OK"));

    Serial.printf("  MISO pin (GPIO19) read: ");
    pinMode(19, INPUT);
    int val = digitalRead(19);
    Serial.printf("%d\n", val);

    Serial.printf("  GDO0 pin (GPIO4) read: ");
    pinMode(4, INPUT);
    val = digitalRead(4);
    Serial.printf("%d\n", val);

    // Try raw SPI transaction
    Serial.println(F("\n--- Raw SPI Test ---"));
    SPI.end();
    delay(10);
    SPI.begin(18, 19, 23, 15);  // SCK, MISO, MOSI, SS
    delay(10);

    // Pull CSN low, send a read command for CC1101 status register (0x35 | 0xC0 = 0xF5)
    // PARTNUM register at address 0x30 (burst read: 0x30 | 0xC0 = 0xF0)
    pinMode(15, OUTPUT);
    digitalWrite(15, LOW);
    delayMicroseconds(10);

    // Wait for MISO to go low (CC1101 ready signal)
    pinMode(19, INPUT);
    uint32_t waitStart = millis();
    bool misoReady = false;
    while ((millis() - waitStart) < 100) {
        if (digitalRead(19) == LOW) {
            misoReady = true;
            break;
        }
        delayMicroseconds(1);
    }
    Serial.printf("  MISO ready (went LOW after CSN): %s\n", misoReady ? "YES" : "NO (TIMEOUT)");

    if (misoReady) {
        // Read PARTNUM register (0x30 | 0xC0 for burst read status)
        SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
        uint8_t status = SPI.transfer(0x31 | 0xC0);  // VERSION register
        uint8_t version = SPI.transfer(0x00);
        SPI.endTransaction();
        digitalWrite(15, HIGH);

        Serial.printf("  SPI Status byte: 0x%02X\n", status);
        Serial.printf("  CC1101 VERSION register: 0x%02X\n", version);

        if (version == 0x14 || version == 0x04) {
            Serial.println(F("  *** CC1101 DETECTED via raw SPI! ***"));
            Serial.println(F("  The library's getCC1101() might have a bug."));
            Serial.println(F("  Let me try re-initializing..."));

            // Try init again
            ELECHOUSE_cc1101.setSpiPin(18, 19, 23, 15);
            ELECHOUSE_cc1101.Init();
            Serial.println(F("  Init called — radio should work now."));
        } else if (version == 0x00 || version == 0xFF) {
            Serial.println(F("  Got 0x00 or 0xFF — SPI bus not communicating."));
            Serial.println(F("  Check: are wires firmly pushed into breadboard?"));
            Serial.println(F("  Check: is the CC1101 getting 3.3V? (measure with multimeter)"));
        } else {
            Serial.printf("  Unexpected version 0x%02X — might be a different chip\n", version);
        }
    } else {
        digitalWrite(15, HIGH);
        Serial.println(F("  MISO never went LOW — CC1101 not responding."));
        Serial.println(F("  Either:"));
        Serial.println(F("    - CSN wire not connected to module's CSN pin"));
        Serial.println(F("    - Module not powered (check 3.3V)"));
        Serial.println(F("    - MISO wire not connected"));
        Serial.println(F("    - Breadboard contact issue"));
    }

    Serial.println(F("\n--- Summary ---"));
    Serial.println(F("If MISO never went LOW: physical wiring problem"));
    Serial.println(F("If version=0x14: library bug, try power cycling the module"));
    Serial.println(F("If version=0x00/0xFF: SPI lines swapped or disconnected"));
}

void SerialConsole::cmdRawCapture() {
    Serial.println(F(""));
    Serial.println(F("╔══════════════════════════════════════════╗"));
    Serial.println(F("║      RAW PULSE CAPTURE (433.92 MHz)     ║"));
    Serial.println(F("╚══════════════════════════════════════════╝"));
    Serial.println(F(""));
    Serial.println(F("  This captures raw signal timings — works with ANY protocol."));
    Serial.println(F("  Press ONE button on the remote during the 10-second window."));
    Serial.println(F(""));
    Serial.println(F("  Listening..."));

    radio_.startRawCapture();

    uint32_t startMs = millis();
    uint16_t lastCount = 0;

    // Wait up to 10 seconds for pulses
    while ((millis() - startMs) < 10000) {
        uint16_t count = radio_.getRawPulseCount();

        // If we got a burst of pulses followed by silence, we probably have a full code
        if (count > 20 && count == lastCount) {
            // No new pulses for this iteration — burst is likely complete
            delay(100);  // Wait a bit more
            if (radio_.getRawPulseCount() == count) {
                break;  // Signal stopped — we have the full transmission
            }
        }
        lastCount = count;
        delay(10);
    }

    radio_.stopRawCapture();

    uint16_t pulseCount = radio_.getRawPulseCount();

    Serial.println(F(""));
    Serial.printf("  Captured %d pulses\n", pulseCount);

    if (pulseCount < 10) {
        Serial.println(F(""));
        Serial.println(F("  ✗ Not enough pulses captured (need at least 10)."));
        Serial.println(F("     The CC1101 GDO0 pin might not be outputting the"));
        Serial.println(F("     demodulated signal. Try pressing the button"));
        Serial.println(F("     RIGHT NEXT to the antenna."));
    } else {
        Serial.println(F("  ─────────────────────────────────────────"));
        Serial.println(F("  Pulse timings (microseconds):"));
        Serial.print(F("  "));
        for (uint16_t i = 0; i < pulseCount && i < 200; i++) {
            Serial.printf("%d", radio_.getRawPulse(i));
            if (i < pulseCount - 1 && i < 199) Serial.print(F(","));
            if ((i + 1) % 20 == 0) {
                Serial.println();
                Serial.print(F("  "));
            }
        }
        Serial.println(F(""));
        Serial.println(F("  ─────────────────────────────────────────"));
        Serial.println(F(""));
        Serial.println(F("  ✓ Signal captured! These timings represent the remote's code."));
        Serial.println(F("    Common patterns:"));
        Serial.println(F("    • Short pulse (~300-500μs) = bit '0' or '1' depending on protocol"));
        Serial.println(F("    • Long pulse (~600-1200μs) = the opposite bit"));
        Serial.println(F("    • Very long gap (>5000μs) = separator between repeats"));
    }
    Serial.println(F(""));
}

void SerialConsole::cmdLearn(const char* args) {
    // Get label for this code
    char label[20] = "button";
    if (args && *args != '\0') {
        strncpy(label, args, sizeof(label) - 1);
        label[sizeof(label) - 1] = '\0';
    }

    Serial.println(F(""));
    Serial.printf("  Learning button: %s\n", label);
    Serial.println(F("  Press the button on the remote NOW (10 seconds)..."));
    Serial.println(F(""));

    radio_.startRawCapture();

    uint32_t startMs = millis();
    uint16_t lastCount = 0;
    uint8_t stableCount = 0;

    while ((millis() - startMs) < 10000) {
        uint16_t count = radio_.getRawPulseCount();
        if (count > 20 && count == lastCount) {
            stableCount++;
            if (stableCount > 10) break;  // Signal stopped
        } else {
            stableCount = 0;
        }
        lastCount = count;
        delay(10);
    }

    radio_.stopRawCapture();

    uint16_t pulseCount = radio_.getRawPulseCount();

    if (pulseCount < 20) {
        Serial.println(F("  ✗ No signal captured. Press the button during the window."));
        Serial.println(F(""));
        return;
    }

    // Copy pulses to a local buffer for decoding
    uint16_t pulses[512];
    uint16_t count = (pulseCount < 512) ? pulseCount : 512;
    for (uint16_t i = 0; i < count; i++) {
        pulses[i] = radio_.getRawPulse(i);
    }

    // Decode
    ArtikaCode decoded = ArtikaProtocol::decode(pulses, count);

    if (!decoded.valid) {
        Serial.printf("  ✗ Could not decode signal (%d pulses captured).\n", pulseCount);
        Serial.println(F("    Showing first 50 pulse timings for debug:"));
        Serial.print(F("    "));
        for (uint16_t i = 0; i < count && i < 50; i++) {
            Serial.printf("%d", pulses[i]);
            if (i < 49 && i < count - 1) Serial.print(",");
        }
        Serial.println(F(""));
        Serial.println(F("  Try 'rawcap' for full raw capture analysis."));
        Serial.println(F(""));
        return;
    }

    // Store the code
    uint8_t slot = 255;
    for (uint8_t i = 0; i < MAX_LEARNED_CODES; i++) {
        if (!learnedCodes[i].used) {
            slot = i;
            break;
        }
    }

    if (slot == 255) {
        Serial.println(F("  ✗ Code storage full (max 16). Use 'codes' to see stored codes."));
        return;
    }

    learnedCodes[slot].code = decoded.code;
    learnedCodes[slot].bitLength = decoded.bitLength;
    strncpy(learnedCodes[slot].label, label, sizeof(learnedCodes[slot].label) - 1);
    learnedCodes[slot].used = true;

    // Also store the raw pulses of the clean signal for reliable replay
    // Find the clean portion (same logic as sendraw)
    uint16_t startIdx = 0;
    for (uint16_t i = 0; i + 3 < count; i++) {
        bool aOk = (pulses[i] >= 300 && pulses[i] <= 600) || (pulses[i] >= 900 && pulses[i] <= 1400);
        bool bOk = (pulses[i+1] >= 300 && pulses[i+1] <= 600) || (pulses[i+1] >= 900 && pulses[i+1] <= 1400);
        bool cOk = (pulses[i+2] >= 300 && pulses[i+2] <= 600) || (pulses[i+2] >= 900 && pulses[i+2] <= 1400);
        bool dOk = (pulses[i+3] >= 300 && pulses[i+3] <= 600) || (pulses[i+3] >= 900 && pulses[i+3] <= 1400);
        if (aOk && bOk && cOk && dOk) {
            startIdx = i;
            break;
        }
    }
    uint16_t endIdx = count;
    for (uint16_t i = startIdx; i < count; i++) {
        if (pulses[i] > 8000) { endIdx = i; break; }
    }
    uint16_t sigLen = endIdx - startIdx;
    if (sigLen > MAX_RAW_PULSES_PER_CODE) sigLen = MAX_RAW_PULSES_PER_CODE;
    learnedCodes[slot].rawPulseCount = sigLen;
    for (uint16_t i = 0; i < sigLen; i++) {
        learnedCodes[slot].rawPulses[i] = pulses[startIdx + i];
    }

    Serial.printf("  ✓ Learned! Saved as #%d (%s)\n", slot, label);
    Serial.printf("    Code: %lu (0x%06lX) | %d bits | %d raw pulses stored\n",
                  decoded.code, decoded.code, decoded.bitLength, sigLen);

    // Map to artikaCodes based on label for UI/Alexa integration
    // Note: Artika uses toggle commands (same code for on/off)
    ArtikaCommand acmd = CMD_MAX;
    ArtikaCommand acmd2 = CMD_MAX;  // Second slot for toggle (on maps to off too)

    if (strstr(label, "fan")) {
        acmd = CMD_FAN_ON;
        acmd2 = CMD_FAN_OFF;
    }
    else if (strstr(label, "light")) {
        acmd = CMD_LIGHT_ON;
        acmd2 = CMD_LIGHT_OFF;
    }
    else if (strstr(label, "low") || strstr(label, "speed1")) acmd = CMD_SPEED_LOW;
    else if (strstr(label, "med") || strstr(label, "speed2")) acmd = CMD_SPEED_MED;
    else if (strstr(label, "high") || strstr(label, "speed3")) acmd = CMD_SPEED_HIGH;
    else if (strstr(label, "reverse")) acmd = CMD_REVERSE;
    else if (strstr(label, "dimmer_up")) acmd = CMD_DIMMER_UP;
    else if (strstr(label, "dimmer_down")) acmd = CMD_DIMMER_DOWN;
    else if (strstr(label, "cct_cool")) acmd = CMD_CCT_COOL;
    else if (strstr(label, "cct_warm")) acmd = CMD_CCT_WARM;
    else if (strstr(label, "timer_1h")) acmd = CMD_TIMER_1H;
    else if (strstr(label, "timer_4h")) acmd = CMD_TIMER_4H;

    if (acmd != CMD_MAX) {
        artikaCodes.store(acmd, decoded.code, decoded.bitLength,
                          learnedCodes[slot].rawPulses, sigLen);
        Serial.printf("    → Mapped to UI/Alexa: %s\n", label);
    }
    if (acmd2 != CMD_MAX) {
        artikaCodes.store(acmd2, decoded.code, decoded.bitLength,
                          learnedCodes[slot].rawPulses, sigLen);
        Serial.println(F("    → Also mapped as toggle (on/off use same code)"));
    }

    Serial.println(F(""));
    Serial.printf("  Test it: send %d\n", slot);
    Serial.println(F(""));
}

void SerialConsole::cmdSend(const char* args) {
    if (!args || *args == '\0') {
        Serial.println(F(""));
        Serial.println(F("  Usage: send <number>     — Send learned code by slot number"));
        Serial.println(F("         send 0x1A2B3C    — Send raw hex code (24 bits)"));
        Serial.println(F(""));
        cmdCodes();
        return;
    }

    // Check if it's a hex code (starts with 0x)
    if (args[0] == '0' && args[1] == 'x') {
        uint32_t code = strtoul(args, NULL, 16);
        uint8_t bits = 24;  // Default 24 bits
        Serial.printf("  ► Sending code 0x%06lX (%d bits) × 10...\n", code, bits);

        ELECHOUSE_cc1101.setSidle();
        ELECHOUSE_cc1101.setModulation(2);
        ELECHOUSE_cc1101.setPktFormat(3);
        ELECHOUSE_cc1101.SetTx();
        delay(5);

        ArtikaProtocol::transmit(4, code, bits, 10);

        ELECHOUSE_cc1101.setSidle();
        ELECHOUSE_cc1101.SetRx();

        Serial.println(F("  ✓ Sent! Did the fan respond?"));
        Serial.println(F(""));
        return;
    }

    // Otherwise it's a slot number
    int slot = atoi(args);
    if (slot < 0 || slot >= MAX_LEARNED_CODES || !learnedCodes[slot].used) {
        Serial.printf("  ✗ No code stored in slot %d.\n", slot);
        Serial.println(F("  Use 'learn <name>' to capture a code first."));
        Serial.println(F(""));
        return;
    }

    Serial.printf("  ► Sending '%s' (code 0x%06lX, %d bits) × 5...\n",
                  learnedCodes[slot].label,
                  learnedCodes[slot].code,
                  learnedCodes[slot].bitLength);

    // Configure CC1101 for async serial TX mode on GDO0
    ELECHOUSE_cc1101.setSidle();
    ELECHOUSE_cc1101.setModulation(2);      // ASK/OOK
    ELECHOUSE_cc1101.setPktFormat(3);       // Async serial mode
    ELECHOUSE_cc1101.SetTx();
    delay(5);  // Let TX settle

    // Use stored raw pulses for exact timing replay
    if (learnedCodes[slot].rawPulseCount > 0) {
        ArtikaProtocol::transmitRaw(4, learnedCodes[slot].rawPulses,
                                     learnedCodes[slot].rawPulseCount, 5);
    } else {
        // Fallback to decoded code
        ArtikaProtocol::transmit(4, learnedCodes[slot].code,
                                  learnedCodes[slot].bitLength, 10);
    }

    ELECHOUSE_cc1101.setSidle();
    // Restore RX config
    ELECHOUSE_cc1101.SetRx();

    Serial.println(F("  ✓ Sent! Did the fan respond?"));
    Serial.println(F(""));
}

void SerialConsole::cmdCodes() {
    Serial.println(F(""));
    Serial.println(F("  Learned codes:"));
    Serial.println(F("  ─────────────────────────────────────────"));

    bool hasAny = false;
    for (uint8_t i = 0; i < MAX_LEARNED_CODES; i++) {
        if (learnedCodes[i].used) {
            Serial.printf("    #%d  %-12s  Code: 0x%06lX  (%d bits)\n",
                          i, learnedCodes[i].label,
                          learnedCodes[i].code, learnedCodes[i].bitLength);
            hasAny = true;
        }
    }

    if (!hasAny) {
        Serial.println(F("    (none — use 'learn <name>' to capture buttons)"));
    }

    Serial.println(F("  ─────────────────────────────────────────"));
    Serial.println(F(""));
}

void SerialConsole::cmdSendRaw() {
    uint16_t pulseCount = radio_.getRawPulseCount();

    if (pulseCount < 20) {
        Serial.println(F("  ✗ No raw capture in buffer. Run 'rawcap' first."));
        return;
    }

    // Find the clean signal portion (look for first sequence of ~410/1210 pulses)
    uint16_t startIdx = 0;
    for (uint16_t i = 0; i + 3 < pulseCount; i++) {
        uint16_t a = radio_.getRawPulse(i);
        uint16_t b = radio_.getRawPulse(i + 1);
        uint16_t c = radio_.getRawPulse(i + 2);
        uint16_t d = radio_.getRawPulse(i + 3);

        // Look for first pair of clean short/long values
        bool aOk = (a >= 300 && a <= 600) || (a >= 900 && a <= 1400);
        bool bOk = (b >= 300 && b <= 600) || (b >= 900 && b <= 1400);
        bool cOk = (c >= 300 && c <= 600) || (c >= 900 && c <= 1400);
        bool dOk = (d >= 300 && d <= 600) || (d >= 900 && d <= 1400);

        if (aOk && bOk && cOk && dOk) {
            startIdx = i;
            break;
        }
    }

    // Find the end (sync gap > 8000μs)
    uint16_t endIdx = pulseCount;
    for (uint16_t i = startIdx; i < pulseCount; i++) {
        if (radio_.getRawPulse(i) > 8000) {
            endIdx = i;
            break;
        }
    }

    uint16_t signalLen = endIdx - startIdx;
    if (signalLen < 10) {
        Serial.println(F("  ✗ Could not find clean signal in raw buffer."));
        return;
    }

    Serial.printf("  ► Replaying raw pulses %d-%d (%d pulses) × 5...\n",
                  startIdx, endIdx, signalLen);

    // Copy the clean portion to a temporary buffer
    uint16_t txPulses[256];
    if (signalLen > 256) signalLen = 256;
    for (uint16_t i = 0; i < signalLen; i++) {
        txPulses[i] = radio_.getRawPulse(startIdx + i);
    }

    // Transmit — configure CC1101 for async TX
    ELECHOUSE_cc1101.setSidle();
    ELECHOUSE_cc1101.setModulation(2);      // ASK/OOK
    ELECHOUSE_cc1101.setPktFormat(3);       // Async serial mode
    ELECHOUSE_cc1101.SetTx();
    delay(5);

    // Replay the exact timing 5 times
    ArtikaProtocol::transmitRaw(4, txPulses, signalLen, 5);

    ELECHOUSE_cc1101.setSidle();
    ELECHOUSE_cc1101.SetRx();

    Serial.println(F("  ✓ Sent! Did the fan respond?"));
    Serial.println(F(""));
}

void SerialConsole::cmdRSSI() {
    Serial.println(F("=== RAW RSSI MONITOR (433.92 MHz) ==="));
    Serial.println(F("Watching signal strength for 15 seconds..."));
    Serial.println(F("Press remote buttons — look for RSSI spikes above -70 dBm"));
    Serial.println();

    radio_.setFrequency(433.92);
    radio_.startListening();

    uint32_t startMs = millis();
    int8_t maxRssi = -128;
    int8_t baseline = radio_.getRSSI();
    uint8_t spikeCount = 0;

    while ((millis() - startMs) < 15000) {
        int8_t rssi = radio_.getRSSI();

        if (rssi > maxRssi) maxRssi = rssi;

        // Print when signal spikes above threshold
        if (rssi > -70) {
            spikeCount++;
            Serial.printf("  SPIKE: %d dBm (at %lums)\n", rssi, millis() - startMs);
        }

        // Print periodic status every 3 seconds
        if (((millis() - startMs) % 3000) < 10) {
            Serial.printf("  ... RSSI: %d dBm (baseline: %d, max: %d)\n", rssi, baseline, maxRssi);
        }

        delay(5);
    }

    radio_.stopListening();

    Serial.println();
    Serial.printf("Done. Baseline: %d dBm, Peak: %d dBm, Spikes: %d\n", baseline, maxRssi, spikeCount);

    if (spikeCount == 0 && maxRssi < -80) {
        Serial.println(F("No signal detected at all. Possible issues:"));
        Serial.println(F("  - Remote is not on 433.92 MHz (try 315 MHz or other)"));
        Serial.println(F("  - CC1101 antenna issue (no antenna connected?)"));
        Serial.println(F("  - Remote battery dead"));
    } else if (spikeCount > 0) {
        Serial.println(F("Signal detected! The remote IS transmitting on 433 MHz."));
        Serial.println(F("RCSwitch can't decode it — the remote likely uses a non-standard protocol."));
        Serial.println(F("Options:"));
        Serial.println(F("  - Try raw capture with different modulation settings"));
        Serial.println(F("  - Use an RTL-SDR dongle to analyze the exact signal"));
        Serial.println(F("  - Check if it uses rolling codes (would need a different approach)"));
    }
}

void SerialConsole::cmdHelp() {
    Serial.println(F("=== Available Commands ==="));
    Serial.println(F(""));
    Serial.println(F("  CAPTURE:"));
    Serial.println(F("    learn <name>     — Learn a remote button (e.g. 'learn fan_on')"));
    Serial.println(F("    rawcap           — Raw pulse capture (advanced)"));
    Serial.println(F("    scanall          — Listen for any 433 MHz signal"));
    Serial.println(F(""));
    Serial.println(F("  CONTROL:"));
    Serial.println(F("    send <number>    — Send a learned code (e.g. 'send 0')"));
    Serial.println(F("    send 0x1A2B3C   — Send a raw hex code"));
    Serial.println(F("    codes            — Show all learned codes"));
    Serial.println(F(""));
    Serial.println(F("  DIAGNOSTICS:"));
    Serial.println(F("    status           — Show device/radio/WiFi status"));
    Serial.println(F("    rssi             — Signal strength monitor"));
    Serial.println(F("    diag             — CC1101 hardware test"));
    Serial.println(F("    help             — This message"));
    Serial.println(F(""));
    Serial.println(F("  WORKFLOW:"));
    Serial.println(F("    1. learn fan_on     (press fan ON button)"));
    Serial.println(F("    2. learn fan_off    (press fan OFF button)"));
    Serial.println(F("    3. learn light_on   (press light button)"));
    Serial.println(F("    4. send 0           (test fan ON)"));
    Serial.println(F("    5. send 1           (test fan OFF)"));
    Serial.println(F(""));
}

#endif // NATIVE_BUILD
