#include "app.h"

#include "screens.h"

// Below this it may be a hand that puts the car onto the roller.
#define SHOWN_SPEED 20
#define IDLE_MS (60 * 1000UL)
#define MENU_MS (20 * 1000UL)
#define WIFI_MS (5 * 60 * 1000UL)

static int sheetsOf(const Session &session) { return session.count > 1 && session.number ? 3 : 2; }

static uint32_t staysFor(Page page) {
  return page == Page::Menu ? MENU_MS : page == Page::Network ? WIFI_MS : IDLE_MS;
}

bool appFollow(App &app, Meter &meter, Session &session, uint32_t now) {
  if (meterFinished(meter)) {
    sessionAdd(session, meter.result);
    app = {Page::Result, Page::Result, 0, now};
    return true;
  }
  // The search for updates pauses the meter, which shows as rolling too and must not wake the idle screen.
  bool turning = app.page == Page::Idle ? meter.motion == Motion::Run : meter.motion != Motion::Rest;
  if (turning && app.page != Page::Menu && app.page != Page::Network) {
    app.touchedAt = now;
    if (app.page == Page::Idle) app.page = Page::Ready;
  }
  bool running = meter.motion == Motion::Run && (meter.speed >= SHOWN_SPEED || app.page == Page::Running);
  if (running && app.page != Page::Running) {
    app.before = app.page;
    app.page = Page::Running;
  }
  if (running) return false;
  if (app.page == Page::Running) app.page = app.before == Page::Result ? Page::Result : Page::Ready;
  else if (app.page != Page::Idle && now - app.touchedAt > staysFor(app.page)) {
    if (app.page == Page::Menu) app.page = Page::Ready;
    else app = {Page::Idle, Page::Idle, 0, now};
  }
  return false;
}

Tile appTap(App &app, const Session &session, int width, int height, int x, int y, bool offered, uint32_t now) {
  app.touchedAt = now;
  Tile tile = Tile::None;
  bool idle = app.page == Page::Idle;
  if (idle) app.page = Page::Ready;
  if (app.page == Page::Ready && offered && offerTapped(height, y)) return Tile::Update;
  if (idle) return Tile::None;
  if (app.page == Page::Result) app.turned = (app.turned + 1) % sheetsOf(session);
  else if (app.page == Page::Ready) app.page = Page::Menu;
  else if (app.page == Page::Network) app.page = Page::Ready;
  else if (app.page == Page::Menu) tile = menuTile(width, height, x, y);
  if (tile == Tile::Close) app.page = Page::Ready;
  if (tile == Tile::Network) app.page = Page::Network;
  return tile == Tile::Update && !offered ? Tile::None : tile;
}

Sheet appSheet(const App &app, const Session &session, Style style) {
  int turned = app.turned % sheetsOf(session);
  if (turned == 2) return Sheet::Middle;
  bool first = turned == 0;
  return first == (style == Style::Curve) ? Sheet::Curve : Sheet::Table;
}
