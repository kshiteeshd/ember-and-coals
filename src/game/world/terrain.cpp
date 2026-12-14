// Terrain: raised ground in tiers (each with a cliff face where it drops toward the camera), rivers
// in their valleys with a bridge wherever a road crosses, and the sea along one edge of the land.
// Everything lives in world (screen-plane) coordinates: a plateau top is where things on it stand,
// its cliff face is a band of ground below its southern edge that nothing stands on. So towers,
// enemies and props need no lifting. Rules and reasoning: docs/TERRAIN.md.
#include "game/world/map.h"
#include "engine/core/jobs.h"
#include "engine/core/mathx.h"
#include "raylib.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace ew {

std::vector<Vector2> smoothLine(const std::vector<Vector2>& ctrl);   // map.cpp

namespace {
constexpr float K = TW / TH;   // screen y -> ground units
constexpr float FIELD_PAD_X = 480, FIELD_PAD_Y = 340;   // the field covers the painted land round the play area

float lineDist(const std::vector<Vector2>& L, Vector2 p) {
  float best = 1e9f;
  const Vector2 g = { p.x, p.y * K };
  for (size_t i = 0; i + 1 < L.size(); i++) {
    const Vector2 a = { L[i].x, L[i].y * K }, b = { L[i + 1].x, L[i + 1].y * K };
    if (std::min(a.x, b.x) - best > g.x || std::max(a.x, b.x) + best < g.x) continue;   // cheap reject
    const Vector2 ab = Vector2Subtract(b, a);
    const float t = clamp01(Vector2DotProduct(Vector2Subtract(g, a), ab) / std::max(1e-5f, Vector2DotProduct(ab, ab)));
    best = std::min(best, Vector2Distance(g, Vector2Add(a, Vector2Scale(ab, t))));
  }
  return best;
}

bool segCross(Vector2 a, Vector2 b, Vector2 c, Vector2 d, Vector2& out) {
  const Vector2 r = Vector2Subtract(b, a), s = Vector2Subtract(d, c);
  const float den = r.x * s.y - r.y * s.x;
  if (std::fabs(den) < 1e-6f) return false;
  const float t = ((c.x - a.x) * s.y - (c.y - a.y) * s.x) / den, u = ((c.x - a.x) * r.y - (c.y - a.y) * r.x) / den;
  if (t < 0 || t > 1 || u < 0 || u > 1) return false;
  out = Vector2Add(a, Vector2Scale(r, t));
  return true;
}

struct Crossing { Vector2 pos, road, river; float sinA; };

void crossings(const std::vector<Vector2>& road, const std::vector<Vector2>& river, std::vector<Crossing>& out) {
  for (size_t i = 0; i + 1 < road.size(); i++)
    for (size_t j = 0; j + 1 < river.size(); j++) {
      Vector2 x;
      if (!segCross(road[i], road[i + 1], river[j], river[j + 1], x)) continue;
      Vector2 rd = Vector2Normalize({ road[i + 1].x - road[i].x, (road[i + 1].y - road[i].y) * K });
      Vector2 vd = Vector2Normalize({ river[j + 1].x - river[j].x, (river[j + 1].y - river[j].y) * K });
      out.push_back({ x, rd, vd, std::fabs(rd.x * vd.y - rd.y * vd.x) });
    }
}
} // namespace

// ---------------------------------------------------------------- queries
float Map::shoreY(float x) const {
  return coast.shore + tnoise.fbm(x * 0.0035f, 3.7f, 3) * 80 + tnoise.fbm(x * 0.016f, 9.1f, 2) * 14;
}

float Map::seaDist(Vector2 p) const {
  if (coast.side == 0) return 1e9f;
  const float s = shoreY(p.x);
  return (coast.side == 1 ? p.y - s : s - p.y) * K;
}

float Map::riverDist(Vector2 p) const {
  float best = 1e9f;
  for (auto& rv : rivers) best = std::min(best, lineDist(rv.line, p) - rv.half);
  return best;
}

