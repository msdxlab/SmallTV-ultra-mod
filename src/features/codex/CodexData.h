// CodexData.h — runtime (volatile) Codex usage snapshot from the daemon.
//
// Codex reports its limits as a primary/secondary window pair, but which windows
// exist depends on the plan: some carry both a rolling 5-hour and a weekly
// window, others (e.g. "prolite") only the weekly one. The daemon normalises
// them into the same two slots the Claude page uses, and marks a slot the plan
// does not have with a negative percentage so this page can drop the card
// instead of drawing a permanent 0%.
#pragma once
#include <Arduino.h>

#define CODEX_NO_WINDOW (-1.0f)

struct CodexData {
  float    sessionPct;       // 5-hour window utilization (0..100), <0 = plan has none
  int      sessionResetMin;  // minutes until the 5-hour window resets
  float    weeklyPct;        // 7-day window utilization (0..100)
  int      weeklyResetMin;   // minutes until the 7-day window resets
  char     status[16];       // "allowed" / "allowed_warning" / "rejected"
  char     plan[16];         // plan token, e.g. "prolite" (shown under the meters)

  bool     valid;            // populated at least once
  bool     error;            // most recent fetch failed
  uint32_t lastOkMs;         // millis() of last good update

  bool hasSession() const { return sessionPct >= 0.0f; }

  void clear() {
    sessionPct = CODEX_NO_WINDOW;
    weeklyPct = 0;
    sessionResetMin = weeklyResetMin = 0;
    status[0] = 0;
    plan[0] = 0;
    valid = false;
    error = false;
    lastOkMs = 0;
  }
};
