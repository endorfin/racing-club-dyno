#include "meter.h"

#include <algorithm>
#include <math.h>
#include <stdlib.h>
#include <string.h>

const float TARGET[TARGETS] = {100, 150, 200};

// The track is 1:50, so a metre per second on the roller is 180 km/h.
#define KMH 180.0f
#define TICK_US 8
#define TICK (TICK_US / 1e6f)
// The comparator chatters while the edge of a slit creeps through the light.
#define GLITCH_US 120
#define REST_US 500000
// The speed at a pulse comes from its neighbours on either side, as many as came within this time.
#define LIVE_TICKS (80000 / TICK_US)
// The car sways on the roller two to four times a second, which must not decide when a speed is reached.
#define RESULT_TICKS (300000 / TICK_US)
#define HALF_MIN 6
#define HALF_MAX 120
#define LAUNCH 8
#define LEAD_MAX 0.45f
#define LEAD_STEP 0.002f
// In slits. A bit more than one, since they are not spaced evenly.
#define LEAD_WAY 1.1f
#define PEAK_MIN 50.0f
// Releasing the throttle ends a run. A real car also loses up to 5 % for more than half a second under full throttle.
#define LIFT_SHARE 0.1f
#define HELD_SHARE 0.03f
// Held for this long, the run counts.
#define HOLD_SECONDS 10
// A run also ends when there is nothing left to gain. A real car gains speed in waves and does not get faster for up
// to a second in between, so anything less patient ends runs that still go on.
#define SETTLED_POINTS 30
#define SETTLED_GAIN 0.01f
#define CREEP_SECONDS 2.0f
#define CREEP_SPEED 20.0f
#define LEARN_SPEED 60.0f
#define LOST_MAX 3

static float pulseLength(const Gauge &gauge) { return gauge.roller * (float)M_PI / gauge.slits / 1000; }

// Ticks from the first pulse of the run to this one.
static uint32_t timeOf(const Meter &m, int i) {
  uint32_t time = m.anchors[i / ANCHOR];
  for (int j = i / ANCHOR * ANCHOR + 1; j <= i; j++) time += m.gaps[j];
  return time;
}

static void append(Meter &m, uint32_t time) {
  if (m.count == PULSES_MAX) return;
  m.gaps[m.count] = m.count ? time - m.lastTime : 0;
  if (m.count % ANCHOR == 0) m.anchors[m.count / ANCHOR] = time;
  m.lastTime = time;
  m.count++;
}

static void clear(Result &result) {
  for (float &time : result.figures.sprint) time = NAN;
  result.figures.pull = NAN;
  result.figures.top = 0;
  result.points = 0;
}

// Least squares for y = c[0] f0 + c[1] f1 + c[2] f2, from the sums of the products.
static bool solve(const float s[3][3], const float y[3], float c[3]) {
  float a = s[1][1] * s[2][2] - s[1][2] * s[2][1];
  float b = s[1][0] * s[2][2] - s[1][2] * s[2][0];
  float d = s[1][0] * s[2][1] - s[1][1] * s[2][0];
  float whole = s[0][0] * a - s[0][1] * b + s[0][2] * d;
  if (fabsf(whole) < 1e-12f) return false;
  c[0] = (y[0] * a - s[0][1] * (y[1] * s[2][2] - s[1][2] * y[2]) + s[0][2] * (y[1] * s[2][1] - s[1][1] * y[2])) / whole;
  c[1] = (s[0][0] * (y[1] * s[2][2] - s[1][2] * y[2]) - y[0] * b + s[0][2] * (s[1][0] * y[2] - y[1] * s[2][0])) / whole;
  c[2] = (s[0][0] * (s[1][1] * y[2] - y[1] * s[2][1]) - s[0][1] * (s[1][0] * y[2] - y[1] * s[2][0]) + y[0] * d) / whole;
  return true;
}

static int halfOf(const Meter &m, int i, int ticks) {
  int half = ticks / std::max<int>(m.gaps[i ? i : 1], 1);
  return half < HALF_MIN ? HALF_MIN : half > HALF_MAX ? HALF_MAX : half;
}

