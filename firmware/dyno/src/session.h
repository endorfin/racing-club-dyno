#pragma once
#include "meter.h"

// A measurement: the middle of three runs that count.
#define TRIES 3

struct Session {
  Result last;
  Result before;
  bool hasLast;
  bool hasBefore;
  uint8_t number;  // of the last run, 0 if it does not count
  uint8_t count;
  Figures tries[TRIES];
};

void sessionAdd(Session &session, const Result &result);
// Takes the last run back, which has to count.
void sessionDiscard(Session &session);
// Number of the next run, from 1 to TRIES.
int sessionNext(const Session &session);
// The middle of the runs that count and half the distance between the outer ones.
void sessionMiddle(const Session &session, Figures &middle, Figures &spread);
