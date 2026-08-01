#ifndef NATIVE_BUILD

#include "wifi_manager.h"

bool WiFiManager::begin(const WiFiConfig& config) {
    // Store config for reconnection attempts
    config_ = config;
    apMode_ = false;

    // Ensure we're in STA mode only — no outbound connections outside local subnet
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(false);  // We handle reconnection ourselves

    // Begin connection
    WiFi.begin(config_.ssid, config_.password);

    // Wait up to 15 seconds for initial connection
    uint32_t startMs = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - startMs) < 15000) {
        delay(250);
    }

    if (WiFi.status() == WL_CONNECTED) {
        Serial.print("[WiFi] Connected. IP: ");
        Serial.println(WiFi.localIP());
        return true;
    }

    Serial.println("[WiFi] Initial connection failed. Will retry in loop().");
    return false;
}

bool WiFiManager::beginAP() {
    apMode_ = true;

    WiFi.mode(WIFI_AP);
    bool success = WiFi.softAP(AP_SSID);

    if (success) {
        Serial.print("[WiFi] AP mode started. SSID: ");
        Serial.println(AP_SSID);
        Serial.print("[WiFi] AP IP: ");
        Serial.println(WiFi.softAPIP());
    } else {
        Serial.println("[WiFi] Failed to start AP mode.");
    }

    return success;
}

bool WiFiManager::isConnected() const {
    if (apMode_) {
        return false;  // AP mode is not "connected" to a network
    }
    return WiFi.status() == WL_CONNECTED;
}

String WiFiManager::getIPAddress() const {
    if (apMode_) {
        return WiFi.softAPIP().toString();
    }
    if (WiFi.status() == WL_CONNECTED) {
        return WiFi.localIP().toString();
    }
    return String("");
}

bool WiFiManager::isAPMode() const {
    return apMode_;
}

void WiFiManager::loop() {
    // No reconnection needed in AP mode
    if (apMode_) {
        return;
    }

    // If already connected, nothing to do
    if (WiFi.status() == WL_CONNECTED) {
        return;
    }

    // Attempt reconnection at fixed intervals
    uint32_t now = millis();
    if (now - lastReconnectAttempt_ >= RECONNECT_INTERVAL_MS) {
        lastReconnectAttempt_ = now;
        Serial.println("[WiFi] Disconnected. Attempting reconnection...");
        WiFi.disconnect();
        WiFi.begin(config_.ssid, config_.password);
    }
}

#endif // NATIVE_BUILD
