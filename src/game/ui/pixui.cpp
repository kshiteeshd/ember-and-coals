#include "game/ui/pixui.h"
#include "game/sound.h"
#include "game/ui/theme.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <functional>
#include <unordered_map>

namespace ew::pui {

namespace {
// ---- palettes: outline, shade, four grain tones, highlight
struct Pal { Color out, sh, t[4], hi; };
const Pal OAKP = { { 40, 22, 12, 255 }, { 96, 58, 32, 255 }, { { 128, 82, 46, 255 }, { 144, 94, 54, 255 }, { 160, 108, 63, 255 }, { 174, 121, 72, 255 } }, { 208, 158, 102, 255 } };
const Pal EMBP = { { 46, 18, 10, 255 }, { 104, 40, 24, 255 }, { { 140, 58, 33, 255 }, { 158, 70, 39, 255 }, { 176, 84, 46, 255 }, { 192, 98, 54, 255 } }, { 234, 150, 92, 255 } };
const Pal WALP = { { 24, 14, 9, 255 }, { 46, 28, 18, 255 }, { { 64, 40, 26, 255 }, { 74, 47, 30, 255 }, { 84, 54, 35, 255 }, { 94, 62, 40, 255 } }, { 136, 96, 62, 255 } };
const Pal FACEP = { { 16, 11, 10, 255 }, { 24, 17, 15, 255 }, { { 33, 24, 21, 255 }, { 37, 27, 23, 255 }, { 41, 30, 25, 255 }, { 45, 33, 27, 255 } }, { 64, 48, 38, 255 } };
const Color IR0 = { 26, 25, 32, 255 }, IR1 = { 62, 63, 76, 255 }, IR2 = { 100, 103, 120, 255 }, IR3 = { 168, 172, 186, 255 };
const Pal& palOf(Wood w) { return w == EMBER ? EMBP : w == WALNUT ? WALP : OAKP; }

Color mix(Color a, Color b, float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  return { (unsigned char)(a.r + (b.r - a.r) * t), (unsigned char)(a.g + (b.g - a.g) * t), (unsigned char)(a.b + (b.b - a.b) * t), (unsigned char)(a.a + (b.a - a.a) * t) };
}
float h2(int x, int y, uint32_t s) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + s * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return ((h ^ (h >> 16)) & 0xffff) / 65535.0f;
}
float vnoise(float x, float y, uint32_t s) {
  const int xi = (int)std::floor(x), yi = (int)std::floor(y);
  float fx = x - xi, fy = y - yi;
  fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
  const float a = h2(xi, yi, s), b = h2(xi + 1, yi, s), c = h2(xi, yi + 1, s), d = h2(xi + 1, yi + 1, s);
  return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}
// Wood grain in four tones: long streaks along the board, a few dark lines.
Color grain(const Pal& p, int x, int y, uint32_t seed, bool vertical) {
  const float u = (float)(vertical ? y : x), v = (float)(vertical ? x : y);
  float n = 0.6f * vnoise(u * 0.07f, v * 0.55f, seed) + 0.28f * vnoise(u * 0.22f, v * 1.2f, seed + 7) + 0.12f * h2(x, y, seed + 3);
  if (vnoise(u * 0.035f, v * 0.8f, seed + 11) > 0.74f) n -= 0.28f;   // a dark streak
  return p.t[std::clamp((int)(n * 4.6f - 0.4f), 0, 3)];
}

std::unordered_map<uint64_t, Texture2D> cache;
Texture2D bake(uint64_t key, int W, int H, const std::function<Color(int, int)>& fn) {
  auto it = cache.find(key);
  if (it != cache.end()) return it->second;
  Image img = GenImageColor(W, H, BLANK);
  Color* px = (Color*)img.data;
  for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) px[y * W + x] = fn(x, y);
  Texture2D t = LoadTextureFromImage(img);
  SetTextureFilter(t, TEXTURE_FILTER_POINT);
  UnloadImage(img);
  cache[key] = t;
  return t;
}
uint64_t key(int kind, int a, int b, int c = 0) { return ((uint64_t)kind << 56) ^ ((uint64_t)(a & 0xffff) << 32) ^ ((uint64_t)(b & 0xffff) << 16) ^ (uint64_t)(c & 0xffff); }
void blit(Texture2D t, float x, float y, int p, Color tint = WHITE) {
  DrawTexturePro(t, { 0, 0, (float)t.width, (float)t.height }, { x, y, (float)t.width * p, (float)t.height * p }, { 0, 0 }, 0, tint);
}
void cell(float x, float y, int p, Color c) { DrawRectangle((int)x, (int)y, p, p, c); }

std::unordered_map<unsigned, float> hotMap;
double hotFrame = -1;

