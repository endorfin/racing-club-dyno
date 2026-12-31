#pragma once
#include <Arduino.h>

#include "app.h"

#define BRIGHTNESS_MIN 10
#define BRIGHTNESS_MAX 100
#define BRIGHTNESS_STEP 10
// Millimetres
#define ROLLER_MIN 5
#define ROLLER_MAX 100
#define SLITS_MIN 2

enum class PanelChoice : uint8_t { Detect, ST7789, ILI9341 };

struct Settings {
  String ssid;
  String password;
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