// Speed at a pulse: the slope of a parabola through its neighbours.
static float speedOf(const Meter &m, int i, int half) {
  int from = i > half ? i - half : 0, to = i + half;
  uint32_t time = timeOf(m, from), middle = timeOf(m, i);
  float span = (timeOf(m, to) - time) * TICK, own = m.slit[i % m.gauge.slits];
  float s[3][3] = {}, y[3] = {}, c[3];
  for (int j = from; j <= to; j++) {
    if (j > from) time += m.gaps[j];
    float u = (int32_t)(time - middle) * TICK / span, x = j - i + m.slit[j % m.gauge.slits] - own;
    float f[3] = {1, u, u * u};
    for (int row = 0; row < 3; row++) {
      for (int column = 0; column < 3; column++) s[row][column] += f[row] * f[column];
      y[row] += f[row] * x;
    }
  }
  if (!solve(s, y, c)) return 0;
  return c[1] / span * pulseLength(m.gauge) * KMH;
}

// The disc stops anywhere between two slits, so the car moves before the first pulse. How long before is what makes
// the first pulses fit a start from rest: x = a t^2 + b t^3.
static float launchLead(const Meter &m) {
  float best = INFINITY, found = 0;
  for (float lead = LEAD_STEP; lead <= LEAD_MAX; lead += LEAD_STEP) {
    float whole = timeOf(m, LAUNCH - 1) * TICK + lead;
    float s[3][3] = {}, y[3] = {}, c[3];
    uint32_t time = 0;
    for (int j = 0; j < LAUNCH; j++) {
      time += m.gaps[j];
      float u = (time * TICK + lead) / whole, x = j + m.slit[j % m.gauge.slits];
      float f[3] = {1, u * u, u * u * u};
      for (int row = 0; row < 3; row++) {
        for (int column = 0; column < 3; column++) s[row][column] += f[row] * f[column];
        y[row] += f[row] * x;
      }
    }
    if (!solve(s, y, c)) continue;
    float way = m.slit[0] - c[0];
    if (c[1] <= 0 || way < 0 || way > LEAD_WAY) continue;
    float rest = 0;
    time = 0;
    for (int j = 0; j < LAUNCH; j++) {
      time += m.gaps[j];
      float u = (time * TICK + lead) / whole;
      float off = c[0] + c[1] * u * u + c[2] * u * u * u - j - m.slit[j % m.gauge.slits];
      rest += off * off;
    }
    if (rest < best) {
      best = rest;
      found = lead;
    }
  }
  return found;
}

static void note(Meter &m, float seconds, float speed) {
  Result &result = m.result;
  Figures &figures = result.figures;
  float passed = seconds - m.seenAt, gained = speed - m.seenSpeed;
  for (int i = 0; i < TARGETS; i++) {
    if (isnan(figures.sprint[i]) && speed >= TARGET[i]) {
      figures.sprint[i] = m.seenAt + (TARGET[i] - m.seenSpeed) / gained * passed;
    }
  }
  while (result.points < CURVE_MAX && result.points * CURVE_STEP <= seconds) {
    float at = m.seenSpeed + (result.points * CURVE_STEP - m.seenAt) / passed * gained;
    result.curve[result.points++] = at > 0 ? lroundf(at * 10) : 0;
  }
  if (speed > figures.top) figures.top = speed;
  m.seenAt = seconds;
  m.seenSpeed = speed;
}

static void follow(Meter &m, int ticks) {
  if (m.count < LAUNCH + HALF_MIN) return;
  if (m.next == 0) {
    m.lead = launchLead(m);
    m.seenAt = m.seenSpeed = 0;
  }
  while (true) {
    int half = halfOf(m, m.next, ticks);
    if (m.next + half >= m.count) break;
    note(m, timeOf(m, m.next) * TICK + m.lead, speedOf(m, m.next, half));
    m.next += half / HALF_MIN;
  }
  m.result.figures.pull = m.result.figures.sprint[TO_200] - m.result.figures.sprint[TO_100];
}

