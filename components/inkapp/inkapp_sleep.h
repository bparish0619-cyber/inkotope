#pragma once
// Deep-sleep planning: state that survives deep sleep plus the pure time arithmetic behind it.
// The arithmetic has no ESP dependencies so tests/test_sleep.cpp can run it on a computer.
#include <algorithm>
#include <cstdint>

namespace esphome {
namespace inkapp {

// Kept in RTC memory: survives deep sleep, zeroed by a power cycle or restart.
struct SleepState {
  int64_t last_sync;    // epoch of the last NTP sync or timer-wake sync attempt
  int64_t clock_seen;   // epoch of the last alarm check (detects alarms that fell due while asleep)
  int32_t rotation;     // display rotation when it went to sleep
  bool manual;          // asleep because of "Sleep Now"
  char resume_app[32];  // built-in app to reopen on a button wake ("" = none)
};
extern SleepState g_sleep_state;

static const int SLEEP_DAY_S = 30 * 60;           // clock refresh during the day
static const int SLEEP_NIGHT_S = 60 * 60;         // Night Mode
static const int SLEEP_MANUAL_S = 8 * 60 * 60;    // "Sleep Now": backup wake, buttons wake it any time
static const int SLEEP_LOW_BAT_S = 12 * 60 * 60;  // battery nearly empty: backup wake only
static const int ALARM_HOLD_S = 120;              // stay awake when an alarm is this close
static const int ALARM_LATE_S = 600;              // still ring an alarm missed by up to this long

inline bool in_night(int hour, int from, int to) {
  return from < to ? (hour >= from && hour < to) : (hour >= from || hour < to);
}

// Seconds from second-of-day `now` until second-of-day `target` (0..86399)
inline int secs_until(int now, int target) { return ((target - now) % 86400 + 86400) % 86400; }

// Timer length for a sleep of `base` seconds, shortened for an alarm due in `alarm_in` seconds (-1 = none).
// The RTC oscillator can drift by a few percent, so aim early (3%, at least 60 s) and sleep again if needed.
inline int plan_sleep(int base, int alarm_in) {
  int s = base;
  if (alarm_in >= 0)
    s = std::min(s, alarm_in - std::max(60, alarm_in / 30));
  return std::max(10, s);
}

// True when the daily alarm at second-of-day `alarm` fell due after epoch `prev` and no more than
// ALARM_LATE_S ago. `now_sod` is the local second-of-day at epoch `now`.
inline bool alarm_due(int64_t prev, int64_t now, int now_sod, int alarm) {
  if (prev <= 0 || now <= prev)
    return false;
  const int since = secs_until(alarm, now_sod);
  return since <= ALARM_LATE_S && since < now - prev;
}

// One NTP sync (or attempt) a day is enough on timer wakes
inline bool sync_due(int64_t now, int64_t last) { return last <= 0 || now < last || now - last >= 86400; }

}  // namespace inkapp
}  // namespace esphome
