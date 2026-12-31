#include "settings.h"

#include <Preferences.h>

#define NAMESPACE "dyno"

void settingsLoad(Settings &settings) {
  Preferences store;
  store.begin(NAMESPACE, false);
  settings.turned = store.getBool("turned", false);
  settings.brightness = constrain(store.getUChar("brightness", 80), 10, 100);
  uint8_t panel = store.getUChar("panel", 0);
  settings.panel = panel <= 2 ? (PanelChoice)panel : PanelChoice::Detect;
  settings.mirrored = store.getBool("mirrored", false);
  settings.inverted = store.getBool("inverted", false);
  settings.style = store.getUChar("style", 0) ? Style::Dial : Style::Curve;
  settings.gauge.roller = constrain(store.getFloat("roller", 19), 5.0f, 100.0f);
  settings.gauge.slits = constrain(store.getUChar("slits", 12), 2, SLITS_MAX);
  store.end();
}

void settingsSave(const Settings &settings) {
  Preferences store;
  store.begin(NAMESPACE, false);
  store.putBool("turned", settings.turned);
  store.putUChar("brightness", settings.brightness);
  store.putUChar("panel", (uint8_t)settings.panel);
  store.putBool("mirrored", settings.mirrored);
  store.putBool("inverted", settings.inverted);
  store.putUChar("style", (uint8_t)settings.style);
  store.putFloat("roller", settings.gauge.roller);
  store.putUChar("slits", settings.gauge.slits);
  store.end();
}