// ---- glyphs: 16 x 16, '#' = carved
const char* const* rowsOf(Glyph g) {
  static const char* PLAY[] = { "................", "................", "....#...........", "....###.........", "....#####.......", "....#######.....",
    "....#########...", "....##########..", "....#########...", "....#######.....", "....#####.......", "....###.........", "....#...........", "................", "................", "................" };
  static const char* HOME[] = { "................", ".......##.......", "......####..##..", ".....######.##..", "....##########..", "...############.",
    "..##############", "....##########..", "....##########..", "....####..####..", "....###....###..", "....###....###..", "....###....###..", "....###....###..", "................", "................" };
  static const char* TOWER[] = { "................", "...##..##..##...", "...##..##..##...", "...##########...", "...##########...", "....########....",
    "....###..###....", "....###..###....", "....########....", "....########....", "....########....", "....###..###....", "...###....###...", "...###....###...", "..############..", "................" };
  static const char* HELM[] = { "........##......", ".......##.......", "......#####.....", "....#########...", "...###########..", "...###########..",
    "...###########..", "...##.......##..", "...###########..", "...#####.#####..", "...#####.#####..", "...###########..", "....#########...", ".....#######....", "................", "................" };
  static const char* BEAST[] = { "................", ".##..........##.", ".###........###.", "..###......###..", "...##########...", "..############..",
    ".##############.", ".###..####..###.", ".###..####..###.", ".##############.", "..############..", "...##.####.##...", "...##########...", "....########....", ".....######.....", "................" };
  static const char* FFWD[] = { "................", "................", "..#......#......", "..##.....##.....", "..###....###....", "..####...####...",
    "..#####..#####..", "..######.######.", "..#####..#####..", "..####...####...", "..###....###....", "..##.....##.....", "..#......#......", "................", "................", "................" };
  static const char* PAUSE[] = { "................", "................", "....###..###....", "....###..###....", "....###..###....", "....###..###....",
    "....###..###....", "....###..###....", "....###..###....", "....###..###....", "....###..###....", "....###..###....", "....###..###....", "................", "................", "................" };
  static const char* LEFT[] = { "................", "..........##....", ".........###....", "........###.....", ".......###......", "......###.......",
    ".....###........", ".....###........", "......###.......", ".......###......", "........###.....", ".........###....", "..........##....", "................", "................", "................" };
  static const char* RIGHT[] = { "................", "....##..........", "....###.........", ".....###........", "......###.......", ".......###......",
    "........###.....", "........###.....", ".......###......", "......###.......", ".....###........", "....###.........", "....##..........", "................", "................", "................" };
  static const char* LOCK[] = { "................", "................", ".....######.....", "....##....##....", "....##....##....", "....##....##....",
    "...##########...", "...##########...", "...####..####...", "...####..####...", "...#####.####...", "...##########...", "...##########...", "................", "................", "................" };
  static const char* ASK[] = { "................", ".....######.....", "....###..###....", "....##....##....", "..........##....", ".........###....",
    "........###.....", ".......###......", ".......##.......", ".......##.......", "................", ".......##.......", ".......##.......", "................", "................", "................" };
  static const char* BACK[] = { "................", "................", "......#.........", ".....##.........", "....#########...", "...###########..",
    "....#########.#.", ".....##......##.", "......#......##.", ".............##.", "............##..", "........#####...", "........####....", "................", "................", "................" };
  static const char* GEAR[16];
  static char gear[16][17];
  if (!GEAR[0]) {
    for (int y = 0; y < 16; y++) {
      for (int x = 0; x < 16; x++) {
        const float dx = x - 7.5f, dy = y - 7.5f, r = std::sqrt(dx * dx + dy * dy), a = std::atan2(dy, dx);
        const bool tooth = std::cos(a * 8) > 0.15f;
        gear[y][x] = r > 2.4f && (r < 5.0f || (tooth && r < 7.2f)) ? '#' : '.';
      }
      gear[y][16] = 0; GEAR[y] = gear[y];
    }
  }
  switch (g) {
    case G_GEAR: return GEAR; case G_PLAY: return PLAY; case G_HOME: return HOME; case G_TOWER: return TOWER; case G_HELM: return HELM;
    case G_BEAST: return BEAST; case G_FFWD: return FFWD; case G_PAUSE: return PAUSE; case G_LEFT: return LEFT; case G_RIGHT: return RIGHT;
    case G_LOCK: return LOCK; case G_ASK: return ASK; default: return BACK;
  }
}
bool on(const char* const* r, int x, int y) { return x >= 0 && y >= 0 && x < 16 && y < 16 && r[y][x] == '#'; }
}   // namespace

int P() { return std::max(2, GetScreenHeight() / 300); }
float snap(float v) { const int p = P(); return std::round(v / p) * p; }

void label(const char* s, float x, float cy, int size, Color c, int align, bool shadow) {
  const float h = ui::measure("Hg", size).y;
  ui::text(s, x, std::round(cy - h * 0.48f), size, c, align, shadow);
}

void rule(float cx, float y, float tw, float alpha) {
  const int p = P();
  const Color c = { ui::GILT.r, ui::GILT.g, ui::GILT.b, (unsigned char)(160 * alpha) };   // gilt, or moonlit in the dark world
  for (float x = cx - tw / 2 - 120; x < cx - tw / 2 - 24; x += 3 * p) DrawRectangle((int)snap(x), (int)snap(y + 12), 2 * p, p, c);
  for (float x = cx + tw / 2 + 24; x < cx + tw / 2 + 120; x += 3 * p) DrawRectangle((int)snap(x), (int)snap(y + 12), 2 * p, p, c);
}

float hotAnim(Rectangle r, bool hot) {
  const double now = GetTime();
  static float dt = 0;
  if (now != hotFrame) { dt = hotFrame < 0 ? 0 : (float)std::min(0.1, now - hotFrame); hotFrame = now; }
  const unsigned k = (unsigned)(int)r.x * 73856093u ^ (unsigned)(int)r.y * 19349663u ^ (unsigned)(int)r.width * 83492791u;   // via int: a negative float to unsigned is undefined
  float& a = hotMap[k];
  a = std::clamp(a + (hot ? 1 : -1) * dt * 9, 0.0f, 1.0f);
  return a;
}

// A glyph's mask at 1x (16) or 2x (32, by EPX: each pixel becomes four, corners following the
// neighbours, so diagonals stay smooth instead of turning into stairs of 2x2 blocks).
struct Mask { int n; bool m[32][32]; bool at(int x, int y) const { return x >= 0 && y >= 0 && x < n && y < n && m[y][x]; } };
Mask maskOf(Glyph g, int scale) {
  const char* const* r = rowsOf(g);
  Mask k{}; k.n = 16 * scale;
  for (int y = 0; y < 16; y++)
    for (int x = 0; x < 16; x++) {
      const bool P0 = on(r, x, y);
      if (scale == 1) { k.m[y][x] = P0; continue; }
      const bool A = on(r, x, y - 1), B = on(r, x + 1, y), C = on(r, x - 1, y), D = on(r, x, y + 1);
      bool e1 = P0, e2 = P0, e3 = P0, e4 = P0;
      if (C == A && C != D && A != B) e1 = A;
      if (A == B && A != C && B != D) e2 = B;
      if (D == C && D != B && C != A) e3 = C;
      if (B == D && B != A && D != C) e4 = D;
      k.m[2 * y][2 * x] = e1; k.m[2 * y][2 * x + 1] = e2; k.m[2 * y + 1][2 * x] = e3; k.m[2 * y + 1][2 * x + 1] = e4;
    }
  return k;
}

void carve(Glyph g, float cx, float cy, float glow, int p, int scale) {
  if (p <= 0) p = P();
  scale = std::clamp(scale, 1, 2);
  const Mask mk = maskOf(g, scale);
  const int n = mk.n;
  auto onm = [&](int x, int y) { return mk.at(x, y); };
  const float x0 = snap(cx - n / 2.0f * p), y0 = snap(cy - n / 2.0f * p);
  const Color deep = mix({ 30, 16, 9, 255 }, { 196, 72, 26, 255 }, glow), base = mix({ 48, 27, 15, 255 }, { 250, 140, 54, 255 }, glow);
  const Color core = mix({ 54, 31, 18, 255 }, { 255, 214, 128, 255 }, glow);
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) {
      if (onm(x, y)) {
        const bool inner = onm(x - 1, y) && onm(x + 1, y) && onm(x, y - 1) && onm(x, y + 1);
        cell(x0 + x * p, y0 + y * p, p, !onm(x, y - 1) || !onm(x - 1, y) ? deep : inner ? core : base);
      } else if (onm(x, y - 1)) cell(x0 + x * p, y0 + y * p, p, { 236, 190, 128, 170 });   // the lit lower lip
      else if (onm(x - 1, y)) cell(x0 + x * p, y0 + y * p, p, { 226, 176, 116, 90 });
    }
}

