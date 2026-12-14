// The SAHAH intro as a sprite sheet, animated from the studio mark itself (intro_logo.inc: the
// logo as 140 x 140 pixel layers: flames, shell, lettering). 90 frames at 12 fps:
//   0-5    a spark at the foot of the fire
//   6-26   the fire kindles: it spreads up through the mark's flame shape behind a hot front
//   18-40  the shell rises out of the fire, revealed top-down, white-hot, cooling to iron
//   41-45  a flash: the shell blazes, a ring of light and a burst of embers
//   46-58  the lettering kindles, letter by letter
//   64-70  a glint crosses the shell
// The flames keep waving the whole time (rows sway, tongues lick upward): clean pixel edges, no
// noise.
#include "game/ui/intro.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <vector>

namespace ew::introart {

namespace {
#include "game/ui/intro_logo.inc"

constexpr int N = FRAME;
constexpr float TAU = 6.2831853f;

Color C(uint32_t hex, unsigned char a = 255) { return { (unsigned char)(hex >> 16), (unsigned char)(hex >> 8), (unsigned char)hex, a }; }
const Color P_RED = C(0xff3d00), P_ORANGE = C(0xff7a10), P_AMBER = C(0xffb030), P_GOLD = C(0xffe08a), P_WHITE = C(0xfff4d6);
const Color P_DEEP = C(0xc42800), P_EMBER = C(0xd42a00), P_OUTLINE = C(0x1c1618), P_HOTLINE = C(0x4a1c0e);
const Color P_CREAM = C(0xf2e6cc), P_CREAM_WARM = C(0xe8b070), P_SHINE = C(0xf6f6fa);
const Color COOL[] = { P_WHITE, P_GOLD, P_AMBER, P_ORANGE, P_RED, C(0x8c1a04) };   // a pixel cooling from white-hot

Color shellColour(char c) {
  switch (c) {
    case 'k': return P_OUTLINE;
    case '1': return C(0x3e3c42);
    case '2': return C(0x6e6c72);
    case '3': return C(0xa2a0a6);
    default: return C(0xe6e6ea);
  }
}
float ease(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3 - 2 * x); }
float easeOut(float x) { x = std::clamp(x, 0.0f, 1.0f); return 1 - (1 - x) * (1 - x) * (1 - x); }
float hash(int x, int y, int k = 0) { uint32_t h = (uint32_t)(x * 73856093) ^ (uint32_t)(y * 19349663) ^ (uint32_t)(k * 83492791); h ^= h >> 13; h *= 0x5bd1e995; h ^= h >> 15; return (h & 0xFFFF) / 65536.0f; }

struct Canvas {
  std::vector<Color> px = std::vector<Color>(N * N, Color{ 0, 0, 0, 0 });
  void set(int x, int y, Color c) { if (x >= 0 && y >= 0 && x < N && y < N) px[y * N + x] = c; }
};

char fireAt(int x, int y) { return x < 0 || y < 0 || x >= N || y >= N ? '.' : LOGO_FIRE[y][x]; }

// What the mark knows about itself, worked out once.
struct Mark {
  int shTop = N, shBot = 0, shL = N, shR = 0;        // the shell's box
  int fTop = N, fBot = 0;                            // the fire's rows
  int txTop = N, txBot = 0;                          // the lettering's rows
  std::vector<int> l0, l1;                           // each letter's columns
  std::vector<int> depth;                            // each fire pixel's distance in from the fire's edge
  std::vector<char> shell;                           // the shell, turned the right way up (drawn upside down)
  float baseX = 70, baseY = 100;                     // where the fire starts
};

Mark study() {
  Mark m;
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      if (LOGO_SHELL[y][x] != '.') { m.shTop = std::min(m.shTop, y); m.shBot = std::max(m.shBot, y); m.shL = std::min(m.shL, x); m.shR = std::max(m.shR, x); }
      if (LOGO_FIRE[y][x] != '.') { m.fTop = std::min(m.fTop, y); m.fBot = std::max(m.fBot, y); }
      if (LOGO_TEXT[y][x] != '.') { m.txTop = std::min(m.txTop, y); m.txBot = std::max(m.txBot, y); }
    }
  m.baseX = (m.shL + m.shR) * 0.5f; m.baseY = (float)m.fBot - 6;
  // the shell was drawn upside down: turn it half a turn about the middle of its box
  m.shell.assign(N * N, '.');
  for (int y = m.shTop; y <= m.shBot; y++)
    for (int x = m.shL; x <= m.shR; x++) m.shell[y * N + x] = LOGO_SHELL[m.shTop + m.shBot - y][m.shL + m.shR - x];
  int run = -1;
  for (int x = 0; x <= N; x++) {
    bool any = false;
    if (x < N) for (int y = 0; y < N; y++) if (LOGO_TEXT[y][x] != '.') { any = true; break; }
    if (any && run < 0) run = x;
    if (!any && run >= 0) { m.l0.push_back(run); m.l1.push_back(x - 1); run = -1; }
  }
  // distance in from the fire's edge (breadth-first from every edge pixel)
  m.depth.assign(N * N, -1);
  std::deque<int> q;
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      if (fireAt(x, y) == '.') continue;
      if (fireAt(x - 1, y) == '.' || fireAt(x + 1, y) == '.' || fireAt(x, y - 1) == '.' || fireAt(x, y + 1) == '.') { m.depth[y * N + x] = 0; q.push_back(y * N + x); }
    }
  while (!q.empty()) {
    int i = q.front(); q.pop_front();
    int x = i % N, y = i / N;
    const int nb[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    for (auto& d : nb) {
      int nx = x + d[0], ny = y + d[1];
      if (fireAt(nx, ny) == '.' || m.depth[ny * N + nx] >= 0) continue;
      m.depth[ny * N + nx] = m.depth[i] + 1; q.push_back(ny * N + nx);
    }
  }
  return m;
}

