#pragma once
// The studio intro: the SAHAH mark as a pixel-art animation, played before the game while it loads
// behind it. The art is a sprite sheet drawn in code (intro_art.cpp): 90 frames of 140 x 140 at
// 12 fps. A spark; a flame kindles and grows; the shell rises out of the fire white-hot and cools
// to iron; a flash; the letters S-A-H-A-H kindle one by one; a glint crosses the shell. The fade
// out is done at runtime. Any key or click skips to the fade.
#include "raylib.h"

namespace ew {

namespace introart {
constexpr int FRAME = 140, FPS = 12, FRAMES = 90, COLS = 10;
/** The whole sprite sheet (COLS x rows of FRAME x FRAME cells), frame i at (i % COLS, i / COLS). */
Image buildSheet();
} // namespace introart

class Intro {
public:
  void start();
  void update(float dt, bool allowSkip = true);
  void draw() const;
  bool finished() const { return t >= LENGTH; }
  void unload();
  static constexpr float LENGTH = 7.9f;   // 90 frames (7.5 s) + the fade
  float t = 0;

private:
  Texture2D sheet{};
  int frames = introart::FRAMES;
};

} // namespace ew
