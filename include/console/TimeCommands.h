#pragma once

#include <Arduino.h>

namespace timeCommands {

bool isTimeCommand(const String& line);
void handleTimeCommand(const String& line);

}  // namespace timeCommands
