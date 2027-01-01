#pragma once

#include <BibleIndex.h>
#include <PlanGuide.h>

#include "activities/Activity.h"
#include "components/UiAppHost.h"

// Shown after the last page of a reading, which is not done if passages were skipped. Returns a PlanReadingResult for
// the next reading, one with week 0 for the plan screen, or a cancelled result to go back to the page.
class ReadingDoneActivity final : public Activity, private UiAppHost {
 public:
  // `guide` and `index` must outlive the screen.
  ReadingDoneActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const readingplan::Guide& guide,
                      const bible::Index& index, readingplan::Key key, bool saveFailed);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool acceptsRemoteInput() const override { return routingReady(); }

 private:
  static void screenTrampoline(UiScreen& screen, void* user);
  void buildScreen(UiScreen& screen);
  void leave(readingplan::Key next);

  const readingplan::Guide& guide;
  const bible::Index& index;
  const readingplan::Key key;
  const readingplan::Key next;
  const bool hasNext;
  const bool saveFailed;
};
