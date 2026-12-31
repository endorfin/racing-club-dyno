#pragma once
#include <Arduino.h>

#include "app.h"

enum class PanelChoice : uint8_t { Detect, ST7789, ILI9341 };

struct Settings {
  // The board lies on its long side, turned by 180 degrees or not.
  bool turned;
  uint8_t brightness;
  PanelChoice panel;
  bool mirrored;
  bool inverted;
  Style style;
  Gauge gauge;
};

void settingsLoad(Settings &settings);
void settingsSave(const Settings &settings);
