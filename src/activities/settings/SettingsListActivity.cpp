#include "SettingsListActivity.h"

#include <GfxRenderer.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "SettingsActivity.h"
#include "activities/home/FileBrowserActivity.h"
#include "activities/plugins/PluginCatalogActivity.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"

namespace fui = freeink::ui;

namespace {
constexpr int16_t ICON_SIZE = 32;
// Row icons, indexed by SettingsSection.
constexpr const freeink::Icon* SECTION_ICONS[SETTINGS_SECTION_COUNT] = {
    &icon_settings_32, &icon_smartphone_32, &icon_book_open_32, &icon_pointer_32, &icon_library_32, &icon_wifi_32,
};
}  // namespace

SettingsListActivity::SettingsListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                           const SettingsSection openSection)
    : UiListActivity("SettingsList", renderer, mappedInput), pendingSection(openSection) {}

void SettingsListActivity::onEnter() {
  UiListActivity::onEnter();
  rebuildRows();
}

void SettingsListActivity::onExit() {
  UiListActivity::onExit();
  UITheme::getInstance().reload();  // Re-apply theme in case it was changed
}

void SettingsListActivity::loop() {
  if (pendingSection != SettingsSection::End) {
    const SettingsSection section = pendingSection;
    pendingSection = SettingsSection::End;
    openSection(section);
    return;
  }
  UiListActivity::loop();
}

// Rebuilds the rows; call when entering and after a child screen returns (the
// UI language or the Plugins setting may have changed).
void SettingsListActivity::rebuildRows() {
  const auto setRow = [this](const size_t row, const StrId label, const freeink::Icon& icon) {
    auto& item = rowItems_[row];
    item.label = I18N.get(label);
    item.icon = fui::bitmapFromIcon(icon);
    item.actionValue = static_cast<int16_t>(row);
  };
  for (size_t i = 0; i < SETTINGS_SECTION_COUNT; ++i) setRow(i, SETTINGS_SECTION_TITLES[i], *SECTION_ICONS[i]);
  setRow(FILES_ROW, StrId::STR_BROWSE_FILES, icon_folder_32);
  // Listed while enabled even with none installed: Plugin Hub installs from there.
  setRow(PLUGINS_ROW, StrId::STR_PLUGINS, icon_blocks_32);
  rowCount_ = SETTINGS.pluginsEnabled ? PLUGINS_ROW + 1 : PLUGINS_ROW;
}

void SettingsListActivity::buildScreen(UiScreen& screen) {
  screen.setContentMarginFromScreen(fullWidthContentMargin());

  fui::ListProps props = makeListProps();
  props.items = rowItems_.data();
  props.count = static_cast<uint16_t>(rowCount_);
  props.action = ACTION_ROW;
  // Rows are as tall as a label plus a small second line, giving the icons air.
  const auto& theme = screen.theme();
  const int16_t textHeight = static_cast<int16_t>(screen.target().lineHeight(theme.bodyText.font) +
                                                  screen.target().lineHeight(theme.smallText.font));
  const int16_t paddingY = mappedInput.hasTouch() ? theme.listTouchRowPaddingY : theme.listRowPaddingY;
  props.rowHeight = static_cast<int16_t>(std::max<int16_t>(textHeight, ICON_SIZE) + 2 * paddingY);
  syncListViewport(screen, props);
  screen.list(props);
}

void SettingsListActivity::activateIndex(const int index) {
  // The child screen replaces this one; a lingering flash would gray an
  // unrelated element on return.
  app.clearTapFlash();
  nav.selected = index;
  switch (static_cast<size_t>(index)) {
    case FILES_ROW:
      openTool(makeUniqueNoThrow<FileBrowserActivity>(renderer, mappedInput));
      break;
    case PLUGINS_ROW:
      openTool(makeUniqueNoThrow<PluginCatalogActivity>(renderer, mappedInput));
      break;
    default:
      openSection(static_cast<SettingsSection>(index));
      break;
  }
}

void SettingsListActivity::openTool(std::unique_ptr<Activity> activity) {
  if (!activity) {
    LOG_ERR("SETTINGS", "OOM: Browse Files or Plugins");
    return;
  }
  startActivityForResult(std::move(activity), [this](const ActivityResult&) { onChildClosed(); });
}

void SettingsListActivity::onChildClosed() {
  rebuildRows();
  // A theme change in a section must restyle this screen too.
  resetUi();
  requestUpdate();
}

void SettingsListActivity::openSection(const SettingsSection section) {
  nav.selected = static_cast<int>(section);
  auto activity = makeUniqueNoThrow<SettingsActivity>(renderer, mappedInput, section);
  if (!activity) {
    LOG_ERR("SETTINGS", "OOM: SettingsActivity");
    return;
  }
  startActivityForResult(std::move(activity), [this](const ActivityResult&) { onChildClosed(); });
}

void SettingsListActivity::onBackButton() { onGoHome(); }

void SettingsListActivity::drawChrome() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  // Version rides in the header's trailing label slot: the footer position
  // conflicts with button hints on non-touch devices.
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight},
                 tr(STR_SETTINGS_TITLE), CROSSPOINT_VERSION);
}
