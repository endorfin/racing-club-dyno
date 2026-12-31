#include <Arduino.h>

#include "src/app.h"
#include "src/demo.h"
#include "src/display.h"
#include "src/pulses.h"
#include "src/settings.h"
#include "src/touch.h"

// build.sh sets the version from version.txt.
#ifndef VERSION
#define VERSION "0.0.0"
#endif

#define SERIAL_MAX 80
// A barrier that flickers without end must not hold up the loop.
#define EDGES_MAX 2000
#define FRAME_MS 50
#define LOGO_MS 1500

static Settings settings;
static Meter meter;
static Session session;
static App app;
static uint32_t frameAt;
static uint32_t frameTook;

static void report() {
  const Result &result = meter.result;
  const Figures &figures = result.figures;
  printf("RUN:%s,0-50=%.3f,0-100=%.3f,0-150=%.3f,0-200=%.3f,100-200=%.3f,top=%.1f,seconds=%.1f\r\n",
         result.verdict == Verdict::Counts ? "counts" : "lifted", figures.sprint[0], figures.sprint[1],
         figures.sprint[2], figures.sprint[3], figures.pull, figures.top, secondsOf(result));
  printf("PULSES:count=%u,lead=%.3f,glitches=%u,extra=%u,missed=%u,lost=%lu\r\n", meter.count, meter.lead,
         meter.glitches, meter.extra, meter.missed, (unsigned long)pulsesLost());
  printf("SLITS:");
  for (int i = 0; i < settings.gauge.slits; i++) printf("%s%+.3f", i ? "," : "", meter.slit[i]);
  printf("\r\nCURVE:");
  for (int i = 0; i < result.points; i++) printf("%s%u", i ? "," : "", result.curve[i]);
  printf("\r\n");
}

static void feed() {
  uint32_t at;
  bool level;
  bool demo = demoRunning();
  for (int i = 0; i < EDGES_MAX && pulsesTake(at, level); i++) {
    if (!demo) meterEdge(meter, at, level);
  }
  if (demo) demoFeed(meter, micros());
  else meterIdle(meter, pulsesSince());
}

static void nextBrightness() {
  settings.brightness = settings.brightness >= 100 ? 10 : settings.brightness + 10;
  displayBrightness(settings);
}

static void change(Tile tile) {
  if (tile == Tile::None || tile == Tile::Close) return;
  if (tile == Tile::Brightness) nextBrightness();
  if (tile == Tile::Style) settings.style = settings.style == Style::Curve ? Style::Dial : Style::Curve;
  if (tile == Tile::Turn) {
    settings.turned = !settings.turned;
    displayApply(settings);
  }
  settingsSave(settings);
}

static void followTouch() {
  int x, y;
  if (!touchTapped(settings.turned ? 2 : 0, displayWidth(), displayHeight(), x, y)) return;
  change(appTap(app, session, displayWidth(), displayHeight(), x, y, millis()));
}

static const char *after(const char *line, const char *command) {
  size_t length = strlen(command);
  return strncmp(line, command, length) == 0 ? line + length : nullptr;
}

static void restartMeter() {
  meterBegin(meter, settings.gauge);
  session = {};
  app = {};
}

static bool carryOut(const char *line) {
  if (strcmp(line, "CMD_GET_VERSION") == 0) {
    printf("MSG_GET_VERSION:" VERSION "\r\n");
  } else if (strcmp(line, "CMD_DEMO") == 0) {
    restartMeter();
    demoStart(micros());
  } else if (strcmp(line, "CMD_CLEAR") == 0) {
    demoStop();
    restartMeter();
  } else if (strcmp(line, "CMD_EDGES") == 0) {
    pulsesDump();
  } else if (strcmp(line, "CMD_SENSOR") == 0) {
    int now, low, high;
    pulsesSignal(now, low, high);
    printf("MSG_SENSOR:light=%d,edges=%lu,mv=%d,low=%d,high=%d,glitches=%u,lost=%lu,frame=%lu\r\n", pulsesLight(),
           (unsigned long)pulsesCount(), now, low, high, meter.glitches, (unsigned long)pulsesLost(),
           (unsigned long)frameTook);
  } else if (strcmp(line, "CMD_MEMORY") == 0) {
    printf("MSG_MEMORY:free=%lu,stack=%u,frame=%lu\r\n", (unsigned long)ESP.getFreeHeap(),
           uxTaskGetStackHighWaterMark(nullptr), (unsigned long)frameTook);
  } else if (const char *value = after(line, "CMD_STYLE:")) {
    settings.style = strcmp(value, "dial") == 0 ? Style::Dial : Style::Curve;
    settingsSave(settings);
  } else if (const char *value = after(line, "CMD_TAP:")) {
    int x = atoi(value), y = strchr(value, ',') ? atoi(strchr(value, ',') + 1) : 0;
    change(appTap(app, session, displayWidth(), displayHeight(), x, y, millis()));
  } else {
    return false;
  }
  return true;
}

static void takeSerial() {
  static char line[SERIAL_MAX];
  static size_t length = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r') continue;
    if (c != '\n') {
      if (length < sizeof line) line[length++] = c;
      continue;
    }
    bool whole = length < sizeof line;
    line[whole ? length : 0] = 0;
    length = 0;
    if (line[0]) printf(carryOut(line) ? "OK\r\n" : "unknown command\r\n");
  }
}

void setup() {
  Serial.begin(115200);
  printf("\r\ndyno %s\r\n", VERSION);
  settingsLoad(settings);
  displayBegin(settings);
  touchBegin();
  meterBegin(meter, settings.gauge);
  printf("sensor: %s, roller %.1f mm, %u slits\r\n", pulsesBegin() ? "ready" : "not available", settings.gauge.roller,
         settings.gauge.slits);
}

void loop() {
  takeSerial();
  feed();
  pulsesWatch();
  pulsesDumpNext();
  if (appFollow(app, meter, session, millis())) report();
  followTouch();
  if (millis() > LOGO_MS && millis() - frameAt >= FRAME_MS) {
    frameAt = millis();
    View view = {0, 0, app.page, appSheet(app, session, settings.style), settings.style, &meter, &session,
                 {settings.brightness, "Version " VERSION}};
    displayRender(view);
    frameTook = millis() - frameAt;
  }
  delay(1);
}