void glyph(Glyph g, float cx, float cy, Color c, int p) {
  if (p <= 0) p = P();
  const char* const* r = rowsOf(g);
  const float x0 = snap(cx - 8 * p), y0 = snap(cy - 8 * p);
  for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) if (on(r, x, y)) cell(x0 + x * p, y0 + y * p, p, c);
}

// ---------------------------------------------------------------- plates
void plate(Rectangle r, Wood w, float hot, bool enabled) {
  const int p = P();
  const int W = std::max(8, (int)std::round(r.width / p)), H = std::max(6, (int)std::round(r.height / p));
  const Pal& pl = palOf(w);
  const uint32_t seed = (uint32_t)(W * 31 + H * 7 + w * 101);
  Texture2D t = bake(key(1, W, H, w), W, H, [&](int x, int y) -> Color {
    const bool ex = x == 0 || x == W - 1, ey = y == 0 || y == H - 1;
    if (ex && ey) return BLANK;                                                        // rounded corners
    if (ex || ey || ((x == 1 || x == W - 2) && (y == 1 || y == H - 2))) return pl.out;
    Color c = grain(pl, x, y, seed, false);
    if (H >= 22 && y == H / 2) return mix(pl.out, pl.sh, 0.4f);                       // two planks: the seam
    if (H >= 22 && y == H / 2 + 1) c = mix(c, pl.hi, 0.35f);
    if (y == 1) c = pl.hi; else if (y == 2) c = mix(c, pl.hi, 0.35f);
    if (y == H - 2) c = pl.sh; else if (y == H - 3) c = mix(c, pl.sh, 0.5f);
    if (x == 1) c = mix(c, pl.hi, 0.4f); else if (x == W - 2) c = mix(c, pl.sh, 0.6f);
    if (W >= 18) {   // a nail at each end
      const int ny = H >= 22 ? H / 4 : H / 2 - 1;
      for (int nx : { 3, W - 5 })
        for (int yy : { ny, H >= 22 ? H - 1 - H / 4 - 1 : -100 }) {
          if (x == nx && y == yy) return IR3;
          if ((x == nx + 1 && y == yy) || (x == nx && y == yy + 1)) return IR1;
          if (x == nx + 1 && y == yy + 1) return IR0;
        }
    }
    return c;
  });
  const float x = snap(r.x), y = snap(r.y) - (hot > 0.5f ? p : 0);
  blit(t, x + p, snap(r.y) + 2 * p, p, { 0, 0, 0, 110 });   // shadow
  blit(t, x, y, p, enabled ? WHITE : Color{ 150, 140, 136, 255 });
  if (hot > 0) {   // warmth under the hand
    BeginBlendMode(BLEND_ADDITIVE);
    blit(t, x, y, p, { (unsigned char)(46 * hot), (unsigned char)(30 * hot), (unsigned char)(14 * hot), 255 });
    EndBlendMode();
  }
}

bool plateButton(Rectangle r, const char* label, Wood w, bool enabled, int size, Glyph g) {
  const int p = P();
  const Vector2 m = GetMousePosition();
  const bool hot = enabled && CheckCollisionPointRec(m, r);
  if (hot) ui::markConsumed();
  const float a = hotAnim(r, hot);
  const bool down = hot && IsMouseButtonDown(MOUSE_BUTTON_LEFT);
  plate(r, w, down ? 0 : a, enabled);
  const float lift = !down && a > 0.5f ? (float)p : 0;
  const float cx = snap(r.x) + std::round(r.width / p) * p / 2, cy = snap(r.y) + std::round(r.height / p) * p / 2 - lift - p * 0.5f;
  if (label) {
    const Color tc = !enabled ? Color{ 150, 136, 122, 255 } : a > 0.5f ? Color{ 255, 236, 190, 255 } : Color{ 250, 238, 216, 255 };
    pui::label(label, cx, cy, size, tc, 1);
  } else if (g != GLYPHS) carve(g, cx, cy, enabled ? a * 0.9f : 0);
  const bool clicked = hot && IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
  if (clicked) { if (w == EMBER) sound::play("ui_confirm", 0.9f); else sound::playVar("ui_click", 3, 0.9f); }
  return clicked;
}

// ---------------------------------------------------------------- shield
bool shield(Vector2 c, Glyph g) {
  const int p = P(), W = 36, H = 42;
  auto inside = [&](int x, int y) {
    if (x < 0 || y < 0 || x >= W || y >= H) return false;
    const float fx = std::fabs(x + 0.5f - W / 2.0f), fy = y + 0.5f;
    if (y < 2 && fx > W / 2.0f - 2 + y) return false;
    float half = W / 2.0f;
    if (fy > H * 0.42f) { const float u = (fy - H * 0.42f) / (H * 0.58f); half *= 1 - std::pow(u, 1.8f); }
    return fx < half;
  };
  auto depth = [&](int x, int y) {   // texels to the edge (1..4, 5 = deep inside)
    for (int d = 1; d <= 4; d++)
      for (int k = -d; k <= d; k++)
        if (!inside(x + k, y - d) || !inside(x + k, y + d) || !inside(x - d, y + k) || !inside(x + d, y + k)) return d;
    return 5;
  };
  Texture2D t = bake(key(2, W, H), W, H, [&](int x, int y) -> Color {
    if (!inside(x, y)) return BLANK;
    const int d = depth(x, y);
    const bool lit = (x + 0.5f - W / 2.0f) * 0.7f + (y - H * 0.35f) < 0;
    if (d == 1) return IR0;
    if (d == 2) {
      const bool rivet = (y == 2 && (x == 5 || x == W / 2 || x == W - 6)) || (y == (int)(H * 0.42f) && (x <= 2 || x >= W - 3)) || (y == H - 7 && std::abs(x - W / 2) >= 6 && std::abs(x - W / 2) <= 8);
      return rivet ? IR3 : lit ? IR2 : IR1;
    }
    if (d == 3) return lit ? IR1 : Color{ 44, 44, 56, 255 };
    const int bw = (W - 6) / 3, b = std::clamp((x - 3) / bw, 0, 2), bx = (x - 3) - b * bw;
    Color cc = grain(OAKP, x, y, 17 + b * 5, true);
    if (bx == 0 && x > 4) cc = OAKP.out; else if (bx == 1) cc = mix(cc, OAKP.hi, 0.3f);
    if (d == 4) cc = mix(cc, BLACK, 0.35f);   // the rim's shadow on the boards
    return cc;
  });
  const float w = (float)W * p, h = (float)H * p;
  const Rectangle hit = { c.x - w / 2, c.y - h / 2, w, h };
  const bool hot = CheckCollisionPointRec(GetMousePosition(), hit);
  if (hot) ui::markConsumed();
  const float a = hotAnim(hit, hot);
  const float x = snap(c.x - w / 2), y = snap(c.y - h / 2) - (a > 0.5f ? 2 * p : 0);
  blit(t, x + p, snap(c.y - h / 2) + 3 * p, p, { 0, 0, 0, 120 });
  blit(t, x, y, p);
  if (a > 0) { BeginBlendMode(BLEND_ADDITIVE); blit(t, x, y, p, { (unsigned char)(40 * a), (unsigned char)(26 * a), (unsigned char)(12 * a), 255 }); EndBlendMode(); }
  carve(g, x + w / 2, y + h * 0.43f, a);
  return hot && IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
}

