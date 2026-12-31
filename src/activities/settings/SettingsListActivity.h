#pragma once

#include <array>
#include <memory>

#include "SettingsSection.h"
#include "activities/UiListActivity.h"

// Settings root: one row per SettingsSection, each opening a
// SettingsActivity with that group's settings, then the tools that are not
// on Home: Browse Files, and Plugins while they are enabled.
class SettingsListActivity final : public UiListActivity {
  // Section opened on the first loop pass (End = none), e.g. returning to
  // Network after the Wi-Fi rows' silent restart.
  SettingsSection pendingSection;

  static constexpr size_t FILES_ROW = SETTINGS_SECTION_COUNT;
  static constexpr size_t PLUGINS_ROW = FILES_ROW + 1;
  std::array<freeink::ui::ListItem, PLUGINS_ROW + 1> rowItems_{};
  size_t rowCount_ = 0;

  void rebuildRows();
  void openSection(SettingsSection section);
  void openTool(std::unique_ptr<Activity> activity);
  void onChildClosed();

  int listCount() const override { return static_cast<int>(rowCount_); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onBackButton() override;
  void drawChrome() override;

 public:
  explicit SettingsListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                SettingsSection openSection = SettingsSection::End);
  void onEnter() override;
  void onExit() override;
  void loop() override;
};