float Map::lakeRadius(const Lake& l, float a) const {
  // a few low harmonics, each with its own phase: bays and headlands, never spikes
  float k = 1;
  uint64_t h = hash64(l.shape * 2654435761ULL + 17);
  for (int n = 2; n <= 5; n++) {
    const float amp = (0.06f + 0.14f * ((h >> (n * 5)) & 31) / 31.0f) / (n * 0.55f);
    const float ph = ((h >> (n * 7 + 3)) & 255) / 255.0f * 6.2831853f;
    k += amp * std::sin(n * a + ph);
  }
  return l.r * k;
}

float Map::lakeDist(Vector2 p) const {
  float best = 1e9f;
  for (auto& l : lakes) {
    const float gx = p.x - l.c.x, gy = (p.y - l.c.y) * K;
    if (std::fabs(gx) - l.r * 1.7f > best || std::fabs(gy) - l.r * 1.7f > best) continue;
    best = std::min(best, std::sqrt(gx * gx + gy * gy) - lakeRadius(l, std::atan2(gy, gx)));
  }
  return best;
}

int Map::sculptIndex(Vector2 p) const {
  if (fgw <= 0) return -1;
  const int x = (int)((p.x - forg.x) / FCELL), y = (int)((p.y - forg.y) / FCELL);
  if (x < 0 || y < 0 || x >= fgw || y >= fgh) return -1;
  return y * fgw + x;
}

void Map::sculptAt(Vector2 p, float radius, float amount) {
  if (fgw <= 0) return;
  if (sculpt.size() != (size_t)fgw * fgh) sculpt.assign((size_t)fgw * fgh, 0);
  const int R = (int)(radius / FCELL) + 1;
  const int cx = (int)((p.x - forg.x) / FCELL), cy = (int)((p.y - forg.y) / FCELL);
  for (int y = cy - (int)(R / K) - 1; y <= cy + (int)(R / K) + 1; y++)
    for (int x = cx - R; x <= cx + R; x++) {
      if (x < 0 || y < 0 || x >= fgw || y >= fgh) continue;
      const Vector2 c = { forg.x + (x + 0.5f) * FCELL, forg.y + (y + 0.5f) * FCELL };
      const float d = groundDist(c, p) / radius;
      if (d >= 1) continue;
      int8_t& v = sculpt[(size_t)y * fgw + x];
      const float w = (1 - d * d);
      v = (int8_t)std::clamp((int)std::lround(v + amount * w * 100), -100, 100);
    }
}

float Map::fieldAt(Vector2 p) const {
  return fieldRaw(p) + tnoise.fbm(p.x * 0.035f, p.y * 0.035f * K, 2) * 0.035f;   // ragged rock edges, not smooth curves
}

float Map::fieldRaw(Vector2 p) const {
  if (field.empty()) return -9;
  const float fx = (p.x - forg.x) / FCELL - 0.5f, fy = (p.y - forg.y) / FCELL - 0.5f;
  const int x0 = std::clamp((int)std::floor(fx), 0, fgw - 2), y0 = std::clamp((int)std::floor(fy), 0, fgh - 2);
  const float tx = clamp01(fx - x0), ty = clamp01(fy - y0);
  const float* f = &field[(size_t)y0 * fgw + x0];
  const float v = lerpf(lerpf(f[0], f[1], tx), lerpf(f[fgw], f[fgw + 1], tx), ty);
  return v;
}

int Map::tierAt(Vector2 p) const {
  const float f = fieldAt(p);
  return (f > tierT[0]) + (f > tierT[1]);
}

bool Map::cliffAt(Vector2 p, float pad) const {
  if (tierT[0] > 8) return false;
  const int t0 = tierAt(p);
  for (float t = 2; t <= CLIFF * 2 + pad; t += 3) {
    const int tt = tierAt({ p.x, p.y - t });
    if (tt > t0 && t <= CLIFF * (tt - t0) + pad) return true;
  }
  return false;
}

