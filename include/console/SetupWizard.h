#pragma once

// Interactive first-run setup over the console. USB serial and browser input
// share the same Serial path; secret prompts additionally pause console echo
// and print asterisks directly to the hardware port.
namespace setupWizard {

// Starts the wizard and prints the first prompt. Safe to call while active.
void begin();

// Consumes one complete line when available. Returns true whenever the wizard
// is active (even for a partial line), so the normal command reader must not
// consume the same RX bytes.
bool loop();

bool isActive();

// Exits the wizard without saving. Used by Ctrl+C in the line reader.
void cancel();

}  // namespace setupWizard
