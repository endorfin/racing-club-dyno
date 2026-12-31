#pragma once
#include <Arduino.h>

#include "settings.h"

// What the page shows; the loop writes it, the web server reads a copy.
struct DeviceSnapshot {
  char ssid[33];
  char ip[16];
  char panel[8];
  bool wifi;
  bool turned;
  uint8_t brightness;
  PanelChoice choice;
  bool mirrored;
  bool inverted;
  Style style;
  Gauge gauge;
};

enum class ActionKind : uint8_t { Config, Settings, Update, Scan };

// Requests from the web server; the loop carries them out, since only it may touch display and WLAN and knows of runs.
// Settings that are not mentioned are negative.
struct DeviceAction {
  ActionKind kind;
  char ssid[33];
  char password[65];
  int8_t turned;
  int8_t brightness;
  int8_t panel;
  int8_t mirrored;
  int8_t inverted;
  int8_t style;
  int8_t slits;
  float roller;
};

void deviceBegin();
void deviceWrite(const DeviceSnapshot &snapshot);
void deviceRead(DeviceSnapshot &snapshot);
// Whether somebody has the page open.
bool deviceWatched();
// During a run nothing is accepted: carried out at its end, it could restart the board before the result is seen.
void deviceBusy(bool busy);
bool devicePost(const DeviceAction &action);
bool deviceTake(DeviceAction &action);
String deviceScan();
void deviceScanned(const String &networks);
