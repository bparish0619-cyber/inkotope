// Host test for the deep-sleep planning helpers:
//   g++ -std=c++17 -Wall -o /tmp/test_sleep tests/test_sleep.cpp && /tmp/test_sleep
#undef NDEBUG
#include "../components/inkapp/inkapp_sleep.h"
#include <cassert>
#include <cstdio>
using namespace esphome::inkapp;

int main() {
  // Night window, including one that crosses midnight
  assert(in_night(0, 0, 6) && in_night(5, 0, 6) && !in_night(6, 0, 6));
  assert(in_night(23, 22, 6) && in_night(3, 22, 6) && !in_night(12, 22, 6));

  assert(secs_until(86390, 10) == 20 && secs_until(10, 10) == 0);

  // No alarm: full length. Alarm: wake at least 60 s early. Never zero, so there is always a timer.
  assert(plan_sleep(1800, -1) == 1800);
  assert(plan_sleep(1800, 7200) == 1800);
  assert(plan_sleep(1800, 1000) == 940);
  assert(plan_sleep(SLEEP_MANUAL_S, 28000) == 28000 - 933);
  assert(plan_sleep(1800, 5) == 10);

  // Any alarm is reached awake, even if every sleep runs 2% long or short
  for (double drift : {0.98, 1.0, 1.02})
    for (int base : {SLEEP_DAY_S, SLEEP_NIGHT_S, SLEEP_MANUAL_S, SLEEP_LOW_BAT_S})
      for (int start = ALARM_HOLD_S + 1; start < 86400; start += 37) {
        double left = start;
        int wakes = 0;
        while (left > ALARM_HOLD_S) {
          left -= plan_sleep(base, (int) left) * drift;
          assert(++wakes < 100);
        }
        assert(left > 0);
      }

  // Alarm at 07:00
  const int a = 7 * 3600;
  assert(alarm_due(1000, 1001, a, a));                // ordinary one-second tick
  assert(!alarm_due(1001, 1002, a + 1, a));           // rings once only
  assert(alarm_due(1000, 1003, a + 2, a));            // skipped second
  assert(alarm_due(1000, 3000, a + 300, a));          // slept through it, 5 min late
  assert(!alarm_due(1000, 9000, a + 601, a));         // too late
  assert(!alarm_due(0, 9000, a, a));                  // first check after power-on
  assert(!alarm_due(5000, 5001, a + 30, a));          // alarm set to a time that just passed
  assert(alarm_due(1000, 1060, 10, 86390));           // across midnight

  assert(sync_due(1000, 0) && sync_due(90000, 100) && sync_due(50, 100) && !sync_due(5000, 100));
  puts("sleep tests passed");
}
