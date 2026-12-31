#include <Arduino.h>

#include "src/app.h"
#include "src/demo.h"
#include "src/device.h"
#include "src/display.h"
#include "src/network.h"
#include "src/pulses.h"
#include "src/settings.h"
#include "src/touch.h"
#include "src/update.h"
#include "src/web.h"

// build.sh sets the version from version.txt.
#ifndef VERSION
#define VERSION "0.0.0"
#endif

#define HOSTNAME "Dyno"
#define SERIAL_MAX 400
// A barrier that flickers without end must not hold up the loop.
#define EDGES_MAX 2000
#define FRAME_MS 50
#define LOGO_MS 1500
#define JOINING 0x4A4F494E

static Settings settings;
static Meter meter;
static Session session;
static App app;
static uint32_t frameAt;
static uint32_t frameTook;
// Survives the restart after a new WLAN was saved, to show then how the page is reached there.
RTC_NOINIT_ATTR static uint32_t joining;

static void restart() {
  delay(200);
  ESP.restart();
}

static void join() {
  settingsSave(settings);
  joining = JOINING;
  restart();
}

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
  bool demo = demoRunning(), updating = updateBusy();
  for (int i = 0; i < EDGES_MAX && pulsesTake(at, level); i++) {
    if (!demo && !updating) meterEdge(meter, at, level);
  }
  if (demo) demoFeed(meter, micros());
  // Pulses get lost while the flash is written.
  else if (updating) meterPause(meter);
  else meterIdle(meter, pulsesSince());
}

static void nextBrightness() {
  settings.brightness = settings.brightness >= BRIGHTNESS_MAX ? BRIGHTNESS_MIN : settings.brightness + BRIGHTNESS_STEP;
  displayBrightness(settings);
}

static void change(Tile tile) {
  switch (tile) {
    case Tile::Style:
      settings.style = settings.style == Style::Curve ? Style::Dial : Style::Curve;
      break;
    case Tile::Brightness:
      nextBrightness();
      break;
    case Tile::Turn:
      settings.turned = !settings.turned;
      displayApply(settings);
      break;
    case Tile::Update:
      updateInstall();
      return;
    default:
      return;
  }
  settingsSave(settings);
}

static void tap(int x, int y) {
  if (updateBusy()) return;
  change(appTap(app, session, displayWidth(), displayHeight(), x, y, updateOffer()[0], millis()));
}

static void followTouch() {
  int x, y;
  if (touchTapped(settings.turned ? 2 : 0, displayWidth(), displayHeight(), x, y)) tap(x, y);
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
    printf("MSG_SENSOR:light=%d,edges=%lu,glitches=%u,lost=%lu,frame=%lu\r\n", pulsesLight(),
           (unsigned long)pulsesCount(), meter.glitches, (unsigned long)pulsesLost(), (unsigned long)frameTook);
  } else if (strcmp(line, "CMD_MEMORY") == 0) {
    // What the core reports counts memory that holds no bytes.
    printf("MSG_MEMORY:free=%u,min=%u,block=%u,stack=%u\r\n", heap_caps_get_free_size(MALLOC_CAP_8BIT),
           heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT), heap_caps_get_largest_free_block(MALLOC_CAP_8BIT),
           uxTaskGetStackHighWaterMark(nullptr));
  } else if (const char *value = after(line, "CMD_STYLE:")) {
    settings.style = strcmp(value, "dial") == 0 ? Style::Dial : Style::Curve;
    settingsSave(settings);
  } else if (const char *value = after(line, "CMD_TAP:")) {
    tap(atoi(value), strchr(value, ',') ? atoi(strchr(value, ',') + 1) : 0);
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
    if (line[0] && !networkCommand(line)) printf(carryOut(line) ? "OK\r\n" : "unknown command\r\n");
  }
}

static void saveNetwork(const String &ssid, const String &password) {
  settings.ssid = ssid;
  settings.password = password;
  join();
}

