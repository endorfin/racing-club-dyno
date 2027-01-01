#pragma once
#include <stddef.h>

#include "app.h"

enum class Told : uint8_t { Nothing, Ready, Rolling, Run };

// What the Racing Club sees while it watches: whether a run can start, the curve as it grows and the result.
struct Live {
  bool on;
  Told told;
  uint16_t sent;
  bool finished;
  bool headed;
};

// Tells everything from the start again. First comes a run that ended while the connection was gone, as long as the
// display still shows its result.
void liveStart(Live &live, const App &app);
// The connection is gone. A run whose start the Racing Club has seen still belongs to it.
void liveLost(Live &live);
// The run is over: its result and the whole curve come next.
void liveResult(Live &live);
// The run that is going on or has just ended does not count any more.
void liveForget(Live &live);
// The next message with at most `room` characters, false if there is nothing to tell. `live` moves on with it; whoever
// could not send it goes on from the one before.
bool liveNext(Live &live, const Meter &meter, const App &app, const Session &session, char *text, size_t room);
