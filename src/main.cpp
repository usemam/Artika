#ifndef NATIVE_BUILD

#include <Arduino.h>
#include <SPIFFS.h>
#include <WiFi.h>
#include <esp_log.h>

#include "config_store.h"
#include "wifi_manager.h"
#include "radio_controller.h"
#include "sniffer_engine.h"
#include "command_dispatcher.h"
#include "state_manager.h"
#include "mqtt_client.h"
#include "rest_handler.h"
#include "webui_server.h"
#include "ota_handler.h"
#include "serial_console.h"
#include "alexa_handler.h"
#include "artika_codes.h"
#include "artika_protocol.h"

// ─── Pin Definitions ─────────────────────────────────────────────────────────
static constexpr uint8_t RF_GDO0_PIN = 4;   // CC1101 GDO0 (TX/RX data)
static constexpr uint8_t RF_CSN_PIN  = 27;  // CC1101 CSN (ACEBOTT ESP32 Max V1.0 has no GPIO15 header)

// ─── Global Component Instances ──────────────────────────────────────────────
static ConfigStore configStore;
static WiFiManager wifiManager;
RadioController radioController;  // Non-static: used by rest_handler for learning
static StateManager stateManager;
static SnifferEngine snifferEngine(radioController);
static RadioControllerAdapter radioAdapter(radioController);
static CommandDispatcher commandDispatcher(radioAdapter, stateManager);
static MQTTClient mqttClient;
static RESTHandler restHandler(commandDispatcher, stateManager, configStore);
static WebUIServer webUIServer;
static OTAHandler otaHandler;
static SerialConsole serialConsole(snifferEngine, stateManager, wifiManager, radioController);
static AlexaHandler alexaHandler(commandDispatcher, stateManager);

static AsyncWebServer server(8080);  // Web UI + REST API on port 8080 (Alexa needs port 80)

// ─── Flags ───────────────────────────────────────────────────────────────────
static bool radioInitialized = false;
static bool mqttEnabled = false;

// ─── Callbacks ───────────────────────────────────────────────────────────────

/**
 * Called by CommandDispatcher when device state changes after a successful command.
 * Publishes updated state to MQTT if connected.
 */
static void onStateChanged(const DeviceState& state, CommandSource source) {
    if (mqttEnabled && mqttClient.isConnected()) {
        mqttClient.publishState(state);
    }
}

/**
 * Called by MQTTClient when a valid command is received from a subscribed topic.
 * Routes the command through the CommandDispatcher.
 */
static void onMQTTCommand(const FanCommand& cmd, CommandSource source) {
    commandDispatcher.execute(cmd, source);
}

// ─── Original remotes ────────────────────────────────────────────────────────

/**
 * Listens for the original remotes whenever the radio isn't sending, so that the
 * tracked on/off state also follows their buttons.
 */
static void followRemotes() {
    static RemotePressDetector detector;
    static uint32_t captureStartMs = 0;
    static constexpr uint32_t RECALIBRATE_MS = 10 * 60 * 1000;

    uint32_t pulses[64];
    uint16_t count;
    bool lost;
    while ((count = radioController.takeNewPulses(pulses, 64, lost)) > 0) {
        if (lost) detector.skip();
        for (uint16_t i = 0; i < count; i++) {
            RemotePress press;
            if (detector.feed(pulses[i], press) && !artikaCodes.noteCode(press.code, press.bitLength)) {
                Serial.printf("[Remote] Code 0x%06lX (%d bits) is not learned\n",
                              (unsigned long)press.code, press.bitLength);
            }
        }
        if (count < 64) break;
    }

    // Starting again also recalibrates the CC1101, whose frequency drifts with temperature
    RadioController::Lock lock(radioController);
    bool stale = millis() - captureStartMs >= RECALIBRATE_MS && !restHandler.isLearning();
    if (radioController.isInitialized() && (!radioController.isRawCapturing() || stale)) {
        radioController.startRawCapture();
        captureStartMs = millis();
    }
}

// ─── Setup ───────────────────────────────────────────────────────────────────