// ---------------------------------------------------------------- the fire
// The mark's flames, alive: each row sways sideways (more toward the tips) and the tongues lick
// upward; the shape is always the logo's, so the edges stay clean pixel art.
void drawFire(Canvas& cv, const Mark& m, int f, float kindle, float heat, bool flash) {
  const float R = kindle * 125;   // the kindling front, from the fire's foot
  for (int y = 0; y < N; y++) {
    const float up = std::clamp((m.fBot - y) / (float)std::max(1, m.fBot - m.fTop), 0.0f, 1.0f);   // 0 at the foot, 1 at the tips
    const int sway = (int)std::lround((0.6f + 2.2f * up * up) * std::sin(f * TAU / 9 + y * 0.21f));
    for (int x = 0; x < N; x++) {
      const int lick = (int)std::lround(2.4f * up * up * (0.5f + 0.5f * std::sin(f * TAU / 7 + x * 0.33f)));
      const int sx = x - sway, sy = y + lick;
      const char c = fireAt(sx, sy);
      if (c == '.') continue;
      // the front is a wavy line (flame-shaped), never a speckled edge
      const float ax = sx - m.baseX, ay = sy - m.baseY;
      const float d = std::sqrt(ax * ax + ay * ay * 0.7f) + 4.0f * std::sin(std::atan2(ay, ax) * 7 + f * 0.9f);
      if (d > R) continue;
      Color col = c == 'r' ? P_RED : P_ORANGE;
      const int depth = m.depth[std::clamp(sy, 0, N - 1) * N + std::clamp(sx, 0, N - 1)];
      // heat: the fire's heart burns amber and gold while it kindles, then settles to the mark's colours
      if (depth >= 2 && heat > 0) {   // hot: each tone one step brighter, so the tongues still read
        const float h = heat * depth / 8.0f;
        if (c == 'o') col = h > 1.3f ? P_GOLD : h > 0.35f ? P_AMBER : P_ORANGE;
        else if (h > 0.5f) col = P_ORANGE;
      }
      if (R - d < 3 && kindle < 1) col = R - d < 1.5f ? P_WHITE : P_GOLD;   // the kindling front
      if (depth == 0 && c == 'r' && !flash) col = P_DEEP;                // a deeper rim against the dark
      if (flash) col = depth > 2 ? P_GOLD : P_AMBER;
      cv.set(x, y, col);
    }
  }
}

// ---------------------------------------------------------------- embers (simulated once)
struct Ember { float x, y, vx, vy, life, max; };
std::vector<std::vector<Ember>> simulateEmbers(const Mark& m) {
  std::vector<std::vector<Ember>> out(FRAMES);
  std::vector<Ember> live;
  int k = 0;
  auto spawn = [&](float x, float y, float sp) {
    float a = hash(k, 1) * TAU, life = 0.5f + hash(k, 2) * 1.0f; k++;
    live.push_back({ x, y, std::cos(a) * sp * 0.5f, -std::fabs(std::sin(a)) * sp - 8, life, life });
  };
  const float dt = 1.0f / FPS, cx = (m.shL + m.shR) * 0.5f, cy = (m.shTop + m.shBot) * 0.5f;
  for (int f = 0; f < FRAMES; f++) {
    if (f > 12) for (int n = 0; n < 3; n++) {   // off the tongue tips
      int x = (int)(20 + hash(f, n, 7) * 100), y = (int)(m.fTop + hash(f, n, 8) * 40);
      if (fireAt(x, y) != '.') spawn((float)x, (float)y, 12 + hash(f, n, 9) * 16);
    }
    if (f == 41) for (int n = 0; n < 60; n++) spawn(cx, cy, 25 + hash(n, 3) * 50);
    for (size_t i = 0; i < m.l0.size(); i++)
      if (f == 46 + (int)i * 3) for (int n = 0; n < 9; n++) spawn((m.l0[i] + m.l1[i]) * 0.5f, (float)m.txBot, 12 + hash(n, (int)i, 4) * 18);
    for (auto& e : live) { e.life -= dt; e.vx += std::sin(e.y * 0.3f + f) * 6 * dt; e.vy -= 4 * dt; e.x += e.vx * dt; e.y += e.vy * dt; }
    live.erase(std::remove_if(live.begin(), live.end(), [](const Ember& e) { return e.life <= 0 || e.y < -2; }), live.end());
    out[f] = live;
  }
  return out;
}
} // namespace

