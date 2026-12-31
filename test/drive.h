#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include <algorithm>
#include <functional>
#include <random>
#include <vector>

#include "../firmware/dyno/src/meter.h"

// A car on the roller: turns a speed over time into the edges the light barrier gives.
struct Drive {
  Gauge gauge = {19.0f, 12};
  std::vector<double> slit;        // mm on the roller each slit is off its place
  double duty = 0.5;               // share of the light in the distance between two slits
  double chatter = 0;              // chance that an edge chatters
  double phase = 0.5;              // where the disc stands at the start, in slits
  uint32_t clock = 1000000;        // microseconds at the start
  std::mt19937 random{1};

  struct Edge {
    uint32_t at;
    bool level;
  };

  double step() const { return gauge.roller * M_PI / gauge.slits / 1000; }

  // `speed` in km/h over seconds
  std::vector<Edge> edges(const std::function<double(double)> &speed, double seconds) {
    const double dt = 2e-4;
    std::vector<double> marks;     // in slits: even ones light up, odd ones go dark
    double length = 0;
    for (double t = 0; t < seconds; t += dt) length += speed(t) / 180 * dt;
    int slits = length / step() + 2;
    for (int i = 1; i <= slits; i++) {
      double off = slit.empty() ? 0 : slit[i % gauge.slits] / 1000 / step();
      marks.push_back(i + off);
      marks.push_back(i + off + duty);
    }
    std::vector<Edge> result;
    double at = phase, before = phase;
    size_t next = 0;
    while (next < marks.size() && marks[next] <= phase) next++;
    std::uniform_real_distribution<double> chance(0, 1);
    for (double t = 0; t < seconds && next < marks.size(); t += dt) {
      before = at;
      at += speed(t) / 180 * dt / step();
      while (next < marks.size() && at >= marks[next]) {
        double when = t + (marks[next] - before) / (at - before) * dt;
        bool level = next % 2 == 0;
        uint32_t stamp = clock + (uint32_t)llround(when * 1e6);
        if (chance(random) < chatter) {
          result.push_back({stamp, level});
          result.push_back({stamp + 40, !level});
          stamp += 90;
        }
        result.push_back({stamp, level});
        next++;
      }
    }
    return result;
  }
};

// When a speed over time first reaches a target.
inline double reached(const std::function<double(double)> &speed, double target, double seconds) {
  for (double t = 0; t < seconds; t += 1e-4) {
    if (speed(t) >= target) return t;
  }
  return NAN;
}

// Gives the edges to the meter and lets the roller rest afterwards.
inline bool give(Meter &meter, const std::vector<Drive::Edge> &edges, bool rest = true) {
  bool finished = false;
  if (!edges.empty()) meter.level = !edges[0].level;
  for (size_t i = 0; i < edges.size(); i++) {
    if (i) {
      uint32_t gap = edges[i].at - edges[i - 1].at;
      if (gap > 400) meterIdle(meter, gap - 100);
    }
    meterEdge(meter, edges[i].at, edges[i].level);
    finished |= meterFinished(meter);
  }
  if (rest) {
    meterIdle(meter, 1000);
    finished |= meterFinished(meter);
    meterIdle(meter, 600000);
    finished |= meterFinished(meter);
  }
  return finished;
}

// Edges as the board prints them after CMD_EDGES:1, without the EDGES: in front: the time since the last one, then what
// the barrier shows.
inline std::vector<Drive::Edge> recorded(const char *path) {
  std::vector<Drive::Edge> edges;
  FILE *file = fopen(path, "r");
  if (!file) return edges;
  uint32_t at = 1000000, gap;
  char level;
  while (fscanf(file, "%u%c", &gap, &level) == 2) edges.push_back({at += gap, level == '+'});
  fclose(file);
  return edges;
}

// Gives the edges the way the loop of the board does, which stands still while a frame is drawn.
inline bool replay(Meter &meter, const std::vector<Drive::Edge> &edges) {
  bool finished = false;
  uint32_t now = edges[0].at, taken = now, frame = now;
  for (size_t next = 0; next < edges.size() || now - taken < 700000; now += 1050) {
    for (; next < edges.size() && edges[next].at <= now; next++, taken = now) meterEdge(meter, edges[next].at, edges[next].level);
    meterIdle(meter, now - taken);
    finished |= meterFinished(meter);
    if (now - frame >= 50000) frame = now += 14000;
  }
  return finished;
}
