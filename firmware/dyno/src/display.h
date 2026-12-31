#pragma once
#include "screens.h"
#include "settings.h"

void displayBegin(const Settings &settings);
void displayApply(const Settings &settings);
void displayBrightness(const Settings &settings);
const char *displayPanel();
int displayWidth();
int displayHeight();
void displayRender(View &view);
