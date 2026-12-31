#pragma once
#include <stdint.h>

// The light barrier: D0 on GPIO 22, on the plug CN1.

bool pulsesBegin();
// The next edge, with its time in microseconds and what the barrier shows after it.
bool pulsesTake(uint32_t &at, bool &level);
// Microseconds since the last edge was taken.
uint32_t pulsesSince();
uint32_t pulsesCount();
uint32_t pulsesLost();
bool pulsesLight();
// Sends every edge to the computer on the USB cable: the time since the last one, then what the barrier shows.
void pulsesTell(bool on);
