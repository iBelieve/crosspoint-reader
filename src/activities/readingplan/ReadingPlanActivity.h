#pragma once

#include <BibleIndex.h>
#include <PlanGuide.h>

#include <memory>
#include <string>

#include "activities/Activity.h"
#include "components/UiAppHost.h"
#include "util/ButtonNavigator.h"

// The plan, a week in each row, with the passages of the selected reading below. From Home it opens
// the Bible on the chosen reading. Over the reader it returns a PlanReadingResult.
class ReadingPlanActivity final : public Activity, private UiAppHost {
 public:
  static constexpr char NAME[] = "ReadingPlan";

  ReadingPlanActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  // `guide` and `index` must outlive the screen.
  ReadingPlanActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, readingplan::Guide& guide,
                      const bible::Index& index, readingplan::Key current);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool acceptsRemoteInput() const override { return routingReady(); }

 private:
  static void screenTrampoline(UiScreen& screen, void* user);
  void buildScreen(UiScreen& screen);
  void buildProblem(UiScreen& screen) const;
  void buildWeeks(UiScreen& screen, const freeink::ui::Rect& area, int rows, int rowHeight);
  void buildReading(UiScreen& screen, const freeink::ui::Rect& area);
  void weekLabel(int week, char* text, size_t size) const;
  void drawHoldHints();
  void load();
  void select(readingplan::Key key);
  void toggleDone();
  void read();

  std::unique_ptr<readingplan::Guide> ownGuide;
  std::unique_ptr<bible::Index> ownIndex;
  std::string biblePath;
  // Both are nullptr when there is a problem to show.
  readingplan::Guide* guide = nullptr;
  const bible::Index* index = nullptr;
  const bool fromHome;
  bool saveFailed = false;
  readingplan::Key chosen;
  ButtonNavigator buttonNavigator;
};
