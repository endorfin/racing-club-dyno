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
// The edges since the last call as they came, for the computer on the USB cable. The first call only starts to keep
// them. The cable is slow, so they go out line by line with every turn of the loop.
void pulsesDump();
void pulsesDumpNext();
