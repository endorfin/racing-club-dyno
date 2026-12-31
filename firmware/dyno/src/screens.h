#pragma once
#include <LovyanGFX.hpp>

#include "app.h"

#define BAND 20

struct Menu {
  int brightness;
  const char *version;
};

struct View {
  int width;
  int height;
  Page page;
  Sheet sheet;
  Style style;
  const Meter *meter;
  const Session *session;
  Menu menu;
};

void screensBegin();
// Draws the part of the screen that starts at `top` into the band.
void screensDraw(lgfx::LGFX_Sprite &band, int top, const View &view);
void screensLogo(lgfx::LGFX_Sprite &band, int top, int width, int height);
// The tile of the menu at this place.
Tile menuTile(int width, int height, int x, int y);
