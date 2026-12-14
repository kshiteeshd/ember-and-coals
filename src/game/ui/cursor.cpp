#include "game/ui/cursor.h"
#include "game/ui/cursor_art.h"
#include "raylib.h"
#include <algorithm>
#include <cmath>

// The cursor is the user's own drawing of a cartoon glove (cursor_art.h): ink lines as drawn,
// painted over in warm umber (creases lighter), the glove a cream lit from the top-left, a soft
// lilac shade along its lower-right rim, a blurred plum shadow under it. Built
// at full size, then scaled down smoothly to the size the window wants.
namespace ew::cursor {
namespace {
struct Built { Texture2D tex{}; Vector2 hot{}; };
Built pose[2];
int builtFor = -1;
float scale = 1;   // art px to screen px

Image art(const uint8_t* d, int w, int h) {
  const int pad = 10;   // room for the soft shadow
  const int W = w + pad, H = h + pad;
  auto lerp = [](Color a, Color b, float t) { return Color{ (unsigned char)(a.r + (b.r - a.r) * t), (unsigned char)(a.g + (b.g - a.g) * t), (unsigned char)(a.b + (b.b - a.b) * t), 255 }; };
  auto out = [&](int x, int y) { if (x < 0 || y < 0 || x >= w || y >= h) return true; const uint8_t v = d[y * w + x]; return v == 0; };
  // the shadow: the silhouette, offset down-right, blurred soft, a deep warm plum rather than black
  Image im = GenImageColor(W, H, BLANK);
  Color* px = (Color*)im.data;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      const uint8_t v = d[y * w + x];
      const float a = (v >> 6) ? 1.0f : (v & 63) / 63.0f;
      if (a > 0) px[(y + 5) * W + x + 3] = { 46, 26, 38, (unsigned char)(78 * a) };
    }
  ImageBlurGaussian(&im, 3);
  px = (Color*)im.data;
  const Color fillTop = { 255, 249, 236, 255 }, fillLow = { 242, 228, 208, 255 }, shade = { 214, 198, 196, 255 };
  const Color ink = { 62, 38, 34, 255 }, inkSoft = { 132, 96, 82, 255 };   // warm umber outline; the creases lighter
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      const uint8_t v = d[y * w + x];
      const int cls = v >> 6;
      const float k = (v & 63) / 63.0f;
      // thinner line: only the core of the sketched stroke stays ink
      float t = std::clamp((k - 0.4f) / 0.6f, 0.0f, 1.0f);
      t = t * t * (3 - 2 * t);
      bool rim = false;   // the outline is ink near the outside; lines further in are creases
      for (int dy = -4; dy <= 4 && !rim; dy++) for (int dx = -4; dx <= 4 && !rim; dx++) rim = out(x + dx, y + dy);
      const Color lc = rim ? ink : inkSoft;
      if (!rim) t *= 0.55f;
      Color& c = px[(y) * W + x];
      if (cls == 0) {
        const float a = rim ? std::max(t, k * 0.35f) : t;   // keep the outer edge smooth
        if (a <= 0) continue;
        const float sa = c.a / 255.0f, oa = a + sa * (1 - a);
        c = { (unsigned char)((lc.r * a + c.r * sa * (1 - a)) / oa), (unsigned char)((lc.g * a + c.g * sa * (1 - a)) / oa), (unsigned char)((lc.b * a + c.b * sa * (1 - a)) / oa), (unsigned char)(oa * 255) };
      } else {
        Color f = lerp(fillTop, fillLow, std::clamp((x * 0.35f + y) / (h * 1.1f), 0.0f, 1.0f));   // light falls from the top-left
        if (cls == 2) f = lerp(f, shade, 0.85f);
        c = lerp(f, lc, t);
      }
    }
  return im;
}

Built bake(const uint8_t* d, int w, int h, int hx, int hy, float s) {
  Image im = art(d, w, h);
  ImageResize(&im, std::max(1, (int)std::lround(im.width * s)), std::max(1, (int)std::lround(im.height * s)));   // a smooth downscale
  Built b;
  b.tex = LoadTextureFromImage(im);
  SetTextureFilter(b.tex, TEXTURE_FILTER_BILINEAR);
  UnloadImage(im);
  b.hot = { (hx + 0.5f) * s, (hy + 0.5f) * s };
  return b;
}

void ensure() {
  const int SH = GetScreenHeight();
  if (builtFor == SH) return;
  for (Built& b : pose) if (b.tex.id) UnloadTexture(b.tex);
  using namespace cursor_art;
  const float s = std::max(25.0f, SH / 900.0f * 44.0f) / POINT_H;   // the pointing glove about 44 px tall at 900 high; both at one scale
  scale = s;
  pose[0] = bake(POINT, POINT_W, POINT_H, POINT_HX, POINT_HY, s);
  pose[1] = bake(PRESS, PRESS_W, PRESS_H, PRESS_HX, PRESS_HY, s);
  builtFor = SH;
}
} // namespace

void draw() {
  ensure();
  if (!IsCursorOnScreen() || !IsWindowFocused()) { if (IsCursorHidden()) ShowCursor(); return; }
  if (!IsCursorHidden()) HideCursor();
  const bool down = IsMouseButtonDown(MOUSE_BUTTON_LEFT) || IsMouseButtonDown(MOUSE_BUTTON_RIGHT);
  // The hand stays put; on a press only the finger bends: the press pose sits where its palm and
  // cuff cover the pointing pose's (offset found when the art was made from the sketch).
  const Vector2 m = GetMousePosition();
  const Built& pt = pose[0];
  Vector2 at = { std::round(m.x - pt.hot.x), std::round(m.y - pt.hot.y) };
  if (down) { at.x += std::round(cursor_art::PRESS_OX * scale); at.y += std::round(cursor_art::PRESS_OY * scale); }
  DrawTextureV(pose[down].tex, at, WHITE);
}

/** Dev: the two poses side by side, then overlaid as the game aligns them (press in red ink). */
void exportPreview(const char* path) {
  using namespace cursor_art;
  Image out = GenImageColor(420, 200, { 82, 120, 70, 255 });
  Image a = art(POINT, POINT_W, POINT_H), b = art(PRESS, PRESS_W, PRESS_H);
  ImageDraw(&out, a, { 0, 0, (float)a.width, (float)a.height }, { 20, 30, (float)a.width, (float)a.height }, WHITE);
  ImageDraw(&out, b, { 0, 0, (float)b.width, (float)b.height }, { 150, 30, (float)b.width, (float)b.height }, WHITE);
  ImageDraw(&out, a, { 0, 0, (float)a.width, (float)a.height }, { 290, 30, (float)a.width, (float)a.height }, { 255, 255, 255, 120 });
  ImageDraw(&out, b, { 0, 0, (float)b.width, (float)b.height }, { 290.0f + PRESS_OX, 30.0f + PRESS_OY, (float)b.width, (float)b.height }, { 255, 120, 120, 150 });
  ExportImage(out, path);
  UnloadImage(a); UnloadImage(b); UnloadImage(out);
}

} // namespace ew::cursor