static void changeSettings(const DeviceAction &action) {
  if (action.turned >= 0) settings.turned = action.turned;
  if (action.brightness >= 0) settings.brightness = action.brightness;
  if (action.mirrored >= 0) settings.mirrored = action.mirrored;
  if (action.inverted >= 0) settings.inverted = action.inverted;
  if (action.style >= 0) settings.style = action.style ? Style::Dial : Style::Curve;
  bool otherGauge = action.roller > 0 || action.slits > 0;
  if (action.roller > 0) settings.gauge.roller = action.roller;
  if (action.slits > 0) settings.gauge.slits = action.slits;
  bool otherPanel = action.panel >= 0 && action.panel != (int)settings.panel;
  if (otherPanel) settings.panel = (PanelChoice)action.panel;
  settingsSave(settings);
  if (otherPanel) restart();
  if (otherGauge) restartMeter();
  displayApply(settings);
}

static void takeActions() {
  DeviceAction action;
  while (deviceTake(action)) {
    switch (action.kind) {
      case ActionKind::Config:
        if (action.ssid[0] && settings.ssid != action.ssid) settings.password = "";
        if (action.ssid[0]) settings.ssid = action.ssid;
        if (action.password[0]) settings.password = action.password;
        join();
        break;
      case ActionKind::Settings:
        changeSettings(action);
        break;
      case ActionKind::Update:
        updateInstall();
        break;
      case ActionKind::Scan:
        deviceScanned(networkScan());
        break;
    }
  }
}

static void publish() {
  DeviceSnapshot snapshot = {};
  settings.ssid.toCharArray(snapshot.ssid, sizeof snapshot.ssid);
  strlcpy(snapshot.ip, networkIp(), sizeof snapshot.ip);
  strlcpy(snapshot.panel, displayPanel(), sizeof snapshot.panel);
  snapshot.wifi = networkConnected();
  snapshot.turned = settings.turned;
  snapshot.brightness = settings.brightness;
  snapshot.choice = settings.panel;
  snapshot.mirrored = settings.mirrored;
  snapshot.inverted = settings.inverted;
  snapshot.style = settings.style;
  snapshot.gauge = settings.gauge;
  deviceWrite(snapshot);
}

void setup() {
  Serial.begin(115200);
  printf("\r\ndyno %s\r\n", VERSION);
  settingsLoad(settings);
  if (joining == JOINING) app.page = Page::Network;
  joining = 0;
  displayBegin(settings);
  touchBegin();
  meterBegin(meter, settings.gauge);
  printf("sensor: %s, roller %.1f mm, %u slits\r\n", pulsesBegin() ? "ready" : "not available", settings.gauge.roller,
         settings.gauge.slits);
  deviceBegin();
  networkBegin(settings.ssid, settings.password, HOSTNAME, saveNetwork);
  webBegin(VERSION);
  updateBegin(VERSION);
}

void loop() {
  takeSerial();
  feed();
  pulsesDumpNext();
  if (appFollow(app, meter, session, millis())) report();
  followTouch();
  bool driving = meter.motion == Motion::Run;
  deviceBusy(driving);
  // Saving or looking for a WLAN takes so long that pulses would get lost.
  if (!driving) {
    takeActions();
    networkLoop(deviceWatched());
    publish();
  }
  updateLoop(driving, !driving && app.page == Page::Ready && !demoRunning());
  if (millis() > LOGO_MS && millis() - frameAt >= FRAME_MS) {
    frameAt = millis();
    View view = {0, 0, app.page, appSheet(app, session, settings.style), settings.style, &meter, &session,
                 settings.brightness, "Version " VERSION,
                 {settings.ssid.c_str(), networkIp(), networkSetupName(), networkSetupPassword(), SETUP_ADDRESS,
                  networkGuest()},
                 {updateOffer(), updateMissed(), updateBusy() ? updateProgress() : -1}};
    displayRender(view);
    frameTook = millis() - frameAt;
  }
  delay(1);
}
