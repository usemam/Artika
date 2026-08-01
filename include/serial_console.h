#pragma once

#ifndef NATIVE_BUILD

#include <Arduino.h>
#include "sniffer_engine.h"
#include "pairing_handler.h"
#include "state_manager.h"
#include "wifi_manager.h"
#include "radio_controller.h"

/**
 * SerialConsole — Lightweight serial command interface for sniffer and control.
 *
 * Reads serial input character-by-character and dispatches commands to
 * SnifferEngine, PairingHandler, StateManager, etc.
 *
 * Supported commands:
 *   scan                      — Scan all RF channels for activity
 *   capture <channel>         — Start packet capture on a channel
 *   stop                      — Stop packet capture
 *   replay <idx> [count] [delay] — Replay a captured packet
 *   pair                      — Initiate RF pairing sequence
 *   status                    — Print current device/radio/WiFi status
 *   help                      — Print list of available commands
 *
 * Requirements: 1.3, 2.5, 3.3, 13.1
 */
class SerialConsole {
public:
    SerialConsole(SnifferEngine& sniffer,
                  PairingHandler& pairing,
                  StateManager& state,
                  WiFiManager& wifi,
                  RadioController& radio);

    /**
     * Call from main loop(). Reads available serial bytes and processes
     * complete lines (terminated by '\n' or '\r').
     */
    void loop();

private:
    SnifferEngine& sniffer_;
    PairingHandler& pairing_;
    StateManager& state_;
    WiFiManager& wifi_;
    RadioController& radio_;

    static constexpr size_t BUFFER_SIZE = 128;
    char buffer_[BUFFER_SIZE];
    size_t bufferPos_ = 0;

    // Command handlers
    void processCommand(const char* line);
    void cmdScan();
    void cmdScanAll();
    void cmdRSSI();
    void cmdRawCapture();
    void cmdLearn(const char* args);
    void cmdSend(const char* args);
    void cmdCodes();
    void cmdSendRaw();
    void cmdDiag();
    void cmdCapture(const char* args);
    void cmdStop();
    void cmdReplay(const char* args);
    void cmdPair();
    void cmdStatus();
    void cmdHelp();
};

#endif // NATIVE_BUILD
