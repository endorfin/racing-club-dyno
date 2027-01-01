#include <LovyanGFX.hpp>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

#include <string>

#include "../firmware/dyno/src/demo.h"
#include "../firmware/dyno/src/live.h"
#include "../firmware/dyno/src/screens.h"
#include "drive.h"

static int failures = 0;
#define CHECK(what)                                  \
  if (!(what)) {                                     \
    printf("FAILED line %d: %s\n", __LINE__, #what); \
    failures++;                                      \
  }

// The main loop of the board has 8 KB of stack, and drawing a screen starts 1 KB down.
#define STACK_MAX 6000

using Speed = std::function<double(double)>;

static Speed car(double top, double tau) {
  return [=](double t) { return t <= 0 ? 0 : top * (1 - exp(-t / tau)); };
}
// Full throttle until `off`, then the roller runs out.
static Speed lifted(double top, double tau, double off) {
  return [=](double t) { return t < off ? car(top, tau)(t) : fmax(0, car(top, tau)(off) - (t - off) * 60); };
}

static Meter meter;

static const Offer NO_OFFER = {"", false, -1}, OFFER = {"0.3.0", false, -1}, ASKS = {"0.3.0", false, -1, false, true};

static void fresh(Drive &drive) {
  meterBegin(meter, drive.gauge);
  meterIdle(meter, 600000);
}

static double off(int i, const Speed &speed) { return fabs(meter.result.figures.sprint[i] - reached(speed, TARGET[i], 30)); }

static void accuracy() {
  std::mt19937 random(3);
  std::uniform_real_distribution<double> phase(0, 1);
  std::normal_distribution<double> slit(0, 0.1);
  for (int run = 0; run < 24; run++) {
    Drive drive;
    drive.phase = phase(random);
    drive.random.seed(run);
    drive.duty = run % 3 == 0 ? 0.3 : 0.5;
    drive.chatter = run % 2 ? 0.3 : 0;
    for (int i = 0; i < 12; i++) drive.slit.push_back(slit(random));
    if (run % 4 == 0) drive.clock = 0xFFFFFFFF - 3000000;
    Speed speed = run % 2 ? car(262, 6.35) : car(300, 2.96);
    fresh(drive);
    CHECK(give(meter, drive.edges(speed, run % 2 ? 32 : 18)));
    CHECK(meter.result.verdict == Verdict::Counts);
    for (int i = 0; i < TARGETS; i++) CHECK(off(i, speed) < 0.015);
    CHECK(fabs(meter.result.figures.top - speed(secondsOf(meter.result))) < 1);
    CHECK((meter.glitches > 100) == (drive.chatter > 0));
    CHECK(meter.extra == 0 && meter.missed == 0);
  }
}

static void matchedRoller() {
  Drive drive;
  drive.gauge.roller = 19.76f;
  Speed speed = car(260, 2.96);
  std::vector<Drive::Edge> edges = drive.edges(speed, 18);
  Drive assumed;
  fresh(assumed);
  CHECK(give(meter, edges));
  long shown = lroundf(meter.result.figures.top), real = lround(speed(secondsOf(meter.result)));
  CHECK(real - shown == 10);
  assumed.gauge.roller = assumed.gauge.roller * real / shown;
  fresh(assumed);
  CHECK(give(meter, edges));
  CHECK(fabs(meter.result.figures.top - speed(secondsOf(meter.result))) < 1);
  for (int i = 0; i < TARGETS; i++) CHECK(off(i, speed) < 0.03);
}

// A slit that is not seen or seen twice must not shift the others.
static void lostPulses() {
  Drive drive;
  Speed speed = car(262, 6.35);
  auto edges = drive.edges(speed, 32);
  edges.erase(edges.begin() + 1600, edges.begin() + 1602);
  edges.erase(edges.begin() + 2400, edges.begin() + 2402);
  Drive::Edge first = edges[3000], second = edges[3001];
  uint32_t third = (second.at - first.at) / 3;
  edges.insert(edges.begin() + 3001, {{first.at + third, !first.level}, {first.at + 2 * third, first.level}});
  fresh(drive);
  CHECK(give(meter, edges));
  CHECK(meter.missed == 2 && meter.extra == 1);
  for (int i = 0; i < TARGETS; i++) CHECK(off(i, speed) < 0.015);
  // Several in a row are filled in too. During the first pulses that costs the start some accuracy, but not the run.
  for (int from : {2, 4, 6, 8, 12, 16, 24, 40, 900, 4000}) {
    for (int count = 1; count <= 3; count++) {
      auto gaps = drive.edges(speed, 32);
      gaps.erase(gaps.begin() + from, gaps.begin() + from + 2 * count);
      fresh(drive);
      CHECK(give(meter, gaps) && meter.result.verdict == Verdict::Counts);
      CHECK(meter.extra <= 2);
      for (int i = 0; i < TARGETS; i++) CHECK(off(i, speed) < (from < 16 ? 0.3 : 0.015));
      if (from >= 40) CHECK(meter.missed == count && meter.extra == 0);
    }
  }
}

// Runs with the real car, throttle held until the end. The first two were recorded while the levels still came from
// the capture unit, where every hundredth is wrong, and once ended after two seconds. The others once ended at a wave
// in the speed, although the throttle was held until 16, 25 and 22 seconds.
static void realRuns(const char *folder) {
  struct {
    const char *name;
    Verdict verdict;
    float sprint[TARGETS], top, seconds;
    int missed;
  } runs[] = {{"235-kmh", Verdict::Lifted, {2.400f, 4.424f, 6.936f}, 234.4f, 9.7f, 22},
              {"212-kmh", Verdict::Lifted, {2.329f, 4.218f, 6.794f}, 212.1f, 7.5f, 19},
              {"267-kmh", Verdict::Counts, {2.428f, 4.339f, 6.915f}, 265.7f, 15.8f, 0},
              {"315-kmh", Verdict::Counts, {2.522f, 4.434f, 6.940f}, 314.0f, 25.2f, 0},
              {"288-kmh", Verdict::Counts, {2.518f, 4.462f, 7.027f}, 287.7f, 20.5f, 0}};
  for (auto &run : runs) {
    auto edges = recorded((std::string(folder) + "/" + run.name + ".txt").c_str());
    CHECK(edges.size() > 3000);
    if (edges.empty()) continue;
    Drive drive;
    fresh(drive);
    CHECK(replay(meter, edges));
    const Figures &figures = meter.result.figures;
    CHECK(meter.result.verdict == run.verdict);
    for (int i = 0; i < TARGETS; i++) CHECK(fabsf(figures.sprint[i] - run.sprint[i]) < 0.005f);
    CHECK(fabsf(figures.top - run.top) < 0.5f && fabsf(secondsOf(meter.result) - run.seconds) < 0.15f);
    CHECK(run.missed ? abs(meter.missed - run.missed) <= 2 && meter.extra <= 1 : !meter.missed && !meter.extra);
  }
}

static void aborted() {
  Drive drive;
  Speed speed = lifted(262, 6.35, 5);
  fresh(drive);
  CHECK(give(meter, drive.edges(speed, 12)));
  CHECK(meter.result.verdict == Verdict::Lifted);
  CHECK(off(TO_100, speed) < 0.015 && isnan(meter.result.figures.sprint[TO_150]) && isnan(meter.result.figures.pull));
  CHECK(fabs(meter.result.figures.top - speed(4.99)) < 2 && fabs(secondsOf(meter.result) - 5) < 0.2);
  CHECK(meter.motion == Motion::Rest);
  // From ten seconds on lifting is the usual end.
  for (double off : {9.5, 10.5, 14.0, 20.0}) {
    Speed late = lifted(262, 6.35, off);
    fresh(drive);
    CHECK(give(meter, drive.edges(late, off + 7)));
    CHECK(meter.result.verdict == (off < 10 ? Verdict::Lifted : Verdict::Counts));
    CHECK(fabs(meter.result.figures.top - late(off - 0.01)) < 3 && fabs(secondsOf(meter.result) - off) < 0.15);
  }
  // The speed sags for a moment, but the throttle is held until there is nothing left to gain.
  for (double from : {4, 12}) {
    Speed sagging = [=](double t) { return car(262, 6.35)(t) * (t > from && t < from + 0.7 ? 0.93 : 1); };
    fresh(drive);
    CHECK(give(meter, drive.edges(sagging, 32)) && meter.result.verdict == Verdict::Counts);
    CHECK(secondsOf(meter.result) > 18);
  }
  // A real car gains speed in waves. That it does not get faster for a second is not the end.
  Speed waves = [](double t) { return car(323, 8.5)(t) + (t > 2 ? 2 * sin(t * 2 * M_PI / 2.4) : 0); };
  fresh(drive);
  CHECK(give(meter, drive.edges(waves, 40)) && meter.result.verdict == Verdict::Counts);
  CHECK(secondsOf(meter.result) > 22 && meter.result.figures.top > 300);
}

static void noRun() {
  Drive drive;
  // A hand puts the car onto the roller.
  fresh(drive);
  CHECK(!give(meter, drive.edges([](double t) { return t < 0.4 ? 12 : 0; }, 1)));
  CHECK(meter.motion == Motion::Rest && meter.speed == 0);
  // Creeping first is no standing start, and there is none without a rest.
  Speed creeping = [](double t) { return t < 3 ? 6 : 6 + car(256, 3)(t - 3); };
  CHECK(!give(meter, drive.edges(creeping, 16), false));
  CHECK(meter.motion == Motion::Rolling);
  meterIdle(meter, 600000);
  drive.clock = 40000000;
  CHECK(give(meter, drive.edges(car(256, 3), 20)));
  CHECK(meter.result.verdict == Verdict::Counts && off(1, car(256, 3)) < 0.015);
  // Throttle again while the roller still turns.
  Speed twice = [](double t) { return t < 8 ? lifted(262, 6.35, 5)(t) : 40 + car(200, 3)(t - 8); };
  drive.clock = 80000000;
  int finished = 0;
  auto edges = drive.edges(twice, 20);
  for (auto &edge : edges) {
    meterEdge(meter, edge.at, edge.level);
    finished += meterFinished(meter);
  }
  CHECK(finished == 1);
  // After an update that did not work the car may still be on the throttle.
  fresh(drive);
  meterPause(meter);
  CHECK(!give(meter, drive.edges(car(256, 3), 20)));
  CHECK(meter.motion == Motion::Rest && give(meter, drive.edges(car(256, 3), 20)));
}

static Result resultOf(double top, double tau, double seconds = 34, double phase = 0.4) {
  Drive drive;
  drive.phase = phase;
  fresh(drive);
  give(meter, drive.edges(car(top, tau), seconds));
  return meter.result;
}

static void measurement() {
  static Session session;
  session = {};
  Result slow = resultOf(255, 6.75), quick = resultOf(262, 6.35), middle = resultOf(258, 6.5);
  Result early = slow;
  early.verdict = Verdict::Lifted;
  CHECK(sessionNext(session) == 1);
  sessionAdd(session, slow);
  CHECK(session.number == 1 && sessionNext(session) == 2 && !session.hasBefore);
  sessionAdd(session, early);
  CHECK(session.number == 0 && session.count == 1 && sessionNext(session) == 2 && session.hasBefore);
  sessionAdd(session, quick);
  sessionAdd(session, middle);
  CHECK(session.number == 3 && session.count == 3 && sessionNext(session) == 1);
  Figures value, spread;
  sessionMiddle(session, value, spread);
  CHECK(value.sprint[TO_100] == middle.figures.sprint[TO_100] && value.top == middle.figures.top);
  CHECK(fabsf(spread.sprint[TO_100] - (slow.figures.sprint[TO_100] - quick.figures.sprint[TO_100]) / 2) < 1e-4f);
  sessionAdd(session, quick);
  CHECK(session.number == 1 && session.count == 1);
  // Two of three did not get that far.
  session.count = 3;
  session.tries[0].sprint[TO_200] = session.tries[1].sprint[TO_200] = NAN;
  sessionMiddle(session, value, spread);
  CHECK(isnan(value.sprint[TO_200]) && !isnan(value.sprint[TO_100]));
}

static void pages() {
  static Session session;
  session = {};
  App app = {};
  Drive drive;
  fresh(drive);
  auto edges = drive.edges(car(262, 3), 20);
  CHECK(!appFollow(app, meter, session, 0) && app.page == Page::Ready);
  auto tap = [&](int x, int y, uint32_t now) { return appTap(app, meter, session, 320, 240, x, y, NO_OFFER, now); };
  CHECK(tap(10, 230, 1000) == Tile::None && app.page == Page::Menu);
  CHECK(tap(10, 100, 2000) == Tile::Settings && app.page == Page::Settings);
  CHECK(tap(10, 10, 2000) == Tile::Style && tap(160, 10, 2000) == Tile::Brightness);
  CHECK(tap(310, 10, 2000) == Tile::Turn && tap(160, 230, 2000) == Tile::None);
  CHECK(appTap(app, meter, session, 320, 240, 160, 230, OFFER, 2000) == Tile::Update && app.page == Page::Settings);
  appFollow(app, meter, session, 23000);
  CHECK(app.page == Page::Ready);
  tap(10, 10, 30000);
  tap(10, 100, 30000);
  CHECK(tap(310, 200, 30000) == Tile::Close && app.page == Page::Ready);
  // Setting up the WLAN with a phone takes longer than a look at the menu.
  tap(10, 10, 30000);
  tap(10, 100, 30000);
  CHECK(tap(160, 200, 30000) == Tile::Network && app.page == Page::Network);
  appFollow(app, meter, session, 200000);
  CHECK(app.page == Page::Network);
  CHECK(tap(160, 200, 200000) == Tile::Close && app.page == Page::Ready);
  // The card lies over the start screen, so nothing but its buttons can be reached.
  auto card = [&](int x, int y) { return appTap(app, meter, session, 320, 240, x, y, ASKS, 200000); };
  CHECK(card(200, 153) == Tile::Update && card(90, 153) == Tile::Later && app.page == Page::Ready);
  CHECK(card(300, 15) == Tile::None && card(160, 80) == Tile::None && card(10, 153) == Tile::None);
  CHECK(app.page == Page::Ready);
  CHECK(appTap(app, meter, session, 320, 240, 10, 200, OFFER, 200000) == Tile::None && app.page == Page::Menu);
  CHECK(card(300, 15) == Tile::Close && app.page == Page::Ready);
  tap(10, 100, 200000);
  // A run closes the menu and shows its result.
  bool finished = false, shown = false;
  for (auto &edge : edges) {
    meterEdge(meter, edge.at, edge.level);
    finished |= appFollow(app, meter, session, 210000);
    shown |= app.page == Page::Running;
  }
  CHECK(shown && finished && app.page == Page::Result && session.number == 1);
  CHECK(appSheet(app, session, Style::Curve) == Sheet::Curve && appSheet(app, session, Style::Dial) == Sheet::Table);
  // Taking the car off the roller turns it as well, the result stays.
  meterIdle(meter, 600000);
  shown = false;
  for (auto &edge : drive.edges([](double t) { return t < 0.4 ? 35 : 0; }, 1)) {
    meterEdge(meter, edge.at, edge.level);
    CHECK(!appFollow(app, meter, session, 210500));
    shown |= app.page == Page::Running;
  }
  CHECK(shown);
  meterIdle(meter, 600000);
  CHECK(!appFollow(app, meter, session, 210600) && app.page == Page::Result && session.count == 1);
  tap(10, 10, 211000);
  CHECK(appSheet(app, session, Style::Curve) == Sheet::Table && appSheet(app, session, Style::Dial) == Sheet::Curve);
  tap(10, 10, 212000);
  CHECK(appSheet(app, session, Style::Curve) == Sheet::Curve);
  sessionAdd(session, session.last);
  tap(10, 10, 213000);
  tap(10, 10, 214000);
  CHECK(appSheet(app, session, Style::Curve) == Sheet::Middle && appSheet(app, session, Style::Dial) == Sheet::Middle);
  appFollow(app, meter, session, 275000);
  CHECK(app.page == Page::Idle);
}

static void menus() {
  static Session session;
  session = {};
  App app = {};
  Drive drive;
  uint32_t now = 0;
  auto edges = drive.edges(car(262, 3), 20);
  auto follow = [&] { return appFollow(app, meter, session, now); };
  auto tap = [&](int x, int y) { return appTap(app, meter, session, 320, 240, x, y, NO_OFFER, now); };
  auto sign = [&] { return tap(300, 15); };
  size_t next = 0;
  auto goOn = [&](double share) {
    bool finished = false;
    for (; next < edges.size() * share; next++) {
      meterEdge(meter, edges[next].at, edges[next].level);
      finished |= follow();
    }
    return finished;
  };
  auto run = [&](double share) {
    fresh(drive);
    next = 0;
    return goOn(share);
  };
  auto rest = [&] {
    meterIdle(meter, 600000);
    return follow();
  };
  // The sign opens the menu of the run, a tap beside it does nothing, and the run goes on behind it.
  run(0.2);
  CHECK(tap(100, 100) == Tile::None && app.page == Page::Running);
  sign();
  CHECK(app.page == Page::RunMenu && !follow() && app.page == Page::RunMenu && appRunning(app));
  CHECK(tap(100, 200) == Tile::Close && app.page == Page::Running);
  sign();
  CHECK(sign() == Tile::Close && app.page == Page::Running);
  sign();
  now += 21000;
  follow();
  CHECK(app.page == Page::Running);
  // Who taps twice, a bit too low, does not cancel it.
  CHECK(tap(300, 40) == Tile::None && app.page == Page::Running);
  // Cancelled, it leaves no result, and the next run needs a rest first.
  sign();
  CHECK(tap(100, 80) == Tile::Cancel && app.page == Page::Ready && !appRunning(app));
  CHECK(!goOn(1) && app.page == Page::Ready);
  CHECK(!rest() && !session.hasLast && session.count == 0);
  // A run that ends shows its result, even if its menu is open.
  run(0.2);
  sign();
  CHECK(goOn(1) && app.page == Page::Result && session.number == 1);
  rest();
  // From the result through the menu and the settings and back, with another style on the way.
  sign();
  CHECK(app.page == Page::Menu && tap(100, 60) == Tile::Style && app.page == Page::Menu);
  CHECK(tap(100, 210) == Tile::Settings && app.page == Page::Settings);
  CHECK(tap(310, 200) == Tile::Close && app.page == Page::Result);
  sign();
  CHECK(sign() == Tile::Close && app.page == Page::Result && app.turned == 0);
  sign();
  now += 21000;
  follow();
  CHECK(app.page == Page::Result);
  // All three runs can be taken back, although only the last two curves are kept.
  CHECK(run(1) && session.number == 2);
  rest();
  CHECK(run(1) && session.number == 3);
  rest();
  sign();
  CHECK(tap(100, 110) == Tile::Discard && session.count == 2 && session.number == 2 && session.hasLast);
  sign();
  CHECK(tap(100, 110) == Tile::Discard && app.page == Page::Ready);
  CHECK(session.count == 1 && session.number == 1 && sessionNext(session) == 2);
  CHECK(!session.hasLast && !session.hasBefore);
  sign();
  CHECK(tap(100, 110) == Tile::Discard && session.count == 0 && !session.hasLast && sessionNext(session) == 1);
  // Nothing is left to take back, so the settings move up.
  sign();
  CHECK(tap(100, 160) == Tile::None && tap(100, 110) == Tile::Settings);
  tap(310, 200);
  CHECK(app.page == Page::Ready);
  // A run that does not count cannot be taken back, but all of them can be cleared.
  CHECK(run(1));
  rest();
  Result early = session.last;
  early.verdict = Verdict::Lifted;
  sessionAdd(session, early);
  sign();
  CHECK(tap(100, 110) == Tile::Clear && app.page == Page::Ready && !session.hasLast && session.count == 0);
  // The first of a new series gives its place back, the old series is over.
  for (int i = 0; i < 4; i++) sessionAdd(session, meter.result);
  sessionDiscard(session);
  CHECK(session.count == 0 && session.number == 0 && session.hasLast && sessionNext(session) == 1);
}

static void starting() {
  static Session session;
  session = {};
  Drive drive;
  fresh(drive);
  const App start = {Page::Start, Page::Ready, 0, 1200};
  App app = start;
  // The logo runs through once, then a minute of the start screen follows.
  appFollow(app, meter, session, 1200 + SWEEP_MS);
  CHECK(app.page == Page::Start);
  appFollow(app, meter, session, 1201 + SWEEP_MS);
  CHECK(app.page == Page::Ready);
  appFollow(app, meter, session, 61000 + SWEEP_MS);
  CHECK(app.page == Page::Ready);
  appFollow(app, meter, session, 61300 + SWEEP_MS);
  CHECK(app.page == Page::Idle);
  // A tap skips it and does nothing else. The meter is not at rest yet when the board starts, which does not end it.
  app = start;
  meterPause(meter);
  appFollow(app, meter, session, 1300);
  CHECK(app.page == Page::Start);
  CHECK(appTap(app, meter, session, 320, 240, 300, 15, NO_OFFER, 2000) == Tile::None && app.page == Page::Ready);
  // So does a run, and it counts.
  app = start;
  fresh(drive);
  bool finished = false, shown = false;
  for (auto &edge : drive.edges(car(262, 3), 20)) {
    meterEdge(meter, edge.at, edge.level);
    finished |= appFollow(app, meter, session, 1300);
    shown |= app.page == Page::Running;
  }
  CHECK(shown && finished && app.page == Page::Result && session.number == 1);
}

// Whoever taps while the card comes up meant something else.
static void covered() {
  static Session session;
  session = {};
  Drive drive;
  fresh(drive);
  App app = {};
  auto turn = [&](const Offer &offer, uint32_t now) {
    appFollow(app, meter, session, now);
    appWatchCard(app, offer, now);
  };
  auto install = [&](uint32_t now) { return appTap(app, meter, session, 320, 240, 200, 153, ASKS, now); };
  // The search ends on the start screen.
  turn(NO_OFFER, 10000);
  turn(ASKS, 10100);
  CHECK(install(10900) == Tile::None && app.page == Page::Ready);
  CHECK(install(11100) == Tile::Update);
  // The same on the idle screen: the tap wakes it up, the card is still there.
  app = {Page::Idle, Page::Ready, 0, 20000};
  turn(NO_OFFER, 30000);
  turn(ASKS, 30100);
  CHECK(install(30200) == Tile::None && app.page == Page::Ready);
  turn(ASKS, 31100);
  CHECK(install(31200) == Tile::Update);
  // The settings are closed with two taps.
  app.page = Page::Settings;
  turn(ASKS, 40000);
  CHECK(appTap(app, meter, session, 320, 240, 260, 160, ASKS, 40010) == Tile::Close && app.page == Page::Ready);
  turn(ASKS, 40100);
  CHECK(appTap(app, meter, session, 320, 240, 260, 160, ASKS, 40300) == Tile::None);
  // A result gives way to the idle screen.
  app = {Page::Result, Page::Result, 0, 50000};
  turn(ASKS, 109900);
  turn(ASKS, 110100);
  CHECK(app.page == Page::Idle && install(110200) == Tile::None);
  // From the start screen to the idle screen the card was there all the time.
  turn(ASKS, 112000);
  turn(ASKS, 171000);
  CHECK(app.page == Page::Idle && install(171100) == Tile::Update);
}

static void idling() {
  static Session session;
  session = {};
  App app = {};
  Drive drive;
  fresh(drive);
  auto follow = [&](uint32_t now) { return appFollow(app, meter, session, now); };
  auto tap = [&](int y, const Offer &offer, uint32_t now) {
    return appTap(app, meter, session, 320, 240, 160, y, offer, now);
  };
  auto turn = [&](const Speed &speed, double seconds, uint32_t now) {
    bool finished = false;
    for (auto &edge : drive.edges(speed, seconds)) {
      meterEdge(meter, edge.at, edge.level);
      finished |= follow(now);
    }
    meterIdle(meter, 600000);
    return finished | follow(now);
  };
  follow(59000);
  CHECK(app.page == Page::Ready);
  follow(61000);
  CHECK(app.page == Page::Idle && app.touchedAt == 61000);
  // The first tap only brings the start screen back.
  CHECK(tap(100, NO_OFFER, 70000) == Tile::None && app.page == Page::Ready);
  follow(129000);
  CHECK(app.page == Page::Ready);
  follow(131000);
  CHECK(app.page == Page::Idle);
  // The card with the update works here at once.
  CHECK(tap(153, ASKS, 140000) == Tile::Update);
  follow(201000);
  CHECK(app.page == Page::Idle);
  // Putting the car onto the roller wakes it up for another minute.
  CHECK(!turn([](double t) { return t < 0.4 ? 15 : 0; }, 1, 300000) && app.page == Page::Ready);
  follow(359000);
  CHECK(app.page == Page::Ready);
  follow(361000);
  CHECK(app.page == Page::Idle);
  // The search for updates keeps the meter from measuring, but nobody is there.
  meterPause(meter);
  follow(362000);
  CHECK(app.page == Page::Idle);
  meterIdle(meter, 600000);
  // Full throttle straight away counts like any other run.
  CHECK(turn(car(262, 3), 20, 400000) && app.page == Page::Result && session.count == 1);
  follow(461000);
  CHECK(app.page == Page::Idle);
  tap(100, NO_OFFER, 470000);
  tap(100, NO_OFFER, 471000);
  CHECK(app.page == Page::Menu);
  follow(492000);
  CHECK(app.page == Page::Ready);
  follow(532000);
  CHECK(app.page == Page::Idle);
  // The result stays for as long as the throttle is held, and a minute longer.
  for (auto &edge : drive.edges(car(262, 3), 20)) {
    meterEdge(meter, edge.at, edge.level);
    follow(600000);
  }
  CHECK(app.page == Page::Result && meter.motion == Motion::Rolling);
  follow(700000);
  CHECK(app.page == Page::Result);
  meterIdle(meter, 600000);
  follow(759000);
  CHECK(app.page == Page::Result);
  follow(761000);
  CHECK(app.page == Page::Idle);
  // The WLAN closes after its five minutes, no matter what the roller does, and the dial starts from zero.
  for (int y : {100, 100, 200}) tap(y, NO_OFFER, 800000);
  CHECK(app.page == Page::Settings && tap(200, NO_OFFER, 800000) == Tile::Network && app.page == Page::Network);
  turn([](double t) { return t < 0.4 ? 15 : 0; }, 1, 1000000);
  CHECK(app.page == Page::Network);
  follow(1101000);
  CHECK(app.page == Page::Idle && app.touchedAt == 1101000);
}

static void demonstration() {
  static Session session;
  session = {};
  App app = {};
  Drive drive;
  meterBegin(meter, drive.gauge);
  demoStart(0);
  int finished = 0;
  for (uint32_t now = 0; now < 100000; now += 60) {
    demoFeed(meter, now * 1000);
    finished += appFollow(app, meter, session, now);
  }
  demoStop();
  CHECK(finished == 3 && session.count == 3);
  CHECK(fabsf(session.tries[1].sprint[TO_100] + 4.1f * logf(1 - 100 / 262.0f)) < 0.01f);
}

// The Racing Club at the other end of the connection, which does not get every seventh message.
struct Listener {
  Live live = {};
  size_t room;
  double now = 0, judgedAt = 0;
  int attempts = 0;
  std::string heard;
  std::string result;
  std::vector<int> curve;
  // The recalculated curve that follows the result.
  std::vector<int> whole;

  void take(const std::string &message) {
    CHECK(message.size() <= room);
    std::string kind = message.substr(0, message.find(':')), content = message.substr(message.find(':') + 1);
    if (kind == "MSG_CURVE") {
      CHECK(std::stoul(content) == curve.size());
      for (size_t comma = content.find(','); comma != std::string::npos; comma = content.find(',', comma + 1)) {
        curve.push_back(std::stoi(content.substr(comma + 1)));
      }
      return;
    }
    if (!result.empty() && whole.empty()) whole = curve;
    curve.clear();
    if (kind == "MSG_RUN") {
      result = content + ",";
      judgedAt = now;
    }
    heard += (heard.empty() ? "" : " ") + content.substr(0, content.find(','));
  }

  void listen(const App &app, const Session &session) {
    char text[245];
    Live next = live;
    while (liveNext(next, meter, app, session, text, room) && ++attempts % 7) {
      take(text);
      live = next;
    }
  }

  bool holds(const std::string &pair) const { return result.find("," + pair + ",") != std::string::npos; }
  bool names(const std::string &name) const { return result.find("," + name + "=") != std::string::npos; }
};

// In seconds after the start of the run.
struct Gap {
  double from, to;
};

// Drives once and lets the Racing Club listen, from the start or only after some seconds. In the gap it is not there.
// The taps come two seconds into the run, one per turn of the loop.
static Listener told(const Speed &speed, double seconds, size_t room, double from, Session &session,
                     Gap gap = {1000, 0}, std::vector<std::pair<int, int>> taps = {}) {
  Listener listener;
  listener.room = room;
  App app = {};
  Drive drive;
  fresh(drive);
  auto edges = drive.edges(speed, seconds);
  uint32_t start = drive.clock - 100000, taken = start;
  size_t next = 0;
  meter.level = !edges[0].level;
  uint32_t end = std::max(edges.back().at + 1000000, drive.clock + (uint32_t)((gap.to + 1) * 1e6));
  for (uint32_t now = start; now < end; now += 1050) {
    double at = listener.now = (int32_t)(now - drive.clock) / 1e6;
    if (at >= gap.from && at < gap.to) {
      liveLost(listener.live);
    } else if (!listener.live.on && at >= from) {
      listener.curve.clear();
      liveStart(listener.live, app);
    }
    for (; next < edges.size() && edges[next].at <= now; next++, taken = now) meterEdge(meter, edges[next].at, edges[next].level);
    meterIdle(meter, next ? now - taken : 600000);
    if (appFollow(app, meter, session, now / 1000)) {
      CHECK(!listener.live.on || listener.curve.size() > 0);
      liveResult(listener.live);
    }
    if (at > 2 && !taps.empty()) {
      appTap(app, meter, session, 320, 240, taps[0].first, taps[0].second, NO_OFFER, now / 1000);
      taps.erase(taps.begin());
    }
    listener.listen(app, session);
  }
  return listener;
}

static bool complete(const Listener &listener, const Result &result) {
  return listener.whole == std::vector<int>(result.curve, result.curve + result.points);
}

// The run ends by itself after about 15 seconds, and its result stays on the display for a minute.
static void interrupted() {
  static Session session;
  auto heard = [](Gap gap, bool whole, size_t room = 244) {
    session = {};
    Listener club = told(car(262, 3), 20, room, -0.1, session, gap);
    CHECK(session.last.points > 100 && complete(club, session.last) == whole);
    return club.heard;
  };
  CHECK(heard({5, 8}, true) == "ready run run counts rolling ready");
  CHECK(heard({5, 30}, true) == "ready run counts ready");
  CHECK(heard({5, 90}, false) == "ready run ready");
  CHECK(heard({30, 32}, true) == "ready run counts rolling ready ready");
  CHECK(heard({-0.05, 30}, false) == "ready ready");
  // Cut off between the judgement and the end of the curve, the run already counts there.
  double judgedAt = told(car(262, 3), 20, 20, -0.1, session).judgedAt;
  CHECK(heard({judgedAt + 0.005, judgedAt + 1}, false, 20) == "ready run counts rolling ready");
}

static void live() {
  static Session session;
  session = {};
  char text[245];
  Live off = {};
  CHECK(!liveNext(off, meter, {}, session, text, 244));
  auto number = [](float value) { return std::to_string(lroundf(value)); };
  for (size_t room : {244, 180, 20}) {
    for (double from : {-0.1, 6.0}) {
      Listener app = told(car(262, 3), 20, room, from, session);
      const Figures &figures = session.last.figures;
      CHECK(complete(app, session.last));
      CHECK(app.heard == (from < 0 ? "ready run counts rolling ready" : "run counts rolling ready"));
      if (room == 20) continue;
      CHECK(app.holds("points=" + number(session.last.points)) && app.holds("top=" + number(figures.top * 10)));
      CHECK(app.holds("0-100=" + number(figures.sprint[TO_100] * 1000)));
      CHECK(app.holds("0-200=" + number(figures.sprint[TO_200] * 1000)));
      CHECK(app.holds("100-200=" + number(figures.pull * 1000)));
    }
  }
  Listener early = told(lifted(262, 6.35, 5), 12, 244, -0.1, session);
  CHECK(early.heard == "ready run lifted rolling ready" && early.names("0-100") && !early.names("0-150"));
  CHECK(complete(early, session.last));
  // The menu of the run does not disturb the curve, and a cancelled run has no result.
  Listener looked = told(car(262, 3), 20, 244, -0.1, session, {1000, 0}, {{300, 15}});
  CHECK(looked.heard == "ready run counts rolling ready" && complete(looked, session.last));
  Listener cancelled = told(car(262, 3), 20, 244, -0.1, session, {1000, 0}, {{300, 15}, {100, 80}});
  CHECK(cancelled.heard == "ready run rolling ready" && cancelled.result.empty());
  // Taken back before it was told, or cancelled while the connection was gone, nothing of it follows.
  Live taken = {true, Told::Run, 0, true, false}, gone = {false, Told::Run};
  liveForget(taken);
  CHECK(liveNext(taken, meter, {}, session, text, 244) && std::string(text) == "MSG_STATE:ready");
  liveForget(gone);
  liveResult(gone);
  CHECK(!gone.finished);
}

struct Part {
  lgfx::LGFX_Sprite &band;
  int top;
  const View &view;
};

// Draws on a stack of its own and returns how much of it that took.
static size_t stackOf(Part part) {
  const size_t size = 1 << 18;
  uint8_t *stack = (uint8_t *)aligned_alloc(1 << 14, size);
  memset(stack, 0xA5, size);
  pthread_attr_t attributes;
  pthread_attr_init(&attributes);
  pthread_attr_setstack(&attributes, stack, size);
  auto draw = [](void *from) -> void * {
    Part &part = *(Part *)from;
    screensDraw(part.band, part.top, part.view);
    return nullptr;
  };
  pthread_t thread;
  pthread_create(&thread, &attributes, draw, &part);
  pthread_join(thread, nullptr);
  size_t untouched = 0;
  while (stack[untouched] == 0xA5) untouched++;
  free(stack);
  return size - untouched;
}

static View viewOf(Page page, Sheet sheet, Style style, const Session &session) {
  return {320, 240, page, sheet, style, &meter, &session, 80, "Version 0.2.0",
          {"Rennbahn", "192.168.178.57", "", "", ""}, {"", false, -1}};
}

static void shoot(const char *out, const char *name, const View &view) {
  lgfx::LGFX_Sprite band;
  band.setColorDepth(16);
  band.createSprite(view.width, BAND);
  char path[300];
  snprintf(path, sizeof path, "%s/%s.ppm", out, name);
  FILE *file = fopen(path, "wb");
  fprintf(file, "P6 %d %d 255\n", view.width, view.height);
  size_t deepest = 0;
  for (int top = 0; top < view.height; top += BAND) {
    deepest = std::max(deepest, stackOf({band, top, view}));
    for (int y = 0; y < BAND; y++) {
      for (int x = 0; x < view.width; x++) {
        lgfx::rgb565_t pixel(band.readPixel(x, y));
        uint8_t rgb[] = {pixel.R8(), pixel.G8(), pixel.B8()};
        fwrite(rgb, 1, 3, file);
      }
    }
  }
  fclose(file);
  if (deepest > STACK_MAX) printf("%s takes %zu bytes of the stack\n", name, deepest);
  CHECK(deepest <= STACK_MAX);
}

// Leaves the meter in the middle of a run.
static void running(double top, double tau, double seconds) {
  Drive drive;
  fresh(drive);
  give(meter, drive.edges(car(top, tau), seconds), false);
}

static void network(const char *out, const Session &session) {
  const Wifi alone = {"", "", "Pruefstand-365C", "40718263", "192.168.4.1"}, joining = {"Rennbahn", "", "", "", ""};
  const Wifi lost = {"Ein ziemlich langer Name im WLAN", "", "Pruefstand-365C", "40718263", "192.168.4.1"};
  auto with = [&](const char *name, Page page, Style style, const Wifi &wifi, const Offer &offer) {
    View view = viewOf(page, Sheet::Curve, style, session);
    view.wifi = wifi;
    view.offer = offer;
    shoot(out, name, view);
  };
  // Nothing set up yet, and the setup WLAN stays closed while the Racing Club is connected.
  const Wifi unknown = {"", "", "", "", ""};
  const Wifi online = {"Rennbahn", "192.168.178.57", "", "", ""};
  const Wifi guest = {"", "", "Pruefstand-365C", "40718263", "192.168.4.1", true};
  const Offer missed = {"0.3.0", true, -1, false, true};
  const Offer looking = {"", false, -1, true};
  with("a-offer-curve", Page::Ready, Style::Curve, online, ASKS);
  with("a-offer-dial", Page::Ready, Style::Dial, online, ASKS);
  with("a-offer-missed", Page::Ready, Style::Curve, online, missed);
  with("a-offer-progress", Page::Ready, Style::Curve, online, {"0.3.0", false, 42});
  with("a-looking-curve", Page::Ready, Style::Curve, online, looking);
  with("a-looking-dial", Page::Ready, Style::Dial, online, looking);
  with("d-idle-offer", Page::Idle, Style::Curve, online, ASKS);
  with("d-idle-looking", Page::Idle, Style::Curve, online, looking);
  with("b-settings-offer", Page::Settings, Style::Curve, online, OFFER);
  with("b-settings-alone", Page::Settings, Style::Dial, alone, NO_OFFER);
  with("b-settings-joining", Page::Settings, Style::Dial, joining, NO_OFFER);
  with("b-settings-new", Page::Settings, Style::Dial, unknown, NO_OFFER);
  with("c-wifi-alone", Page::Network, Style::Curve, alone, NO_OFFER);
  with("c-wifi-guest", Page::Network, Style::Curve, guest, NO_OFFER);
  with("c-wifi-joining", Page::Network, Style::Curve, joining, NO_OFFER);
  with("c-wifi-lost", Page::Network, Style::Curve, lost, NO_OFFER);
  with("c-wifi-online", Page::Network, Style::Curve, online, NO_OFFER);
}

static void screens(const char *out) {
  static Session none, first, second, third, early, quick;
  Result slow = resultOf(255, 6.75), fast = resultOf(262, 6.35), middle = resultOf(258, 6.5), rapid = resultOf(345, 3, 20);
  Drive drive;
  fresh(drive);
  give(meter, drive.edges(lifted(262, 6.35, 5), 12));
  Result cut = meter.result;
  none = {};
  first = {};
  sessionAdd(first, slow);
  second = first;
  sessionAdd(second, fast);
  third = second;
  sessionAdd(third, middle);
  early = second;
  sessionAdd(early, cut);
  quick = {};
  sessionAdd(quick, rapid);
  auto both = [&](const char *name, Page page, Sheet sheet, const Session &session) {
    char path[60];
    snprintf(path, sizeof path, "%s-curve", name);
    shoot(out, path, viewOf(page, sheet, Style::Curve, session));
    snprintf(path, sizeof path, "%s-dial", name);
    shoot(out, path, viewOf(page, sheet, Style::Dial, session));
  };
  both("1-ready-first", Page::Ready, Sheet::Curve, none);
  both("2-ready", Page::Ready, Sheet::Curve, first);
  running(262, 6.35, 0.9);
  both("3-run-start", Page::Running, Sheet::Curve, none);
  running(262, 6.35, 3.8);
  both("4-run", Page::Running, Sheet::Curve, first);
  running(345, 3, 9);
  both("5-run-quick", Page::Running, Sheet::Curve, first);
  shoot(out, "6-result-a", viewOf(Page::Result, Sheet::Curve, Style::Curve, first));
  shoot(out, "6-result-b", viewOf(Page::Result, Sheet::Curve, Style::Curve, second));
  shoot(out, "7-table-a", viewOf(Page::Result, Sheet::Table, Style::Dial, first));
  shoot(out, "7-table-b", viewOf(Page::Result, Sheet::Table, Style::Dial, second));
  shoot(out, "7-table-c", viewOf(Page::Result, Sheet::Table, Style::Dial, third));
  shoot(out, "8-early-a", viewOf(Page::Result, Sheet::Curve, Style::Curve, early));
  shoot(out, "8-early-b", viewOf(Page::Result, Sheet::Table, Style::Curve, early));
  shoot(out, "8-middle", viewOf(Page::Result, Sheet::Middle, Style::Curve, third));
  shoot(out, "8-quick", viewOf(Page::Result, Sheet::Curve, Style::Curve, quick));
  both("9-settings", Page::Settings, Sheet::Curve, none);
  both("e-menu", Page::Menu, Sheet::Curve, second);
  shoot(out, "e-menu-first", viewOf(Page::Menu, Sheet::Curve, Style::Curve, none));
  shoot(out, "e-menu-early", viewOf(Page::Menu, Sheet::Curve, Style::Curve, early));
  meterPause(meter);
  both("e-rolling", Page::Ready, Sheet::Curve, first);
  meterIdle(meter, 600000);
  shoot(out, "e-menu-run", viewOf(Page::RunMenu, Sheet::Curve, Style::Curve, first));
  for (int seconds : {0, 2, 5}) {
    char name[20];
    snprintf(name, sizeof name, "d-idle-%d", seconds);
    View view = viewOf(Page::Idle, Sheet::Curve, Style::Curve, first);
    view.logo = seconds * 1000;
    shoot(out, name, view);
  }
  network(out, first);
}

int main(int count, char **arguments) {
  accuracy();
  matchedRoller();
  lostPulses();
  realRuns("test/runs");
  aborted();
  noRun();
  measurement();
  pages();
  menus();
  starting();
  covered();
  idling();
  demonstration();
  live();
  interrupted();
  screensBegin();
  if (count > 1) screens(arguments[1]);
  printf(failures ? "%d checks failed\n" : "all checks passed\n", failures);
  return failures ? 1 : 0;
}