// ---------------------------------------------------------------- round shield
namespace {
// The emblems, 22 x 22 texels: true where the brass is. Holes (the gear's hub, the door) are false.
bool emblem(Glyph g, int x, int y) {
  if (x < 0 || y < 0 || x >= 22 || y >= 22) return false;
  const float fx = x + 0.5f - 11, fy = y + 0.5f - 11;
  if (g == G_GEAR) {
    const float r = std::sqrt(fx * fx + fy * fy), a = std::atan2(fy, fx);
    if (r < 3.2f) return false;                                           // the hub hole
    const float tooth = std::fabs(std::remainder(a + PI / 8, PI / 4));    // eight teeth
    const float outer = tooth < 0.24f ? 10.6f : 7.6f;
    return r < outer;
  }
  if (g == G_PLAY) {   // a fat triangle pointing right, its corners softened
    const float px = x + 0.5f, py = y + 0.5f;
    if (px < 6 || px > 19.5f) return false;
    const float half = (19.5f - px) * 0.62f;
    if (std::fabs(py - 11) > half) return false;
    return !(px < 7 && std::fabs(py - 11) > half - 1.2f);
  }
  if (g == G_HOME) {
    const bool roof = y >= 2 && y <= 11 && std::fabs(fx) <= (y - 1.5f) + 0.4f;   // the roof, a wide triangle
    const bool eave = y == 11 && std::fabs(fx) <= 10.5f;
    const bool body = y >= 11 && y <= 19 && x >= 5 && x <= 16;
    const bool chim = x >= 15 && x <= 17 && y >= 3 && y <= 8;
    const bool door = x >= 9 && x <= 12 && y >= 14 && y <= 19;
    return (roof || eave || body || chim) && !door;
  }
  if (g == G_LEFT) {   // back: an arrow pointing left, a wide head and a thick shaft
    const float px = x + 0.5f;
    if (px >= 3 && px <= 11) return std::fabs(fy) <= (px - 3) * 0.95f + 0.6f;
    return px > 11 && px <= 19 && std::fabs(fy) <= 2.6f;
  }
  if (g == G_MAP) {   // a map pin: a round head with a hole, tapering to a point on the ground
    const float dx = fx, dy = fy + 3.0f, r = std::sqrt(dx * dx + dy * dy);
    if (r < 2.4f) return false;                                           // the hole
    if (r < 6.8f) return true;                                            // the head
    return fy > -1 && fy < 8.6f && std::fabs(fx) < (8.6f - fy) * 0.55f;   // the point
  }
  if (g == G_BACK) {   // replay: a ring with an arrow at its top, running clockwise
    const float r = std::sqrt(fx * fx + fy * fy), a = std::atan2(fy, fx);
    const bool ring = r > 5.0f && r < 8.4f && !(a > -PI / 2 && a < -PI / 5);
    const float ax = fx + 0.5f, ay = fy + 6.7f;                           // the arrowhead, at the top, pointing right
    const bool head = ax > -1.0f && ax < 4.5f && std::fabs(ay) <= (4.5f - ax) * 0.85f;
    return ring || head;
  }
  return false;
}
} // namespace

bool roundShield(Vector2 c, Glyph g) {
  const int p = P();
  const Vector2 m = GetMousePosition();
  const float baseR = 20;
  static const int forced = std::getenv("EW_FORCEHOT") ? std::atoi(std::getenv("EW_FORCEHOT")) : -1;   // dev: show one as hovered in screenshots
  const bool hot = std::sqrt((m.x - c.x) * (m.x - c.x) + (m.y - c.y) * (m.y - c.y)) < (baseR + 2) * p || forced == (int)g;
  if (hot) ui::markConsumed();
  static float ease[GLYPHS] = {};
  float& a = ease[g];
  a = std::clamp(a + (hot ? 1.0f : -1.0f) * std::min(0.1f, GetFrameTime()) * 9, 0.0f, 1.0f);
  const bool big = a > 0.5f;
  const int R = big ? 22 : 20, D = 2 * R + 1;
  const float Rr = 12.5f;   // the flat disc behind the emblem
  // Flat: one outline, a plain iron band, plain boards with faint seams, a flat red disc, a flat gold
  // emblem with a dark outline. No bevels, rivets or shading.
  Texture2D t = bake(key(10, R, (int)g, big), D, D, [&](int x, int y) -> Color {
    const float dx = x - (float)R, dy = y - (float)R, d = std::sqrt(dx * dx + dy * dy);
    if (d > R + 0.45f) return BLANK;
    if (d > R - 0.55f) return IR0;
    if (d > R - 2.6f) return big ? Color{ 96, 98, 114, 255 } : Color{ 76, 78, 92, 255 };   // the iron band
    if (d > R - 3.5f) return IR0;
    const int ix = x - R + 11, iy = y - R + 11;
    if (emblem(g, ix, iy)) {
      const bool edge = !emblem(g, ix - 1, iy) || !emblem(g, ix + 1, iy) || !emblem(g, ix, iy - 1) || !emblem(g, ix, iy + 1);
      return edge ? Color{ 46, 24, 16, 255 } : big ? Color{ 255, 220, 140, 255 } : Color{ 238, 188, 98, 255 };
    }
    if (d <= Rr) return d > Rr - 1 ? Color{ 46, 24, 16, 255 } : big ? Color{ 136, 46, 32, 255 } : Color{ 112, 38, 28, 255 };
    const int bw = (2 * R) / 5;
    if (x % bw == 0) return big ? Color{ 136, 88, 50, 255 } : Color{ 118, 76, 42, 255 };   // a faint seam between boards
    return big ? Color{ 176, 118, 70, 255 } : Color{ 154, 102, 58, 255 };
  });
  const float w = (float)D * p, lift = big ? 3.0f * p : 0;
  const float x = snap(c.x - w / 2), y = snap(c.y - w / 2 - lift);
  if (a > 0.01f) {   // a warm glow behind
    BeginBlendMode(BLEND_ADDITIVE);
    DrawCircleGradient((int)c.x, (int)c.y, w * 0.85f, { (unsigned char)(80 * a), (unsigned char)(38 * a), 12, 255 }, { 0, 0, 0, 255 });
    EndBlendMode();
  }
  blit(t, x, snap(c.y - w / 2) + 3 * p, p, { 0, 0, 0, 90 });   // a flat shadow straight under it
  blit(t, x, y, p);
  return hot && IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
}

