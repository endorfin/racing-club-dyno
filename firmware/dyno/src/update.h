#pragma once
#include <ArduinoJson.h>

void updateBegin(const char *version);
// Belongs into every turn of the loop. `driving` is during a run, `idle` while nobody uses the display either.
void updateLoop(bool driving, bool idle);
void updateInstall();
bool updateBusy();
// Asks for the memory of Bluetooth; updateGiveMemory() says that it is free.
bool updateNeedsMemory();
void updateGiveMemory();
// Looks for a newer version right now.
bool updateLooking();
// The newer version that can be installed, empty without one and while it looks for the next.
const char *updateOffer();
// Whether the display should ask for it: not after updatePostpone(), until the next search has found it again.
bool updateAsks();
void updatePostpone();
// The last attempt to install it did not work, or the board went back to the old version.
bool updateMissed();
int updateProgress();
void updateDescribe(JsonObject status);
