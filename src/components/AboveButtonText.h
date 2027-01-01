#pragma once

#include <GfxRenderer.h>

#include "UITheme.h"

// The center of one of the four button hints on a 480 px wide portrait screen. `index` counts from
// the left, as MappedInputManager::frontRolesInPhysicalOrder() does.
constexpr int buttonHintCenter(const size_t index) {
  constexpr int CENTERS[] = {86, 182, 298, 394};
  return CENTERS[index];
}

// Draws `text` above the button hints, centered on `x`.
inline void drawAboveButtons(GfxRenderer& renderer, const int x, const int font, const char* text, const int lift = 0) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int y = renderer.getScreenHeight() - metrics.buttonHintsHeight - metrics.verticalSpacing / 2 - lift -
                renderer.getLineHeight(font);
  renderer.drawText(font, x - renderer.getTextWidth(font, text) / 2, y, text);
}
