#pragma once

#include <DevotionalCalendar.h>

#include "DevotionalReaderState.h"
#include "activities/Activity.h"
#include "components/UiAppHost.h"
#include "util/ButtonNavigator.h"

// One month at a time, across the years on the card. Returns a DevotionalDayResult for the chosen day.
class DevotionalCalendarActivity final : public Activity, private UiAppHost {
 public:
  // `state` must outlive the calendar, and its map must not be empty.
  DevotionalCalendarActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const DevotionalReaderState& state,
                             devotional::Day current);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool acceptsRemoteInput() const override { return routingReady(); }

 private:
  static void screenTrampoline(UiScreen& screen, void* user);
  void buildScreen(UiScreen& screen);
  void move(int delta);
  void moveMonth(int delta);
  void drawHoldHints();
  void showYear(int newYear);
  const devotional::DayMap& days() const { return year == state.year ? state.days : otherDays; }
  bool hasToday() const;
  void open(const devotional::Date& date);

  const DevotionalReaderState& state;
  int year;
  devotional::DayMap otherDays;  // for a year that is not open: assumed complete
  devotional::Day chosen;
  ButtonNavigator buttonNavigator;
};