void setup() {
    // 1. Serial for debug output
    Serial.begin(115200);
    delay(100);

    // Suppress noisy GPIO error logs (harmless during raw capture)
    esp_log_level_set("gpio", ESP_LOG_WARN);

    Serial.println(F("[Boot] Artika Bridge starting..."));

    // 2. Initialize NVS-backed config store
    if (!configStore.begin()) {
        Serial.println(F("[Boot] WARNING: ConfigStore init failed"));
    }

    // 3. Restore device state from NVS
    stateManager.load();

    // 4. Load WiFi config and connect (or start AP mode)
    // Turn off WiFi modem sleep so web and API requests get prompt replies.
    // The core re-applies this each time station mode starts, so it also covers
    // the reconnect paths in loop().
    WiFi.setSleep(false);

    WiFiConfig wifiConfig = {};
    if (configStore.loadWiFiConfig(wifiConfig) && strlen(wifiConfig.ssid) > 0) {
        Serial.printf("[Boot] Connecting to WiFi SSID: %s\n", wifiConfig.ssid);
        wifiManager.begin(wifiConfig);

        // Wait for connection with 30 second timeout
        uint32_t wifiStart = millis();
        while (!wifiManager.isConnected() && (millis() - wifiStart < 30000)) {
            delay(100);
        }

        if (wifiManager.isConnected()) {
            Serial.printf("[Boot] WiFi connected, IP: %s\n", wifiManager.getIPAddress().c_str());
        } else {
            // Fallback to AP mode so user can update WiFi config
            Serial.println(F("[Boot] WiFi connection failed — starting AP mode for reconfiguration"));
            Serial.println(F("[Boot] Will retry WiFi every 60 seconds in background"));
            wifiManager.beginAP();
            Serial.printf("[Boot] AP started: ArtikaBridge-Setup, IP: %s\n", wifiManager.getIPAddress().c_str());
        }
    } else {
        Serial.println(F("[Boot] No WiFi config found, starting AP mode"));
        wifiManager.beginAP();
        Serial.printf("[Boot] AP started: ArtikaBridge-Setup, IP: %s\n", wifiManager.getIPAddress().c_str());
    }

    // Load learned codes from NVS, even without a radio: `diag` can bring it up later
    artikaCodes.loadFromNVS();

    // 5. Always initialize radio hardware (needed for scanning even without config)
    Serial.println(F("[Boot] Initializing CC1101 radio..."));
    if (radioController.begin(RF_GDO0_PIN, RF_CSN_PIN)) {
        // Configure radio for 433.92 MHz OOK
        radioController.setFrequency(433.92);
        radioController.setAutoRetry(0, 10);  // No delay, 10 repeats per transmission
        radioInitialized = true;
        Serial.println(F("[Boot] Radio initialized at 433.92 MHz (CC1101 OOK)"));

        // Load saved RF config if available (for paired address/codes)
        RFConfig rfConfig = {};
        if (configStore.loadRFConfig(rfConfig) && configStore.validateRFConfig(rfConfig)) {
            Serial.println(F("[Boot] Loaded saved RF config"));
        }
    } else {
        Serial.println(F("[Boot] ERROR: CC1101 not found! Check SPI wiring."));
        Serial.println(F("[Boot] Scanning/sniffing will not work without radio."));
    }

    // 7. Register state change callback on dispatcher
    commandDispatcher.onStateChange(onStateChanged);

    // 8. Start MQTT if WiFi is connected and MQTT config exists
    MQTTConfig mqttConfig = {};
    if (wifiManager.isConnected() && configStore.loadMQTTConfig(mqttConfig) && strlen(mqttConfig.host) > 0) {
        Serial.printf("[Boot] Starting MQTT, broker: %s:%d\n", mqttConfig.host, mqttConfig.port);
        mqttClient.onCommand(onMQTTCommand);
        mqttClient.begin(mqttConfig);
        mqttEnabled = true;
    } else {
        Serial.println(F("[Boot] MQTT not configured or WiFi not connected — skipping"));
    }

    // 9. Initialize SPIFFS for Web UI static files
    if (!SPIFFS.begin(true)) {
        Serial.println(F("[Boot] WARNING: SPIFFS mount failed"));
    }

    // 10. Register all HTTP routes on the web server
    restHandler.begin(server);
    webUIServer.begin(server);
    otaHandler.begin(server);

    // 11. Start the web server
    server.begin();
    Serial.println(F("[Boot] Web server started on port 8080"));

    // 12. Start Alexa (fauxmoESP) integration
    if (wifiManager.isConnected()) {
        alexaHandler.begin();
    }

    // 13. Mark boot successful (cancels OTA rollback timer)
    otaHandler.markBootSuccessful();

    Serial.println(F("[Boot] Startup complete"));
    if (!radioInitialized) {
        Serial.println(F("[Boot] NOTE: Radio not available — use Web UI /config to set RF parameters"));
    }
}