Image buildSheet() {
  const int rows = (FRAMES + COLS - 1) / COLS;
  Image sheet = GenImageColor(COLS * N, rows * N, BLANK);
  Color* dst = (Color*)sheet.data;
  const Mark m = study();
  const auto embers = simulateEmbers(m);
  std::vector<float> born(N * N, -1);   // the frame each shell pixel came out of the fire
  for (int f = 0; f < FRAMES; f++) {
    Canvas cv;
    const float ff = (float)f;
    // 1. the spark
    if (f < 8) {
      const int sx = (int)m.baseX, sy = (int)m.baseY;
      if (f % 2 == 0 || f > 3) cv.set(sx, sy, f > 3 ? P_AMBER : P_GOLD);
      if (f > 4) { cv.set(sx, sy - 1, P_GOLD); cv.set(sx - 1, sy, P_RED); cv.set(sx + 1, sy, P_RED); cv.set(sx, sy - 2, f % 2 ? P_ORANGE : P_RED); }
    }
    // 2. the fire
    const float kindle = ease((ff - 6) / 24), heat = 1.2f * (1 - ease((ff - 28) / 14));
    if (f >= 6) drawFire(cv, m, f, kindle, heat, f == 41);
    // 3. the shell rising out of it
    const int dy = (int)std::lround(18 * (1 - easeOut((ff - 18) / 22)));
    const float glint = (ff - 64) / 6 * ((m.shR - m.shL) + (m.shBot - m.shTop) + 8);
    for (int y = m.shTop; y <= m.shBot; y++)
      for (int x = m.shL; x <= m.shR; x++) {
        const char c = m.shell[y * N + x];
        if (c == '.') continue;
        float& b = born[y * N + x];
        const float tr = 18 + 19.0f * (y - m.shTop) / std::max(1, m.shBot - m.shTop) + hash(x, y) * 1.5f;
        if (b < 0) { if (ff < tr) continue; b = std::floor(tr); }
        const int age = (int)(ff - b);
        Color col = shellColour(c);
        if (age < 6) col = COOL[age];
        else if (c == 'k' && age < 14) col = P_HOTLINE;   // the lines still hold the heat
        if (f == 41) col = P_WHITE;
        const float g = (x - m.shL) + (y - m.shTop);
        if (f >= 64 && f <= 70 && c != 'k' && g < glint && g > glint - 4) col = P_SHINE;
        cv.set(x, y + dy, col);
      }
    // 4. the flash: a ring of light
    if (f >= 41 && f <= 45) {
      const float r = (ff - 40.5f) * 15, cx = (m.shL + m.shR) * 0.5f, cy = (m.shTop + m.shBot) * 0.5f;
      for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
          float d = std::sqrt((x + 0.5f - cx) * (x + 0.5f - cx) + (y + 0.5f - cy) * (y + 0.5f - cy));
          if (std::fabs(d - r) < 0.7f) cv.set(x, y, f < 44 ? P_WHITE : P_GOLD);
        }
    }
    // 5. the lettering, kindled letter by letter from the bottom up
    for (size_t i = 0; i < m.l0.size(); i++) {
      const float tl = 46.0f + i * 3;
      if (ff < tl) continue;
      const float age = ff - tl, wipe = std::min(1.0f, (age + 1) / 2);
      for (int y = m.txTop; y <= m.txBot; y++) {
        const float rel = (y - m.txTop) / (float)std::max(1, m.txBot - m.txTop);
        if (1 - rel > wipe) continue;
        for (int x = m.l0[i]; x <= m.l1[i]; x++) {
          if (LOGO_TEXT[y][x] == '.') continue;
          cv.set(x, y, age < 1 ? P_WHITE : age < 2 ? P_GOLD : age < 3 ? P_AMBER : rel > 0.7f ? P_CREAM_WARM : P_CREAM);
        }
      }
    }
    // 6. embers
    for (auto& e : embers[f]) {
      const float k = e.life / e.max;
      cv.set((int)e.x, (int)e.y, k > 0.6f ? P_GOLD : k > 0.3f ? P_ORANGE : P_EMBER);
    }
    const int ox = (f % COLS) * N, oy = (f / COLS) * N;
    for (int y = 0; y < N; y++)
      for (int x = 0; x < N; x++) dst[(oy + y) * sheet.width + ox + x] = cv.px[y * N + x];
  }
  return sheet;
}

} // namespace ew::introart
