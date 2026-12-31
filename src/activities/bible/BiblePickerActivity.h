#pragma once

#include <BibleIndex.h>

#include "activities/Activity.h"
#include "components/UiAppHost.h"
#include "util/ButtonNavigator.h"

// Book list, then chapter grid. Returns a ChapterResult, or a cancelled result that
// carries a MenuResult when the menu was asked for. Without an index it explains
// that no Bible is installed.
class BiblePickerActivity final : public Activity, private UiAppHost {
 public:
  static constexpr char NAME[] = "BiblePicker";

  // `index` must outlive the picker.
  BiblePickerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const bible::Index* index = nullptr,
                      bible::Chapter current = {});

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool acceptsRemoteInput() const override { return routingReady(); }

 private:
  enum class Step : uint8_t { Missing, Books, Chapters };

  static void screenTrampoline(UiScreen& screen, void* user);
  static void provideRow(void* user, uint16_t row, freeink::ui::ListItem& item);
  void buildScreen(UiScreen& screen);
  void buildBooks(UiScreen& screen);
  void buildChapters(UiScreen& screen);
  const char* title() const;
  void move(int direction, bool coarse);
  void choose();
  void back();
  void open(int chapter);
  void cancel(bool toMenu);

  const bible::Index* index;
  const bible::Chapter current;
  Step step;
  bible::Chapter chosen;
  int topRow = 0;
  freeink::ui::ListNav nav;
  ButtonNavigator buttonNavigator;
  char countText[12] = {};
};