// Mean time over one whole turn around a pulse. All slits have the same share, so their spacing drops out.
static float turnMean(const Meter &m, int i, uint32_t from) {
  int slits = m.gauge.slits, half = slits / 2;
  uint32_t time = timeOf(m, i - half);
  bool even = slits % 2 == 0;
  float sum = 0;
  for (int j = i - half; j <= i + half; j++) {
    if (j > i - half) time += m.gaps[j];
    float share = even && (j == i - half || j == i + half) ? 0.5f : 1;
    sum += share * (int32_t)(time - from);
  }
  return sum / slits;
}

// How far each slit is off its place, in parts of the distance between two.
static void learnSlits(Meter &m) {
  int slits = m.gauge.slits, half = slits / 2;
  float sum[SLITS_MAX] = {}, bend = (slits % 2 ? slits * slits - 1 : slits * slits + 2) / 24.0f;
  uint16_t found[SLITS_MAX] = {};
  float gapMax = pulseLength(m.gauge) * KMH / LEARN_SPEED / TICK;
  memset(m.slit, 0, sizeof m.slit);
  for (int i = half + 1; i + half + 1 < m.count; i++) {
    uint32_t time = timeOf(m, i);
    float gap = (timeOf(m, i + half) - timeOf(m, i - half)) / (2.0f * half);
    if (gap > gapMax) continue;
    float mean = turnMean(m, i, time), before = turnMean(m, i - 1, time), after = turnMean(m, i + 1, time);
    sum[i % slits] -= (mean - bend * (after - 2 * mean + before)) / gap;
    found[i % slits]++;
  }
  float all = 0;
  for (int k = 0; k < slits; k++) {
    if (found[k] < 8) return;
    sum[k] /= found[k];
    if (fabsf(sum[k]) > 0.3f) return;
    all += sum[k] / slits;
  }
  for (int k = 0; k < slits; k++) m.slit[k] = sum[k] - all;
}

static bool settled(const Meter &m) {
  const Result &result = m.result;
  if (m.seenAt < HOLD_SECONDS) return false;
  float before = result.curve[result.points - 1 - SETTLED_POINTS] / 10.0f;
  return result.figures.top - before <= SETTLED_GAIN * result.figures.top;
}

static void finish(Meter &m, Verdict verdict) {
  learnSlits(m);
  clear(m.result);
  m.next = 0;
  follow(m, verdict == Verdict::Lifted ? LIVE_TICKS : RESULT_TICKS);
  Result &result = m.result;
  result.verdict = verdict;
  // Without the rolling out.
  float held = result.figures.top * 10 * (1 - HELD_SHARE / 2);
  while (result.points > 1 && result.curve[result.points - 1] < held) result.points--;
  m.motion = Motion::Rolling;
  m.finished = true;
}

static void judge(Meter &m) {
  float top = m.result.figures.top;
  if (m.next && m.seenAt > CREEP_SECONDS && top < CREEP_SPEED) {
    m.motion = Motion::Rolling;
    return;
  }
  if (top >= PEAK_MIN) {
    if (settled(m)) return finish(m, Verdict::Counts);
    if (m.seenSpeed >= top * (1 - HELD_SHARE)) m.heldAt = m.seenAt;
    if (m.seenSpeed < top * (1 - LIFT_SHARE)) return finish(m, m.heldAt < HOLD_SECONDS ? Verdict::Lifted : Verdict::Counts);
  }
  if (m.count == PULSES_MAX || m.result.points == CURVE_MAX) finish(m, Verdict::Counts);
}

static void startRun(Meter &m, uint32_t at) {
  m.motion = Motion::Run;
  m.count = m.next = m.extra = m.missed = m.rawCount = 0;
  m.rawTime = 0;
  m.firstAt = at;
  m.speed = m.seenAt = m.seenSpeed = m.heldAt = 0;
  memset(m.slit, 0, sizeof m.slit);
  clear(m.result);
  append(m, 0);
}

