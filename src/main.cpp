#include <Arduino.h>
#include <WebSerialConsole.h>
#include <WiFi.h>
#include "BusTrace.h"
#include "ModuleRuntime.h"
#include "Rs485Link.h"
#include "network/WifiMqttHandler.h"
#include "security/Esp32OtaAuthorizer.h"

void setup() {
    Serial.begin(115200);
    delay(500);

    // Register console sources before anything is logged.
    busTraceBegin();

    rs485Begin();

    // Non-blocking WiFi start: the device still boots when the router is not
    // up yet, and associates later from handleMqtt().
    beginWifi();
    // setupMqtt() calls masterControl.begin(), which initializes NVS pairing.
    setupMqtt();
    moduleRuntime.begin();
}

void loop() {
    handleMqtt();

    // USB serial is the only local control path. Network OTA and the web
    // console are deliberately not started: firmware updates must be
    // authorized through the paired MQTT channel.
    if (Serial.available()) {
        String line = Serial.readStringUntil('\n');
        line.trim();
        if (line.length() > 0) {
            if (line == "!pair") {
                esp32OtaAuthorizer.rotate();
            } else {
                rs485SendLine(line);
            }
        }
    }

    yield();
}
