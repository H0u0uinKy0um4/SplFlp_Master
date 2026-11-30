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
    // Debug console only; firmware updates stay on the paired MQTT channel.
    WebSerial.beginWeb();
    moduleRuntime.begin();
}

void loop() {
    // Serves the console page, pumps the WebSocket and bridges USB serial.
    WebSerial.loop();
    handleMqtt();

    // USB serial and the browser console share this RX path. The pairing
    // secret is printed directly to hardware serial, so it is not replayed to
    // browser clients.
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