bool pedestal(Vector2 base, int id, Rectangle* pic, bool enabled) {
  const int p = P();
  const int RX = 14, RY = 7, T = 3;   // tilted toward the eye: the top shows as a fat oval   // the top's half width and half height, the side's thickness (texels)
  const float boxS = 38.0f * p;   // the figures keep their size; the pedestal is smaller than them   // what stands on it (a little wider than the top)
  const Vector2 m = GetMousePosition();
  const Rectangle hit = { base.x - RX * p, base.y - boxS - 2.0f * p, 2.0f * RX * p, boxS + (RY + T + 2.0f) * p };
  static const int forced = std::getenv("EW_FORCEHOT") ? std::atoi(std::getenv("EW_FORCEHOT")) : -1;
  const bool hot = enabled && (CheckCollisionPointRec(m, hit) || forced == 10 + id);
  if (hot) ui::markConsumed();
  static float ease[8] = {};
  float& a = ease[std::clamp(id, 0, 7)];
  a = std::clamp(a + (hot ? 1.0f : -1.0f) * std::min(0.1f, GetFrameTime()) * 9, 0.0f, 1.0f);
  const bool lit = a > 0.5f;
  const int W = 2 * RX + 1, H = 2 * RY + 1 + T;
  Texture2D t = bake(key(12, RX, RY, lit), W, H, [&](int x, int y) -> Color {
    auto inTop = [&](int xx, int yy) { const float dx = (xx - RX) / (RX + 0.45f), dy = (yy - RY) / (RY + 0.45f); return dx * dx + dy * dy <= 1; };
    auto inSide = [&](int xx, int yy) { for (int k = 0; k <= T; k++) if (inTop(xx, yy - k)) return true; return false; };
    if (!inSide(x, y)) return BLANK;
    const bool top = inTop(x, y);
    const bool edge = !inSide(x - 1, y) || !inSide(x + 1, y) || !inSide(x, y - 1) || !inSide(x, y + 1);
    if (edge) return IR0;
    if (!top) return (x + y) % 9 == 0 ? Color{ 84, 72, 64, 255 } : Color{ 96, 84, 74, 255 };   // the side, in shade
    const bool rim = !inTop(x - 1, y) || !inTop(x + 1, y) || !inTop(x, y - 1) || !inTop(x, y + 1);
    if (rim) return lit ? Color{ 248, 206, 120, 255 } : Color{ 196, 180, 156, 255 };   // the top's lip (gold under the hand)
    if (!inTop(x, y + 2) && inTop(x, y)) return { 150, 136, 118, 255 };                // the front lip, a step darker
    return lit ? Color{ 184, 168, 146, 255 } : Color{ 168, 152, 132, 255 };              // the flat top: pale stone
  });
  const float x = snap(base.x - RX * p - p / 2.0f), y = snap(base.y - RY * p - p / 2.0f);
  DrawEllipse((int)base.x, (int)(base.y + (RY + T) * p * 0.6f), (RX + 3) * p, (RY + 2) * p, { 0, 0, 0, 60 });   // its shadow on the ground
  if (a > 0.01f) {
    BeginBlendMode(BLEND_ADDITIVE);
    DrawCircleGradient((int)base.x, (int)(base.y - boxS * 0.35f), boxS * 0.8f, { (unsigned char)(70 * a), (unsigned char)(34 * a), 10, 255 }, { 0, 0, 0, 255 });
    EndBlendMode();
  }
  blit(t, x, y, p, enabled ? WHITE : Color{ 150, 150, 150, 255 });
  const float lift = snap(a * 3 * p);
  if (pic) *pic = { base.x - boxS / 2, base.y - boxS - lift, boxS, boxS };   // its bottom edge is the middle of the pedestal's top
  return hot && IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
}

// ---------------------------------------------------------------- medallion
bool medallion(Vector2 c, int R, Glyph g, bool* hovered, bool enabled, int glyphScale) {
  const int p = P(), D = 2 * R + 1;
  Texture2D t = bake(key(3, R, 0), D, D, [&](int x, int y) -> Color {
    const float dx = x - (float)R, dy = y - (float)R, d = std::sqrt(dx * dx + dy * dy);
    if (d > R + 0.45f) return BLANK;
    if (d > R - 0.55f) return IR0;
    const bool lit = dx + dy < 0;
    if (d > R - 2.6f) {
      const float a = std::atan2(dy, dx) + PI / 4;
      const bool rivet = d > R - 2.0f && d < R - 1.0f && std::fabs(std::remainder(a, PI / 2)) < 0.9f / R;
      return rivet ? IR3 : lit ? IR2 : IR1;
    }
    if (d > R - 3.5f) return { 36, 30, 34, 255 };
    if (R >= 18 && d > R - 5.5f) return d > R - 4.5f ? (lit ? Color{ 236, 192, 104, 255 } : Color{ 176, 128, 58, 255 }) : Color{ 92, 60, 26, 255 };   // a brass inner ring (big medallions)
    Color cc = grain(OAKP, x, y, 23 + R, false);
    if (dx + dy > R * 0.75f) cc = mix(cc, OAKP.sh, 0.55f);
    else if (dx + dy < -R * 0.9f) cc = mix(cc, OAKP.hi, 0.35f);
    if (d > R - 4.5f) cc = mix(cc, BLACK, 0.3f);
    return cc;
  });
  const float w = (float)D * p;
  const bool hot = enabled && Vector2Distance(GetMousePosition(), c) < w / 2;
  if (hot) ui::markConsumed();
  if (hovered) *hovered = hot;
  const float a = hotAnim({ c.x, c.y, w, 3 }, hot);
  const float x = snap(c.x - w / 2), y = snap(c.y - w / 2) - (a > 0.5f ? p : 0);
  blit(t, x + p, snap(c.y - w / 2) + 2 * p, p, { 0, 0, 0, 110 });
  blit(t, x, y, p, enabled ? WHITE : Color{ 120, 116, 116, 255 });
  if (a > 0) { BeginBlendMode(BLEND_ADDITIVE); blit(t, x, y, p, { (unsigned char)(40 * a), (unsigned char)(26 * a), (unsigned char)(12 * a), 255 }); EndBlendMode(); }
  if (g != GLYPHS) carve(g, x + w / 2, y + w / 2, a, 0, glyphScale);
  return hot && IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
}

