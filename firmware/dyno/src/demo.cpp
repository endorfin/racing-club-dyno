#include "demo.h"

#include <math.h>

#define STEP_US 500
#define REST_SECONDS 6

struct Car {
  float top;
  float pull;
};

static const Car CARS[] = {{255, 4.4f}, {262, 4.1f}, {258, 4.25f}};

enum class Drive : uint8_t { Rest, Pull, Coast };

static bool on;
static Drive drive;
static int run;
static float speed;
static float seconds;
static double way;  // in slits
static uint32_t at;
static uint32_t edgeAt;

void demoStart(uint32_t now) {
  on = true;
  drive = Drive::Rest;
  run = 0;
  speed = 0;
  seconds = REST_SECONDS - 2;
  way = 0.3;
  at = edgeAt = now;
}

void demoStop() { on = false; }
bool demoRunning() { return on; }

static void push(Meter &meter, float passed) {
  const Car &car = CARS[run];
  seconds += passed;
  if (drive == Drive::Rest) {
    if (seconds < REST_SECONDS || meter.motion != Motion::Rest) return;
    drive = Drive::Pull;
    seconds = 0;
  }
  if (drive == Drive::Pull) {
    speed = car.top * (1 - expf(-seconds / car.pull));
    if (seconds > 1 && meter.motion != Motion::Run) drive = Drive::Coast;
  }
  if (drive == Drive::Coast) {
    speed -= (30 + speed * 0.7f) * passed;
    if (speed > 0) return;
    speed = 0;
    seconds = 0;
    drive = Drive::Rest;
    run = (run + 1) % (sizeof CARS / sizeof CARS[0]);
  }
}

void demoFeed(Meter &meter, uint32_t now) {
  double slit = meter.gauge.roller * M_PI / meter.gauge.slits / 1000;
  while ((int32_t)(now - at) >= STEP_US) {
    push(meter, STEP_US / 1e6f);
    double before = way;
    way += speed / 180 * (STEP_US / 1e6) / slit;
    // Light at every whole slit, dark half a slit later.
    for (double mark = floor(before * 2 + 1) / 2; mark <= way; mark += 0.5) {
      edgeAt = at + (uint32_t)((mark - before) / (way - before) * STEP_US);
      meterEdge(meter, edgeAt, mark == floor(mark));
    }
    at += STEP_US;
  }
  meterIdle(meter, at - edgeAt);
}
