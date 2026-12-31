#if CROSSPOINT_BIBLE

#include "BiblePickerActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <components/controls/button.h>

#include <algorithm>
#include <cstdio>
#include <utility>

#include "MappedInputManager.h"
#include "activities/reader/ReaderUtils.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace fui = freeink::ui;
using Button = MappedInputManager::Button;

namespace {
constexpr int CELL_HEIGHT = 52;
constexpr int CELL_GAP = 8;
constexpr int SIDE_MARGIN = 16;
}  // namespace

BiblePickerActivity::BiblePickerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                         const bible::Index* index, const bible::Chapter current)
    : Activity(NAME, renderer, mappedInput),
      UiAppHost(renderer),
      index(index),
      current(current),
      step(index ? Step::Books : Step::Missing),
      chosen(current) {}

void BiblePickerActivity::onEnter() {
  Activity::onEnter();
  nav.reset(current.book);
  resetUi();
  app.setScreen(&BiblePickerActivity::screenTrampoline, this);
  requestUpdate();
}

void BiblePickerActivity::screenTrampoline(UiScreen& screen, void* user) {
  static_cast<BiblePickerActivity*>(user)->buildScreen(screen);
}

void BiblePickerActivity::provideRow(void* user, const uint16_t row, fui::ListItem& item) {
  auto& self = *static_cast<BiblePickerActivity*>(user);
  const bible::Index& index = *self.index;
  snprintf(self.countText, sizeof(self.countText), "%d", index.chapters(row));
  item.label = index.name(row);
  item.value = self.countText;
  item.actionValue = static_cast<int16_t>(row);
  const int group = index.groupOf(row);
  const char* heading = index.groupName(group);
  if (index.firstBookOf(group) == row && heading[0] != '\0') item.sectionHeading = heading;
}

void BiblePickerActivity::buildScreen(UiScreen& screen) {
  screen.setContentMarginFromScreen(safeAreaContentMargin(renderer));
  switch (step) {
    case Step::Missing: {
      const fui::Rect body = screen.body();
      const int middle = body.y + body.height / 2 - 60;
      const Rect area{body.x + 40, middle, body.width - 80, 160};
      UITheme::drawCenteredWrappedText(renderer, Rect{area.x, area.y - 60, area.width, 50}, UI_12_FONT_ID,
                                       tr(STR_BIBLE_MISSING), 2, true, EpdFontFamily::BOLD);
      UITheme::drawCenteredWrappedText(renderer, area, UI_10_FONT_ID, tr(STR_BIBLE_MISSING_HINT), 6, true,
                                       EpdFontFamily::REGULAR, UITheme::TextVerticalAlignment::TOP);
      break;
    }
    case Step::Books:
      buildBooks(screen);
      break;
    case Step::Chapters:
      buildChapters(screen);
      break;
  }
}

void BiblePickerActivity::buildBooks(UiScreen& screen) {
  fui::ListProps props = makeListProps();
  props.rowProvider = &BiblePickerActivity::provideRow;
  props.rowProviderCtx = this;
  props.count = static_cast<uint16_t>(index->bookCount());
  props.inputMask = fui::InputNone;
  props.valueInset = 8;
  props.partialTrailingRow = true;
  const int prevTop = nav.top;
  const bool trusted = nav.trusts(props.count);
  const int drawn = nav.drawnRows;
  screen.syncListViewport(nav, props, props.count, 0);
  // Keep the view still while the selection moves inside it, as UiListActivity does.
  if (nav.followPending && trusted && drawn > 0 && props.selectedIndex >= prevTop &&
      props.selectedIndex < prevTop + drawn) {
    nav.top = prevTop;
    props.topIndex = static_cast<uint16_t>(prevTop);
  }
  screen.list(props);
}

void BiblePickerActivity::buildChapters(UiScreen& screen) {
  const auto& theme = screen.theme();
  const int lineHeight = screen.target().lineHeight(theme.smallText.font);
  const fui::Rect footer = screen.takeBottom(static_cast<int16_t>(lineHeight + CELL_GAP), CELL_GAP);
  char text[96];
  snprintf(text, sizeof(text), tr(STR_BIBLE_GO_TO), index->reference(chosen).c_str());
  fui::TextStyle centered = theme.smallText;
  centered.align = fui::TextAlign::Center;
  screen.target().text(footer, text, centered);

  const fui::Rect body = screen.body();
  const int columns = bible::gridColumns(renderer.getScreenWidth() > renderer.getScreenHeight());
  const int count = index->chapters(chosen.book);
  const int width = (body.width - 2 * SIDE_MARGIN - (columns - 1) * CELL_GAP) / columns;
  const int rows = std::max(1, (body.height + CELL_GAP) / (CELL_HEIGHT + CELL_GAP));
  if (width <= 0) return;
  topRow = bible::gridTopRow(topRow, chosen.chapter, columns, rows, count);

  // Reused across cells; its styles are too large for the stack.
  static fui::ButtonProps cell;
  cell.inputMask = fui::InputNone;
  cell.text = theme.bodyText;
  cell.text.align = fui::TextAlign::Center;
  cell.styles = fui::defaultKeyStyles();
  cell.radius = 4;
  cell.minTouchSize = 0;
  char label[12];
  cell.label = label;
  for (int i = 0; i < rows * columns; ++i) {
    const int chapter = topRow * columns + i + 1;
    if (chapter > count) break;
    snprintf(label, sizeof(label), "%d", chapter);
    cell.state = chapter == chosen.chapter ? fui::StateSelected : fui::StateNormal;
    const fui::Rect rect{static_cast<int16_t>(body.x + SIDE_MARGIN + (i % columns) * (width + CELL_GAP)),
                         static_cast<int16_t>(body.y + (i / columns) * (CELL_HEIGHT + CELL_GAP)),
                         static_cast<int16_t>(width), CELL_HEIGHT};
    fui::button(screen.frame(), rect, cell);
  }
  cell.label = nullptr;
}

