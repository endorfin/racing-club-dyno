#pragma once
#include "session.h"

enum class Style : uint8_t { Curve, Dial };
enum class Page : uint8_t { Ready, Running, Result, Menu, Network, Idle };
enum class Sheet : uint8_t { Curve, Table, Middle };
enum class Tile : uint8_t { None, Brightness, Turn, Style, Network, Update, Close };

// Which screen is on, from what the meter sees and what is tapped.
struct App {
  Page page;
  // Where to go back to if it was no run.
  Page before;
  uint8_t turned;
  // The last tap or turn of the roller, or when the idle screen came on.
  uint32_t touchedAt;
};

// True when a run has just been finished.
bool appFollow(App &app, Meter &meter, Session &session, uint32_t now);
// What a tap at this place asks for.
Tile appTap(App &app, const Session &session, int width, int height, int x, int y, bool offered, uint32_t now);
Sheet appSheet(const App &app, const Session &session, Style style);
