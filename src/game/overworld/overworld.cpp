#include "game/overworld/overworld.h"
#include "game/ui/theme.h"
#include "game/ui/font.h"
#include "game/ui/pixui.h"
#include "engine/core/noise.h"
#include "engine/core/rng.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "engine/core/jobs.h"

namespace ew { const char* levelName(int n); }   // campaign.cpp (its header clashes with the map's own names)

namespace ew {

namespace {

constexpr float K = 44.0f / 64.0f;   // the ground ellipse rule: a circle on the ground is K times as tall as wide

float bayer(int x, int y) {
  static const int B[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
  return (B[y & 3][x & 3] + 0.5f) / 16.0f;
}
Color hex(unsigned v) { return { (unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v, 255 }; }
Color mixc(Color a, Color b, float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  return { (unsigned char)(a.r + (b.r - a.r) * t), (unsigned char)(a.g + (b.g - a.g) * t), (unsigned char)(a.b + (b.b - a.b) * t), 255 };
}
Color mulc(Color a, float k) { return { (unsigned char)std::min(255.0f, a.r * k), (unsigned char)std::min(255.0f, a.g * k), (unsigned char)std::min(255.0f, a.b * k), 255 }; }

struct Canvas {
  int w, h; std::vector<Color> px;
  Canvas(int w, int h) : w(w), h(h), px((size_t)w * h, BLACK) {}
  bool in(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h; }
  Color& at(int x, int y) { return px[(size_t)y * w + x]; }
  void put(int x, int y, Color c) { if (in(x, y)) at(x, y) = c; }
  void shade(int x, int y, float k) { if (in(x, y)) at(x, y) = mulc(at(x, y), k); }
};

// Four tones per region, dark to light.
struct Tones { Color c[4]; };
const Tones MEADOW = { { hex(0x557f3e), hex(0x6c9a4b), hex(0x86b45c), hex(0xa4cb74) } };
const Tones GOLDEN = { { hex(0x8a8240), hex(0xa79e4c), hex(0xc2b65e), hex(0xd9cd7c) } };
const Tones FOREST = { { hex(0x2c4a2e), hex(0x3a5d37), hex(0x4b7342), hex(0x608a50) } };
const Tones DOWNS = { { hex(0x5f8068), hex(0x749879), hex(0x8cb28c), hex(0xa7c8a0) } };
const Tones FEN = { { hex(0x4a5560), hex(0x5c6872), hex(0x707d84), hex(0x88959a) } };
// The dark world's realms mirror the light ones. These are their colours before night falls on
// them: the dusk grade (night()) is laid over the whole map by how far east it is.
const Tones ASHEN = { { hex(0x5a5c54), hex(0x6a6c62), hex(0x7c7d72), hex(0x908f84) } };
const Tones HOLLOW = { { hex(0x7a7050), hex(0x8a805c), hex(0x9c9068), hex(0xaea078) } };
const Tones INK = { { hex(0x3c3654), hex(0x484062), hex(0x554c70), hex(0x645a80) } };
const Tones DROWNED = { { hex(0x40565c), hex(0x4c646a), hex(0x5a7378), hex(0x6a8488) } };
const Tones THRONE = { { hex(0x5a3640), hex(0x68424c), hex(0x784e58), hex(0x885c64) } };
const Tones* REGION_TONES[] = { &MEADOW, &GOLDEN, &FOREST, &DOWNS, &FEN, &ASHEN, &HOLLOW, &INK, &DROWNED, &THRONE };

// Night over the dark world: colours lose half their saturation, dim, and cool toward violet.
Color night(Color c, float k) {
  if (k <= 0) return c;
  float L = c.r * 0.3f + c.g * 0.59f + c.b * 0.11f;
  float r = (c.r + (L - c.r) * 0.3f) * 0.64f + 4, g = (c.g + (L - c.g) * 0.3f) * 0.62f + 2, b = (c.b + (L - c.b) * 0.3f) * 0.76f + 10;
  return { (unsigned char)(c.r + (r - c.r) * k), (unsigned char)(c.g + (g - c.g) * k), (unsigned char)(c.b + (b - c.b) * k), 255 };
}

void deadTree(Canvas& c, float cx, float cy, float r, uint32_t h) {
  const Color BARK = hex(0x4a3e44), LIT = hex(0x6e6068);
  float sx = cx + r * 0.5f, sy = cy + 1, srx = r * 0.8f, sry = srx * K;   // a thin shadow
  for (int y = (int)(sy - sry); y <= (int)(sy + sry); y++)
    for (int x = (int)(sx - srx); x <= (int)(sx + srx); x++) {
      float u = (x + 0.5f - sx) / srx, v = (y + 0.5f - sy) / sry;
      if (u * u + v * v <= 1) c.shade(x, y, 0.75f);
    }
  int top = (int)(cy - r * 2.2f);
  for (int y = top; y <= (int)cy; y++) { c.put((int)cx, y, BARK); if (y > cy - r) c.put((int)cx - 1, y, LIT); }
  for (int b = 0; b < 3; b++) {   // bare branches, rising out and up
    int dir = ((h >> b) & 1) ? 1 : -1, by = top + (int)(r * (0.4f + 0.5f * b)), len = (int)(r * (0.9f - 0.2f * b)) + 1;
    for (int k = 1; k <= len; k++) c.put((int)cx + dir * k, by - k / 2 - (k == len ? 1 : 0), BARK);
  }
}

struct PaintItem { float y; int kind; float x, r; int region; };   // painted back to front
enum { P_TREE, P_PINE, P_BUSH, P_ROCK, P_POND, P_TUFT, P_FLOWER, P_DEAD, P_MOTE };   // first five match Overworld::FeatureKind

void tree(Canvas& c, float cx, float cy, float r, const Tones& t, const Noise& n, bool pine) {
  // shadow: a ground ellipse (the ellipse rule), cast down-right
  float sx = cx + r * 0.6f, sy = cy + 1, srx = r * 1.15f, sry = srx * K;
  for (int y = (int)(sy - sry); y <= (int)(sy + sry); y++)
    for (int x = (int)(sx - srx); x <= (int)(sx + srx); x++) {
      float u = (x + 0.5f - sx) / srx, v = (y + 0.5f - sy) / sry;
      if (u * u + v * v <= 1) c.shade(x, y, 0.62f);
    }
  for (int y = (int)(cy - r * 0.7f); y <= (int)cy; y++) c.put((int)cx, y, hex(0x4a3424));   // trunk
  if (pine) {
    float h = r * 2.6f, top = cy - r * 0.4f - h;
    for (int y = (int)top; y <= (int)(cy - r * 0.3f); y++) {
      float d = (y - top) / h, tier = std::fmod(d * 3, 1.0f);
      float hw = r * (0.25f + 0.75f * d) * (0.55f + 0.45f * tier);
      for (int x = (int)(cx - hw); x <= (int)(cx + hw); x++) {
        float l = 0.55f - (x + 0.5f - cx) / std::max(1.0f, hw) * 0.45f - tier * 0.2f + bayer(x, y) * 0.3f;
        c.put(x, y, t.c[std::clamp((int)(l * 3.2f), 0, 3)]);
      }
    }
    return;
  }
  float ccx = cx, ccy = cy - r * 0.95f;
  for (int y = (int)(ccy - r - 1); y <= (int)(ccy + r + 1); y++)
    for (int x = (int)(ccx - r - 1); x <= (int)(ccx + r + 1); x++) {
      float dx = x + 0.5f - ccx, dy = y + 0.5f - ccy, d = std::sqrt(dx * dx + dy * dy), a = std::atan2(dy, dx);
      float rr = r * (0.86f + 0.14f * n.perlin(std::cos(a) * 1.7f + cx * 0.37f, std::sin(a) * 1.7f + cy * 0.21f));
      if (d > rr) continue;
      float nx = dx / r, ny = dy / r;
      float l = 0.5f + 0.55f * (-nx * 0.55f - ny * 0.75f) + 0.25f * n.perlin(x * 0.45f, y * 0.45f) + (bayer(x, y) - 0.5f) * 0.3f;
      c.put(x, y, t.c[std::clamp((int)(l * 3.6f), 0, 3)]);
    }
}

void rock(Canvas& c, float cx, float cy, float r, bool dark = false) {
  float ry = r * 0.72f;
  for (int y = (int)(cy - ry + 1); y <= (int)(cy + ry * 0.5f + 1); y++)
    for (int x = (int)(cx - r * 1.2f); x <= (int)(cx + r * 1.4f); x++) {
      float u = (x + 0.5f - cx - r * 0.3f) / (r * 1.1f), v = (y + 0.5f - cy) / (r * 1.1f * K);
      if (u * u + v * v <= 1) c.shade(x, y, 0.7f);
    }
  for (int y = (int)(cy - ry * 2); y <= (int)cy; y++)
    for (int x = (int)(cx - r); x <= (int)(cx + r); x++) {
      float u = (x + 0.5f - cx) / r, v = (y + 0.5f - (cy - ry)) / ry;
      if (u * u + v * v > 1) continue;
      float l = 0.55f - u * 0.3f - v * 0.45f + (bayer(x, y) - 0.5f) * 0.25f;
      static const Color R[4] = { hex(0x5b5a5e), hex(0x7a787a), hex(0x9c9893), hex(0xc0bab0) };
      static const Color OB[4] = { hex(0x3a3442), hex(0x4e4658), hex(0x645c70), hex(0x80788c) };   // obsidian
      c.put(x, y, (dark ? OB : R)[std::clamp((int)(l * 3.4f), 0, 3)]);
    }
}

void pond(Canvas& c, float cx, float cy, float rx, float ry, bool dark = false) {
  for (int y = (int)(cy - ry - 2); y <= (int)(cy + ry + 2); y++)
    for (int x = (int)(cx - rx - 2); x <= (int)(cx + rx + 2); x++) {
      float u = (x + 0.5f - cx) / rx, v = (y + 0.5f - cy) / ry, d = std::sqrt(u * u + v * v);
      if (d <= 1) {
        float depth = 1 - d;
        Color w = dark ? mixc(hex(0x3e5068), hex(0x1e2838), depth * 1.4f + (bayer(x, y) - 0.5f) * 0.3f)   // still black water
                       : mixc(hex(0x5f9ab0), hex(0x2f5f7a), depth * 1.4f + (bayer(x, y) - 0.5f) * 0.3f);
        if (v < -0.2f && std::abs(std::fmod(std::abs(u * 5 + v * 2), 2.0f) - 1) < 0.18f && d > 0.4f && d < 0.8f) w = dark ? hex(0x9a9cc4) : hex(0xb8dce4);
        c.put(x, y, w);
      } else if (d <= 1 + 1.6f / rx) c.put(x, y, dark ? mixc(hex(0x6a6458), hex(0x56524a), bayer(x, y)) : mixc(hex(0xb7a77c), hex(0x8e8a5e), bayer(x, y)));   // sandy rim
    }
}

} // namespace

void Overworld::unload() { if (tex.id) UnloadTexture(tex); tex = {}; built = false; }

void Overworld::initRegions() {
  regs = {
    { "Hearthmeadow", "Farmland plains, where the last Heartflame is kindled.", 0, 330, false, 0 },
    { "Goldensweep", "Tall gold grass under a wide sky. Nowhere to hide.", 330, 640, false, 1 },
    { "Elderhollow", "Old forest. The Gloam waits between the trees.", 640, 960, false, 2 },
    { "Stillmere Downs", "Cool hills, standing stones and still ponds.", 960, 1250, false, 3 },
    { "Sunfall Heights", "Where the Sunforge fell. The light thins here.", 1250, 1500, false, 4 },
    // Act II: under each realm lies its mirror, held by the Gloam.
    { "Ashen Meadow", "Hearthmeadow's mirror. Grey fields where nothing was ever kindled.", 1500, 1800, false, 0, true },
    { "Hollow Sweep", "Dry bone-gold grass, and a wind with no sky above it.", 1800, 2100, false, 1, true },
    { "Inkhollow", "A forest of ink. The trees lean in to listen.", 2100, 2400, false, 2, true },
    { "Drowned Downs", "Black water in every hollow. The reflections look back.", 2400, 2700, false, 3, true },
    { "Unlit Throne", "Where Aldric waits, and the Gloam is oldest.", 2700, (float)MAP_W, false, 4, true },
  };
}

float Overworld::darknessAt(float x) {
  float t = std::clamp((x - 1300) / 320.0f, 0.0f, 1.0f);   // dusk falls across Sunfall Heights
  return t * t * (3 - 2 * t);
}

float Overworld::viewDarkness() const {
  return darknessAt(scrollX + GetScreenWidth() / std::max(1.0f, scale) * 0.5f);
}

void Overworld::build(uint64_t sd) {
  unload();
  initRegions();
  if (!load(file)) generate(sd);
  paint();
}

// Catmull-Rom through the road's control points.
std::vector<Vector2> Overworld::curve() const {
  std::vector<Vector2> out;
  for (size_t i = 0; i + 1 < path.size(); i++) {
    Vector2 p0 = path[i ? i - 1 : 0].p, p1 = path[i].p, p2 = path[i + 1].p, p3 = path[std::min(i + 2, path.size() - 1)].p;
    int steps = (int)(Vector2Distance(p1, p2) * 1.5f) + 2;
    for (int s = 0; s < steps; s++) {
      float t = (float)s / steps, t2 = t * t, t3 = t2 * t;
      out.push_back({ 0.5f * (2 * p1.x + (-p0.x + p2.x) * t + (2 * p0.x - 5 * p1.x + 4 * p2.x - p3.x) * t2 + (-p0.x + 3 * p1.x - 3 * p2.x + p3.x) * t3),
                      0.5f * (2 * p1.y + (-p0.y + p2.y) * t + (2 * p0.y - 5 * p1.y + 4 * p2.y - p3.y) * t2 + (-p0.y + 3 * p1.y - 3 * p2.y + p3.y) * t3) });
    }
  }
  if (!path.empty()) out.push_back(path.back().p);
  return out;
}

// Realm shapes: a Voronoi of anchors in warped space; borders dither where two realms are nearly
// equidistant.
void Overworld::computeRegions() {
  const int W = MAP_W, H = MAP_H;
  Noise n(seed), n2(seed ^ 0xA5A5);
  auto warp = [&](float x, float y) {
    return Vector2{ x + 70 * n.fbm(x * 0.005f, y * 0.007f + 11, 3) + 12 * n2.perlin(x * 0.05f, y * 0.05f),
                    y + 45 * n.fbm(x * 0.006f + 31, y * 0.006f, 3) + 8 * n2.perlin(x * 0.05f + 5, y * 0.05f) };
  };
  std::vector<Anchor> wa;
  for (auto& a : anchors) wa.push_back({ warp(a.p.x, a.p.y), a.region });
  regMap.assign((size_t)W * H, 0);
  if (wa.empty()) return;
  fogMinX = (float)W;
  jobs::parallelRows(0, H - 1, [&](int y) {
    for (int x = 0; x < W; x++) {
      Vector2 q = warp((float)x, (float)y);
      float d1 = 1e9f, d2 = 1e9f; int r1 = wa[0].region, r2 = r1;
      for (auto& a : wa) {
        float d = (q.x - a.p.x) * (q.x - a.p.x) + (q.y - a.p.y) * (q.y - a.p.y) * 1.6f;
        if (d < d1) { if (a.region != r1) { d2 = d1; r2 = r1; } d1 = d; r1 = a.region; }
        else if (d < d2 && a.region != r1) { d2 = d; r2 = a.region; }
      }
      float gap = std::sqrt(d2) - std::sqrt(d1);
      int rr = gap < bayer(x, y) * 7 ? r2 : r1;
      regMap[(size_t)y * W + x] = (uint8_t)rr;
    }
  });
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++)
      if (regs[regMap[(size_t)y * W + x]].fogged) { fogMinX = std::min(fogMinX, (float)x); break; }
}

void Overworld::generate(uint64_t sd) {
  seed = sd;
  const int W = MAP_W, H = MAP_H;
  Rng r(seed);
  // Road: five stones per realm, winding up and down, entering from the west edge.
  path.clear(); anchors.clear(); feats.clear(); undo.clear();
  std::vector<Vector2> stones;
  int num = 1;
  for (int ri = 0; ri < (int)regs.size(); ri++) {
    const Region& g = regs[ri];
    for (int i = 0; i < 5; i++, num++) {
      float x = g.x0 + (g.x1 - g.x0) * (i + 0.5f) / 5 + r.range(-10, 10) + (ri == 0 && i == 0 ? 34 : 0);
      float y = H * 0.55f + 72 * std::sin(num * 0.95f + 0.4f) + r.range(-12, 12);
      stones.push_back({ x, std::clamp(y, 64.0f, H - 48.0f) });
      anchors.push_back({ stones.back(), ri });   // each stone anchors its realm
    }
  }
  path.push_back({ { -30, stones[0].y + 20 }, false });
  for (auto& s : stones) path.push_back({ s, true });
  path.push_back({ { (float)W + 30, stones.back().y }, false });
  // Extra anchors round each realm push lobes and tongues into its neighbours.
  for (int ri = 0; ri < (int)regs.size(); ri++)
    for (int k = 0; k < 4; k++) {
      float x = r.range(regs[ri].x0 - 60, regs[ri].x1 + 60), y = k % 2 ? r.range(15, H * 0.35f) : r.range(H * 0.65f, H - 10.0f);
      anchors.push_back({ { x, y }, ri });
    }
  computeRegions();
  // Features, per realm, in clumps, off the road and the stones.
  road = curve();
  std::vector<uint8_t> clear((size_t)W * H, 0);
  auto stamp = [&](Vector2 p, float rad) {
    for (int y = (int)(p.y - rad); y <= (int)(p.y + rad); y++)
      for (int x = (int)(p.x - rad); x <= (int)(p.x + rad); x++)
        if (x >= 0 && y >= 0 && x < W && y < H && (x - p.x) * (x - p.x) + (y - p.y) * (y - p.y) <= rad * rad) clear[(size_t)y * W + x] = 1;
  };
  for (size_t i = 0; i < road.size(); i += 2) stamp(road[i], 8);
  for (auto& s : stones) stamp(s, 16);
  auto isClear = [&](float x, float y) { int xi = (int)x, yi = (int)y; return xi < 0 || yi < 0 || xi >= W || yi >= H || clear[(size_t)yi * W + xi]; };
  auto regionAt = [&](float x, float y) { return (int)regMap[(size_t)std::clamp((int)y, 0, H - 1) * W + std::clamp((int)x, 0, W - 1)]; };
  Noise n(seed);
  const float riverBase = (stones[9].x + stones[10].x) / 2, river2 = (stones[34].x + stones[35].x) / 2;
  auto riverDist = [&](float x, float y) {   // to the nearer river (the Black Water mirrors the first)
    float a = riverBase + 14 * std::sin(y * 0.035f) + 9 * n.perlin(y * 0.02f, 50.5f), b = river2 + 14 * std::sin(y * 0.03f + 2) + 9 * n.perlin(y * 0.02f, 80.5f);
    return std::min(std::abs(x - a), std::abs(x - b));
  };
  auto scatter = [&](int region, int kind, int count, float rmin, float rmax, float density) {
    const Region& g = regs[region];
    for (int i = 0, tries = 0; i < count && tries < count * 20; tries++) {
      float x = r.range(g.x0 - 60, g.x1 + 60), y = r.range(4, H - 2);
      if (regionAt(x, y) != region || isClear(x, y)) continue;
      if (density > -1 && n.perlin(x * 0.012f + region * 13, y * 0.02f) < density) continue;   // clumps
      if (riverDist(x, y) < 8) continue;
      if (kind == F_POND) {
        float rx = r.range(14, 22), ry = rx * K * 0.9f; bool ok = true;
        for (int k = 0; k < 12 && ok; k++) { float an = k / 12.0f * 6.2831853f; ok = !isClear(x + std::cos(an) * (rx + 6), y + std::sin(an) * (ry + 6)); }
        if (!ok) continue;
        feats.push_back({ kind, { x, y }, rx }); i++; continue;
      }
      feats.push_back({ kind, { x, y }, r.range(rmin, rmax) }); i++;
    }
  };
  scatter(0, F_TREE, 26, 4, 7, 0.15f); scatter(0, F_BUSH, 40, 2.5f, 3.5f, -0.1f); scatter(0, F_POND, 1, 0, 0, -2);
  scatter(1, F_TREE, 10, 4, 6, 0.2f); scatter(1, F_BUSH, 14, 2.5f, 3.5f, 0);
  scatter(2, F_TREE, 230, 5, 9, -0.55f); scatter(2, F_PINE, 170, 4, 6, -0.45f); scatter(2, F_BUSH, 30, 2.5f, 4, -2);
  scatter(3, F_ROCK, 34, 2, 5, -0.2f); scatter(3, F_TREE, 22, 4, 6, 0.1f); scatter(3, F_PINE, 18, 3.5f, 5, 0.15f); scatter(3, F_POND, 3, 0, 0, -2);
  scatter(4, F_PINE, 60, 4, 6, -0.4f); scatter(4, F_TREE, 40, 5, 8, -0.4f); scatter(4, F_ROCK, 20, 3, 5, -2);
  // the dark world: each realm the mirror of the one above it
  scatter(5, F_BUSH, 30, 2.5f, 3.5f, -0.1f); scatter(5, F_ROCK, 14, 2, 4, -0.2f); scatter(5, F_POND, 1, 0, 0, -2);
  scatter(6, F_BUSH, 12, 2.5f, 3.5f, 0); scatter(6, F_ROCK, 12, 2, 4, 0);
  scatter(7, F_TREE, 230, 5, 9, -0.55f); scatter(7, F_PINE, 170, 4, 6, -0.45f); scatter(7, F_BUSH, 30, 2.5f, 4, -2);
  scatter(8, F_POND, 6, 0, 0, -2); scatter(8, F_ROCK, 30, 2, 5, -0.2f); scatter(8, F_PINE, 20, 3.5f, 5, 0.15f); scatter(8, F_TREE, 14, 4, 6, 0.1f);
  scatter(9, F_ROCK, 44, 3, 6, -0.3f); scatter(9, F_PINE, 40, 4, 6, -0.3f);
}

void Overworld::paint() {
  const int W = MAP_W, H = MAP_H;
  Noise n(seed), n2(seed ^ 0xA5A5);
  Rng r(seed ^ 0x5EED);
  road = curve();
  computeRegions();
  auto regionAt = [&](float x, float y) { return (int)regMap[(size_t)std::clamp((int)y, 0, H - 1) * W + std::clamp((int)x, 0, W - 1)]; };
  // Levels: the stones, numbered along the road; each belongs to the realm it stands in.
  nodes.clear();
  for (auto& pp : path) if (pp.stone) { int num = (int)nodes.size() + 1; nodes.push_back({ num, regionAt(pp.p.x, pp.p.y), pp.p, num <= unlocked }); }
  // Keep-clear mask: no trees on the road or the stones.
  std::vector<uint8_t> clear((size_t)W * H, 0);
  auto stamp = [&](Vector2 p, float rad) {
    for (int y = (int)(p.y - rad); y <= (int)(p.y + rad); y++)
      for (int x = (int)(p.x - rad); x <= (int)(p.x + rad); x++)
        if (x >= 0 && y >= 0 && x < W && y < H && (x - p.x) * (x - p.x) + (y - p.y) * (y - p.y) <= rad * rad) clear[(size_t)y * W + x] = 1;
  };
  for (size_t i = 0; i < road.size(); i += 2) stamp(road[i], 8);
  for (auto& nd : nodes) stamp(nd.pos, 16);
  auto isClear = [&](float x, float y) { int xi = (int)x, yi = (int)y; return xi < 0 || yi < 0 || xi >= W || yi >= H || clear[(size_t)yi * W + xi]; };
  // Name labels: over the realm's own ground, near the top, closest to the middle of its stones.
  for (int ri = 0; ri < (int)regs.size(); ri++) {
    float mx = 0; int cnt = 0;
    for (auto& nd : nodes) if (nd.region == ri) { mx += nd.pos.x; cnt++; }
    if (!cnt) { float sx = 0; int c2 = 0; for (auto& a : anchors) if (a.region == ri) { sx += a.p.x; c2++; } mx = c2 ? sx / c2 : (regs[ri].x0 + regs[ri].x1) / 2; }
    else mx /= cnt;
    Vector2 best = { mx, 34 }; float bestD = 1e9f;
    for (int y = 26; y < 90; y += 4)
      for (int x = (int)mx - 160; x <= (int)mx + 160; x += 4) {
        bool ok = true;
        for (int dx = -50; dx <= 50 && ok; dx += 10) if (regionAt((float)(x + dx), (float)y) != ri) ok = false;
        float d = std::abs(x - mx) + (y - 26) * 2.0f;
        if (ok && d < bestD) { bestD = d; best = { (float)x, (float)y }; }
      }
    regs[ri].label = best;
  }
  float riverBase = 650, river2 = 2250;
  if (nodes.size() > 10) riverBase = (nodes[9].pos.x + nodes[10].pos.x) / 2;   // between the grasslands' last stone and the forest's first
  if (nodes.size() > 35) river2 = (nodes[34].pos.x + nodes[35].pos.x) / 2;     // the Black Water: its mirror in the dark world
  auto riverA = [&](float y) { return riverBase + 14 * std::sin(y * 0.035f) + 9 * n.perlin(y * 0.02f, 50.5f); };
  auto riverB = [&](float y) { return river2 + 14 * std::sin(y * 0.03f + 2) + 9 * n.perlin(y * 0.02f, 80.5f); };
  auto riverDist = [&](float x, float y) { return std::min(std::abs(x - riverA(y)), std::abs(x - riverB(y))); };
  // How deep into the dusk each pixel is: the line wanders with the land, so night seeps in.
  auto duskAt = [&](float x, float y) { return darknessAt(x + 70 * n2.fbm(x * 0.004f + 3, y * 0.012f, 3)); };

  // ---- Ground: four tones per region, value noise + directional hatching strokes, dithered.
  Canvas c(W, H);
  jobs::parallelRows(0, H - 1, [&](int y) {
    for (int x = 0; x < W; x++) {
      int ri = regionAt((float)x, (float)y);
      const Tones& t = *REGION_TONES[ri];
      float v = 0.52f + 0.38f * n.fbm(x * 0.022f, y * 0.03f, 4);
      float ang = 0.5f + 0.4f * n2.perlin(x * 0.006f, y * 0.006f);            // stroke direction drifts
      float s = (x * std::cos(ang) + y * 1.6f * std::sin(ang)) / 3.5f + 0.8f * n2.perlin(x * 0.06f, y * 0.06f);
      float sf = s - std::floor(s);
      if (sf < 0.34f) v += 0.16f * n2.perlin(x * 0.03f + 9, y * 0.05f);       // hatching
      if ((ri == 1 || ri == 6) && n.perlin(x * 0.02f + 40, y * 0.03f) > 0.28f)   // grassland: striped fields
        v += ((x * 0.6f + y) / 3.0f - std::floor((x * 0.6f + y) / 3.0f) < 0.5f) ? 0.22f : -0.05f;
      v += (bayer(x, y) - 0.5f) * 0.28f;
      Color col = t.c[std::clamp((int)(v * 4), 0, 3)];
      col = mixc(col, hex(0xb9c7c8), (1 - y / (float)H) * 0.16f - 0.02f);   // aerial haze toward the far (top) edge
      if (y > H - 26) col = mulc(col, 1 - (y - (H - 26)) / 26.0f * 0.22f);
      c.at(x, y) = col;
    }
  });
  // ---- Rivers: between the grasslands and the forest, and its black mirror below.
  for (int k = 0; k < 2; k++)
    for (int y = 0; y < H; y++) {
      float rx = k ? riverB((float)y) : riverA((float)y), w = 3.2f + 1.2f * std::sin(y * 0.05f + k * 2);
      for (int x = (int)(rx - w - 2); x <= (int)(rx + w + 2); x++) {
        float d = std::abs(x + 0.5f - rx);
        float glint = bayer(x, y) * 0.6f + (std::sin(y * 0.4f + x) > 0.85f ? 0.6f : 0);
        if (d <= w) c.put(x, y, k ? mixc(hex(0x2c3a50), hex(0x56628a), glint) : mixc(hex(0x4f8aa4), hex(0x7cb8c8), glint));
        else if (d <= w + 1.4f) c.put(x, y, k ? mixc(hex(0x5e5a50), hex(0x4a4842), bayer(x, y)) : mixc(hex(0x9a9a6a), hex(0x7a8056), bayer(x, y)));
      }
    }
  // ---- Features (the layout's, plus flowers and tufts sprinkled per realm), back to front.
  std::vector<PaintItem> fs, glow;   // glow: lights that night does not dim (painted after the dusk)
  for (auto& f : feats) {
    if (f.kind != F_POND && isClear(f.p.x, f.p.y)) continue;   // the road was moved over it
    fs.push_back({ f.p.y, f.kind, f.p.x, f.r, regionAt(f.p.x, f.p.y) });
  }
  auto sprinkle = [&](int region, int kind, int count, float density, std::vector<PaintItem>& into) {
    for (int i = 0, tries = 0; i < count && tries < count * 30; tries++) {
      float x = r.range(0, (float)W), y = r.range(4, H - 2);
      if (regionAt(x, y) != region || isClear(x, y) || riverDist(x, y) < 6) continue;
      if (n.perlin(x * 0.012f + region * 13, y * 0.02f) < density) continue;
      into.push_back({ y, kind, x, kind == P_DEAD ? r.range(3, 5.5f) : 0, region }); i++;
    }
  };
  sprinkle(0, P_FLOWER, 900, 0.05f, fs); sprinkle(1, P_TUFT, 1300, -0.3f, fs); sprinkle(3, P_FLOWER, 260, 0.1f, fs);
  sprinkle(5, P_DEAD, 46, -0.2f, fs); sprinkle(6, P_TUFT, 1100, -0.3f, fs); sprinkle(6, P_DEAD, 14, -2, fs);
  sprinkle(9, P_DEAD, 34, -0.3f, fs);
  sprinkle(5, P_MOTE, 110, 0.0f, glow); sprinkle(8, P_MOTE, 90, -0.1f, glow); sprinkle(7, P_MOTE, 50, -2, glow);
  std::sort(fs.begin(), fs.end(), [](const PaintItem& a, const PaintItem& b) { return a.y < b.y; });
  for (const PaintItem& f : fs) {
    const Tones& t = *REGION_TONES[f.region];
    static const Tones LEAF[10] = {
      { { hex(0x355a32), hex(0x4a7a3c), hex(0x67984c), hex(0x8fbe64) } }, { { hex(0x5c6e30), hex(0x76883c), hex(0x93a44c), hex(0xb4bf64) } },
      { { hex(0x1e3824), hex(0x2f5232), hex(0x467042), hex(0x6a9456) } }, { { hex(0x355a32), hex(0x4a7a3c), hex(0x67984c), hex(0x8fbe64) } },
      { { hex(0x2e353e), hex(0x3c4550), hex(0x4e5962), hex(0x64707a) } },
      { { hex(0x3c4038), hex(0x4e5248), hex(0x62655a), hex(0x7a7b6e) } }, { { hex(0x5a5238), hex(0x6e6442), hex(0x847850), hex(0x9c8f62) } },
      { { hex(0x2a2440), hex(0x3a3256), hex(0x4c4270), hex(0x62588a) } }, { { hex(0x24363e), hex(0x30474f), hex(0x3e5a60), hex(0x507074) } },
      { { hex(0x2c2228), hex(0x3a2c34), hex(0x4a3840), hex(0x5c4850) } } };
    const Tones& leaf = LEAF[f.region % 10];
    const bool dark = regs[f.region].dark;
    switch (f.kind) {
      case P_TREE: tree(c, f.x, f.y, f.r, leaf, n, false); break;
      case P_PINE: { Tones p = f.region == 4 || dark ? leaf : Tones{ { hex(0x1c3328), hex(0x284636), hex(0x365c44), hex(0x4d7656) } }; tree(c, f.x, f.y, f.r, p, n, true); break; }
      case P_BUSH: tree(c, f.x, f.y + f.r * 0.6f, f.r, leaf, n, false); break;
      case P_ROCK: rock(c, f.x, f.y, f.r, dark); break;
      case P_POND: pond(c, f.x, f.y, f.r, f.r * K * 0.9f, dark); break;
      case P_DEAD: deadTree(c, f.x, f.y, f.r, (uint32_t)(f.x * 131 + f.y * 17)); break;
      case P_TUFT: {
        int h = r.rangei(2, 4); Color lt = t.c[3], dk = t.c[0];
        for (int k = 0; k < h; k++) c.put((int)f.x + (k == h - 1 ? r.rangei(-1, 1) : 0), (int)f.y - k, k == 0 ? dk : mixc(lt, dark ? hex(0xd8ccae) : hex(0xeee3a0), 0.3f));
        break; }
      case P_FLOWER: { static const unsigned FC[] = { 0xf4f0dc, 0xf2d35a, 0xe89ab0, 0xc9b8f0 }; c.put((int)f.x, (int)f.y, hex(FC[r.rangei(0, 3)])); break; }
    }
  }
  // ---- Road: dark worn edge, earthen bed with pebbles; planks where it crosses a river. In the
  // dark world it turns to old grey flagstone.
  for (int pass = 0; pass < 2; pass++)
    for (size_t i = 0; i < road.size(); i++) {
      Vector2 p = road[i]; float rad = pass ? 2.7f : 3.8f;
      const float stoneK = std::clamp((p.x - 1440) / 120.0f, 0.0f, 1.0f);
      for (int y = (int)(p.y - rad); y <= (int)(p.y + rad); y++)
        for (int x = (int)(p.x - rad); x <= (int)(p.x + rad); x++) {
          float d = std::hypot(x + 0.5f - p.x, y + 0.5f - p.y);
          if (d > rad || !c.in(x, y)) continue;
          bool river = riverDist(x + 0.5f, (float)y) < 5.5f;
          if (pass == 0) c.at(x, y) = river ? hex(0x4a3424) : mixc(mixc(hex(0x7d6646), hex(0x55505a), stoneK), c.at(x, y), 0.35f * bayer(x, y));
          else if (river) c.at(x, y) = (x % 3 == 0) ? hex(0x6e5034) : hex(0x9a7650);
          else {
            float v = 0.5f + 0.35f * n.perlin(x * 0.4f, y * 0.4f) + (bayer(x, y) - 0.5f) * 0.4f - (y + 0.5f - p.y) * 0.06f;
            static const Color RD[4] = { hex(0x9c8058), hex(0xb49868), hex(0xc8ae7c), hex(0xdac494) };
            static const Color FL[4] = { hex(0x6a6570), hex(0x7e7884), hex(0x928c98), hex(0xa8a2ac) };
            int k = std::clamp((int)(v * 4), 0, 3);
            c.at(x, y) = mixc(RD[k], FL[k], stoneK);
          }
        }
    }
  // ---- Dusk: night falls gradually across Sunfall Heights and holds over the dark world.
  jobs::parallelRows(0, H - 1, [&](int y) {
    for (int x = 0; x < W; x++) {
      float k = duskAt((float)x, (float)y);
      if (k > 0) c.at(x, y) = night(c.at(x, y), k);
    }
  });
  // ---- Lights night does not dim: Gloam motes.
  for (const PaintItem& g : glow) {
    static const unsigned MC[] = { 0xa894d8, 0x8cb8c8, 0xc4b4ec };
    c.put((int)g.x, (int)g.y, mixc(c.at((int)std::clamp(g.x, 0.0f, W - 1.0f), (int)std::clamp(g.y, 0.0f, H - 1.0f)), hex(MC[r.rangei(0, 2)]), 0.7f));
  }
  // ---- Mist over uncharted realms (baked; drifting veils are drawn on top at runtime).
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++)
      if (regs[regionAt((float)x, (float)y)].fogged) c.at(x, y) = mixc(c.at(x, y), hex(0xd6d4e2), 0.42f + (bayer(x, y) - 0.5f) * 0.08f);
  Image img = { c.px.data(), W, H, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
  if (const char* dump = std::getenv("EW_MAPDUMP")) ExportImage(img, dump);   // dev: the whole painted map
  if (tex.id) UpdateTexture(tex, c.px.data());
  else { tex = LoadTextureFromImage(img); SetTextureFilter(tex, TEXTURE_FILTER_POINT); }
  built = true;
  dirty = false;
}

// ---------------------------------------------------------------- layout file
bool Overworld::save(const std::string& fpath) const {
  std::FILE* f = std::fopen(fpath.c_str(), "w");
  if (!f) return false;
  std::fprintf(f, "EWMAP 2\n# world map layout: road points (stone = a level), realm anchors, features\nseed %llu\n", (unsigned long long)seed);
  for (auto& p : path) std::fprintf(f, "point %.1f %.1f %d\n", p.p.x, p.p.y, p.stone ? 1 : 0);
  for (auto& a : anchors) std::fprintf(f, "anchor %.1f %.1f %d\n", a.p.x, a.p.y, a.region);
  static const char* KN[] = { "tree", "pine", "bush", "rock", "pond" };
  for (auto& ft : feats) std::fprintf(f, "%s %.1f %.1f %.2f\n", KN[ft.kind % F_KINDS], ft.p.x, ft.p.y, ft.r);
  std::fclose(f);
  return true;
}

bool Overworld::load(const std::string& fpath) {
  std::FILE* f = std::fopen(fpath.c_str(), "r");
  if (!f) return false;
  std::vector<PathPoint> P; std::vector<Anchor> A; std::vector<Feature> F; unsigned long long sd = seed;
  char key[32]; char line[256];
  if (!std::fgets(line, sizeof line, f) || std::strncmp(line, "EWMAP 2", 7)) { std::fclose(f); return false; }   // an older (25-level) layout: regenerate
  while (std::fgets(line, sizeof line, f)) {
    if (line[0] == '#' || std::sscanf(line, "%31s", key) != 1) continue;
    std::string k = key;
    float x, y, v; int i;
    if (k == "seed") std::sscanf(line, "%*s %llu", &sd);
    else if (k == "point" && std::sscanf(line, "%*s %f %f %d", &x, &y, &i) == 3) P.push_back({ { x, y }, i != 0 });
    else if (k == "anchor" && std::sscanf(line, "%*s %f %f %d", &x, &y, &i) == 3) A.push_back({ { x, y }, std::clamp(i, 0, (int)regs.size() - 1) });
    else if (std::sscanf(line, "%*s %f %f %f", &x, &y, &v) == 3) {
      static const char* KN[] = { "tree", "pine", "bush", "rock", "pond" };
      for (int kk = 0; kk < F_KINDS; kk++) if (k == KN[kk]) F.push_back({ kk, { x, y }, v });
    }
  }
  std::fclose(f);
  if (P.size() < 2 || A.empty()) return false;
  seed = sd; path = P; anchors = A; feats = F; undo.clear();
  return true;
}

int Overworld::frame(float dt, bool input) {
  t += dt;
  const float SW = (float)GetScreenWidth(), SH = (float)GetScreenHeight();
  Vector2 m = GetMousePosition();
  // the camera: fully out to start; Ctrl + wheel zooms in up to two whole-pixel steps, about the
  // cursor; the wheel, a drag, the keys and the strip below pan
  const float base = std::max(1.0f, SH / MAP_H);   // fills the height (whole pixels left bars at 1080p)
  // the wheel rolls the map along the road; with Ctrl held it zooms
  const bool zoomKey = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
  const float wheelRaw = input ? GetMouseWheelMove() : 0;
  if (wheelRaw != 0 && !zoomKey) vel = std::clamp(vel - wheelRaw * 520, -1400.0f, 1400.0f);   // a push that glides and eases out (the drag's own friction)
  const float wheel = zoomKey ? wheelRaw : 0;
  if (wheel != 0) {
    const float oldScale = base + zoomStep, ax = scrollX + m.x / oldScale, ay = (m.y - offY) / oldScale;
    zoomStep = std::clamp(zoomStep + (wheel > 0 ? 1 : -1), 0, ZOOM_STEPS);
    scale = base + zoomStep;
    scrollX = ax - m.x / scale; scrollY = ay - m.y / scale; vel = 0;
  }
  scale = base + zoomStep;
  const float maxScroll = std::max(0.0f, MAP_W - SW / scale), maxScrollY = std::max(0.0f, MAP_H - SH / scale);
  scrollY = std::clamp(scrollY, 0.0f, maxScrollY);
  offY = maxScrollY > 0 ? -std::round(scrollY * scale) : std::floor((SH - MAP_H * scale) / 2);
  if (IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D)) vel = 320;
  if (IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_A)) vel = -320;
  if (editing) {   // the editor owns the mouse; it pans on empty ground
    if (input) editFrame(); else hot = {};
    if (!dragging) { scrollX += vel * dt; vel *= std::exp(-dt * 5); }
    scrollX = std::clamp(scrollX, 0.0f, maxScroll);
    hover = -1;
    return 0;
  }
  if (input && !stripDrag && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { dragging = true; dragFrom = m.x; dragScroll = scrollX; dragFromY = m.y; dragScrollY = scrollY; dragMoved = 0; vel = 0; }
  int clicked = 0;
  if (dragging) {
    float before = scrollX;
    scrollX = dragScroll - (m.x - dragFrom) / scale;
    scrollY = std::clamp(dragScrollY - (m.y - dragFromY) / scale, 0.0f, maxScrollY);
    offY = maxScrollY > 0 ? -std::round(scrollY * scale) : offY;
    dragMoved = std::max(dragMoved, std::max(std::abs(m.x - dragFrom), std::abs(m.y - dragFromY)));
    if (dt > 0) vel = (scrollX - before) / dt * 0.6f;
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
      dragging = false;
      if (dragMoved < 5) { vel = 0; if (hover >= 0 && nodes[hover].open) clicked = nodes[hover].number; }
    }
  } else {
    scrollX += vel * dt;
    vel *= std::exp(-dt * 5);
  }
  scrollX = std::clamp(scrollX, 0.0f, maxScroll);
  hover = -1;
  for (int i = 0; i < (int)nodes.size(); i++) {
    Vector2 s = toScreen(nodes[i].pos);
    float dx = (m.x - s.x) / (12 * scale), dy = (m.y - s.y) / (10 * scale);
    if (input && dx * dx + dy * dy < 1 && !regs[nodes[i].region].fogged) hover = i;
  }
  if (const char* h = std::getenv("EW_HOVER")) hover = std::clamp(std::atoi(h) - 1, 0, (int)nodes.size() - 1);   // dev: hold a stone's label for a capture
  if (IsKeyPressed(KEY_ENTER)) clicked = 1;
  return clicked;
}

