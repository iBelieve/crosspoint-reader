#pragma once

#include <GfxRenderer.h>

#include "UITheme.h"

// Draws `text` centered above one of the four button hints of a 480 px wide portrait screen.
// `index` counts from the left, as MappedInputManager::frontRolesInPhysicalOrder() does.
inline void drawAboveButton(GfxRenderer& renderer, const size_t index, const int font, const char* text,
                            const int lift = 0) {
  static constexpr int CENTERS[] = {86, 182, 298, 394};
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int y = renderer.getScreenHeight() - metrics.buttonHintsHeight - metrics.verticalSpacing / 2 - lift -
                renderer.getLineHeight(font);
  renderer.drawText(font, CENTERS[index] - renderer.getTextWidth(font, text) / 2, y, text);
}