// ---------------------------------------------------------------- generation
void Map::pickCoast(Rng& r, bool designed) {
  tnoise = Noise(subSeed(seed, 91));
  coast = {}; mTop = mBot = 46;
  const float chance = biome == Biome::Grassland ? 0.25f : biome == Biome::Heights ? 0.25f : biome == Biome::Forest ? 0.25f : 0.4f;
  if (!r.chance(chance)) return;
  if (!designed) {
    coast.side = r.chance(0.6f) ? 1 : 2;
    const float s = r.range(170, 300);
    if (coast.side == 1) { coast.shore = s; mTop = s + 100 + 170; }
    else { coast.shore = H - s; mBot = s + 100 + 170; }
    return;
  }
  // a designed level: the sea keeps to the land beyond everything the designer placed
  float lo = 1e9f, hi = -1e9f;
  auto see = [&](Vector2 p) { lo = std::min(lo, p.y); hi = std::max(hi, p.y); };
  for (auto& p : roadLine) see(p);
  for (auto& b : branches) for (auto& p : b.line) see(p);
  for (auto& p : sites) see(p);
  for (auto& p : props) see(p.pos);
  for (auto& pd : ponds) { see({ pd.c.x, pd.c.y - pd.ry }); see({ pd.c.x, pd.c.y + pd.ry }); }
  const bool north = r.chance(0.6f);
  for (int k = 0; k < 2; k++) {
    const int side = (north ^ (k == 1)) ? 1 : 2;
    if (side == 1 && lo - 300 > 140) { coast = { 1, std::min(320.0f, lo - 300) }; return; }
    if (side == 2 && hi + 300 < H - 140) { coast = { 2, std::max(H - 320.0f, hi + 300) }; return; }
  }
}

