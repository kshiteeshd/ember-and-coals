#include "game/ui/intro.h"
#include <algorithm>
#include <cmath>

namespace ew {

namespace {
float ease(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3 - 2 * x); }
constexpr float FADE_AT = 7.2f;   // the sheet's last frames hold, then the fade
}

void Intro::start() {
  t = 0;
  if (!sheet.id) {
    // An artist's sheet next to the game wins (intro_sheet.png: 140 x 140 frames, 10 a row, 12 fps);
    // otherwise the sheet drawn in code.
    Image im = FileExists("intro_sheet.png") ? LoadImage("intro_sheet.png") : introart::buildSheet();
    frames = std::max(1, (im.width / introart::FRAME) * (im.height / introart::FRAME));
    sheet = LoadTextureFromImage(im);
    UnloadImage(im);
    SetTextureFilter(sheet, TEXTURE_FILTER_POINT);
  }
}

void Intro::unload() { if (sheet.id) UnloadTexture(sheet); sheet = {}; }

void Intro::update(float dt, bool allowSkip) {
  if (allowSkip && t > 0.8f && t < FADE_AT && (GetKeyPressed() != 0 || IsMouseButtonPressed(MOUSE_BUTTON_LEFT))) t = LENGTH - 0.12f;   // skipped: a blink of fade, then straight on
  t += dt;
}

void Intro::draw() const {
  using namespace introart;
  const int SW = GetScreenWidth(), SH = GetScreenHeight();
  const float fade = 1 - ease((t - FADE_AT) / (LENGTH - FADE_AT));
  ClearBackground({ 10, 7, 12, 255 });
  const int f = std::clamp((int)(t * FPS), 0, frames - 1);
  const int cols = std::max(1, sheet.width / FRAME);
  // whole screen pixels per art pixel (crisp), the mark about 40% of the screen's short side
  const int S = std::max(1, (int)std::lround(std::min(SW, SH) * 0.39f / FRAME));
  const int x0 = (SW - FRAME * S) / 2, y0 = (SH - FRAME * S) / 2;
  const float glow = ease((t - 0.6f) / 2.0f) * fade;   // warm light behind the fire
  if (glow > 0) DrawCircleGradient(SW / 2, y0 + 62 * S, FRAME * S * 0.55f, { 90, 30, 10, (unsigned char)(60 * glow) }, { 10, 7, 12, 0 });
  const Rectangle src = { (float)((f % cols) * FRAME), (float)((f / cols) * FRAME), (float)FRAME, (float)FRAME };
  DrawTexturePro(sheet, src, { (float)x0, (float)y0, (float)(FRAME * S), (float)(FRAME * S) }, { 0, 0 }, 0, { 255, 255, 255, (unsigned char)(255 * fade) });
}

} // namespace ew
