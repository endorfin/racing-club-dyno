#pragma once
#include "meter.h"

// A made-up car, to see the screens without the roller.
void demoStart(uint32_t now);
void demoStop();
bool demoRunning();
// Gives the meter the edges up to this time in microseconds.
void demoFeed(Meter &meter, uint32_t now);
