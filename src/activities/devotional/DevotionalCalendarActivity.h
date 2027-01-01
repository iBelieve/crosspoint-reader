#pragma once

#include <DevotionalCalendar.h>

#include "activities/Activity.h"
#include "components/UiAppHost.h"
#include "util/ButtonNavigator.h"

struct DevotionalReaderState;

// One month of the year at a time. Returns a ChapterResult for the chosen day, or a cancelled
// result that carries a MenuResult when the menu was asked for.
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
  void cancel(bool toMenu);

  const DevotionalReaderState& state;
  devotional::Day chosen;
  ButtonNavigator buttonNavigator;
};
