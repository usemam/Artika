#ifndef NATIVE_BUILD

#include "webui_server.h"
#include <SPIFFS.h>

void WebUIServer::begin(AsyncWebServer& server) {
    // Serve index.html at root
    server.on("/", HTTP_GET, [](AsyncWebServerRequest* request) {
        request->send(SPIFFS, "/index.html", "text/html");
    });

    // Serve config page
    server.on("/config", HTTP_GET, [](AsyncWebServerRequest* request) {
        request->send(SPIFFS, "/config.html", "text/html");
    });

    // Serve setup/learn page
    server.on("/setup", HTTP_GET, [](AsyncWebServerRequest* request) {
        request->send(SPIFFS, "/setup.html", "text/html");
    });

    // Serve setup page by filename too
    server.on("/setup.html", HTTP_GET, [](AsyncWebServerRequest* request) {
        request->send(SPIFFS, "/setup.html", "text/html");
    });

    // Serve OTA page
    server.on("/ota", HTTP_GET, [](AsyncWebServerRequest* request) {
        request->send(SPIFFS, "/ota.html", "text/html");
    });

    // Serve static assets with proper MIME types
    server.on("/style.css", HTTP_GET, [](AsyncWebServerRequest* request) {
        request->send(SPIFFS, "/style.css", "text/css");
    });

    server.on("/app.js", HTTP_GET, [](AsyncWebServerRequest* request) {
        request->send(SPIFFS, "/app.js", "application/javascript");
    });

    // Serve pages by filename as well (for direct navigation)
    server.on("/index.html", HTTP_GET, [](AsyncWebServerRequest* request) {
        request->send(SPIFFS, "/index.html", "text/html");
    });

    server.on("/config.html", HTTP_GET, [](AsyncWebServerRequest* request) {
        request->send(SPIFFS, "/config.html", "text/html");
    });

    server.on("/ota.html", HTTP_GET, [](AsyncWebServerRequest* request) {
        request->send(SPIFFS, "/ota.html", "text/html");
    });
}

#endif // NATIVE_BUILD
