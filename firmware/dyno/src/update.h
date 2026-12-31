#pragma once
#include <ArduinoJson.h>

void updateBegin(const char *version);
// Belongs into every turn of the loop. `driving` is during a run, `idle` while nobody uses the display either.
void updateLoop(bool driving, bool idle);
void updateInstall();
bool updateBusy();
// The newer version that can be installed, empty without one.
const char *updateOffer();
// The last attempt to install it since the start did not work.
bool updateMissed();
int updateProgress();
void updateDescribe(JsonObject status);
