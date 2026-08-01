#pragma once

#ifndef NATIVE_BUILD

#include <Arduino.h>
#include <WiFi.h>
#include "models.h"

/**
 * WiFi Manager for the Artika Bridge.
 * 
 * Handles WiFi connectivity in STA mode (connecting to an existing network)
 * or AP mode (creating a setup access point when no config exists).
 * 
 * All services bind to local network interfaces only (Req 15.4).
 * Operates without internet connectivity (Req 15.1).
 */
class WiFiManager {
public:
    /**
     * Connect to WiFi in STA (station) mode using the provided config.
     * @param config WiFi credentials (SSID and password)
     * @return true if connection was initiated successfully
     */
    bool begin(const WiFiConfig& config);

    /**
     * Start AP mode for initial device setup.
     * Creates an open access point named "ArtikaBridge-Setup".
     * @return true if AP started successfully
     */
    bool beginAP();

    /**
     * Check if the device is connected to WiFi in STA mode.
     * @return true if connected
     */
    bool isConnected() const;

    /**
     * Get the current IP address (STA or AP mode).
     * @return IP address as a string, or empty string if not connected
     */
    String getIPAddress() const;

    /**
     * Check if the device is currently in AP mode.
     * @return true if in AP mode
     */
    bool isAPMode() const;

    /**
     * Handle WiFi reconnection logic. Call this in the main loop.
     * Attempts reconnection at RECONNECT_INTERVAL_MS intervals when disconnected.
     */
    void loop();

private:
    bool apMode_ = false;
    WiFiConfig config_ = {};
    uint32_t lastReconnectAttempt_ = 0;
    static constexpr uint32_t RECONNECT_INTERVAL_MS = 10000;

    static constexpr const char* AP_SSID = "ArtikaBridge-Setup";
};

#endif // NATIVE_BUILD
