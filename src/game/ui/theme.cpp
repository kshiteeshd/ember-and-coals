#include "game/ui/theme.h"
#include "game/sound.h"
#include "game/ui/pixui.h"
#include "game/ui/font.h"
#include "game/ui/logo.h"
#include "engine/core/noise.h"
#include <algorithm>
#include <string>
#include <cmath>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ew::ui {

namespace {
std::unordered_map<unsigned, float> hotAnim;   // per-widget hover glow (0..1), keyed by position
bool consumed = false;
float lastT = 0, dt = 0;
Texture2D logoTex{};
int logoStyle = logo::Hand, logoLevel = 1;   // the chosen body (Hand); dressed for the level in progress
std::vector<Rectangle> woodRects;              // wood drawn this frame: text over it is carved in
float darkK = 0;
bool plainOn = false;                          // plainText(): no carving

unsigned keyOf(Rectangle r) { return (unsigned)r.x * 73856093u ^ (unsigned)r.y * 19349663u ^ (unsigned)r.width * 83492791u; }
float anim(Rectangle r, bool hot) {
  float& a = hotAnim[keyOf(r)];
  a += (hot ? 1 : -1) * dt * 8; a = std::clamp(a, 0.0f, 1.0f);
  return a;
}
Color lerpc(Color a, Color b, float t) {
  return { (unsigned char)(a.r + (b.r - a.r) * t), (unsigned char)(a.g + (b.g - a.g) * t), (unsigned char)(a.b + (b.b - a.b) * t), (unsigned char)(a.a + (b.a - a.a) * t) };
}
// A colour of the light theme, moved toward its dark-world counterpart.
Color th(Color light, Color dark) { return lerpc(light, dark, darkK); }
Rectangle snap(Rectangle r) { return { std::round(r.x / U) * U, std::round(r.y / U) * U, std::round(r.width / U) * U, std::round(r.height / U) * U }; }
float bayer(int x, int y) {
  static const int B[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
  return (B[y & 3][x & 3] + 0.5f) / 16.0f;
}

// ---- wood: painted once into textures (1 texel = one UI pixel), drawn at U screen px per texel
const Color OUTLINE = { 58, 32, 16, 255 };
const Color IRON = { 58, 54, 62, 255 }, IRON_HI = { 120, 116, 124, 255 };
// A texture of boards: grain streaks, colour per board, knots, end joints, dark seams.
Texture2D paintBoards(int W, int H, int boardH, uint64_t seed, const Color* tones, bool seams) {
  Noise n(seed), n2(seed ^ 0x5151);
  Image img = GenImageColor(W, H, BLANK);
  for (int y = 0; y < H; y++) {
    int board = y / boardH, by = y % boardH;
    float tint = 0.08f * n2.perlin(board * 3.7f, 1.3f);
    float jointA = std::fmod(std::abs(n2.perlin(board * 1.9f, 7.1f)) * 997.0f, (float)W);
    float kx = std::fmod(std::abs(n2.perlin(board * 2.3f, 3.3f)) * 1500.0f, (float)W), ky = board * boardH + boardH * 0.5f;
    const bool hasKnot = n2.perlin(board * 4.1f, 9.7f) > 0.15f;
    const bool hasJoint = n2.perlin(board * 3.3f, 2.9f) > -0.1f;
    for (int x = 0; x < W; x++) {
      float g = 0.5f + 0.42f * n.perlin(x * 0.012f + board * 13.0f, by * 0.32f + board * 5.0f)
              + 0.22f * n.perlin(x * 0.06f, y * 0.7f) + tint;
      float kd = std::hypot((x - kx) * 0.45f, (y - ky) * 1.2f);   // a knot on some boards: rings round a seeded spot
      if (hasKnot) { if (kd < 4.0f) g += 0.18f * std::sin(kd * 2.2f) - (kd < 1.2f ? 0.3f : 0); else if (kd < 10) g += 0.08f * std::sin(kd * 0.9f); }
      int ti = std::clamp((int)((g + (bayer(x, y) - 0.5f) * 0.22f) * 4), 0, 3);
      Color c = tones[ti];
      if (seams) {
        if (by == boardH - 1) c = OUTLINE;                                 // the gap between boards
        else if (by == 0) c = lerpc(c, WHITE, 0.12f);                      // the board's lit top edge
        else if (by == boardH - 2) c = lerpc(c, BLACK, 0.25f);
        if (hasJoint && std::abs(x - jointA) < 1.0f && by < boardH - 1) c = OUTLINE;  // end joint (some boards)
      }
      ImageDrawPixel(&img, x, y, c);
    }
  }
  Texture2D t = LoadTextureFromImage(img);
  SetTextureFilter(t, TEXTURE_FILTER_POINT);
  SetTextureWrap(t, TEXTURE_WRAP_REPEAT);
  UnloadImage(img);
  return t;
}
const Color OAK[4] = { { 138, 96, 60, 255 }, { 152, 108, 68, 255 }, { 166, 120, 78, 255 }, { 180, 134, 88, 255 } };   // light oak: carving reads dark on it
const Color PLANK[4] = { { 146, 102, 62, 255 }, { 162, 116, 72, 255 }, { 178, 130, 82, 255 }, { 194, 146, 96, 255 } };
Texture2D& boardsTex() { static Texture2D t = paintBoards(512, 288, 288, 0xB0A2D, OAK, false); return t; }   // one smooth surface of wood: no boards, no seams
Texture2D& plankTex() { static Texture2D t = paintBoards(256, 32, 32, 0x91A4C, PLANK, false); return t; }

void px(float x, float y, float w, float h, Color c) { DrawRectangle((int)x, (int)y, (int)w, (int)h, c); }
bool onWood(float x, float y) { if (plainOn) return false; for (auto& r : woodRects) if (x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height) return true; return false; }
} // namespace

void setDark(float k) {
  k = std::clamp(k, 0.0f, 1.0f);
  if (std::abs(k - darkK) < 0.002f && k != 0 && k != 1) return;
  darkK = k;
  INK = th({ 20, 16, 26, 236 }, { 10, 8, 18, 240 }); INK_HOT = th({ 40, 30, 46, 244 }, { 30, 24, 48, 248 });
  EMBER = th({ 78, 38, 26, 244 }, { 52, 34, 78, 244 }); EMBER_HOT = th({ 112, 56, 32, 250 }, { 78, 52, 118, 250 });
  GILT = th({ 240, 194, 122, 255 }, { 206, 186, 250, 255 });      // gold -> moonlit lilac
  GOLD_DIM = th({ 138, 108, 72, 255 }, { 108, 96, 140, 255 });
  CREAM = th({ 246, 236, 214, 255 }, { 222, 224, 238, 255 });     // warm paper -> cool moon-white
  DIM = th({ 158, 148, 136, 255 }, { 132, 130, 156, 255 });
}
float dark() { return darkK; }
Color tone(Color light, Color dark) { return lerpc(light, dark, darkK); }
void plainText(bool on) { plainOn = on; }

void beginFrame() {
  float t = (float)GetTime(); dt = std::min(0.1f, t - lastT); lastT = t;
  consumed = false;
  plainOn = false;
  woodRects.clear();
}
bool mouseConsumed() { return consumed; }
void markConsumed() { consumed = true; }
Image buildLogo(std::vector<int16_t>* owner) { return logo::build(logoStyle, logoLevel, owner); }

// ---- smooth type: ten candidate faces (system fonts while we choose; the pick ships as an OFL font)
namespace {
struct Face { const char* name; const char* file; float scale; };
const Face FACES[UI_FACES] = {
  { "Palatino Linotype", "pala.ttf", 1.22f },   { "Georgia", "georgia.ttf", 1.15f },
  { "Constantia", "constan.ttf", 1.22f },       { "Book Antiqua", "BOOKOS.TTF", 1.2f },
  { "Garamond", "GARA.TTF", 1.32f },            { "Centaur", "CENTAUR.TTF", 1.35f },
  { "Baskerville Old Face", "BASKVILL.TTF", 1.25f }, { "Calisto MT", "CALIST.TTF", 1.25f },
  { "Bell MT", "BELL.TTF", 1.3f },              { "Candara", "Candara.ttf", 1.2f },
};
int curFace = 0;
Font faceFont[UI_FACES] = {};
bool faceTried[UI_FACES] = {};
const Font* smooth() {
  if (curFace < 0) return nullptr;
  if (!faceTried[curFace]) {
    faceTried[curFace] = true;
    const std::string path = std::string("C:/Windows/Fonts/") + FACES[curFace].file;
    if (FileExists(path.c_str())) {
      faceFont[curFace] = LoadFontEx(path.c_str(), 64, nullptr, 0);   // Latin-1: 64 px glyphs, drawn smaller (crisp, smooth)
      GenTextureMipmaps(&faceFont[curFace].texture);
      SetTextureFilter(faceFont[curFace].texture, TEXTURE_FILTER_TRILINEAR);
    }
  }
  return faceFont[curFace].texture.id ? &faceFont[curFace] : nullptr;
}
float smoothSize(int size) { return 12.0f * (size >= 14 && size < 20 ? size / 10.0f : (float)std::max(1, size / 10)) * FACES[std::max(0, curFace)].scale; }   // 10 / 20 / 30 as steps; 14-19 between (small body text)
}
void setFace(int f) { curFace = std::clamp(f, -1, UI_FACES - 1); }
int face() { return curFace; }
const char* faceName(int f) { return f < 0 ? "Pixel" : FACES[std::clamp(f, 0, UI_FACES - 1)].name; }

Vector2 measure(const char* s, int size) {
  if (const Font* F = smooth()) return MeasureTextEx(*F, s, smoothSize(size), 0.4f);
  int k = std::max(1, size / 10);
  return MeasureTextEx(gameFont(), s, (float)(gameFont().baseSize * k), (float)k);
}

// Text. Over wood it is carved: a dark groove with a lit lower lip; coloured text is an inlay that
// glows (embers in the carving). Elsewhere it is plain type with a soft shadow.
void text(const char* s, float x, float y, int size, Color c, int align, bool shadow) {
  if (const Font* F = smooth()) {   // smooth type: a soft shadow under it, no carving
    const float fs = smoothSize(size);
    const Vector2 m = MeasureTextEx(*F, s, fs, 0.4f);
    const float tx = std::round(align == 1 ? x - m.x / 2 : align == 2 ? x - m.x : x);
    const float ty = std::round(y - fs * 0.08f);
    if (shadow) {
      DrawTextEx(*F, s, { tx + 1, ty + 1.5f }, fs, 0.4f, { 6, 4, 10, (unsigned char)(c.a * 0.55f) });
      DrawTextEx(*F, s, { tx, ty + 2 }, fs, 0.4f, { 6, 4, 10, (unsigned char)(c.a * 0.25f) });
    }
    DrawTextEx(*F, s, { tx, ty }, fs, 0.4f, c);
    return;
  }
  const int k = std::max(1, size / 10);
  const float fs = (float)(gameFont().baseSize * k), sp = (float)k;
  Vector2 m = measure(s, size);
  float tx = align == 1 ? x - m.x / 2 : align == 2 ? x - m.x : x;
  tx = std::round(tx / k) * k; y = std::round(y / k) * k;
  const Font& f = gameFont();
  if (onWood(tx + 1, y + fs * 0.5f)) {
    const unsigned char a = c.a;
    int hi = std::max({ c.r, c.g, c.b }), lo = std::min({ c.r, c.g, c.b });
    const bool inlay = hi - lo > 60;
    if (k > 1) DrawTextEx(f, s, { tx, y + k }, fs, sp, th({ 222, 176, 124, (unsigned char)(a * 0.8f) }, { 92, 80, 118, (unsigned char)(a * 0.7f) }));   // the lit lower lip (not on the smallest type: it would blur it)
    if (inlay || darkK > 0) {
      const unsigned char ai = inlay ? a : (unsigned char)(a * darkK);   // on dark wood, pale carving glows like an inlay
      const Color rim = th({ 56, 26, 10, ai }, { 12, 8, 20, ai });                                                      // the carved rim round the inlay
      DrawTextEx(f, s, { tx - k, y }, fs, sp, rim); DrawTextEx(f, s, { tx + k, y }, fs, sp, rim);
      DrawTextEx(f, s, { tx, y - k }, fs, sp, rim);
      DrawTextEx(f, s, { tx, y }, fs, sp, { c.r, c.g, c.b, ai });                               // the inlay
      if (inlay) return;
    }
    {
      float L = (c.r + c.g + c.b) / 3.0f;
      const unsigned char ag = (unsigned char)(a * (1 - darkK));
      Color groove = L > 190 ? Color{ 48, 22, 10, ag } : Color{ 60, 30, 14, ag };   // burnt umber: pale text cuts deep, dim text a little shallower
      DrawTextEx(f, s, { tx, y }, fs, sp, groove);
    }
    return;
  }
  if (shadow) DrawTextEx(f, s, { tx + k, y + k }, fs, sp, { 8, 6, 12, (unsigned char)(c.a * 0.7f) });
  DrawTextEx(f, s, { tx, y }, fs, sp, c);
}

void drawText(const char* s, int x, int y, int size, Color c) {
  text(s, (float)x, (float)y, std::max(10, (int)std::lround(size / 10.0) * 10), c, 0, true);
}

// A wood panel: one smooth surface of grained wood set into a thick frame of darker walnut. The
// frame is four mitred pieces (a joint runs diagonally into each corner), bevelled (lit along its
// top and left, shaded bottom and right, a groove where it meets the face) and capped at each corner
// with an iron plate and rivets.
void panel(Rectangle r, bool ember) {
  r = snap(r);
  px(r.x + U, r.y + 3 * U, r.width, r.height, { 0, 0, 0, 100 });                                // drop shadow
  const float F = std::clamp(std::floor(std::min(r.width, r.height) / (8 * U)), 3.0f, 7.0f) * U;   // frame thickness: thick on big boards, slim on small plates
  DrawTexturePro(plankTex(), { 40, 0, r.width / U, r.height / U }, r, { 0, 0 }, 0, th({ 150, 100, 74, 255 }, { 62, 52, 70, 255 }));   // walnut frame (charred in the dark)
  // bevel across the frame's width: lit outer half on top/left, shaded on bottom/right
  const int bev = std::min(3, (int)(F / U) - 2);
  for (int i = 0; i < bev; i++) {
    unsigned char hi = (unsigned char)(70 - i * 20), lo = (unsigned char)(90 - i * 25);
    px(r.x + (i + 1) * U, r.y + (i + 1) * U, r.width - 2 * (i + 1) * U, U, { 255, 220, 170, hi });
    px(r.x + (i + 1) * U, r.y + (i + 1) * U, U, r.height - 2 * (i + 1) * U, { 255, 220, 170, (unsigned char)(hi * 0.7f) });
    px(r.x + (i + 1) * U, r.y + r.height - (i + 2) * U, r.width - 2 * (i + 1) * U, U, { 30, 12, 4, lo });
    px(r.x + r.width - (i + 2) * U, r.y + (i + 1) * U, U, r.height - 2 * (i + 1) * U, { 30, 12, 4, lo });
  }
  for (int i = 1; i < (int)(F / U); i++) {   // mitre joints running into the corners
    Color j = { 50, 24, 10, 200 };
    px(r.x + i * U, r.y + i * U, U, U, j); px(r.x + r.width - (i + 1) * U, r.y + i * U, U, U, j);
    px(r.x + i * U, r.y + r.height - (i + 1) * U, U, U, j); px(r.x + r.width - (i + 1) * U, r.y + r.height - (i + 1) * U, U, U, j);
  }
  // the face, set into the frame
  Rectangle in = { r.x + F, r.y + F, r.width - 2 * F, r.height - 2 * F };
  const float ox = (float)((unsigned)(r.width * 7 + r.height * 3) % 300), oy = (float)((unsigned)(r.width + r.height * 5) % 150);
  DrawTexturePro(boardsTex(), { ox, oy, in.width / U, in.height / U }, in, { 0, 0 }, 0, th(ember ? Color{ 230, 200, 190, 255 } : WHITE, { 92, 82, 104, 255 }));
  px(in.x - U, in.y - U, in.width + 2 * U, U, { 40, 18, 8, 255 }); px(in.x - U, in.y - U, U, in.height + 2 * U, { 40, 18, 8, 255 });   // the groove
  px(in.x - U, in.y + in.height, in.width + 2 * U, U, th({ 200, 150, 104, 200 }, { 96, 84, 120, 200 })); px(in.x + in.width, in.y - U, U, in.height + 2 * U, th({ 200, 150, 104, 160 }, { 96, 84, 120, 160 }));
  px(in.x, in.y, in.width, 2 * U, { 30, 14, 6, 70 }); px(in.x, in.y, 2 * U, in.height, { 30, 14, 6, 50 });                             // the frame's shadow on the face
  DrawRectangleLinesEx(r, U, OUTLINE);
  // iron corner plates
  auto plate = [&](float x, float y, int sx, int sy) {
    const float L = std::min(11 * U * 1.0f, F + 4 * U), T = std::min(4 * U * 1.0f, F * 0.6f);
    float hx = sx > 0 ? x : x - L, vy = sy > 0 ? y : y - L, hy = sy > 0 ? y : y - T, vx = sx > 0 ? x : x - T;
    px(hx, hy, L, T, IRON); px(vx, vy, T, L, IRON);
    px(hx, hy, L, U, IRON_HI); px(vx, vy, U, L, { IRON_HI.r, IRON_HI.g, IRON_HI.b, 150 });
    DrawRectangleLinesEx({ hx, hy, L, T }, 1, { 26, 22, 28, 255 }); DrawRectangleLinesEx({ vx, vy, T, L }, 1, { 26, 22, 28, 255 });
    float r1x = sx > 0 ? x + 7 * U : x - 8 * U, r1y = sy > 0 ? y + U : y - 3 * U;
    float r2x = sx > 0 ? x + U : x - 3 * U, r2y = sy > 0 ? y + 7 * U : y - 8 * U;
    for (auto [rx, ry] : { std::pair<float, float>{ r1x, r1y }, { r2x, r2y } }) { px(rx, ry, 2 * U, 2 * U, { 30, 26, 32, 255 }); px(rx, ry, U, U, { 190, 184, 176, 255 }); }
  };
  plate(r.x, r.y, 1, 1); plate(r.x + r.width, r.y, -1, 1); plate(r.x, r.y + r.height, 1, -1); plate(r.x + r.width, r.y + r.height, -1, -1);
  woodRects.push_back(r);
}

void board(Rectangle r) {
  r = snap(r);
  px(r.x + U, r.y + 2 * U, r.width, r.height, { 0, 0, 0, 70 });                                 // soft drop shadow
  const float ox = (float)((unsigned)(r.width * 5 + r.height * 3) % 300);
  DrawTexturePro(boardsTex(), { ox, 20, r.width / U, r.height / U }, r, { 0, 0 }, 0, th(WHITE, { 92, 82, 104, 255 }));
  px(r.x, r.y, r.width, U, { 255, 226, 180, 60 });                                               // lit top edge
  px(r.x, r.y + r.height - U, r.width, U, { 60, 30, 12, 140 });                                  // shaded bottom edge
  px(r.x, r.y, U, r.height, { 60, 30, 12, 70 }); px(r.x + r.width - U, r.y, U, r.height, { 60, 30, 12, 110 });
  woodRects.push_back(r);
}

// A groove cut across the planks, with a rivet in the middle.
void divider(float x, float y, float w) {
  y = std::round(y / U) * U;
  px(x, y, w, U, th({ 84, 44, 22, 220 }, { 20, 14, 30, 220 })); px(x, y + U, w, U, th({ 196, 150, 104, 110 }, { 120, 104, 160, 110 }));
  px(x + w / 2 - U, y - U, 2 * U, 2 * U, IRON); px(x + w / 2 - U, y - U, U, U, IRON_HI);
}

// A single plank: sanded wood, bevelled, nailed at both ends. Primary planks are stained dark and
// their carving glows; hovering warms the wood and lights the carving.
// A plank: the pixel kit's wooden plate (pixui.h), ember-stained for the main action.
void plank(Rectangle b, Kind k, bool enabled, float hot, bool pressed) {
  (void)pressed;
  pui::plate(b, k == Primary ? pui::EMBER : pui::OAK, std::min(hot, 0.45f), enabled);
  woodRects.push_back(b);
}

bool button(Rectangle r, const char* label, Kind k, bool enabled, int size) {
  r = snap(r);
  Vector2 m = GetMousePosition();
  bool hot = enabled && CheckCollisionPointRec(m, r);
  if (hot) consumed = true;
  float a = anim(r, hot);
  bool down = hot && IsMouseButtonDown(MOUSE_BUTTON_LEFT);
  Rectangle b = down ? Rectangle{ r.x, r.y + U, r.width, r.height } : r;
  if (k != Quiet) plank(b, k, enabled, a, down);
  Color tc = !enabled ? Color{ 120, 110, 100, 255 } : (k == Primary || a > 0.5f) ? GILT : CREAM;
  text(label, b.x + b.width / 2, b.y + (b.height - 10 * std::max(1, size / 10)) / 2, size, tc, 1);
  const bool clicked = hot && IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
  if (clicked) { if (k == Primary) sound::play("ui_confirm", 0.9f); else sound::playVar("ui_click", 3, 0.9f); }
  return clicked;
}

// A label carved on the left; on the right a slot cut into the wood with a peg that slides across:
// when on, the slot glows with embers.
bool toggle(Rectangle r, const char* label, bool& v) {
  r = snap(r);
  Vector2 m = GetMousePosition();
  bool hot = CheckCollisionPointRec(m, r);
  if (hot) consumed = true;
  float a = anim(r, hot);
  if (a > 0) px(r.x, r.y, r.width, r.height, { 255, 220, 160, (unsigned char)(22 * a) });
  text(label, r.x + 4 * U, r.y + (r.height - 20) / 2, 20, a > 0.5f ? GILT : CREAM);
  const float sw = 22 * U, sh = 8 * U;
  Rectangle s = { r.x + r.width - sw - 4 * U, std::round((r.y + (r.height - sh) / 2) / U) * U, sw, sh };
  px(s.x, s.y, s.width, s.height, th({ 70, 38, 18, 255 }, { 22, 16, 32, 255 }));                                            // the slot
  px(s.x, s.y + s.height, s.width, U, { 196, 150, 104, 140 });                                    // its lit lower lip
  if (v) {                                                                                         // embers glowing in it
    px(s.x + U, s.y + U, s.width - 2 * U, s.height - 2 * U, th({ 200, 70, 24, 255 }, { 110, 70, 200, 255 }));
    px(s.x + U, s.y + 2 * U, s.width - 2 * U, 2 * U, th({ 255, 160, 70, 255 }, { 190, 160, 255, 255 }));
  }
  Rectangle kb = { v ? s.x + sw - 9 * U : s.x - U, s.y - 2 * U, 10 * U, s.height + 4 * U };      // the peg
  plank(kb, Normal, true, a, false);
  bool clicked = hot && IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
  if (clicked) v = !v;
  return clicked;
}

// A plank with grooves between its choices; the chosen one is pressed in and its carving glows.
int segmented(Rectangle r, const char* const* opts, int n, int sel, const char* label, float labelW, int size) {
  r = snap(r);
  if (label) { text(label, r.x + 4 * U, r.y + (r.height - 20) / 2, 20, CREAM); r.x += labelW; r.width -= labelW; }
  plank(r, Normal, true, 0, false);
  float w = std::floor(r.width / n / U) * U;
  for (int i = 0; i < n; i++) {
    Rectangle c = { r.x + i * w, r.y, i == n - 1 ? r.width - i * w : w, r.height };
    bool hot = CheckCollisionPointRec(GetMousePosition(), c);
    if (hot) consumed = true;
    float a = anim(c, hot);
    if (i > 0) { px(c.x, c.y + U, U, c.height - 2 * U, th({ 84, 44, 22, 255 }, { 20, 14, 30, 255 })); px(c.x + U, c.y + U, U, c.height - 2 * U, { 196, 150, 104, 90 }); }   // groove
    if (i == sel) { px(c.x + 2 * U, c.y + 2 * U, c.width - 4 * U, c.height - 4 * U, { 30, 14, 6, 110 }); px(c.x + 2 * U, c.y + 2 * U, c.width - 4 * U, U, { 0, 0, 0, 90 }); }   // pressed in
    else if (a > 0) px(c.x + U, c.y + U, c.width - 2 * U, c.height - 2 * U, { 255, 230, 190, (unsigned char)(40 * a) });
    text(opts[i], c.x + c.width / 2, c.y + (c.height - size) / 2, size, i == sel || a > 0.5f ? GILT : CREAM, 1);
    if (hot && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) sel = i;
  }
  return sel;
}

void dim(float a) { DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), { 8, 6, 14, (unsigned char)(255 * a) }); }

