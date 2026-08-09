// ClockMode.h — the time + weather face (see Mode.h).
//
// The default screen: big clock, date, and (optionally) current conditions with
// today's high/low. Time comes from the shared SNTP clock (Clock.h); weather
// from WeatherClient.
#pragma once
#include "Mode.h"
#include "config.h"

class ClockFaceMode : public DisplayMode {
 public:
  const char* id() const override { return "clock"; }
  uint8_t modeConst() const override { return MODE_CLOCK; }

  void begin(const Settings& s) override;
  void service(const Settings& s) override;
  void invalidate(const Settings& s) override;
  void wake(const Settings& s) override { needRender_ = true; }

 private:
  int      lastMin_ = -1;       // minute currently painted
  int      lastSec_ = -1;       // second currently painted (seconds display only)
  uint32_t wxRendered_ = 0xFFFFFFFF;
  bool     needRender_ = true;
};

extern ClockFaceMode g_clockMode;
