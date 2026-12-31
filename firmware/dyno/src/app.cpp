#include "app.h"

#include "screens.h"

// Below this it may be a hand that puts the car onto the roller.
#define SHOWN_SPEED 20
#define RESULT_MS (60 * 1000UL)
#define MENU_MS (20 * 1000UL)

static int sheetsOf(const Session &session) { return session.count > 1 && session.number ? 3 : 2; }

bool appFollow(App &app, Meter &meter, Session &session, uint32_t now) {
  if (meterFinished(meter)) {
    sessionAdd(session, meter.result);
    app = {Page::Result, Page::Result, 0, now};
    return true;
  }
  bool running = meter.motion == Motion::Run && (meter.speed >= SHOWN_SPEED || app.page == Page::Running);
  if (running && app.page != Page::Running) {
    app.before = app.page;
    app.page = Page::Running;
  }
  if (running) return false;
  if (app.page == Page::Running) app.page = app.before == Page::Result ? Page::Result : Page::Ready;
  else if (app.page == Page::Result && now - app.touchedAt > RESULT_MS) app.page = Page::Ready;
  else if (app.page == Page::Menu && now - app.touchedAt > MENU_MS) app.page = Page::Ready;
  return false;
}

Tile appTap(App &app, const Session &session, int width, int height, int x, int y, uint32_t now) {
  app.touchedAt = now;
  if (app.page == Page::Result) app.turned = (app.turned + 1) % sheetsOf(session);
  if (app.page == Page::Menu) {
    Tile tile = menuTile(width, height, x, y);
    if (tile == Tile::Close) app.page = Page::Ready;
    return tile;
  }
  if (app.page == Page::Ready) app.page = Page::Menu;
  return Tile::None;
}

Sheet appSheet(const App &app, const Session &session, Style style) {
  int turned = app.turned % sheetsOf(session);
  if (turned == 2) return Sheet::Middle;
  bool first = turned == 0;
  return first == (style == Style::Curve) ? Sheet::Curve : Sheet::Table;
}
