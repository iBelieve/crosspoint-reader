#if CROSSPOINT_BIBLE

#include "ReadingDoneActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <cstdio>
#include <string>
#include <utility>

#include "MappedInputManager.h"
#include "PlanText.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace fui = freeink::ui;
using Button = MappedInputManager::Button;

namespace {
constexpr int CHECK_SIZE = 130;
constexpr int SIDE_MARGIN = 40;
constexpr int GAP = 14;
}  // namespace

ReadingDoneActivity::ReadingDoneActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                         const readingplan::Guide& guide, const bible::Index& index,
                                         const readingplan::Key key, const bool saveFailed)
    : Activity("ReadingDone", renderer, mappedInput),
      UiAppHost(renderer),
      guide(guide),
      index(index),
      key(key),
      next(guide.opening()),
      hasNext(!guide.isDone(next)),
      saveFailed(saveFailed) {}

void ReadingDoneActivity::onEnter() {
  Activity::onEnter();
  resetUi();
  app.setScreen(&ReadingDoneActivity::screenTrampoline, this);
  requestUpdate();
}

void ReadingDoneActivity::screenTrampoline(UiScreen& screen, void* user) {
  static_cast<ReadingDoneActivity*>(user)->buildScreen(screen);
}

void ReadingDoneActivity::buildScreen(UiScreen& screen) {
  screen.setContentMarginFromScreen(safeAreaContentMargin(renderer));
  const fui::Rect body = screen.body();
  int y = body.y + body.height / 10;
  const int width = body.width - 2 * SIDE_MARGIN;
  const auto text = [&](const int font, const char* words, const int lines, const bool bold) {
    const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const auto wrapped = renderer.wrappedText(font, words, width, lines, style);
    const int height = static_cast<int>(wrapped.size()) * renderer.getLineHeight(font);
    UITheme::drawCenteredWrappedText(renderer, Rect{body.x + SIDE_MARGIN, y, width, height}, font, words, lines, true,
                                     style, UITheme::TextVerticalAlignment::TOP);
    y += height;
  };
  const bool done = guide.isDone(key);
  const bool portrait = renderer.getOrientation() == GfxRenderer::Orientation::Portrait ||
                        renderer.getOrientation() == GfxRenderer::Orientation::PortraitInverted;
  if (done && portrait) {
    const fui::Rect check{static_cast<int16_t>(body.x + (body.width - CHECK_SIZE) / 2), static_cast<int16_t>(y),
                          CHECK_SIZE, CHECK_SIZE};
    planText::drawCheck(screen.target(), check, fui::Color::Black);
    y += CHECK_SIZE;
  }
  text(UI_12_FONT_ID, done ? tr(STR_PLAN_COMPLETE) : tr(STR_PLAN_INCOMPLETE), 2, true);
  y += GAP / 2;
  text(UI_10_FONT_ID, planText::passages(guide, key, index).c_str(), 2, false);
  y += GAP;
  screen.target().fill({static_cast<int16_t>(body.x + 2 * SIDE_MARGIN), static_cast<int16_t>(y),
                        static_cast<int16_t>(body.width - 4 * SIDE_MARGIN), 1},
                       fui::Paint::solid(fui::Color::Black));
  y += 2 * GAP;
  char line[128];
  if (hasNext) {
    const readingplan::Lesson* sunday = guide.lesson(next);
    if (sunday) {
      snprintf(line, sizeof(line), tr(STR_PLAN_NEXT_SUNDAY), sunday->name.c_str());
    } else {
      snprintf(line, sizeof(line), tr(STR_PLAN_NEXT), next.week, next.day);
    }
    text(UI_12_FONT_ID, line, 2, true);
    text(UI_10_FONT_ID, planText::passages(guide, next, index).c_str(), 2, false);
    y += GAP;
  }
  if (saveFailed) {
    snprintf(line, sizeof(line), "%s", tr(STR_PLAN_SAVE_FAILED));
  } else {
    planText::pace(guide, line, sizeof(line));
  }
  text(UI_10_FONT_ID, line, 2, false);
}

void ReadingDoneActivity::render(RenderLock&&) {
  renderer.clearScreen();
  char done[48];
  snprintf(done, sizeof(done), tr(STR_PLAN_DONE_COUNT), guide.progress.countDone(guide.plan), guide.plan.count());
  GUI.drawHeader(renderer, UITheme::getInstance().getHeaderRect(renderer, true, false), tr(STR_DAILY_READING), done);
  renderUi();
  const auto labels = mappedInput.mapLabels(tr(STR_HOME), tr(STR_PLAN_SHORT), tr(STR_PLAN_PAGE_BACK),
                                            hasNext ? tr(STR_PLAN_NEXT_READING) : "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

void ReadingDoneActivity::leave(const readingplan::Key target) {
  setResult(PlanReadingResult{target.week, target.day});
  finish();
}

void ReadingDoneActivity::loop() {
  if (mappedInput.wasReleased(Button::Back)) {
    onGoHome();
    return;
  }
  if (mappedInput.wasReleased(Button::Confirm)) {
    leave({});
    return;
  }
  // A remote's clicks keep their direction in every orientation.
  const bool swapped = mappedInput.isNavDirectionSwapped() && !mappedInput.hasRemoteClick();
  const bool left = mappedInput.wasReleased(Button::Left);
  const bool right = mappedInput.wasReleased(Button::Right);
  // The side buttons turn pages as they do in the reader.
  if (mappedInput.wasReleased(Button::PageBack) || (swapped ? right : left)) {
    ActivityResult result;
    result.isCancelled = true;
    setResult(std::move(result));
    finish();
  } else if (hasNext && (mappedInput.wasReleased(Button::PageForward) || (swapped ? left : right))) {
    leave(next);
  }
}

#endif  // CROSSPOINT_BIBLE