// The usual distance between two pulses. It must not depend on what was filled in, or a mistake would go on forever.
static float usualGap(const Meter &m) {
  if (m.rawCount < USUAL_GAPS) return 0;
  uint16_t gaps[USUAL_GAPS];
  std::copy_n(m.rawGaps, USUAL_GAPS, gaps);
  std::nth_element(gaps, gaps + USUAL_GAPS / 2, gaps + USUAL_GAPS);
  return gaps[USUAL_GAPS / 2];
}

static void pulse(Meter &m, uint32_t at) {
  if (m.motion == Motion::Rolling || !m.gaps) return;
  if (m.motion == Motion::Rest) return startRun(m, at);
  uint32_t time = (at - m.firstAt) / TICK_US;
  float gap = time - m.lastTime, usual = usualGap(m);
  m.rawGaps[m.rawCount++ % USUAL_GAPS] = time - m.rawTime;
  m.rawTime = time;
  // The first gaps shrink quickly, there is no usual one yet.
  if (gap < (usual ? 0.5f * usual : 0.2f * m.gaps[m.count - 1])) {
    m.extra++;
    return;
  }
  int whole = usual ? lroundf(gap / usual) : 1;
  if (whole > 1 && whole <= LOST_MAX + 1) {
    uint32_t from = m.lastTime;
    for (int i = 1; i < whole; i++) append(m, from + gap * i / whole);
    m.missed += whole - 1;
  }
  append(m, time);
  follow(m, LIVE_TICKS);
  m.speed = m.next ? m.seenSpeed : pulseLength(m.gauge) * KMH / (gap * TICK);
  judge(m);
}

static void commit(Meter &m) {
  if (!m.pending) return;
  m.pending = false;
  m.level = !m.level;
  if (m.level) pulse(m, m.edgeAt);
}

void meterBegin(Meter &m, const Gauge &gauge) {
  uint16_t *gaps = m.gaps;
  memset(&m, 0, sizeof m);
  m.gauge = gauge;
  m.gaps = gaps;
  clear(m.result);
  meterReserve(m);
}

bool meterReserve(Meter &m) {
  if (!m.gaps) m.gaps = (uint16_t *)malloc(PULSES_MAX * sizeof *m.gaps);
  return m.gaps;
}

void meterRelease(Meter &m) {
  meterPause(m);
  free(m.gaps);
  m.gaps = nullptr;
}

void meterEdge(Meter &m, uint32_t at, bool level) {
  if (at - m.edgeAt >= GLITCH_US) commit(m);
  if (m.pending || level == m.level) m.glitches++;
  m.pending = level != m.level;
  m.edgeAt = at;
}

void meterIdle(Meter &m, uint32_t since) {
  if (since >= GLITCH_US) commit(m);
  float highest = pulseLength(m.gauge) * KMH / (since / 1e6f);
  if (m.speed > highest) m.speed = highest;
  if (since < REST_US) return;
  m.speed = 0;
  if (m.motion == Motion::Run && m.result.figures.top >= PEAK_MIN) finish(m, Verdict::Lifted);
  m.motion = Motion::Rest;
}

void meterPause(Meter &m) { m.motion = Motion::Rolling; }

bool meterFinished(Meter &m) {
  bool finished = m.finished;
  m.finished = false;
  return finished;
}

float meterSeconds(const Meter &m) { return m.next ? m.lastTime * TICK + m.lead : 0; }

float secondsOf(const Result &result) { return result.points ? (result.points - 1) * CURVE_STEP : 0; }

float speedAt(const Result &result, float seconds) {
  if (!result.points || seconds <= 0) return 0;
  float at = seconds / CURVE_STEP;
  int i = at;
  if (i >= result.points - 1) return result.curve[result.points - 1] / 10.0f;
  return (result.curve[i] + (at - i) * (result.curve[i + 1] - result.curve[i])) / 10.0f;
}
