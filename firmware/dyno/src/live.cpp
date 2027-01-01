#include "live.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static const char *const NAMES[] = {"", "ready", "rolling", "run"};
static const char *const SPRINTS[TARGETS] = {"0-100", "0-150", "0-200"};

static Told stateOf(const Meter &meter, const App &app) {
  if (appRunning(app)) return Told::Run;
  return meter.motion == Motion::Rolling ? Told::Rolling : Told::Ready;
}

// What does not fit is left out whole: a number cut short would be a wrong one.
static bool append(char *text, size_t &length, size_t room, const char *part) {
  size_t more = strlen(part);
  if (length + more > room) return false;
  memcpy(text + length, part, more + 1);
  length += more;
  return true;
}

static bool curveNext(const Result &result, uint16_t &sent, char *text, size_t room) {
  if (sent >= result.points) return false;
  size_t length = snprintf(text, room + 1, "MSG_CURVE:%u", sent);
  while (sent < result.points) {
    char value[8];
    snprintf(value, sizeof value, ",%u", result.curve[sent]);
    if (!append(text, length, room, value)) break;
    sent++;
  }
  return true;
}

static void add(char *text, size_t &length, size_t room, const char *name, float value) {
  char pair[24];
  if (isnan(value)) return;
  snprintf(pair, sizeof pair, ",%s=%ld", name, lroundf(value));
  append(text, length, room, pair);
}

static void head(const Result &result, char *text, size_t room) {
  const Figures &figures = result.figures;
  size_t length = snprintf(text, room + 1, "MSG_RUN:%s", result.verdict == Verdict::Counts ? "counts" : "lifted");
  add(text, length, room, "points", result.points);
  add(text, length, room, "top", figures.top * 10);
  for (int i = 0; i < TARGETS; i++) add(text, length, room, SPRINTS[i], figures.sprint[i] * 1000);
  add(text, length, room, "100-200", figures.pull * 1000);
}

void liveStart(Live &live, const App &app) {
  bool missed = live.finished && !live.headed && app.home == Page::Result && !appRunning(app);
  live = {};
  live.on = true;
  live.finished = missed;
}

void liveLost(Live &live) { live.on = false; }

void liveResult(Live &live) {
  live.finished = live.on || live.told == Told::Run;
  live.headed = false;
  if (!live.on) live.told = Told::Nothing;
}

void liveForget(Live &live) {
  live.finished = false;
  live.told = Told::Nothing;
}

bool liveNext(Live &live, const Meter &meter, const App &app, const Session &session, char *text, size_t room) {
  if (!live.on) return false;
  if (live.finished) {
    if (!live.headed) {
      live.headed = true;
      live.sent = 0;
      head(session.last, text, room);
      return true;
    }
    if (curveNext(session.last, live.sent, text, room)) return true;
    live.finished = false;
    live.told = Told::Nothing;
  }
  Told state = stateOf(meter, app);
  if (state != live.told) {
    live.told = state;
    live.sent = 0;
    snprintf(text, room + 1, "MSG_STATE:%s", NAMES[(int)state]);
    return true;
  }
  return state == Told::Run && curveNext(meter.result, live.sent, text, room);
}