float logo(float cx, float y, int scale, float t) {
  if (!logoTex.id) {
    Image img = logo::build(logoStyle, logoLevel);
    logoTex = LoadTextureFromImage(img);
    SetTextureFilter(logoTex, TEXTURE_FILTER_POINT);
    UnloadImage(img);
  }
  if (scale <= 0) scale = std::max(1, (int)(GetScreenWidth() * 0.5f / logoTex.width));   // auto: up to half the screen wide
  float w = (float)logoTex.width * scale, h = (float)logoTex.height * scale;
  float x = std::round((cx - w / 2) / scale) * scale;
  // warm glow behind the letters
  DrawTexturePro(logoTex, { 0, 0, (float)logoTex.width, (float)logoTex.height }, { x, std::round(y), w, h }, { 0, 0 }, 0, WHITE);
  // embers rising off the letters
  for (int i = 0; i < 22; i++) {
    float ph = std::fmod(t * (0.25f + (i % 5) * 0.04f) + i * 0.137f, 1.0f);
    float ex = x + std::fmod(i * 97.31f, w), ey = y + h * 0.4f - ph * h * 1.3f + std::sin(t * 2 + i) * 2;
    ex += std::sin(ph * 6 + i) * scale;
    unsigned char a = (unsigned char)(255 * std::sin(ph * 3.14159f));
    int sz = ph < 0.4f ? 2 * U : U;
    DrawRectangle((int)(std::round(ex / U) * U), (int)(std::round(ey / U) * U), sz, sz, ph < 0.5f ? Color{ 255, 226, 150, a } : Color{ 240, 140, 70, a });
  }
  return h;
}

