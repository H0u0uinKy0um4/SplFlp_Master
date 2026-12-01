#pragma once

#include <Arduino.h>

namespace certCommands {

bool isCertCommand(const String& line);
void handleCertCommand(const String& line);

bool isTimeCommand(const String& line);
void handleTimeCommand(const String& line);

}  // namespace certCommands
