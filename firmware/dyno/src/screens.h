#pragma once
#include <LovyanGFX.hpp>

#include "app.h"

#define BAND 20
// The dial of the logo goes up and down once, see sweep().
#define SWEEP_MS 8000

// Texts are empty where there is nothing to tell.
struct Wifi {
  const char *ssid;
  const char *ip;
  const char *setupName;
  const char *setupPassword;
  const char *setupAddress;
  // A phone has joined the setup WLAN.
  bool guest;
};

struct Offer {
  const char *version;
  // The last attempt to install it did not work.
  bool missed;
  // Percent, negative while it is not being installed.
  int progress;
  // Looks for a newer version, nothing is measured meanwhile.
  bool looking;
  // A card over the start screen and the logo asks whether to install it.
  bool asks;
};

struct View {
  int width;
  int height;
  Page page;
  Sheet sheet;
  Style style;
  const Meter *meter;
  const Session *session;
  int brightness;
  const char *version;
  Wifi wifi;
  Offer offer;
  // Milliseconds since the logo came on.
  uint32_t logo;
  uint32_t now;
};

void screensBegin();
// Draws the part of the screen that starts at `top` into the band.
void screensDraw(lgfx::LGFX_Sprite &band, int top, const View &view);
// The sign for the menu is at this place, and so is the cross that closes it.
bool menuTapped(int width, int x, int y);
// The row of the menu at this place.
Tile menuTile(const Session &session, bool running, int width, int height, int x, int y);
// The tile of the settings at this place.
Tile settingsTile(int width, int height, int x, int y);
// The button of the card at this place.
Tile cardTile(int width, int height, int x, int y);
