#pragma once

// Cover sizing swaps the panel dimensions; match the 129x2 PNG fixture.
struct PngTestDisplay {
  int width = 2;
  int height = 129;
  int getDisplayWidth() const { return width; }
  int getDisplayHeight() const { return height; }
};
inline PngTestDisplay display;