void Overworld::render(bool chrome) {
  const float SW = (float)GetScreenWidth();
  ClearBackground({ 16, 14, 20, 255 });
  if (!built) return;
  const float sx = std::round(scrollX * scale) / scale;   // snap to whole screen pixels
  DrawTexturePro(tex, { sx, 0, SW / scale, (float)MAP_H }, { 0, offY, SW, MAP_H * scale }, { 0, 0 }, 0, WHITE);
  auto S = [&](Vector2 a) { return Vector2{ std::round((a.x - sx) * scale), std::round(a.y * scale + offY) }; };
  auto px = [&](float ax, float ay, float w, float h, Color c) {   // one block of art pixels, on the art grid
    const Vector2 p = S({ std::floor(ax), std::floor(ay) }), q = S({ std::floor(ax) + w, std::floor(ay) + h });   // edge to edge: no gaps at a fractional scale
    DrawRectangle((int)p.x, (int)p.y, (int)(q.x - p.x), (int)(q.y - p.y), c);
  };
  auto ellipse = [&](Vector2 c0, float rx, float ry, Color col, bool ring) {   // art-pixel ellipse (on the ground: ry = rx·K)
    for (int y = (int)std::floor(-ry); y <= (int)std::ceil(ry); y++)
      for (int x = (int)std::floor(-rx); x <= (int)std::ceil(rx); x++) {
        auto in = [&](int qx, int qy) { const float u = (qx + 0.5f) / rx, v = (qy + 0.5f) / ry; return u * u + v * v <= 1; };
        if (!in(x, y)) continue;
        if (ring && in(x - 1, y) && in(x + 1, y) && in(x, y - 1) && in(x, y + 1)) continue;   // a ring: the unbroken one-pixel edge
        px(c0.x + x, c0.y + y, 1, 1, col);
      }
  };
  // drifting cloud shadows (in the light) and Gloam wisps (in the dark)
  for (int i = 0; i < 14; i++) {
    float cxw = std::fmod(i * 233.0f + t * 6.0f, MAP_W + 200.0f) - 100, cyw = 40 + std::fmod(i * 97.0f, MAP_H - 60.0f);
    float dk = darknessAt(cxw);
    Vector2 p = S({ cxw, cyw });
    if (dk < 1) DrawEllipse((int)p.x, (int)p.y, 60 * scale, 60 * K * scale, { 10, 20, 30, (unsigned char)(22 * (1 - dk)) });
  }
  BeginBlendMode(BLEND_ADDITIVE);
  for (int i = 0; i < 20; i++) {
    float wx = 1350 + std::fmod(i * 157.0f + t * (2.0f + i % 3), (float)MAP_W - 1250), wy = 30 + std::fmod(i * 113.0f, MAP_H - 50.0f) + 6 * std::sin(t * 0.4f + i);
    float dk = darknessAt(wx), a = dk * (0.6f + 0.4f * std::sin(t * 0.7f + i * 1.7f));
    if (a <= 0.02f) continue;
    Vector2 p = S({ wx, wy });
    DrawEllipse((int)p.x, (int)p.y, 44 * scale, 44 * K * scale, { 70, 46, 120, (unsigned char)(16 * a) });
  }
  EndBlendMode();
  if (!chrome) hover = -1;
  // level stones; every fifth is a boss: a wide stepped plinth with an Embershard pillar
  for (int i = 0; i < (int)nodes.size() && chrome; i++) {
    const LevelNode& nd = nodes[i];
    if (regs[nd.region].fogged) { ellipse({ nd.pos.x, nd.pos.y }, 6, 6 * K, { 70, 74, 84, 160 }, false); continue; }
    bool hot = i == hover;
    const bool boss = nd.number % 5 == 0;
    const float dk = darknessAt(nd.pos.x);
    const float R = boss ? 12.0f : 9.0f;
    auto lerp = [&](Color a, Color b) { return Color{ (unsigned char)(a.r + (b.r - a.r) * dk), (unsigned char)(a.g + (b.g - a.g) * dk), (unsigned char)(a.b + (b.b - a.b) * dk), a.a }; };
    const Color side = nd.open ? lerp({ 150, 120, 84, 255 }, { 118, 100, 96, 255 }) : lerp({ 104, 100, 96, 255 }, { 58, 54, 70, 255 });
    const Color top = nd.open ? lerp({ 236, 200, 132, 255 }, { 200, 176, 150, 255 }) : lerp({ 150, 146, 138, 255 }, { 92, 88, 108, 255 });
    const Color rune = lerp({ 84, 80, 80, 255 }, { 150, 120, 220, 255 });
    Vector2 c0 = nd.pos;
    const float pulse0 = 0.5f + 0.5f * std::sin(t * 2.4f + i * 0.7f);
    if (nd.open) {   // a pool of warm light on the ground round the stone (under it: the stone keeps its own colour)
      BeginBlendMode(BLEND_ADDITIVE);
      const Vector2 g = S({ c0.x + 0.5f, c0.y + 0.5f });
      for (int k = 0; k < 6; k++) {
        const float r = (R + 4 + k * 2.2f + pulse0) * scale;
        DrawEllipse((int)g.x, (int)g.y, r, r * K, { 255, 176, 90, (unsigned char)(9 + 3 * pulse0) });
      }
      EndBlendMode();
      ellipse(c0, R + 3, (R + 3) * K, { 255, 214, 140, (unsigned char)(70 + 60 * pulse0) }, true);   // a thin gold ring on the ground
    }
    const Color pl = lerp({ 150, 142, 130, 255 }, { 88, 82, 104, 255 }), pd = lerp({ 98, 92, 86, 255 }, { 50, 46, 64, 255 }), ph = lerp({ 200, 192, 176, 255 }, { 126, 118, 148, 255 });
    if (boss) {   // the boss's wide stepped plinth
      ellipse({ c0.x + 1, c0.y + 2 }, R + 0.5f, (R + 0.5f) * K, { 20, 16, 12, 70 }, false);
      ellipse({ c0.x, c0.y + 1 }, R, R * K, side, false);
      ellipse({ c0.x, c0.y + 1 }, R, R * K, { 52, 40, 30, 230 }, true);
      ellipse({ c0.x, c0.y - 1 }, R - 0.5f, (R - 0.5f) * K, top, false);
      ellipse({ c0.x, c0.y - 1 }, R - 0.5f, (R - 0.5f) * K, { (unsigned char)(side.r * 0.8f), (unsigned char)(side.g * 0.8f), (unsigned char)(side.b * 0.8f), 255 }, true);
    } else {   // a stone lantern on a flagstone: base, post, a box with a window (lit when open), a stepped roof
      const float x = c0.x, y = c0.y;
      ellipse({ x + 1, y + 1.5f }, 9.5f, 9.5f * K, { 20, 16, 12, 80 }, false);                                  // contact shadow
      ellipse({ x, y + 0.5f }, 8.5f, 8.5f * K, side, false);                                                     // the flagstone
      ellipse({ x, y + 0.5f }, 8.5f, 8.5f * K, { 52, 40, 30, 200 }, true);
      ellipse({ x, y - 0.5f }, 7.5f, 7.5f * K, top, false);
      // Every block is a square turned 45 degrees, seen from above at the map's angle (K): its top is a
      // diamond, its two faces slope down to the corner nearest the eye (lit left, shaded right).
      const Color rl = lerp({ 128, 112, 100, 255 }, { 80, 72, 96, 255 }), rd = lerp({ 76, 66, 62, 255 }, { 42, 38, 54, 255 }), rh = lerp({ 170, 152, 132, 255 }, { 112, 104, 136, 255 });
      auto prism = [&](float a, float b, float h, Color L, Color E, Color Rr, Color T) {   // half-diagonal a, from height b, h tall
        const int n = (int)std::ceil(a);
        for (int cx2 = -n; cx2 <= n; cx2++) {
          const float f = (a - std::abs((float)cx2)) * K;   // how far this column's corner comes toward the eye
          if (f < 0) continue;
          const int yTop = (int)std::lround(-b - h - f), yMid = (int)std::lround(-b - h + f), yBot = (int)std::lround(-b + f);
          const Color face = cx2 < 0 ? L : cx2 > 0 ? Rr : E;
          if (yBot > yMid) px(x + cx2, y + yMid, 1, (float)(yBot - yMid), face);
          if (yMid > yTop) px(x + cx2, y + yTop, 1, (float)(yMid - yTop), T);
          else px(x + cx2, y + yMid - 1, 1, 1, T);
        }
      };
      auto pyramid = [&](float a, float b, float h, Color L, Color E, Color Rr) {   // eaves of half-diagonal a at height b, apex h above
        const int n = (int)std::ceil(a);
        for (int cx2 = -n; cx2 <= n; cx2++) {
          const float d = std::abs((float)cx2), f = (a - d) * K;
          if (f < 0) continue;
          const int yTop = (int)std::lround(-b - h * (1 - d / a) - f * 0.35f), yBot = (int)std::lround(-b + f);
          px(x + cx2, y + yTop, 1, (float)std::max(1, yBot - yTop), cx2 < 0 ? L : cx2 > 0 ? Rr : E);
          px(x + cx2, y + yBot, 1, 1, rd);   // the eaves' shadowed lip
        }
      };
      const float fl = nd.open ? 0.8f + 0.2f * std::sin(t * 9 + i) : 0;
      const Color win = nd.open ? Color{ 255, (unsigned char)(196 + 40 * fl), (unsigned char)(110 + 50 * fl), 255 } : lerp({ 40, 36, 36, 255 }, { 70, 56, 110, 255 });
      const Color winR = nd.open ? Color{ 232, (unsigned char)(140 + 30 * fl), 70, 255 } : lerp({ 30, 28, 28, 255 }, { 54, 44, 88, 255 });
      prism(6.0f, 0, 3, pl, ph, pd, top);                  // the plinth
      prism(2.2f, 3, 7, pl, ph, pd, ph);                   // the post
      prism(4.6f, 10, 1, pl, ph, pd, top);                 // the sill
      prism(4.0f, 11, 5, pl, ph, pd, ph);                  // the lantern box
      for (int cx2 = -3; cx2 <= 3; cx2++) {                // its windows, one on each face, following the slope
        if (cx2 == 0) continue;
        const float f = (4.0f - std::abs((float)cx2)) * K;
        px(x + cx2, y + std::lround(-11 - 3 + f), 1, 3, cx2 < 0 ? win : winR);
      }
      pyramid(6.0f, 17.5f, 7, rh, rh, rl);                 // the roof, its eaves just over the box
      px(x, y - 25, 1, 1, ph);                             // the finial
    }
    if (boss) {
      // a ring of standing stones round the plinth (the back ones first)
      for (int k = 0; k < 6; k++) {
        float a = k / 6.0f * 6.2831853f + 0.5f, sx2 = c0.x + std::cos(a) * (R + 2), sy2 = c0.y + std::sin(a) * (R + 2) * K;
        if (std::sin(a) > 0) continue;
        px(sx2, sy2 - 4, 2, 4, pd); px(sx2, sy2 - 4, 1, 4, pl); px(sx2, sy2 - 5, 1, 1, ph);
      }
      ellipse({ c0.x, c0.y - 2 }, R - 3, (R - 3) * K, side, false);                                         // second tier
      ellipse({ c0.x, c0.y - 3 }, R - 4, (R - 4) * K, top, false);
      ellipse({ c0.x, c0.y - 4 }, R - 6, (R - 6) * K, side, false);                                         // third tier
      ellipse({ c0.x, c0.y - 5 }, R - 7, (R - 7) * K, top, false);
      // the pillar: a stepped foot, a banded shaft with carved runes, a cap, then the Embershard
      px(c0.x - 2, c0.y - 7, 5, 2, pd); px(c0.x - 2, c0.y - 7, 5, 1, pl);
      for (int y = 0; y < 15; y++) {
        float yy = c0.y - 8 - y;
        px(c0.x - 1, yy, 3, 1, pl); px(c0.x + 1, yy, 1, 1, pd); px(c0.x - 1, yy, 1, 1, ph);
        if (y == 4 || y == 10) px(c0.x - 1, yy, 3, 1, pd);                                                 // iron bands
      }
      px(c0.x, c0.y - 12, 1, 2, rune); px(c0.x, c0.y - 16, 1, 2, rune);                                     // carved runes
      px(c0.x - 2, c0.y - 23, 5, 1, pd); px(c0.x - 2, c0.y - 24, 5, 1, pl);                                 // the cap, with two prongs
      px(c0.x - 2, c0.y - 26, 1, 2, pl); px(c0.x + 2, c0.y - 26, 1, 2, pd);
      const float pulse = 0.5f + 0.5f * std::sin(t * 1.8f + i);
      const float bob = std::round(std::sin(t * 1.3f + i) * 0.6f);
      const Color shard = nd.open ? Color{ 255, 140, 70, 255 } : dk > 0.5f ? Color{ 140, 104, 210, 255 } : Color{ 150, 84, 60, 255 };
      const Color shardHi = nd.open ? Color{ 255, 226, 170, 255 } : dk > 0.5f ? Color{ 196, 176, 250, 255 } : Color{ 196, 130, 100, 255 };
      const Color shardLo = { (unsigned char)(shard.r * 0.6f), (unsigned char)(shard.g * 0.6f), (unsigned char)(shard.b * 0.6f), 255 };
      const float cy = c0.y - 30 + bob;                                                                       // it floats over the cap
      px(c0.x, cy, 1, 1, shardHi); px(c0.x - 1, cy + 1, 3, 1, shard); px(c0.x - 1, cy + 2, 3, 1, shard);
      px(c0.x + 1, cy + 1, 1, 2, shardLo); px(c0.x - 1, cy + 1, 1, 1, shardHi); px(c0.x, cy + 3, 1, 1, shardLo);
      BeginBlendMode(BLEND_ADDITIVE);
      Vector2 g = S({ c0.x + 0.5f, cy + 1.5f });
      DrawCircleGradient((int)g.x, (int)g.y, (9 + 3 * pulse) * scale, { shard.r, shard.g, shard.b, (unsigned char)((nd.open ? 80 : 44) + 30 * pulse) }, { 0, 0, 0, 0 });
      EndBlendMode();
      for (int k = 0; k < 6; k++) {                                                                         // front standing stones
        float a = k / 6.0f * 6.2831853f + 0.5f, sx2 = c0.x + std::cos(a) * (R + 2), sy2 = c0.y + std::sin(a) * (R + 2) * K;
        if (std::sin(a) <= 0) continue;
        px(sx2, sy2 - 4, 2, 4, pd); px(sx2, sy2 - 4, 1, 4, pl); px(sx2, sy2 - 5, 1, 1, ph);
        if (nd.open) px(sx2, sy2 - 6 - ((int)(t * 6) + k) % 2, 1, 1, { 255, 190, 90, 255 });                // each holds a flame
      }
    }
    if (nd.open && !boss) {   // the window's glow, round the lantern only
      BeginBlendMode(BLEND_ADDITIVE);
      const Vector2 g = S({ c0.x + 0.5f, c0.y - 13.5f });
      DrawCircleGradient((int)g.x, (int)g.y, (6 + 1.5f * pulse0) * scale, { 255, 170, 80, (unsigned char)(70 + 30 * pulse0) }, { 0, 0, 0, 0 });
      EndBlendMode();
    }
    if (hot) ellipse(c0, R + 3, (R + 3) * K, nd.open ? Color{ 255, 240, 200, 255 } : Color{ 200, 196, 186, 200 }, true);
  }
  // mist over the uncharted realms (layered, drifting)
  for (const Region& g : regs) {
    if (!g.fogged) continue;
    if (editing) break;   // see the ground while editing
    const float x0 = fogMinX, span = std::max(60.0f, MAP_W - x0);
    for (int i = 0; i < 26; i++) {
      float fx = x0 - 30 + std::fmod(i * 53.0f + t * (3 + i % 3), span + 60), fy = std::fmod(i * 71.0f, (float)MAP_H);
      float a = std::clamp((fx - x0 + 20) / 80, 0.0f, 1.0f);
      Vector2 p = S({ fx, fy });
      DrawEllipse((int)p.x, (int)p.y, 48 * scale, 30 * scale, { 214, 212, 226, (unsigned char)(60 * a) });
    }
  }
  if (!chrome) return;
  // region names, set in the land
  Font f = ui::gameFont();
  for (const Region& g : regs) {
    const char* name = g.fogged ? "Uncharted" : g.name;
    Vector2 sz = MeasureTextEx(f, name, 20, 3);
    Vector2 p = S(g.label);
    p.x = std::round(p.x - sz.x / 2);
    if (p.x + sz.x < 0 || p.x > SW) continue;
    DrawTextEx(f, name, { p.x + 2, p.y + 2 }, 20, 3, { 20, 24, 18, 150 });
    DrawTextEx(f, name, p, 20, 3, g.fogged ? Color{ 90, 88, 110, 255 } : g.dark ? Color{ 214, 206, 240, 255 } : Color{ 246, 236, 210, 255 });
  }
  // level numbers
  for (int i = 0; i < (int)nodes.size(); i++) {
    const LevelNode& nd = nodes[i];
    if (regs[nd.region].fogged) continue;
    const bool boss = nd.number % 5 == 0;
    const char* s = TextFormat("%d", nd.number);
    Vector2 p = S({ nd.pos.x, nd.pos.y + (boss ? 11.0f : 9.0f) });
    ui::text(s, p.x, p.y, 28, nd.open ? Color{ 255, 240, 200, 255 } : Color{ 236, 232, 222, 235 }, 1);
    if (!nd.open) continue;
    // three flames: as many lit as were won (0..3), the rest cold ash
    const int won = nd.number < (int)flawless.size() ? flawless[nd.number] : 0;
    const float q = 4;   // one flame pixel, in screen px
    const float fy = std::round(p.y + 30);
    // 5 x 7 flame: o = outer, i = inner, c = core, t = tip
    static const char* FLAME[7] = { "..t..", "..to.", ".oio.", "oiiio", "oicio", "oiiio", ".ooo." };
    for (int k = 0; k < 3; k++) {
      const bool lit = k < won;
      const float fx = std::round(p.x + (k - 1) * 6.5f * q - 2.5f * q);
      const int fl = lit ? ((int)(t * 6) + k) % 2 : 0;   // the tip flickers
      for (int pass = 0; pass < 2; pass++)
        for (int gy = 0; gy < 7; gy++)
          for (int gx = 0; gx < 5; gx++) {
            char ch = FLAME[gy][gx];
            if (ch == '.') continue;
            int dx = (ch == 't' && fl) ? (gy == 0 ? -1 : 0) : 0;
            Color c;
            if (pass == 0) c = { 12, 8, 14, 150 };                                                      // shadow
            else if (lit) c = ch == 't' ? Color{ 255, 226, 150, 255 } : ch == 'o' ? Color{ 236, 110, 44, 255 } : ch == 'i' ? Color{ 255, 170, 70, 255 } : Color{ 255, 244, 210, 255 };
            else c = ch == 'c' ? Color{ 34, 28, 38, 235 } : Color{ 74, 66, 76, 235 };                     // an empty slot: the flame in cold ash
            DrawRectangle((int)(fx + (gx + dx) * q + (pass == 0 ? q : 0)), (int)(fy + gy * q + (pass == 0 ? q : 0)), (int)q, (int)q, c);
          }
    }
  }
  if (editing) { editOverlay(); return; }
  // hover label: dark glass with a warm rim and a notch toward the stone, in the pixel type: the
  // level's number small and gilt, its name, and for a sealed one a lock
  if (hover >= 0) {
    const LevelNode& nd = nodes[hover];
    const char* named = levelName(nd.number);
    const int oldFace = ui::face();
    ui::setFace(-1);
    const char* l1 = TextFormat("LEVEL %d", nd.number);
    const char* l2 = named ? named : regs[nd.region].name;
    const int pp = pui::P();
    const float lockW = nd.open ? 0 : ui::measure("Sealed", 12).x + 9.0f * pp;
    const float w = std::round(std::max({ ui::measure(l1, 12).x, ui::measure(l2, 20).x, lockW }) + 40), h = nd.open ? 62.0f : 84.0f;
    const Vector2 p = S(nd.pos);
    const float x = std::round(std::clamp(p.x - w / 2, 8.0f, SW - w - 8));
    float y = std::round(p.y - 14 * scale - h - 8);
    const bool below = y < 70;
    if (below) y = std::round(p.y + 14 * scale + 8);
    const Rectangle r = { x, y, w, h };
    const Color glass = ui::tone({ 16, 11, 14, 215 }, { 12, 10, 22, 220 }), rim = Fade(ui::GILT, 0.45f);
    const float nx = std::clamp(p.x, x + 16, x + w - 16);
    if (below) DrawTriangle({ nx, y - 7 }, { nx + 7, y + 1 }, { nx - 7, y + 1 }, glass);
    else DrawTriangle({ nx - 7, y + h - 1 }, { nx + 7, y + h - 1 }, { nx, y + h + 7 }, glass);
    DrawRectangleRounded(r, 0.3f, 8, glass);
    DrawRectangleRoundedLinesEx(r, 0.3f, 8, 1.5f, rim);
    const float cx = x + w / 2;
    ui::text(l1, cx, y + 10, 12, nd.open ? ui::GILT : ui::DIM, 1);
    ui::text(l2, cx, y + 28, 20, nd.open ? ui::CREAM : Fade(ui::CREAM, 0.75f), 1);
    if (!nd.open) {
      const float lx = std::round(cx - lockW / 2);
      pui::glyph(pui::G_LOCK, lx + 3.0f * pp, y + 66, ui::DIM, std::max(1, pp / 2));
      ui::text("Sealed", lx + 9.0f * pp, y + 59, 12, ui::DIM);
    }
    ui::setFace(oldFace);
  }
}