void gemIcon(float cx, float cy, float r, unsigned char al) {
  // a brilliant seen from the side: a flat table on top, crown facets, a pointed pavilion below
  const Vector2 tl = { cx - r * 0.5f, cy - r * 0.62f }, tr = { cx + r * 0.5f, cy - r * 0.62f };
  const Vector2 gl = { cx - r, cy - r * 0.18f }, gr = { cx + r, cy - r * 0.18f }, bot = { cx, cy + r };
  const Vector2 tm = { cx, cy - r * 0.62f }, gm = { cx, cy - r * 0.18f };
  auto C = [&](int r_, int g_, int b_) { return Color{ (unsigned char)r_, (unsigned char)g_, (unsigned char)b_, al }; };
  auto T = [](Vector2 a, Vector2 b, Vector2 c, Color k) { DrawTriangle(a, b, c, k); DrawTriangle(a, c, b, k); };   // either winding
  DrawEllipse((int)cx, (int)(cy + r * 1.15f), r * 0.8f, r * 0.22f, { 10, 8, 16, (unsigned char)(al * 0.25f) });   // a soft shadow
  T(gl, bot, gm, C(70, 150, 214));        // pavilion, left (shade)
  T(gm, bot, gr, C(110, 196, 244));       // pavilion, right
  T(tl, gl, gm, C(150, 214, 250));        // crown facets
  T(tl, gm, tm, C(196, 236, 255));
  T(tm, gm, tr, C(170, 224, 252));
  T(tr, gm, gr, C(120, 200, 246));
  DrawLineEx(gl, gr, 1.0f, C(230, 248, 255));         // the girdle catches the light
  T({ tl.x + r * 0.12f, tl.y + r * 0.08f }, { gl.x + r * 0.35f, gl.y }, { tm.x - r * 0.1f, tm.y + r * 0.08f }, C(240, 252, 255));   // a glint
}

} // namespace ew::ui
