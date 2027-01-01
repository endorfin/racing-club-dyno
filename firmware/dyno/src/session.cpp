#include "session.h"

#include <math.h>

void sessionAdd(Session &session, const Result &result) {
  session.before = session.last;
  session.hasBefore = session.hasLast;
  session.last = result;
  session.hasLast = true;
  session.number = 0;
  if (session.count == TRIES) session.count = 0;
  if (result.verdict != Verdict::Counts) return;
  session.tries[session.count] = result.figures;
  session.number = ++session.count;
}

void sessionDiscard(Session &session) {
  session.count--;
  session.last = session.before;
  session.hasLast = session.hasBefore;
  session.hasBefore = false;
  session.number = session.hasLast && session.last.verdict != Verdict::Counts ? 0 : session.count;
}

int sessionNext(const Session &session) { return session.count % TRIES + 1; }

template <typename Pick>
static void middleOf(const Session &session, Pick pick, float &middle, float &spread) {
  float values[TRIES];
  int count = 0;
  for (int i = 0; i < session.count; i++) {
    float value = pick(session.tries[i]);
    if (isnan(value)) continue;
    int at = count++;
    for (; at > 0 && values[at - 1] > value; at--) values[at] = values[at - 1];
    values[at] = value;
  }
  middle = spread = NAN;
  // A value that half of the runs did not reach does not stand for the measurement.
  if (count * 2 <= session.count) return;
  middle = (values[(count - 1) / 2] + values[count / 2]) / 2;
  spread = (values[count - 1] - values[0]) / 2;
}

void sessionMiddle(const Session &session, Figures &middle, Figures &spread) {
  for (int i = 0; i < TARGETS; i++) {
    middleOf(session, [i](const Figures &one) { return one.sprint[i]; }, middle.sprint[i], spread.sprint[i]);
  }
  middleOf(session, [](const Figures &one) { return one.pull; }, middle.pull, spread.pull);
  middleOf(session, [](const Figures &one) { return one.top; }, middle.top, spread.top);
}