void Overworld::drawStrip(float cx, float y, float w) {
  // the whole road in one bar: each land a band of its colour, a mark for every stone (lit when
  // open), and a frame round the part on screen; drag it (or click) to go there
  const float SW = (float)GetScreenWidth();
  const float h = 10, x0 = std::round(cx - w / 2);
  const Color REG[] = { { 134, 180, 92, 255 }, { 194, 182, 94, 255 }, { 75, 115, 66, 255 }, { 140, 178, 140, 255 }, { 112, 125, 132, 255 },
                        { 84, 86, 92, 255 }, { 104, 96, 80, 255 }, { 58, 50, 86, 255 }, { 50, 72, 86, 255 }, { 86, 52, 62, 255 } };
  const Rectangle back = { x0 - 12, y - 10, w + 24, h + 20 };
  DrawRectangleRounded(back, 0.5f, 8, ui::tone({ 16, 11, 14, 200 }, { 12, 10, 22, 210 }));
  DrawRectangleRoundedLinesEx(back, 0.5f, 8, 1.5f, Fade(ui::GILT, 0.4f));
  for (int i = 0; i < (int)regs.size(); i++) {
    const float a = x0 + regs[i].x0 / MAP_W * w, b = x0 + std::min((float)MAP_W, regs[i].x1) / MAP_W * w;
    const Color c = regs[i].fogged ? Color{ 60, 58, 70, 255 } : REG[i % 10];
    DrawRectangle((int)a, (int)y, (int)(b - a) - 1, (int)h, c);
  }
  for (auto& nd : nodes) DrawRectangle((int)(x0 + nd.pos.x / MAP_W * w) - 1, (int)y + 3, 2, 4, nd.open ? ui::CREAM : Color{ 30, 26, 32, 200 });
  const float vw = SW / scale / MAP_W * w, vx = x0 + scrollX / MAP_W * w;
  DrawRectangleLinesEx({ std::round(vx) - 2, y - 4, std::round(vw) + 4, h + 8 }, 2, ui::GILT);
  const Vector2 m = GetMousePosition();
  const Rectangle hit = { x0, y - 8, w, h + 16 };
  if (CheckCollisionPointRec(m, hit)) ui::markConsumed();
  if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(m, hit)) stripDrag = true;
  if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) stripDrag = false;
  if (stripDrag) { scrollX = std::clamp((m.x - x0) / w * MAP_W - SW / scale / 2, 0.0f, std::max(0.0f, MAP_W - SW / scale)); vel = 0; dragging = false; }
}

} // namespace ew