void Map::growTerrain(Rng& r) {
  tnoise = Noise(subSeed(seed, 91));
  static const float HILLS[BIOMES] = { 0.45f, 0.25f, 0.5f, 0.8f, 1.0f };   // meadow, grassland, forest, downs, heights
  static const float RIVER[BIOMES] = { 0.55f, 0.35f, 0.55f, 0.45f, 0.5f };
  hills = std::clamp(HILLS[(int)biome % BIOMES] * r.range(0.7f, 1.25f), 0.0f, 1.0f);
  rivers.clear();
  lakes.clear();
  // A lake (most levels in wet country): the widest free ground away from the play
  static const float LAKE[BIOMES] = { 0.35f, 0.2f, 0.4f, 0.25f, 0.3f };
  if (r.chance(LAKE[(int)biome % BIOMES])) {
    float bestR = 0; Vector2 bestC{};
    for (int t = 0; t < 400; t++) {
      const Vector2 c = { r.range(W * 0.1f, W * 0.9f), r.range(H * 0.08f, H * 0.92f) };
      float room = roadDist(c) - roadHalf - 60;
      room = std::min(room, heartDist(c) - 230);
      room = std::min(room, riftDist(c) - 220);
      room = std::min(room, seaDist(c) - 160);
      for (auto& pd : ponds) room = std::min(room, groundDist(pd.c, c) - pd.rx - 90);
      for (auto& s : sites) room = std::min(room, groundDist(s, c) - 70);
      for (auto& pr : props) if (pr.radius() > 0) room = std::min(room, groundDist(pr.pos, c) - pr.radius() - 40);
      if (room > bestR) { bestR = room; bestC = c; }
    }
    if (bestR > 95) {
      Lake l; l.c = bestC; l.r = std::min(bestR / 1.3f, r.range(110, 210)); l.shape = (uint32_t)r.rangei(1, 1 << 30);
      l.style = 0;
      if (l.r > 80) lakes.push_back(l);
    }
  }
  if (riverMode == 1) { River rv; rv.ctrl = riverCtrl; rv.half = 24; rv.line = smoothLine(rv.ctrl); rivers.push_back(rv); }   // the designed river
  else if (riverMode != 0 && r.chance(RIVER[(int)biome % BIOMES] + (lakes.empty() ? 0.0f : 0.15f))) {
    std::vector<std::vector<Vector2>> roads = { roadLine };
    for (auto& b : branches) roads.push_back(b.line);
    std::vector<Vector2> keep;   // things the river keeps clear of
    for (auto& p : rifts()) keep.push_back(p);
    for (auto& p : hearts()) keep.push_back(p);
    for (int tries = 0; tries < 80; tries++) {
      River rv;
      rv.half = r.range(18, 27);
      // from one edge to the other (north-south: across the roads, which run west to east), or
      // from the far edge down into the sea
      float y0 = -FIELD_PAD_Y - 40, y1 = H + FIELD_PAD_Y + 40;
      if (coast.side == 1) { y0 = H + FIELD_PAD_Y + 40; y1 = coast.shore - 160; }
      else if (coast.side == 2) { y1 = coast.shore + 160; }
      float x = r.range(W * 0.22f, W * 0.82f);
      const int n = r.rangei(6, 8);
      for (int i = 0; i <= n; i++) {
        const float t = i / (float)n;
        rv.ctrl.push_back({ x, lerpf(y0, y1, t) });
        x = std::clamp(x + r.range(-190, 190), W * 0.1f, W * 0.9f);
      }
      if (!lakes.empty() && tries % 2 == 0) {   // half the tries run the river through the lake
        const Lake& lk = lakes[0];
        size_t bi = 0; float bd = 1e9f;
        for (size_t i = 1; i + 1 < rv.ctrl.size(); i++) { const float d = std::fabs(rv.ctrl[i].y - lk.c.y); if (d < bd) { bd = d; bi = i; } }
        rv.ctrl[bi] = lk.c;
      }
      rv.line = smoothLine(rv.ctrl);
      // where it meets the roads: at least one crossing, at a good angle, away from the portals
      std::vector<Crossing> xs;
      int trunk = 0;
      for (size_t k = 0; k < roads.size(); k++) {
        const size_t before = xs.size();
        crossings(roads[k], rv.line, xs);
        if (k == 0) trunk = (int)(xs.size() - before);
      }
      if (trunk < 1 || trunk > 2 || xs.size() > 3) continue;
      bool ok = true;
      for (size_t a = 0; a < xs.size() && ok; a++) {
        if (xs[a].sinA < 0.62f) ok = false;
        for (auto& p : keep) if (groundDist(xs[a].pos, p) < 250) ok = false;
        for (auto& b : branches) if (!b.line.empty() && groundDist(xs[a].pos, b.entry ? b.line.back() : b.line.front()) < 140) ok = false;
        for (size_t c = a + 1; c < xs.size(); c++) if (groundDist(xs[a].pos, xs[c].pos) < 280) ok = false;
      }
      if (!ok) continue;
      // nowhere else near a road (no running alongside one)
      for (auto& L : roads)
        for (size_t i = 0; i < L.size() && ok; i += 2) {
          if (lineDist(rv.line, L[i]) > rv.half + roadHalf + 30) continue;
          bool nearX = false;
          for (auto& c : xs) if (groundDist(L[i], c.pos) < (rv.half + roadHalf) / c.sinA + 40) nearX = true;
          if (!nearX) ok = false;
        }
      for (auto& p : keep) if (lineDist(rv.line, p) < rv.half + 180) ok = false;
      for (auto& p : sites) if (lineDist(rv.line, p) < rv.half + 60) ok = false;
      for (auto& pr : props) if (pr.radius() > 0 && lineDist(rv.line, pr.pos) < rv.half + pr.radius() + 30) ok = false;
      for (size_t i = 0; i < rv.line.size() && ok; i += 3) if (pondDist(rv.line[i]) < 1.7f) ok = false;
      if (!ok) continue;
      rivers.push_back(rv);
      break;
    }
  }
  deriveTerrain();
}

