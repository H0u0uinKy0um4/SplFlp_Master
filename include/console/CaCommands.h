#pragma once

#include <Arduino.h>

// Console commands for the public CA certificate copied from the HAOS add-on.
// The device never holds a CA private key; this certificate is only its trust
// anchor for certificate-verified MQTT TLS.
namespace caCommands {

bool isCaCommand(const String& line);
void handleCaCommand(const String& line);

// Owns the RX path while a PEM is being pasted. Call before the normal command
// reader so PEM lines are not interpreted as RS485 commands.
bool loop();

// Print a one-line status line, used at boot and by `setup show`.
void printStatus();

}  // namespace caCommands
