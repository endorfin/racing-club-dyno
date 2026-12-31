#pragma once
#include <stdint.h>

// Turns the edges of the light barrier into runs: a standing start and full throttle, until it is released.

#define CURVE_STEP 0.1f
#define CURVE_MAX 450
#define PULSES_MAX 12288
#define ANCHOR 64
#define SLITS_MAX 48
#define USUAL_GAPS 5

// The sprints are measured from a standstill. There is none to 50 km/h: the cars jump to 40 or 55 at once, so that time
// would be down to chance.
enum { TO_100, TO_150, TO_200, TARGETS };
// km/h
extern const float TARGET[TARGETS];

struct Gauge {
  float roller;  // mm
  uint8_t slits;
};

struct Figures {
  // Seconds, NAN where the speed was not reached.
  float sprint[TARGETS];
  float pull;  // from 100 to 200 km/h
  float top;   // km/h
};

enum class Verdict : uint8_t { Counts, Lifted };

struct Result {
  Verdict verdict;
  Figures figures;
  uint16_t points;
  uint16_t curve[CURVE_MAX];  // tenths of km/h, every CURVE_STEP seconds from the start
};

enum class Motion : uint8_t { Rolling, Rest, Run };

struct Meter {
  Gauge gauge;
  Motion motion;
  float speed;
  // Grows during the run and stays until the next one starts.
  Result result;
  bool finished;

  uint16_t count;
  uint16_t next;
  uint16_t glitches;
  uint16_t extra;
  uint16_t missed;
  float lead;
  float seenAt;
  float seenSpeed;
  // When the speed was close to its top for the last time.
  float heldAt;
  float slit[SLITS_MAX];

  bool level;
  // The level has turned at edgeAt, but not for long enough yet.
  bool pending;
  uint32_t edgeAt;
  uint32_t firstAt;
  uint32_t lastTime;
  // The last gaps as they came, with nothing left out or filled in.
  uint32_t rawTime;
  uint16_t rawCount;
  uint16_t rawGaps[USUAL_GAPS];
  uint32_t anchors[PULSES_MAX / ANCHOR];
  uint16_t *gaps;
};

// Has to be zero before the first call, later ones keep the memory for the gaps.
void meterBegin(Meter &meter, const Gauge &gauge);
// The gaps take 24 KB. Without them the meter ignores every pulse.
bool meterReserve(Meter &meter);
void meterRelease(Meter &meter);
// An edge at this time in microseconds, `level` is what the barrier shows after it.
void meterEdge(Meter &meter, uint32_t at, bool level);
// Belongs into every turn of the loop, with the microseconds since the last edge.
void meterIdle(Meter &meter, uint32_t since);
// Pulses are getting lost, so the next run needs a rest first.
void meterPause(Meter &meter);
// True once per run, when its result is complete.
bool meterFinished(Meter &meter);
// Seconds since the start of the run.
float meterSeconds(const Meter &meter);
// Speed of a result at a time, held at its end.
float speedAt(const Result &result, float seconds);
float secondsOf(const Result &result);
