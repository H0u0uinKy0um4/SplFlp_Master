#pragma once

#include <Arduino.h>

// Short-lived HTTP endpoint used by the HAOS helper app to submit a CSR. It is
// opened only by 'cert serve', accepts a single token-protected request, and
// closes immediately after signing (or after ten minutes).
namespace certServer {

void begin();

bool start();
void stop();
void loop();

bool isActive();
String url();
String token();
unsigned long remainingSeconds();

}  // namespace certServer