const char* BiblePickerActivity::title() const {
  switch (step) {
    case Step::Missing:
      return tr(STR_BIBLE);
    case Step::Books:
      return tr(STR_BIBLE_GO_TO_BOOK);
    case Step::Chapters:
      return index->name(chosen.book);
  }
  return "";
}

void BiblePickerActivity::render(RenderLock&&) {
  char count[32] = "";
  const char* subtitle = nullptr;
  if (step == Step::Books) {
    subtitle = index->id();
  } else if (step == Step::Chapters) {
    snprintf(count, sizeof(count), tr(STR_BIBLE_CHAPTER_COUNT), index->chapters(chosen.book));
    subtitle = count;
  }
  for (int pass = 0; pass < 9; ++pass) {
    renderer.clearScreen();
    GUI.drawHeader(renderer, UITheme::getInstance().getHeaderRect(renderer, true, false), title(), subtitle);
    renderUi();
    if (!nav.consumeRebuildNeeded()) break;
  }
  MappedInputManager::Labels labels;
  switch (step) {
    case Step::Missing:
      labels = mappedInput.mapLabels(tr(STR_BACK), "", "", "");
      break;
    case Step::Books:
      labels = mappedInput.mapLabels(tr(STR_BACK), tr(STR_SELECT), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
      break;
    case Step::Chapters:
      labels = mappedInput.mapLabels(tr(STR_BACK), tr(STR_OPEN), "-1", "+1");
      break;
  }
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

void BiblePickerActivity::move(const int direction, const bool coarse) {
  if (step == Step::Books) {
    const int book = nav.selected;
    nav.requestSelection(coarse ? bible::stepGroup(*index, book, direction) : bible::stepBook(*index, book, direction));
  } else if (step == Step::Chapters) {
    RenderLock lock;
    chosen.chapter = bible::stepChapter(chosen.chapter, coarse ? direction * bible::COARSE_CHAPTER_STEP : direction,
                                        index->chapters(chosen.book));
  }
  requestUpdate();
}

void BiblePickerActivity::open(const int chapter) {
  setResult(ChapterResult{index->spineIndex({chosen.book, chapter}), {}});
  finish();
}

void BiblePickerActivity::cancel(const bool toMenu) {
  ActivityResult result;
  result.isCancelled = true;
  if (toMenu) result.data = MenuResult{};
  setResult(std::move(result));
  finish();
}

void BiblePickerActivity::choose() {
  switch (step) {
    case Step::Missing:
      cancel(false);
      return;
    case Step::Books:
      chosen = {nav.selected, bible::initialChapter(current, nav.selected)};
      if (index->chapters(chosen.book) == 1) {
        open(1);
        return;
      }
      {
        RenderLock lock;
        step = Step::Chapters;
        topRow = 0;
      }
      requestUpdate();
      return;
    case Step::Chapters:
      open(chosen.chapter);
      return;
  }
}

void BiblePickerActivity::back() {
  if (step != Step::Chapters) {
    cancel(false);
    return;
  }
  {
    RenderLock lock;
    step = Step::Books;
  }
  requestUpdate();
}

void BiblePickerActivity::loop() {
  if (step != Step::Missing && mappedInput.wasLongPressed(Button::Confirm, ReaderUtils::BOOKMARK_HOLD_MS)) {
    cancel(true);
    return;
  }
  if (mappedInput.wasReleased(Button::Back)) {
    back();
    return;
  }
  if (mappedInput.wasReleased(Button::Confirm)) {
    choose();
    return;
  }
  if (step == Step::Missing) return;

  // A remote's clicks keep their direction in every orientation.
  const int forward = mappedInput.isNavDirectionSwapped() && !mappedInput.hasRemoteClick() ? -1 : 1;
  const int down = mappedInput.isNavDirectionSwapped() ? -1 : 1;
  buttonNavigator.onPressAndContinuous({Button::Left}, [this, forward] { move(-forward, false); });
  buttonNavigator.onPressAndContinuous({Button::Right}, [this, forward] { move(forward, false); });
  buttonNavigator.onPressAndContinuous({Button::Up}, [this, down] { move(-down, true); });
  buttonNavigator.onPressAndContinuous({Button::Down}, [this, down] { move(down, true); });
}

#endif  // CROSSPOINT_BIBLE
