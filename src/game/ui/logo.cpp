#include "game/ui/logo.h"
#include "engine/core/noise.h"
#include "engine/core/rng.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

namespace ew::logo {

namespace {

constexpr float PI_ = 3.14159265f;

// ---------------------------------------------------------------- letter skeletons
// Centre-line strokes in a box 1 high (y down) and `w` wide. Curves are sampled arcs.
struct Glyph { float w; std::vector<std::vector<Vector2>> strokes; };

void arc(std::vector<Vector2>& s, float cx, float cy, float rx, float ry, float a0, float a1, int steps = 14) {
  for (int i = 0; i <= steps; i++) {
    float a = (a0 + (a1 - a0) * i / steps) * PI_ / 180;
    s.push_back({ cx + rx * std::cos(a), cy + ry * std::sin(a) });
  }
}

const std::map<char, Glyph>& glyphs() {
  static std::map<char, Glyph> G;
  if (!G.empty()) return G;
  G['E'] = { 0.62f, { { { 0, 0 }, { 0, 1 } }, { { 0, 0 }, { 0.62f, 0 } }, { { 0, 0.5f }, { 0.5f, 0.5f } }, { { 0, 1 }, { 0.62f, 1 } } } };
  G['M'] = { 0.86f, { { { 0, 1 }, { 0, 0 }, { 0.43f, 0.6f }, { 0.86f, 0 }, { 0.86f, 1 } } } };
  { Glyph b{ 0.66f, { { { 0, 0 }, { 0, 1 } } } };
    std::vector<Vector2> s = { { 0, 0 }, { 0.38f, 0 } }; arc(s, 0.38f, 0.25f, 0.24f, 0.25f, -90, 90); s.push_back({ 0, 0.5f }); b.strokes.push_back(s);
    s = { { 0, 0.5f }, { 0.42f, 0.5f } }; arc(s, 0.42f, 0.75f, 0.24f, 0.25f, -90, 90); s.push_back({ 0, 1 }); b.strokes.push_back(s);
    G['B'] = b; }
  { Glyph g{ 0.66f, {} };
    std::vector<Vector2> s = { { 0, 1 }, { 0, 0 }, { 0.38f, 0 } }; arc(s, 0.38f, 0.25f, 0.24f, 0.25f, -90, 90); s.push_back({ 0, 0.5f }); g.strokes.push_back(s);
    g.strokes.push_back({ { 0.3f, 0.5f }, { 0.66f, 1 } });
    G['R'] = g; }
  { Glyph g{ 0.7f, {} }; std::vector<Vector2> s; arc(s, 0.4f, 0.5f, 0.4f, 0.5f, 40, 320, 22); g.strokes.push_back(s); G['C'] = g; }
  { Glyph g{ 0.72f, {} }; std::vector<Vector2> s; arc(s, 0.36f, 0.5f, 0.36f, 0.5f, 0, 360, 26); g.strokes.push_back(s); G['O'] = g; }
  G['A'] = { 0.74f, { { { 0, 1 }, { 0.37f, 0 }, { 0.74f, 1 } }, { { 0.15f, 0.64f }, { 0.59f, 0.64f } } } };
  G['L'] = { 0.56f, { { { 0, 0 }, { 0, 1 }, { 0.56f, 1 } } } };
  { Glyph g{ 0.62f, {} }; std::vector<Vector2> s;
    arc(s, 0.31f, 0.26f, 0.29f, 0.24f, -20, -270, 12); arc(s, 0.31f, 0.74f, 0.29f, 0.24f, -90, 160, 12);
    g.strokes.push_back(s); G['S'] = g; }
  { Glyph g{ 0.9f, {} };   // tail up into the top loop, round it, down into the bottom bowl, out to the right
    std::vector<Vector2> s = { { 0.92f, 1.0f } };
    arc(s, 0.38f, 0.22f, 0.17f, 0.2f, 130, 420, 16);
    s.push_back({ 0.16f, 0.7f });
    arc(s, 0.38f, 0.76f, 0.24f, 0.22f, 180, -35, 14);
    s.push_back({ 0.9f, 0.5f });
    g.strokes.push_back(s); G['&'] = g; }
  return G;
}

// ---------------------------------------------------------------- the five bodies
struct BodySpec {
  float H;        // letter height (texels)
  float gap;      // letter spacing (texels; negative overlaps)
  int depth;      // extrusion steps
  float shear;    // italic
};
BodySpec spec(int body) {
  switch (body) {
    case Bubble: return { 38, -4, 7, 0 };
    case Serif: return { 40, 4, 8, 0 };
    case Rune: return { 36, 3, 9, 0.22f };
    case Hand: return { 38, 3, 8, 0.04f };
    default: return { 36, 4, 9, 0 };
  }
}

struct Canvas {
  int W, H;
  std::vector<uint8_t> word;   // 0 empty, 1 EMBER, 2 COALS, 3 &
  std::vector<int16_t> lid;    // letter index (separates touching letters)
  std::vector<float> v;        // height within the letter, 0 top .. 1 bottom
  Canvas(int w, int h) : W(w), H(h), word((size_t)w * h, 0), lid((size_t)w * h, -1), v((size_t)w * h, 0) {}
};

// Stamps one pen dab at (x, y) for letter `id`; `vy` is the height within the letter.
void dab(Canvas& c, int body, float x, float y, float vy, float weight, uint8_t word, int id) {
  const float r = 4.5f;
  for (int py = (int)std::floor(y - r - 1); py <= (int)std::ceil(y + r + 1); py++)
    for (int px = (int)std::floor(x - r - 1); px <= (int)std::ceil(x + r + 1); px++) {
      if (px < 0 || py < 0 || px >= c.W || py >= c.H) continue;
      float dx = px + 0.5f - x, dy = py + 0.5f - y;
      bool in = false;
      switch (body) {
        case Block: in = std::abs(dx) <= 2.6f && std::abs(dy) <= 2.6f; break;                 // square slab pen
        case Bubble: in = dx * dx + dy * dy <= 4.4f * 4.4f; break;                              // fat round pen
        case Serif: {                                                                           // broad nib at 35°
          const float ca = 0.82f, sa = -0.57f;
          float t = std::clamp(dx * ca + dy * sa, -3.4f, 3.4f);
          float ex = dx - ca * t, ey = dy - sa * t;
          in = ex * ex + ey * ey <= 0.95f * 0.95f;
          break; }
        case Rune: in = std::abs(dx) <= 1.7f && std::abs(dy) <= 1.9f; break;                  // narrow chisel
        case Hand: in = dx * dx + dy * dy <= weight * weight; break;                            // a felt pen that varies
      }
      if (!in) continue;
      size_t i = (size_t)py * c.W + px;
      if (c.word[i] && c.lid[i] != id && body != Bubble) continue;   // letters only overlap in Bubble
      c.word[i] = word; c.lid[i] = (int16_t)id; c.v[i] = std::clamp(vy, 0.0f, 1.0f);
    }
}

using XF = void (*)(int, float&, float&, void*);

// Draws a word at (x0, y0) with letter height H; `xf(i, dy, rot)` bends each letter. Returns its width.
template <class F>
float drawWord(Canvas& c, int body, const char* s, float x0, float y0, float H, uint8_t word, int& id, F xf) {
  const BodySpec B = spec(body);
  Noise n(0xBEEF + word * 31);
  float x = x0;
  int idx = 0;
  for (const char* ch = s; *ch; ch++, idx++) {
    const Glyph& g = glyphs().at(*ch);
    float h = (*ch == '&') ? H * 0.7f : H;
    float dyL = 0, rot = 0;
    xf(idx, dyL, rot);
    float cr = std::cos(rot), sr = std::sin(rot);
    const float inset = body == Bubble ? 5.0f : body == Serif ? 4.0f : 3.0f;
    float sw = g.w * (h - 2 * inset), sh = h - 2 * inset;
    for (const auto& st : g.strokes) {
      std::vector<Vector2> pts;   // runes: curves cut into facets
      for (size_t k = 0; k < st.size(); k++) if (body != Rune || st.size() < 6 || k % 4 == 0 || k + 1 == st.size()) pts.push_back(st[k]);
      float along = 0;
      for (size_t k = 0; k + 1 < pts.size(); k++) {
        Vector2 a = pts[k], b = pts[k + 1];
        float len = std::hypot((b.x - a.x) * sw, (b.y - a.y) * sh);
        int steps = std::max(1, (int)(len * 3));
        for (int q = 0; q <= steps; q++) {
          float t = (float)q / steps;
          float u = a.x + (b.x - a.x) * t, vv = a.y + (b.y - a.y) * t;
          float lx = inset + u * sw, ly = inset + vv * sh;
          if (body == Hand) { lx += 1.8f * n.perlin(lx * 0.15f + idx * 7, ly * 0.15f); ly += 1.8f * n.perlin(lx * 0.15f + 50, ly * 0.15f + idx * 3); }
          lx += (h - ly) * B.shear;   // italic
          float cx = inset + sw / 2, cy = h / 2, rx = lx - cx, ry = ly - cy;   // turn the letter round its centre
          float X = x + cx + rx * cr - ry * sr, Y = y0 + dyL + (H - h) + cy + rx * sr + ry * cr;
          float wgt = body == Hand ? 2.3f + 1.1f * (0.5f + 0.5f * n.perlin(along * 0.12f + idx * 3.1f, 9.0f)) : 0;
          dab(c, body, X, Y, vv, wgt, word, id);
          along += len / steps;
        }
      }
    }
    if (body == Serif && *ch != '&' && *ch != 'O' && *ch != 'C' && *ch != 'S')   // serifs at the ends of upright strokes
      for (const auto& st : g.strokes)
        for (const Vector2& e : { st.front(), st.back() }) {
          if (e.y > 0.05f && e.y < 0.95f) continue;
          float lx = inset + e.x * sw, ly = inset + e.y * sh + (e.y < 0.5f ? -1.0f : 1.0f);
          float cx = inset + sw / 2, cy = h / 2, rx = lx - cx, ry = ly - cy;
          float X = x + cx + rx * cr - ry * sr, Y = y0 + dyL + (H - h) + cy + rx * sr + ry * cr;
          for (float s2 = -3.2f; s2 <= 3.2f; s2 += 0.5f)
            for (float s3 = -0.6f; s3 <= 0.6f; s3 += 0.5f) {
              int px = (int)std::floor(X + s2), py = (int)std::floor(Y + s3);
              if (px >= 0 && py >= 0 && px < c.W && py < c.H) { size_t i = (size_t)py * c.W + px; if (!c.word[i] || c.lid[i] == id) { c.word[i] = word; c.lid[i] = (int16_t)id; c.v[i] = e.y; } }
            }
        }
    x += sw + 2 * inset + B.gap;
    id++;
  }
  return x - B.gap - x0;
}

Color hex(unsigned v, unsigned char a = 255) { return { (unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v, a }; }
Color mix(Color a, Color b, float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  return { (unsigned char)(a.r + (b.r - a.r) * t), (unsigned char)(a.g + (b.g - a.g) * t), (unsigned char)(a.b + (b.b - a.b) * t), 255 };
}
Color mul(Color a, float k) { return { (unsigned char)std::min(255.0f, a.r * k), (unsigned char)std::min(255.0f, a.g * k), (unsigned char)std::min(255.0f, a.b * k), a.a }; }
float bayer(int x, int y) {
  static const int B[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
  return (B[y & 3][x & 3] + 0.5f) / 16.0f;
}
Color ramp4(const Color* c, float v, int x, int y) { return c[std::clamp((int)((v + (bayer(x, y) - 0.5f) * 0.3f) * 4), 0, 3)]; }

} // namespace

const char* bodyName(int b) {
  static const char* N[] = { "Block", "Bubble", "Serif", "Rune", "Hand" };
  return N[b % BODIES];
}

Image build(int body, int level, std::vector<int16_t>* owner) {
  const BodySpec B = spec(body);
  const int CW = 480, CH = 240;
  Canvas c(CW, CH);
  int id = 0;
  const float H = B.H, top = 14;
  auto none = [](int, float&, float&) {};
  auto measure = [&](const char* s, float h) { Canvas t(CW, CH); int k = 0; return drawWord(t, body, s, 0, -500, h, 1, k, none); };
  switch (body) {
    case Bubble: {   // centred stack, letters overlap, & in a coin at the side
      float w1 = measure("EMBER", H), w2 = measure("COALS", H), cx = CW / 2.0f;
      drawWord(c, body, "EMBER", cx - w1 / 2, top, H, 1, id, none);
      drawWord(c, body, "COALS", cx - w2 / 2, top + H - 1, H, 2, id, none);
      drawWord(c, body, "&", cx + std::max(w1, w2) / 2 - 4, top + H * 0.62f, H, 3, id, none);
      break; }
    case Serif: {    // EMBER arched over COALS
      float w1 = measure("EMBER", H), w2 = measure("COALS", H), cx = CW / 2.0f;
      const float arch = 12;
      drawWord(c, body, "EMBER", cx - w1 / 2, top + arch, H, 1, id, [&](int i, float& dy, float& rot) {
        float u = (i + 0.5f) / 5.0f; dy = -arch * std::sin(PI_ * u); rot = -0.18f * std::cos(PI_ * u); });
      drawWord(c, body, "COALS", cx - w2 / 2, top + arch + H + 3, H, 2, id, none);
      drawWord(c, body, "&", cx + std::max(w1, w2) / 2 + 2, top + arch + H * 0.55f, H, 3, id, none);
      break; }
    case Rune: {     // italic, staggered
      float w1 = drawWord(c, body, "EMBER", 6, top, H, 1, id, none);
      drawWord(c, body, "COALS", 6 + 24, top + H + 6, H, 2, id, none);
      (void)w1; drawWord(c, body, "&", 2, top + H + 6 + H * 0.3f, H, 3, id, none);
      break; }
    case Hand: {     // as sketched: EMBER, COALS bigger below and further left, a small & at the right
      Rng rr(77);
      std::vector<float> wob(6); for (auto& w : wob) w = rr.range(-1, 1);
      float w1 = drawWord(c, body, "EMBER", 24, top, H, 1, id, [&](int i, float& dy, float& rot) { dy = wob[i] * 2.5f; rot = wob[(i + 2) % 6] * 0.07f; });
      drawWord(c, body, "COALS", 6, top + H + 5, H * 1.12f, 2, id, [&](int i, float& dy, float& rot) { dy = wob[(i + 1) % 6] * 2.5f; rot = wob[(i + 4) % 6] * 0.08f; });
      drawWord(c, body, "&", 24 + w1 + 2, top + H * 0.55f, H, 3, id, none);
      break; }
    default: {       // Block: the sketch's layout, straight
      float w1 = drawWord(c, body, "EMBER", 22, top, H, 1, id, none);
      drawWord(c, body, "COALS", 6, top + H + 6, H, 2, id, none);
      drawWord(c, body, "&", 22 + w1 + 3, top + H * 0.62f, H, 3, id, none);
      break; }
  }
  const int W = c.W, Hh = c.H;
  auto M = [&](int x, int y) { return x >= 0 && y >= 0 && x < W && y < Hh ? c.word[(size_t)y * W + x] : (uint8_t)0; };
  auto L = [&](int x, int y) { return x >= 0 && y >= 0 && x < W && y < Hh ? c.lid[(size_t)y * W + x] : (int16_t)-1; };
  auto edge = [&](int x, int y) {   // distance to the outside or to another letter (1..4)
    int me = L(x, y);
    for (int d = 1; d <= 4; d++)
      for (int a = -d; a <= d; a++) for (int b = -d; b <= d; b++) if (!M(x + b, y + a) || L(x + b, y + a) != me) return d;
    return 5;
  };

  // ---- one theme for comparing bodies: ember over coal
  const Color FA[4] = { hex(0xd9542c), hex(0xff9440), hex(0xffd06a), hex(0xfff2c4) };
  const Color FB[4] = { hex(0x262026), hex(0x332c34), hex(0x423a44), hex(0x564c58) };
  const Color AMP = hex(0xffd890), TOPA = hex(0xb0582c), SIDEA = hex(0x6e2e22), TOPB = hex(0x3a3238), SIDEB = hex(0x1e191e);
  const Color OUTL = hex(0x1a0e0c), CRACK = hex(0xff7a30), CRACKHOT = hex(0xffd070);
  Noise n(0xC0A1 + body * 7);
  Rng rng(0x10605 + body * 13 + level);
  std::vector<Color> img((size_t)W * Hh, BLANK);
  std::vector<int16_t> own((size_t)W * Hh, -1);   // which letter each pixel belongs to (for the intro)
  auto at = [&](int x, int y) -> Color& { return img[(size_t)y * W + x]; };

  // ---- extrusion, back to front: lit tops, shaded sides, darker with depth
  // One-point perspective: every letter's depth runs back toward a vanishing point at the centre
  // of the logo, so letters left of it extrude right, letters above it extrude down, and so on.
  Vector2 vp{ 0, 0 };
  {
    float sx = 0, sy = 0; int cnt = 0, bx0 = W, bx1 = 0, by0 = Hh, by1 = 0;
    for (int y = 0; y < Hh; y++) for (int x = 0; x < W; x++) if (M(x, y)) { bx0 = std::min(bx0, x); bx1 = std::max(bx1, x); by0 = std::min(by0, y); by1 = std::max(by1, y); cnt++; }
    (void)sx; (void)sy;
    vp = { (bx0 + bx1) / 2.0f, (by0 + by1) / 2.0f };
    if (!cnt) vp = { W / 2.0f, Hh / 2.0f };
  }
  const int D = B.depth * 2;                 // finer steps: no gaps between depth slices
  const float reach = 0.13f;                 // how far toward the vanishing point the back face sits
  for (int i = D; i >= 1; i--) {
    float f = reach * i / D;
    float k = 1.0f - (i - 1) / (float)D * 0.5f;
    for (int y = 0; y < Hh; y++)
      for (int x = 0; x < W; x++) {
        int w = M(x, y);
        if (!w) continue;
        int X = (int)std::lround(x + (vp.x - x) * f), Y = (int)std::lround(y + (vp.y - y) * f);
        if (X < 0 || Y < 0 || X >= W || Y >= Hh) continue;
        // which face this edge is: tops catch the light, undersides fall dark, sides between
        bool upE = !M(x, y - 1), downE = !M(x, y + 1), sideE = !M(x - 1, y) || !M(x + 1, y);
        Color col = w == 2 ? TOPB : w == 3 ? hex(0xc89858) : TOPA;
        if (downE) col = w == 2 ? SIDEB : w == 3 ? hex(0x7a5428) : SIDEA;
        else if (!upE) col = mul(col, sideE ? 0.8f : 0.72f);
        at(X, Y) = mul(col, k);
        own[(size_t)Y * W + X] = L(x, y);
      }
  }
  // ---- front faces
  for (int y = 0; y < Hh; y++)
    for (int x = 0; x < W; x++) {
      int w = M(x, y);
      if (!w) continue;
      float v = c.v[(size_t)y * W + x];
      int e = edge(x, y);
      Color col;
      float puff = body == Bubble ? (std::min(e, 4) - 1) / 3.0f * 0.35f : 0;   // bubble letters swell toward their middles
      if (w == 3) col = mix(AMP, mul(AMP, 0.75f), v);
      else if (w == 1) col = ramp4(FA, 1 - v + puff + 0.08f * n.perlin(x * 0.5f, y * 0.5f), x, y);
      else {
        float t = 0.5f + 0.45f * std::round(n.perlin(x * 0.22f, y * 0.22f) * 3) / 3 - v * 0.2f + puff;
        col = ramp4(FB, t, x, y);
        float cr = std::abs(n.perlin(x * 0.16f + 40, y * 0.2f));
        if (cr < 0.035f && e >= 2) col = cr < 0.014f ? CRACKHOT : CRACK;
      }
      if (e == 1) {   // bevel; a seam where letters touch
        int me = L(x, y);
        bool seam = (M(x - 1, y) && L(x - 1, y) != me) || (M(x, y - 1) && L(x, y - 1) != me) || (M(x + 1, y) && L(x + 1, y) != me) || (M(x, y + 1) && L(x, y + 1) != me);
        if (seam) col = mul(col, 0.55f);
        else if (!M(x, y - 1) || !M(x - 1, y)) col = mix(col, WHITE, 0.28f);
        else if (!M(x, y + 1) || !M(x + 1, y)) col = mul(col, 0.72f);
      }
      at(x, y) = col;
      own[(size_t)y * W + x] = L(x, y);
    }
  // ---- level dressing
  std::vector<uint8_t> deco((size_t)W * Hh, 0);   // dressing pixels: no outline round them, so grass stays fine
  int16_t curL = -1;   // the letter the dressing grows on
  auto putD = [&](int x, int y, Color col) { if (x >= 0 && y >= 0 && x < W && y < Hh) { at(x, y) = col; own[(size_t)y * W + x] = curL; if (!M(x, y)) deco[(size_t)y * W + x] = 1; } };
  if (level == 1) {   // Hearthmeadow: a moss cap with drips, leaning grass clumps, daisies and meadow flowers
    const Color MOSS[3] = { hex(0x3f7430), hex(0x5c9640), hex(0x86bc58) };
    const Color GR[4] = { hex(0x3f7a2e), hex(0x5f9c40), hex(0x86bc58), hex(0xb2d878) };
    for (int y = 1; y < Hh; y++)
      for (int x = 0; x < W; x++) {
        if (!M(x, y) || M(x, y - 1)) continue;
        curL = L(x, y);
        const bool amp = M(x, y) == 3;
        float cap = n.perlin(x * 0.11f, y * 0.07f + 7);
        if (amp && cap < 0.25f) continue;                           // the & keeps most of its gold
        if (cap > -0.3f) {                                          // moss cap, 1-3 px thick
          int th = 1 + (cap > 0.1f) + (cap > 0.35f);
          for (int k = 0; k < th && M(x, y + k); k++) at(x, y + k) = MOSS[k == 0 ? 2 : (k == 1 ? 1 : 0)];
          if (cap > 0.45f && rng.chance(0.18f) && (!M(x - 1, y + 3) || !M(x + 1, y + 3)))   // a drip down the side
            for (int k = th; k < th + rng.rangei(2, 4) && M(x, y + k); k++) at(x, y + k) = MOSS[k % 2];
        }
        float clump = n.perlin(x * 0.2f + 30, y * 0.2f);
        if (clump < -0.05f || !rng.chance(0.62f)) continue;
        int h = 2 + (int)((clump + 0.05f) * 6) + rng.rangei(0, 1);  // taller in the middle of a clump
        int lean = rng.rangei(-1, 1);
        int tx = x, ty = y;
        for (int k = 1; k <= h; k++) {
          tx = x + (k > h / 2 ? lean : 0); ty = y - k;
          putD(tx, ty, GR[std::min(3, k * 4 / (h + 1))]);
        }
        if (h >= 4 && rng.chance(0.09f)) {                          // a daisy
          putD(tx, ty - 1, hex(0xf6f0dc)); putD(tx - 1, ty, hex(0xf6f0dc)); putD(tx + 1, ty, hex(0xf6f0dc)); putD(tx, ty, hex(0xf2c94a));
        } else if (h >= 3 && rng.chance(0.07f)) {
          static const unsigned FL[] = { 0xf2d35a, 0xe89ab0, 0xc9b8f0, 0xf6f0dc };
          putD(tx, ty - 1, hex(FL[rng.rangei(0, 3)]));
        }
      }
  }
  // ---- outline, drop shadow, then crop to the drawing
  std::vector<Color> out = img;
  std::vector<int16_t> outOwn = own;
  for (int y = 0; y < Hh; y++)
    for (int x = 0; x < W; x++) {
      if (img[(size_t)y * W + x].a) continue;
      bool nb = false;
      int16_t nbOwn = -1;
      for (int a = -1; a <= 1 && !nb; a++) for (int b = -1; b <= 1 && !nb; b++) {
        int X = x + b, Y = y + a;
        if ((a == 0 || b == 0) && X >= 0 && Y >= 0 && X < W && Y < Hh && img[(size_t)Y * W + X].a && !deco[(size_t)Y * W + X]) { nb = true; nbOwn = own[(size_t)Y * W + X]; }
      }
      if (nb) { out[(size_t)y * W + x] = OUTL; outOwn[(size_t)y * W + x] = nbOwn; }
      else if (x >= 2 && y >= 2 && img[(size_t)(y - 2) * W + x - 1].a) { out[(size_t)y * W + x] = { 8, 6, 10, 110 }; outOwn[(size_t)y * W + x] = own[(size_t)(y - 2) * W + x - 1]; }
    }
  int x0 = W, y0 = Hh, x1 = 0, y1 = 0;
  for (int y = 0; y < Hh; y++) for (int x = 0; x < W; x++) if (out[(size_t)y * W + x].a) { x0 = std::min(x0, x); y0 = std::min(y0, y); x1 = std::max(x1, x); y1 = std::max(y1, y); }
  if (x1 < x0) { x0 = y0 = 0; x1 = y1 = 1; }
  x0 = std::max(0, x0 - 2); y0 = std::max(0, y0 - 2); x1 = std::min(W - 1, x1 + 2); y1 = std::min(Hh - 1, y1 + 2);
  Image res = GenImageColor(x1 - x0 + 1, y1 - y0 + 1, BLANK);
  for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) ((Color*)res.data)[(size_t)(y - y0) * res.width + (x - x0)] = out[(size_t)y * W + x];
  if (owner) {
    owner->assign((size_t)res.width * res.height, -1);
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) (*owner)[(size_t)(y - y0) * res.width + (x - x0)] = outOwn[(size_t)y * W + x];
  }
  return res;
}

} // namespace ew::logo