// ─── Loop ────────────────────────────────────────────────────────────────────

void loop() {
    // 1. WiFi handling — retry connection if in AP fallback mode
    static uint32_t lastWifiRetry = 0;
    if (wifiManager.isAPMode()) {
        // Retry saved WiFi every 30 seconds while in AP mode
        if (millis() - lastWifiRetry >= 30000) {
            lastWifiRetry = millis();
            WiFiConfig wifiConfig = {};
            if (configStore.loadWiFiConfig(wifiConfig) && strlen(wifiConfig.ssid) > 0) {
                Serial.printf("[WiFi] Retrying connection to %s...\n", wifiConfig.ssid);

                // Disconnect any stale connection attempt before retrying
                WiFi.disconnect(true);
                delay(100);

                WiFi.mode(WIFI_AP_STA);  // Both AP and STA simultaneously
                WiFi.begin(wifiConfig.ssid, wifiConfig.password);

                // Wait up to 10 seconds for connection
                uint32_t start = millis();
                while (WiFi.status() != WL_CONNECTED && (millis() - start < 10000)) {
                    delay(100);
                }

                if (WiFi.status() == WL_CONNECTED) {
                    Serial.printf("[WiFi] Reconnected! IP: %s — disabling AP mode\n",
                                  WiFi.localIP().toString().c_str());
                    WiFi.mode(WIFI_STA);  // Drop AP, keep STA
                } else {
                    // Clean up failed attempt so next retry starts fresh
                    Serial.printf("[WiFi] Failed (status=%d). Will retry in 30s.\n", WiFi.status());
                    WiFi.disconnect(true);
                    delay(100);
                    WiFi.mode(WIFI_AP);
                    WiFi.softAP("ArtikaBridge-Setup");
                }
            }
        }
    } else {
        wifiManager.loop();
    }

    // 2. MQTT reconnection and message polling
    if (mqttEnabled) {
        mqttClient.loop();
    }

    // 3. Sniffer polling (if in capture mode)
    snifferEngine.pollCapture();

    // 4. Alexa handler (fauxmoESP UDP/TCP)
    alexaHandler.loop();

    // 5. Pending TX from Web UI (must run outside async HTTP context)
    extern volatile int8_t pendingTxCmd;
    extern volatile uint8_t pendingTxDevice;
    extern uint16_t pendingTxPulses[];
    extern uint16_t pendingTxPulseCount;

    if (pendingTxCmd >= 0) {
        int8_t cmd = pendingTxCmd;
        uint8_t dev = pendingTxDevice;
        pendingTxCmd = -1;

        if (cmd == 127) {
            // Special: transmit from pendingTxPulses buffer
            if (pendingTxPulseCount > 0) {
                radioController.stopRawCapture();
                ELECHOUSE_cc1101.setSidle();
                ELECHOUSE_cc1101.setModulation(2);
                ELECHOUSE_cc1101.setPktFormat(3);
                ELECHOUSE_cc1101.SetTx();
                delay(5);
                ArtikaProtocol::transmitRaw(4, pendingTxPulses, pendingTxPulseCount, 5);
                ELECHOUSE_cc1101.setSidle();
                ELECHOUSE_cc1101.SetRx();
                Serial.println(F("[TX] Sent from UI"));
            }
        } else {
            artikaCodes.send(dev, (ArtikaCommand)cmd);
            Serial.printf("[TX] Sent d%d cmd %d from UI\n", dev, cmd);
        }
    }

    // 6. Serial command processing
    serialConsole.loop();

    // 7. Follow the original remotes, and remember on/off across restarts
    followRemotes();
    artikaCodes.saveStatesIfChanged();

    // 8. Reboot after a firmware update from the web page
    otaHandler.loop();
}

#endif // NATIVE_BUILD
