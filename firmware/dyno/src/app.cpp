#include "app.h"

#include "screens.h"

// Below this it may be a hand that puts the car onto the roller.
#define SHOWN_SPEED 20
#define IDLE_MS (60 * 1000UL)
#define MENU_MS (20 * 1000UL)
#define WIFI_MS (5 * 60 * 1000UL)
#define CARD_MS 1000

static int sheetsOf(const Session &session) { return session.count > 1 && session.number ? 3 : 2; }

// Somebody has opened these, and they close by themselves, whatever the roller does.
static bool isOpened(Page page) {
  return page == Page::Menu || page == Page::RunMenu || page == Page::Settings || page == Page::Network;
}

static uint32_t staysFor(Page page) {
  if (page == Page::Start) return SWEEP_MS;
  return page == Page::Network ? WIFI_MS : isOpened(page) ? MENU_MS : IDLE_MS;
}

static bool isLogo(Page page) { return page == Page::Start || page == Page::Idle; }

bool appRunning(const App &app) { return app.page == Page::Running || app.page == Page::RunMenu; }

static void show(App &app, Page page, Page home, uint32_t now) {
  app.page = page;
  app.home = home;
  app.turned = 0;
  app.touchedAt = now;
}

static void goReady(App &app) { app.page = app.home = Page::Ready; }
static void goBack(App &app) { app.page = app.page == Page::RunMenu ? Page::Running : app.home; }

bool appFollow(App &app, Meter &meter, Session &session, uint32_t now) {
  if (meterFinished(meter)) {
    sessionAdd(session, meter.result);
    show(app, Page::Result, Page::Result, now);
    return true;
  }
  // The search for updates pauses the meter, which shows as rolling too and must not end the logo.
  bool turning = isLogo(app.page) ? meter.motion == Motion::Run : meter.motion != Motion::Rest;
  if (turning && !isOpened(app.page)) {
    app.touchedAt = now;
    if (isLogo(app.page)) app.page = Page::Ready;
  }
  bool running = meter.motion == Motion::Run && (meter.speed >= SHOWN_SPEED || appRunning(app));
  if (running != appRunning(app)) app.page = running ? Page::Running : app.home;
  if (app.page == Page::Idle || now - app.touchedAt <= staysFor(app.page)) return false;
  if (isOpened(app.page) && app.page != Page::Network) goBack(app);
  else show(app, app.page == Page::Start ? Page::Ready : Page::Idle, Page::Ready, now);
  return false;
}

void appWatchCard(App &app, const Offer &offer, uint32_t now) {
  bool covered = offer.asks && (app.page == Page::Ready || app.page == Page::Idle);
  if (!covered) app.uncoveredAt = now;
}

Tile appTap(App &app, Meter &meter, Session &session, int width, int height, int x, int y, const Offer &offer,
            uint32_t now) {
  app.touchedAt = now;
  bool logo = isLogo(app.page);
  if (logo) app.page = Page::Ready;
  if (app.page == Page::Ready && offer.asks) {
    return now - app.uncoveredAt > CARD_MS ? cardTile(width, height, x, y) : Tile::None;
  }
  if (logo) return Tile::None;
  Tile tile = Tile::None;
  switch (app.page) {
    case Page::Ready:
      app.page = Page::Menu;
      break;
    case Page::Running:
      if (menuTapped(width, x, y)) app.page = Page::RunMenu;
      break;
    case Page::Result:
      if (menuTapped(width, x, y)) app.page = Page::Menu;
      else app.turned = (app.turned + 1) % sheetsOf(session);
      break;
    case Page::Menu:
    case Page::RunMenu:
      tile = menuTile(session, app.page == Page::RunMenu, width, height, x, y);
      break;
    case Page::Settings:
      tile = settingsTile(width, height, x, y);
      break;
    case Page::Network:
      tile = Tile::Close;
      break;
    default:
      break;
  }
  switch (tile) {
    case Tile::Close:
      goBack(app);
      break;
    case Tile::Settings:
      app.page = Page::Settings;
      break;
    case Tile::Network:
      app.page = Page::Network;
      break;
    case Tile::Cancel:
      meterPause(meter);
      goReady(app);
      break;
    case Tile::Discard:
      sessionDiscard(session);
      goReady(app);
      break;
    case Tile::Clear:
      session = {};
      goReady(app);
      break;
    default:
      break;
  }
  return tile == Tile::Update && !offer.version[0] ? Tile::None : tile;
}

Sheet appSheet(const App &app, const Session &session, Style style) {
  int turned = app.turned % sheetsOf(session);
  if (turned == 2) return Sheet::Middle;
  bool first = turned == 0;
  return first == (style == Style::Curve) ? Sheet::Curve : Sheet::Table;
}