void Map::deriveTerrain() {
  tnoise = Noise(subSeed(seed, 91));
  for (auto& rv : rivers) rv.line = smoothLine(rv.ctrl);
  // Bridges: one wherever a road (the playable roads and their run-on off the map) crosses a river.
  bridges.clear();
  {
    std::vector<const std::vector<Vector2>*> roads = { &roadLine, &roadLead, &roadTail };
    for (auto& b : branches) roads.push_back(&b.line);
    for (auto& r : roadRuns) roads.push_back(&r);
    std::vector<Crossing> xs;
    for (auto& rv : rivers) for (auto* L : roads) crossings(*L, rv.line, xs);
    for (auto& c : xs) {
      bool dup = false;
      for (auto& b : bridges) if (groundDist(b.pos, c.pos) < 40) dup = true;
      if (dup) continue;
      float half = 24; for (auto& rv : rivers) if (lineDist(rv.line, c.pos) < rv.half + 2) half = rv.half;
      Bridge b;
      b.pos = c.pos;
      b.dir = Vector2Normalize({ c.road.x, c.road.y / K });   // screen direction
      b.len = 2 * (half + 5) / std::max(0.55f, c.sinA) + 34;
      b.half = roadHalf * 0.86f;
      b.stone = world == World::Dark || (hash64(seed ^ (uint64_t)(c.pos.x * 7 + c.pos.y)) % 3 == 0);
      bridges.push_back(b);
    }
  }
  // The field: smooth hills, pressed flat near the roads, the rivers, the water, the Heartflame,
  // the rifts, the build plots and the landmarks (the play happens on the low ground; the raised
  // ground rises beside it).
  forg = { -FIELD_PAD_X, -FIELD_PAD_Y };
  fgw = (int)((W + FIELD_PAD_X * 2) / FCELL) + 2;
  fgh = (int)((H + FIELD_PAD_Y * 2) / FCELL) + 2;
  field.assign((size_t)fgw * fgh, -9.0f);
  tierT[0] = tierT[1] = 9;
  const bool carved = sculpt.size() == (size_t)fgw * fgh && std::any_of(sculpt.begin(), sculpt.end(), [](int8_t v) { return v != 0; });
  if (hills <= 0.01f && !carved) return;
  const float hk = std::clamp(hills * 2.5f, 0.0f, 1.0f);   // flat country: only hand-raised ground
  const Noise hn(subSeed(seed, 92));
  std::vector<std::pair<Vector2, float>> marks;   // landmarks keep their ground
  for (auto& pr : props) if (pr.el == Element::Structure || pr.el == Element::Relic) marks.push_back({ pr.pos, pr.radius() });
  jobs::parallelRows(0, fgh - 1, [&](int y) {
    for (int x = 0; x < fgw; x++) {
      const Vector2 p = { forg.x + (x + 0.5f) * FCELL, forg.y + (y + 0.5f) * FCELL };
      float f = hn.warped(p.x * 0.0024f, p.y * 0.0024f * K, 1.1f, 3) * 1.3f * hk;
      if (rim.z > 0) {   // the crater: a ring of high ground, the bowl inside it low
        const float u = (p.x - rim.x) / rim.z, w = (p.y - rim.y) / rim.w, q = std::sqrt(u * u + w * w), e = (q - 1) / 0.2f;
        f = f * 0.5f + 2.2f * std::exp(-e * e) - (q < 1 ? 0.8f * (1 - q) : 0.0f);
      }
      auto ramp = [](float d, float r0, float r1) { return 1 - smooth(r0, r1, d); };
      float pen = ramp(roadDist(p), roadHalf + 70, roadHalf + 170);
      pen = std::max(pen, ramp(heartDist(p), 250, 390));
      pen = std::max(pen, ramp(riftDist(p), 230, 360));
      if (!rivers.empty()) pen = std::max(pen, ramp(riverDist(p), 40, 140));
      if (!ponds.empty()) pen = std::max(pen, ramp(pondDist(p), 1.5f, 2.6f));
      if (coast.side) pen = std::max(pen, ramp(seaDist(p), 60, 190));
      if (!lakes.empty()) pen = std::max(pen, ramp(lakeDist(p), 40, 150));
      for (auto& s : sites) pen = std::max(pen, ramp(groundDist(p, s), 70, 130));
      for (auto& m : marks) pen = std::max(pen, ramp(groundDist(p, m.first), m.second + 50, m.second + 110));
      field[(size_t)y * fgw + x] = f - pen * 3;
    }
  });
  // Thresholds: the share of the play area raised grows with the hills; a second tier on high ground.
  std::vector<float> v;
  for (int y = 0; y < fgh; y++)
    for (int x = 0; x < fgw; x++) {
      const float px = forg.x + (x + 0.5f) * FCELL, py = forg.y + (y + 0.5f) * FCELL;
      if (px >= 0 && px <= W && py >= 0 && py <= H) v.push_back(field[(size_t)y * fgw + x]);
    }
  if (v.empty()) return;
  if (hills <= 0.01f) { tierT[0] = 0.5f; tierT[1] = 1.15f; }
  else {
  std::sort(v.begin(), v.end());
  auto quant = [&](float share) { return v[std::min(v.size() - 1, (size_t)((1 - share) * v.size()))]; };
  const float share1 = 0.06f + 0.2f * hills;
  tierT[0] = std::max(0.08f, quant(share1));
  tierT[1] = hills > 0.5f ? std::max(tierT[0] + 0.22f, quant(share1 * 0.3f)) : (carved ? std::max(tierT[0] + 0.6f, 1.15f) : 9.0f);
  }
  // Hand-sculpted ground (the editor's terrain brush) on top: the thresholds stay where the land's
  // own hills put them, so raising a patch makes it a tier without moving the rest.
  if (carved) for (size_t i = 0; i < field.size(); i++) field[i] += sculpt[i] * 0.012f;
  // Clean shapes: no slivers (a strip narrower than its own cliff reads as a wall, not raised
  // ground) and no crumbs. Per tier, an opening (erode, then grow back) and small pieces dropped.
  for (int t = 0; t < 2; t++) {
    const float T = tierT[t];
    if (T > 8) break;
    std::vector<uint8_t> on((size_t)fgw * fgh), er(on.size(), 0), op(on.size(), 0);
    for (size_t i = 0; i < on.size(); i++) on[i] = field[i] > T;
    const int R = 3;   // cells (36 world px)
    auto disc = [&](const std::vector<uint8_t>& src, std::vector<uint8_t>& dst, bool erode) {
      for (int y = 0; y < fgh; y++)
        for (int x = 0; x < fgw; x++) {
          bool v = erode;
          for (int dy = -R; dy <= R && v == erode; dy++)
            for (int dx = -R; dx <= R; dx++) {
              if (dx * dx + dy * dy > R * R) continue;
              const int xx = std::clamp(x + dx, 0, fgw - 1), yy = std::clamp(y + dy, 0, fgh - 1);
              if ((bool)src[(size_t)yy * fgw + xx] != erode) { v = !erode; break; }
            }
          dst[(size_t)y * fgw + x] = v;
        }
    };
    disc(on, er, true);
    disc(er, op, false);
    // drop pieces smaller than ~ 150 x 100 world px
    std::vector<int> comp(on.size(), -1), stack;
    for (size_t s0 = 0; s0 < op.size(); s0++) {
      if (!op[s0] || comp[s0] >= 0) continue;
      std::vector<size_t> cells;
      stack.assign(1, (int)s0); comp[s0] = (int)s0;
      while (!stack.empty()) {
        const int i = stack.back(); stack.pop_back(); cells.push_back(i);
        const int x = i % fgw, y = i / fgw;
        const int nb[4] = { x > 0 ? i - 1 : -1, x < fgw - 1 ? i + 1 : -1, y > 0 ? i - fgw : -1, y < fgh - 1 ? i + fgw : -1 };
        for (int n : nb) if (n >= 0 && op[n] && comp[n] < 0) { comp[n] = (int)s0; stack.push_back(n); }
      }
      if (cells.size() < 100) for (size_t c : cells) op[c] = 0;
    }
    for (size_t i = 0; i < on.size(); i++) if (on[i] && !op[i]) field[i] = std::min(field[i], T - 0.12f);
  }
  if (std::getenv("EW_TIME")) std::printf("terrain: hills %.2f coast %d rivers %d lakes %d bridges %d tiers %.2f %.2f\n", hills, coast.side, (int)rivers.size(), (int)lakes.size(), (int)bridges.size(), tierT[0], tierT[1]);
}

} // namespace ew
