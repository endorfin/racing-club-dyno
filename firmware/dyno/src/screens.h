#pragma once
#include <LovyanGFX.hpp>

#include "app.h"

#define BAND 20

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
  // Milliseconds since the idle screen came on.
  uint32_t idle;
};

void screensBegin();
// Draws the part of the screen that starts at `top` into the band.
void screensDraw(lgfx::LGFX_Sprite &band, int top, const View &view);
void screensLogo(lgfx::LGFX_Sprite &band, int top, int width, int height);
// The tile of the menu at this place.
Tile menuTile(int width, int height, int x, int y);
bool offerTapped(int height, int y);