// ---------------------------------------------------------------- bare HUD pieces
bool iconButton(Vector2 c, Glyph g, bool on, float t) {
  const int p = P();
  const Rectangle hit = { c.x - 10 * p, c.y - 10 * p, 20.0f * p, 20.0f * p };
  const bool hot = CheckCollisionPointRec(GetMousePosition(), hit);
  if (hot) ui::markConsumed();
  const float a = hotAnim(hit, hot);
  const float y = c.y - (a > 0.5f ? p : 0);
  float x = c.x;
  if (on) {   // racing: leaning forward and back, wind streaks behind
    x += (std::fmod(t * 6, 2.0f) < 1 ? 1.0f : 0.0f) * p;
    for (int k = 0; k < 3; k++) {
      const float ph = std::fmod(t * 2.2f + k * 0.37f, 1.0f);
      DrawRectangle((int)snap(c.x - 13 * p + ph * 6 * p), (int)snap(c.y + (k * 5 - 6) * p), 3 * p, p, { 255, 220, 160, (unsigned char)(150 * std::sin(ph * PI)) });
    }
  }
  const Color ink = { 14, 10, 12, 170 };
  for (int k = 0; k < 4; k++) glyph(g, x + (k == 0 ? p : k == 1 ? -p : 0), y + (k == 2 ? p : k == 3 ? -p : 0) + p, ink);   // the outline (and a drop below)
  glyph(g, x, y, ink);
  const Color fill = on ? mix({ 255, 150, 60, 255 }, { 255, 220, 140, 255 }, 0.5f + 0.5f * std::sin(t * 10)) : mix({ 246, 236, 214, 255 }, { 255, 214, 130, 255 }, a);
  glyph(g, x, y - p, fill);
  return hot && IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
}

void disc(Vector2 c, int R, unsigned char alpha) {
  const int p = P();
  for (int y = -R; y <= R; y++)
    for (int x = -R; x <= R; x++) {
      const float d = std::sqrt((float)(x * x + y * y));
      if (d > R + 0.45f) continue;
      const Color k = d > R - 0.55f ? Color{ 255, 240, 214, (unsigned char)(alpha / 2) } : Color{ 14, 11, 16, alpha };
      cell(snap(c.x) + x * p - p / 2, snap(c.y) + y * p - p / 2, p, k);
    }
}

// ---------------------------------------------------------------- frames, boxes, pages
void frame(Rectangle r) {
  const int p = P(), W = (int)std::round(r.width / p), H = (int)std::round(r.height / p), F = 6;
  Texture2D t = bake(key(4, W, H), W, H, [&](int x, int y) -> Color {
    const bool ex = x == 0 || x == W - 1, ey = y == 0 || y == H - 1;
    if (ex && ey) return BLANK;
    if (ex || ey) return WALP.out;
    const int dl = x, dr = W - 1 - x, dt = y, db = H - 1 - y, d = std::min({ dl, dr, dt, db });
    // iron corner brackets
    for (int cxs : { 0, 1 }) for (int cys : { 0, 1 }) {
      const int lx = cxs ? W - 1 - x : x, ly = cys ? H - 1 - y : y;
      const bool armA = lx >= 1 && lx <= 13 && ly >= 1 && ly <= 4, armB = lx >= 1 && lx <= 4 && ly >= 1 && ly <= 13;
      if (armA || armB) {
        if ((lx == 10 && ly == 2) || (lx == 2 && ly == 10) || (lx == 2 && ly == 2)) return IR3;
        if ((armA && (lx == 13 || ly == 4) && !(armB && lx <= 4)) || (armB && (ly == 13 || lx == 4) && !(armA && ly <= 4))) return IR0;
        return ly == 1 || lx == 1 ? IR2 : IR1;
      }
    }
    if (d < F) {   // the frame: mitred walnut, bevelled
      const bool horiz = std::min(dt, db) <= std::min(dl, dr);
      Color c = grain(WALP, x, y, 41 + (horiz ? 0 : 9), !horiz);
      if ((dl == dt || dr == dt || dl == db || dr == db) && d < F) c = WALP.out;   // mitre joints
      const bool topLeft = d == dt || d == dl;
      if (d == 1) c = topLeft ? WALP.hi : mix(c, WALP.out, 0.4f);
      else if (d == F - 1) c = WALP.out;                                          // the groove round the face
      else if (d == F - 2) c = topLeft ? mix(c, WALP.out, 0.3f) : mix(c, WALP.hi, 0.35f);
      return c;
    }
    Color c = grain(FACEP, x, y, 77, false);   // the face: dark stained boards
    if ((y - F) % 18 == 17) c = FACEP.out;
    const int di = std::min(dt, dl) - F;
    if (di == 0) c = mix(c, BLACK, 0.5f); else if (di == 1) c = mix(c, BLACK, 0.25f);
    return c;
  });
  const float x = snap(r.x), y = snap(r.y);
  blit(t, x + 2 * p, y + 3 * p, p, { 0, 0, 0, 120 });
  blit(t, x, y, p);
}

void inset(Rectangle r, Color fill) {
  const int p = P();
  const float x = snap(r.x), y = snap(r.y), w = snap(r.width), h = snap(r.height);
  DrawRectangle((int)x, (int)y, (int)w, (int)h, fill);
  DrawRectangle((int)x, (int)y, (int)w, p, { 8, 5, 4, 230 });
  DrawRectangle((int)x, (int)y, p, (int)h, { 8, 5, 4, 230 });
  DrawRectangle((int)x + p, (int)y + p, (int)w - 2 * p, p, { 0, 0, 0, 70 });
  DrawRectangle((int)x, (int)(y + h - p), (int)w, p, { 150, 110, 76, 120 });
  DrawRectangle((int)(x + w - p), (int)y, p, (int)h, { 150, 110, 76, 90 });
}

