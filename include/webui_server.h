#pragma once

#ifndef NATIVE_BUILD

#include <ESPAsyncWebServer.h>

/**
 * WebUIServer — Serves static HTML/CSS/JS from SPIFFS for the browser control panel.
 * 
 * Pages served:
 *   /           — index.html (main control panel)
 *   /config     — config.html (WiFi, MQTT, RF settings)
 *   /ota        — ota.html (firmware update)
 *   /style.css  — shared responsive CSS
 *   /app.js     — shared JavaScript for API calls and state management
 */
class WebUIServer {
public:
    /**
     * Register static file routes on the given AsyncWebServer.
     * Files are served from SPIFFS at the root path.
     * Must be called after SPIFFS.begin() and before server.begin().
     */
    void begin(AsyncWebServer& server);
};

#endif // NATIVE_BUILD
