#ifndef NATIVE_BUILD

#include "alexa_handler.h"
#include <fauxmoESP.h>
#include "artika_codes.h"

// fauxmoESP instance
static fauxmoESP fauxmo;

// Pointer to handler instance for callback
static AlexaHandler* instance_ = nullptr;

AlexaHandler::AlexaHandler(CommandDispatcher& dispatcher, StateManager& state)
    : dispatcher_(dispatcher)
    , state_(state)
{
    instance_ = this;
}

void AlexaHandler::begin() {
    fauxmo.createServer(true);
    fauxmo.setPort(80);
    fauxmo.enable(true);

    // Register 4 devices: Fan and Light for each room
    fauxmo.addDevice("Bedroom Fan");
    fauxmo.addDevice("Bedroom Light");
    fauxmo.addDevice("Living Room Fan");
    fauxmo.addDevice("Living Room Light");

    fauxmo.onSetState([](unsigned char device_id, const char* device_name,
                         bool state, unsigned char value) {
        if (instance_ == nullptr) return;

        Serial.printf("[Alexa] Device: %s | State: %s | Value: %d\n",
                      device_name, state ? "ON" : "OFF", value);

        // Determine which device (room) and what type (fan/light)
        uint8_t roomId = 0;
        bool isFan = false;
        bool isLight = false;

        if (strcmp(device_name, "Bedroom Fan") == 0) {
            roomId = 0; isFan = true;
        } else if (strcmp(device_name, "Bedroom Light") == 0) {
            roomId = 0; isLight = true;
        } else if (strcmp(device_name, "Living Room Fan") == 0) {
            roomId = 1; isFan = true;
        } else if (strcmp(device_name, "Living Room Light") == 0) {
            roomId = 1; isLight = true;
        }

        if (isFan) {
            const DeviceFanState& st = artikaCodes.getState(roomId);
            if (state) {
                // Alexa wants fan ON
                if (!st.fanOn) {
                    // Fan is off, send toggle to turn it on
                    artikaCodes.send(roomId, CMD_FAN_ON);
                }
                // If value is set, also set speed
                if (value > 0) {
                    uint8_t speed = instance_->percentToSpeed(value);
                    ArtikaCommand speedCmd = (ArtikaCommand)(CMD_SPEED1 + speed - 1);
                    artikaCodes.send(roomId, speedCmd);
                }
            } else {
                // Alexa wants fan OFF
                if (st.fanOn) {
                    // Fan is on, send toggle to turn it off
                    artikaCodes.send(roomId, CMD_FAN_OFF);
                }
            }
        } else if (isLight) {
            const DeviceFanState& st = artikaCodes.getState(roomId);
            if (state) {
                // Alexa wants light ON
                if (!st.lightOn) {
                    artikaCodes.send(roomId, CMD_LIGHT_ON);
                }
            } else {
                // Alexa wants light OFF
                if (st.lightOn) {
                    artikaCodes.send(roomId, CMD_LIGHT_OFF);
                }
            }
        }
    });

    Serial.println(F("[Alexa] Enabled — 4 devices: Bedroom Fan/Light, Living Room Fan/Light"));
}

void AlexaHandler::loop() {
    fauxmo.handle();
}

uint8_t AlexaHandler::percentToSpeed(uint8_t value) {
    if (value == 0) return 1;
    uint8_t speed = ((uint16_t)value * 6) / 255;
    if (speed < 1) speed = 1;
    if (speed > 6) speed = 6;
    return speed;
}

uint8_t AlexaHandler::percentToBrightness(uint8_t value) {
    if (value == 0) return 1;
    uint8_t brightness = ((uint16_t)value * 6) / 255;
    if (brightness < 1) brightness = 1;
    if (brightness > 6) brightness = 6;
    return brightness;
}

#endif // NATIVE_BUILD