void parchment(Rectangle r, bool left) {
  const int p = P(), W = (int)std::round(r.width / p), H = (int)std::round(r.height / p);
  Texture2D t = bake(key(5, W, H, left), W, H, [&](int x, int y) -> Color {
    const int spine = left ? W - 1 - x : x;   // texels from the spine
    const int edge = std::min({ left ? x : W - 1 - x, y, H - 1 - y });
    if (edge == 0) return { 92, 62, 38, 255 };
    Color c = { 228, 208, 164, 255 };
    const float n = vnoise(x * 0.09f, y * 0.09f, 5 + left) * 0.6f + h2(x, y, 9) * 0.4f;
    if (n > 0.66f) c = { 220, 198, 152, 255 }; else if (n < 0.2f) c = { 234, 216, 176, 255 };
    if (edge <= 2) c = mix(c, { 176, 140, 92, 255 }, edge == 1 ? 0.7f : 0.35f);       // aged edges
    if (spine < 10) c = mix(c, { 120, 88, 56, 255 }, (10 - spine) / 10.0f * 0.55f);  // the fold of the spine
    if (y >= H - 3 && edge > 0) c = mix(c, { 150, 116, 76, 255 }, 0.5f);           // page edges below
    return c;
  });
  blit(t, snap(r.x), snap(r.y), p);
}

float pips(float x, float y, int n, int base, int extra, Color c) {
  const int p = P();
  x = snap(x); y = snap(y);
  for (int i = 0; i < n; i++) {   // a 5-texel cell: dark rim, a 3-texel gem of colour, lit on its top edge
    const float px = x + i * 6 * p;
    DrawRectangle((int)px, (int)y, 5 * p, 5 * p, { 12, 8, 8, 230 });
    const bool lit = i < base + extra;
    const Color f = i < base ? c : lit ? Color{ 255, 214, 110, 255 } : Color{ 70, 58, 52, 255 };
    DrawRectangle((int)px + p, (int)y + p, 3 * p, 3 * p, f);
    if (lit) { DrawRectangle((int)px + p, (int)y + p, 3 * p, p, mix(f, WHITE, 0.35f)); DrawRectangle((int)px + p, (int)y + 3 * p, 3 * p, p, mix(f, BLACK, 0.25f)); }
  }
  return x + n * 6 * p;
}

float meter(float x, float cy, float base, float now, Color c, int cells) {
  const int p = P(), cw = 6, ch = 3;   // a cell: 6 x 3 texels, a texel apart
  const int total = cells * cw;        // texels of fill across the whole scale
  x = snap(x);
  const float y = snap(cy - ch * p / 2.0f);
  const int fb = (int)std::lround(std::clamp(base, 0.0f, 100.0f) / 100 * total), fn = std::max(fb, (int)std::lround(std::clamp(now, 0.0f, 100.0f) / 100 * total));
  const Color gilt = ui::GILT, empty = ui::tone({ 52, 40, 36, 255 }, { 44, 42, 58, 255 }), rim = { 10, 7, 8, 220 };
  for (int i = 0; i < cells; i++) {
    const float cx = x + i * (cw + 1) * p;
    DrawRectangle((int)cx - p, (int)y - p, (cw + 2) * p, (ch + 2) * p, rim);
    DrawRectangle((int)cx, (int)y, cw * p, ch * p, empty);
    DrawRectangle((int)cx, (int)y, cw * p, p, mix(empty, WHITE, 0.08f));   // the empty cell's faint top: the scale is there
    for (int k = 0; k < cw; k++) {
      const int t = i * cw + k;
      if (t >= fn) break;
      const Color f = t < fb ? c : gilt;
      DrawRectangle((int)(cx + k * p), (int)y, p, ch * p, f);
      DrawRectangle((int)(cx + k * p), (int)y, p, p, mix(f, WHITE, 0.3f));
      DrawRectangle((int)(cx + k * p), (int)y + (ch - 1) * p, p, p, mix(f, BLACK, 0.25f));
    }
  }
  return cells * (cw + 1) * p - p;
}

void node(Vector2 c, int state, Color tint, float hot, float t, int p) {
  if (p <= 0) p = P();
  const int R = 7;
  const float x0 = snap(c.x - R * p - p / 2.0f), y0 = snap(c.y - R * p - p / 2.0f);
  const float pulse = 0.5f + 0.5f * std::sin(t * 4);
  for (int y = 0; y <= 2 * R; y++)
    for (int x = 0; x <= 2 * R; x++) {
      const float dx = (float)(x - R), dy = (float)(y - R), d = std::sqrt(dx * dx + dy * dy);
      if (d > R + 0.45f) continue;
      Color k;
      const bool lit = dx + dy < 0;
      if (d > R - 0.55f) k = state == 1 ? mix(IR0, { 255, 214, 120, 255 }, pulse * 0.8f + hot * 0.2f) : IR0;
      else if (d > R - 2.4f) k = lit ? IR2 : IR1;
      else if (state == 2) {
        k = mix(tint, WHITE, lit ? 0.25f : 0.0f);
        if (dx + dy > 2.5f) k = mix(tint, BLACK, 0.3f);
        if (x == R - 2 && y == R - 3) k = { 255, 255, 240, 255 };
      } else k = state == 1 ? mix({ 52, 38, 32, 255 }, { 92, 64, 44, 255 }, hot) : Color{ 34, 28, 30, 255 };
      cell(x0 + x * p, y0 + y * p, p, k);
    }
}

// ---------------------------------------------------------------- colour pictures
namespace {
void art(const char* const* rows, int w, int h, const Color* pal, const char* keys, float cx, float cy, int p, unsigned char a = 255) {
  const float x0 = snap(cx - w * p / 2.0f), y0 = snap(cy - h * p / 2.0f);
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      const char ch = rows[y][x];
      if (ch == '.') continue;
      for (int k = 0; keys[k]; k++) if (keys[k] == ch) { Color c = pal[k]; c.a = (unsigned char)(c.a * a / 255); cell(x0 + x * p, y0 + y * p, p, c); break; }
    }
}
}

