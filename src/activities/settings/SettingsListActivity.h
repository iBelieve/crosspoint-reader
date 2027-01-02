#pragma once

#include <array>
#include <memory>

#include "SettingsSection.h"
#include "activities/UiListActivity.h"

// Settings root: one row per SettingsSection, each opening a
// SettingsActivity with that group's settings, then the tools that are not
// on Home: File Transfer, Sync Content once its service is set, the OPDS browser once a server is saved, Browse Files,
// and Plugins while they are enabled.
class SettingsListActivity final : public UiListActivity {
  // Section opened on the first loop pass (End = none), e.g. returning to
  // Network after the Wi-Fi rows' silent restart.
  SettingsSection pendingSection;

  // What a row opens: a SettingsSection, or one of these.
  enum Tool : int16_t {
    FILE_TRANSFER = SETTINGS_SECTION_COUNT,
    SYNC_CONTENT,
    OPDS_BROWSER,
    BROWSE_FILES,
    PLUGINS,
    TOOL_END
  };
  std::array<freeink::ui::ListItem, TOOL_END> rowItems_{};
  std::array<int16_t, TOOL_END> rowTargets_{};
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
