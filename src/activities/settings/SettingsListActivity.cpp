#include "SettingsListActivity.h"

#include <GfxRenderer.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "OpdsServerListActivity.h"
#include "OpdsServerStore.h"
#include "SettingsActivity.h"
#if CROSSPOINT_BIBLE
#include "activities/contentsync/ContentSyncActivity.h"
#include "activities/contentsync/ContentSyncStore.h"
#endif
#include "activities/home/FileBrowserActivity.h"
#include "activities/network/CrossPointWebServerActivity.h"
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
// UI language, the OPDS servers or the Plugins setting may have changed).
void SettingsListActivity::rebuildRows() {
  rowCount_ = 0;
  const auto addRow = [this](const int16_t target, const StrId label, const freeink::Icon& icon) {
    auto& item = rowItems_[rowCount_];
    item.label = I18N.get(label);
    item.icon = fui::bitmapFromIcon(icon);
    item.actionValue = static_cast<int16_t>(rowCount_);  // a tap reports it as the row
    rowTargets_[rowCount_++] = target;
  };
  for (size_t i = 0; i < SETTINGS_SECTION_COUNT; ++i) {
    addRow(static_cast<int16_t>(i), SETTINGS_SECTION_TITLES[i], *SECTION_ICONS[i]);
  }
  addRow(FILE_TRANSFER, StrId::STR_FILE_TRANSFER, icon_upload_32);
#if CROSSPOINT_BIBLE
  if (CONTENT_SYNC_STORE.isSet()) addRow(SYNC_CONTENT, StrId::STR_CONTENT_SYNC, icon_refresh_cw_32);
#endif
  if (OPDS_STORE.hasServers()) addRow(OPDS_BROWSER, StrId::STR_OPDS_BROWSER, icon_book_32);
  addRow(BROWSE_FILES, StrId::STR_BROWSE_FILES, icon_folder_32);
  // Listed while enabled even with none installed: Plugin Hub installs from there.
  if (SETTINGS.pluginsEnabled) addRow(PLUGINS, StrId::STR_PLUGINS, icon_blocks_32);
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
  const int16_t target = rowTargets_[index];
  switch (target) {
    case FILE_TRANSFER:
      openTool(makeUniqueNoThrow<CrossPointWebServerActivity>(renderer, mappedInput));
      break;
#if CROSSPOINT_BIBLE
    case SYNC_CONTENT:
      openTool(makeUniqueNoThrow<ContentSyncActivity>(renderer, mappedInput));
      break;
#endif
    case OPDS_BROWSER:
      openTool(OpdsServerListActivity::createBrowser(renderer, mappedInput));
      break;
    case BROWSE_FILES:
      openTool(makeUniqueNoThrow<FileBrowserActivity>(renderer, mappedInput));
      break;
    case PLUGINS:
      openTool(makeUniqueNoThrow<PluginCatalogActivity>(renderer, mappedInput));
      break;
    default:
      openSection(static_cast<SettingsSection>(target));
      break;
  }
}

void SettingsListActivity::openTool(std::unique_ptr<Activity> activity) {
  if (!activity) {
    LOG_ERR("SETTINGS", "OOM: tool screen");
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