void gem(float cx, float cy, unsigned char a, int p) {
  if (p <= 0) p = P();
  static const char* G[] = { "...oooooo...", "..oddcccbo..", ".odddccbbbo.", "oeeeeeeeeeeo", ".obbbccddbo.", "..obbccdbo..", "...obccdo...", "....obco....", ".....oo....." };
  static const Color PAL[] = { { 20, 36, 70, 255 }, { 56, 120, 196, 255 }, { 104, 184, 238, 255 }, { 168, 226, 255, 255 }, { 232, 250, 255, 255 } };
  art(G, 12, 9, PAL, "obcde", cx, cy, p, a);
}

void coin(float cx, float cy, int p) {
  if (p <= 0) p = P();
  static const char* C[] = { "...oooooo...", "..orrrrrro..", ".orffssfffro", "orffffsffffr", "orfssssssffr", "orffffsffhfr", "orffffsfhffr", "orfsfssssffr", "orffffsffffr", ".orffssfffro", "..orrrrrro..", "...oooooo..." };
  static const Color PAL[] = { { 58, 30, 12, 255 }, { 180, 112, 34, 255 }, { 232, 180, 70, 255 }, { 150, 86, 24, 255 }, { 255, 244, 190, 255 } };
  art(C, 12, 12, PAL, "orfsh", cx, cy, p);
}

void heartflame(float cx, float cy, float t, float hp, float flash, int p) {
  if (p <= 0) p = P();
  constexpr int W = 13, H = 17;
  hp = std::clamp(hp, 0.0f, 1.0f);
  // the shape: a teardrop whose width and tip sway (more toward the top), its heat falling from the
  // core outward and upward; colours in bands, then a dark outline round whatever is lit
  signed char cell[H][W];
  const float height = 0.62f + 0.38f * hp;
  const float cool = (1 - hp) * 0.22f - flash * 0.25f;
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      cell[y][x] = -1;
      const float u = ((H - 1 - y) + 0.5f) / (H - 1) / height;   // 0 at the base, 1 at the tip
      if (u > 1 || y == H - 1) continue;
      const float sway = (std::sin(t * 4.6f + u * 3.8f) * 1.3f + std::sin(t * 7.9f + u * 6.5f) * 0.6f) * u * u;
      const float half = 0.5f * (W - 2) * std::pow(std::sin(PI * std::pow(u, 0.62f)), 1.15f) * (1 + 0.07f * std::sin(t * 11 + u * 9));
      const float dx = x + 0.5f - W / 2.0f - sway;
      if (std::fabs(dx) > half) continue;
      const float heat = (1 - std::fabs(dx) / half) * (1.05f - u * 0.8f) + 0.07f * std::sin(t * 15 + x * 1.7f + y * 0.9f) - cool;
      cell[y][x] = heat < 0.16f ? 0 : heat < 0.38f ? 1 : heat < 0.6f ? 2 : heat < 0.8f ? 3 : 4;
    }
  static const Color PAL[5] = { { 150, 36, 22, 255 }, { 214, 70, 34, 255 }, { 252, 146, 54, 255 }, { 255, 210, 120, 255 }, { 255, 246, 214, 255 } };
  const float x0 = snap(cx - W * p / 2.0f), y0 = snap(cy - H * p / 2.0f);
  // a warm glow behind (brighter when struck)
  BeginBlendMode(BLEND_ADDITIVE);
  const float g = (0.45f + 0.25f * hp) * (0.9f + 0.1f * std::sin(t * 6)) + flash * 0.6f;
  DrawCircleGradient((int)cx, (int)(cy + 2 * p), 14.0f * p, { (unsigned char)(std::min(1.0f, g) * 120), (unsigned char)(std::min(1.0f, g) * 50), 12, 255 }, { 0, 0, 0, 255 });
  EndBlendMode();
  auto lit = [&](int x, int y) { return x >= 0 && y >= 0 && x < W && y < H && cell[y][x] >= 0; };
  for (int y = -1; y <= H; y++)
    for (int x = -1; x <= W; x++)
      if (!lit(x, y) && (lit(x - 1, y) || lit(x + 1, y) || lit(x, y - 1) || lit(x, y + 1)))
        DrawRectangle((int)(x0 + x * p), (int)(y0 + y * p), p, p, { 52, 16, 10, 255 });
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++)
      if (cell[y][x] >= 0) DrawRectangle((int)(x0 + x * p), (int)(y0 + y * p), p, p, PAL[(int)cell[y][x]]);
  // sparks shed off the tip, each on its own short loop
  for (int i = 0; i < 3; i++) {
    const float ph = std::fmod(t * (0.9f + 0.25f * i) + i * 0.37f, 1.0f);
    const float sx = cx + std::sin(t * 2 + i * 2.1f) * (2 + 4 * ph) * p + (i - 1) * 2 * p;
    const float sy = y0 + (H * (1 - height) - 1) * p - ph * 12 * p;
    DrawRectangle((int)snap(sx), (int)snap(sy), p, p, { 255, (unsigned char)(200 - 80 * ph), 110, (unsigned char)(230 * (1 - ph)) });
  }
}

void flame(float cx, float cy, float t, int p) {
  if (p <= 0) p = P();
  static const char* A[] = { ".....o......", "....oao.....", "....oaao....", "...oaabo.o..", "...oabbaoao.", "..oabbbaoao.", "..oabcbbaao.", ".oabccbbbao.", ".oabcccbbao.", ".oabccccbao.", "..oabccbao..", "...oooooo..." };
  static const char* B[] = { "......o.....", ".....oao....", "....oaao....", "..o.obaao...", ".oaoabbao...", ".oaoabbbao..", ".oaabbcbao..", ".oabbbccbao.", ".oabbcccbao.", ".oabccccbao.", "..oabccbao..", "...oooooo..." };
  static const Color PAL[] = { { 60, 20, 10, 255 }, { 214, 70, 34, 255 }, { 252, 146, 54, 255 }, { 255, 230, 150, 255 } };
  // four frames at 10 a second: A, B, then each mirrored, so the flame licks both ways
  static char mA[12][13], mB[12][13];
  static const char* MA[12]; static const char* MB[12];
  static bool made = false;
  if (!made) {
    for (int y = 0; y < 12; y++) { for (int x = 0; x < 12; x++) { mA[y][x] = A[y][11 - x]; mB[y][x] = B[y][11 - x]; } mA[y][12] = mB[y][12] = 0; MA[y] = mA[y]; MB[y] = mB[y]; }
    made = true;
  }
  const char* const* F[] = { A, B, MA, MB };
  const int f = (int)std::floor(t * 10) & 3;
  art(F[f], 12, 12, PAL, "oabc", cx, cy - (f == 1 || f == 3 ? p : 0), p);
}

} // namespace ew::pui
