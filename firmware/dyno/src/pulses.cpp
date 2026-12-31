#include "pulses.h"

#include <Arduino.h>
#include <driver/mcpwm_cap.h>
#include <hal/gpio_ll.h>

#define SENSOR 22
#define SIGNAL 27
#define RING 1024
// Enough for a whole run until the roller rests again.
#define KEPT 16384
#define DUMP_LINE 24

static mcpwm_cap_timer_handle_t timer;
static mcpwm_cap_channel_handle_t channel;
static volatile uint32_t stamps[RING];
static volatile bool levels[RING];
static volatile uint32_t head;
static volatile uint32_t lost;
static uint32_t tail;
static uint32_t perMicrosecond = 80;

static uint32_t lastStamp;
static uint32_t lastAt;
static uint32_t takenAt;
static bool any;

// Time and level of an edge in one number.
static uint32_t kept[KEPT];
static uint32_t keptCount;
static uint32_t dumped;
static uint32_t dumpEnd;

#define SIGNAL_MAX 9999
static int signalLow = SIGNAL_MAX, signalHigh, signalNow;

// The hardware takes the time of the edge, so it does not matter how late this runs. The level comes from the pin:
// when the barrier flickers, the edge the hardware reports with the time is sometimes the wrong one.
static bool IRAM_ATTR caught(mcpwm_cap_channel_handle_t, const mcpwm_capture_event_data_t *event, void *) {
  uint32_t next = (head + 1) % RING;
  if (next == tail) {
    lost = lost + 1;
    return false;
  }
  stamps[head] = event->cap_value;
  levels[head] = gpio_ll_get_level(&GPIO, SENSOR);
  head = next;
  return false;
}

bool pulsesBegin() {
  mcpwm_capture_timer_config_t clock = {};
  clock.clk_src = MCPWM_CAPTURE_CLK_SRC_DEFAULT;
  if (mcpwm_new_capture_timer(&clock, &timer) != ESP_OK) return false;
  mcpwm_capture_channel_config_t input = {};
  input.gpio_num = SENSOR;
  input.prescale = 1;
  input.flags.pos_edge = true;
  input.flags.neg_edge = true;
  input.flags.pull_up = true;
  if (mcpwm_new_capture_channel(timer, &input, &channel) != ESP_OK) return false;
  mcpwm_capture_event_callbacks_t callbacks = {};
  callbacks.on_cap = caught;
  if (mcpwm_capture_channel_register_event_callbacks(channel, &callbacks, nullptr) != ESP_OK) return false;
  if (mcpwm_capture_channel_enable(channel) != ESP_OK || mcpwm_capture_timer_enable(timer) != ESP_OK) return false;
  if (mcpwm_capture_timer_start(timer) != ESP_OK) return false;
  uint32_t resolution = 0;
  if (mcpwm_capture_timer_get_resolution(timer, &resolution) == ESP_OK && resolution) perMicrosecond = resolution / 1000000;
  analogSetPinAttenuation(SIGNAL, ADC_11db);
  return true;
}

bool pulsesTake(uint32_t &at, bool &level) {
  if (tail == head) return false;
  uint32_t stamp = stamps[tail];
  level = levels[tail];
  tail = (tail + 1) % RING;
  uint32_t now = micros();
  // The counter of the hardware turns over every 53 seconds, a longer rest is taken from the clock.
  if (any && now - takenAt < 40000000) {
    uint32_t passed = (stamp - lastStamp) / perMicrosecond;
    lastAt += passed;
    lastStamp += passed * perMicrosecond;
  } else {
    lastAt = now;
    lastStamp = stamp;
  }
  any = true;
  takenAt = now;
  at = lastAt;
  kept[keptCount++ % KEPT] = at << 1 | level;
  return true;
}

uint32_t pulsesSince() { return any ? micros() - takenAt : UINT32_MAX; }

uint32_t pulsesCount() { return keptCount; }
uint32_t pulsesLost() { return lost; }
bool pulsesLight() { return digitalRead(SENSOR); }

static uint32_t dumpBefore;

void pulsesDump() {
  dumpEnd = keptCount;
  dumped = max(dumped, keptCount > KEPT ? keptCount - KEPT : 0);
  dumpBefore = kept[dumped % KEPT] >> 1;
  printf("EDGES:%lu\r\n", (unsigned long)(dumpEnd - dumped));
  if (dumped == dumpEnd) printf("EDGES:END\r\n");
}

void pulsesDumpNext() {
  if (dumped >= dumpEnd) return;
  for (int i = 0; i < DUMP_LINE && dumped < dumpEnd; i++, dumped++) {
    uint32_t edge = kept[dumped % KEPT], at = edge >> 1;
    printf("%s%lu%c", i ? " " : "", (unsigned long)((at - dumpBefore) & 0x7FFFFFFF), edge & 1 ? '+' : '-');
    dumpBefore = at;
  }
  printf(dumped < dumpEnd ? "\r\n" : "\r\nEDGES:END\r\n");
}

void pulsesWatch() {
  signalNow = analogReadMilliVolts(SIGNAL);
  signalLow = min(signalLow, signalNow);
  signalHigh = max(signalHigh, signalNow);
}

void pulsesSignal(int &now, int &low, int &high) {
  now = signalNow;
  low = signalLow;
  high = signalHigh;
  signalLow = SIGNAL_MAX;
  signalHigh = 0;
}
