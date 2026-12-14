#include "game/towers/tower_art.h"
#include "game/art/pix.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>

namespace ew {
using namespace pix3;
using pix::ramp;
using pix::rgba;

namespace {

Vector3 V(float x, float y, float z) { return { x, y, z }; }
Color dk(Color c, float k) { return { (unsigned char)(c.r * k), (unsigned char)(c.g * k), (unsigned char)(c.b * k), c.a }; }
[[maybe_unused]] Color lt(Color c, float k) { return { (unsigned char)std::min(255.0f, c.r * k), (unsigned char)std::min(255.0f, c.g * k), (unsigned char)std::min(255.0f, c.b * k), c.a }; }
int glowMat(Model& m, Col c) { Mat g; g.ramp = ramp(c); g.emissive = true; g.glow = rgba(c); return m.mat(g); }

// ---- materials with painted detail (paint sees the hit point and the primitive-local coords)
int planks(Model& m, Col c, bool vertical = false) {   // boards with dark seams
  Mat t; t.ramp = ramp(c); t.speck = 0.06f;
  t.paint = [vertical](const Hit& h, int&, Color& col, Color&) {
    float u = vertical ? (h.p.x + h.p.y) : h.p.z;
    if (std::fmod(std::abs(u) + 100, 3.2f) < 0.5f) col = dk(col, 0.86f);   // soft seams between boards
  };
  return m.mat(t);
}
int masonry(Model& m, Col c, float course = 5.5f) {   // stone courses with staggered joints (soft, so the wall reads smooth)
  Mat t; t.ramp = ramp(c); t.speck = 0.1f; t.facets = 0;
  t.paint = [course](const Hit& h, int&, Color& col, Color&) {
    float z = h.p.z + 100;
    int row = (int)(z / course);
    float along = std::atan2(h.p.y, h.p.x) * 14.0f + (row % 2) * 2.5f + h.p.x * 0.0f;
    if (std::fmod(z, course) < 0.6f) col = dk(col, 0.86f);
    else if (std::fmod(std::abs(along) + 100, 7.0f) < 0.55f) col = dk(col, 0.88f);
    else if (pix::hashf(row, (int)std::floor(along / 7.0f), 3) < 0.2f) col = dk(col, 0.96f);   // gentle stone-to-stone variation
  };
  return m.mat(t);
}
int blocks(Model& m, Col c, float course = 5.5f) {   // masonry on flat walls (boxes): joints from x/y
  Mat t; t.ramp = ramp(c); t.speck = 0.1f;
  t.paint = [course](const Hit& h, int&, Color& col, Color&) {
    float z = h.p.z + 100; int row = (int)(z / course);
    float along = h.p.x + h.p.y + (row % 2) * 3.0f;
    if (std::fmod(z, course) < 0.6f) col = dk(col, 0.86f);
    else if (std::fmod(std::abs(along) + 100, 8.0f) < 0.6f) col = dk(col, 0.88f);
    else if (pix::hashf(row, (int)std::floor(along / 8.0f), 5) < 0.2f) col = dk(col, 0.96f);
  };
  return m.mat(t);
}
int shingles(Model& m, Col c) {   // roof tiles in rows along the cone
  Mat t; t.ramp = ramp(c); t.speck = 0.05f;
  t.paint = [](const Hit& h, int&, Color& col, Color&) {
    float along = h.local.x, ang = h.local.y;
    int row = (int)(along * 9);
    if (std::fmod(along * 7, 1.0f) < 0.16f) col = dk(col, 0.86f);
    else if (std::fmod(std::abs(ang * 6 + (row % 2) * 0.5f) + 50, 1.0f) < 0.1f) col = dk(col, 0.92f);
  };
  return m.mat(t);
}
// A banner of the watch: cloth with a gold border and an emblem. Emblems: 0 the watch's flame,
// 1 fire arrows (a three-tongued blaze), 2 poison arrows (a venom drop), 3 exploding arrows (a burst).
// The banner box is narrower than tall, so u is rescaled to keep the emblem round.
int banner(Model& m, Col cloth, int emblem = 0, float aspect = 0.55f) {
  Mat t; t.ramp = ramp(cloth);
  t.paint = [emblem, aspect](const Hit& h, int&, Color& col, Color& glow) {
    float u = h.local.x, v = h.local.z;   // -1..1 across, -1..1 up
    if (std::abs(u) > 0.87f || v > 0.9f || v < -0.94f) { col = { 226, 180, 96, 255 }; return; }   // thin gold border
    float x = u * aspect * 0.62f, y = (v - 0.03f) * 0.62f;                                 // emblem space (round), the emblem large
    switch (emblem) {
      case 1: {   // fire: three tongues, red rim, orange body, yellow core
        auto tongue = [&](float cx, float top, float w) {
          float yy = (y + 0.42f) / (top + 0.42f);   // 0 at the base .. 1 at the tip
          if (yy < 0 || yy > 1) return 0.0f;
          float half = w * std::sqrt(1 - yy) * (yy < 0.25f ? std::sqrt(yy / 0.25f) * 0.4f + 0.6f : 1);
          return half - std::abs(x - cx - 0.04f * std::sin(yy * 5));
        };
        float d = std::max({ tongue(-0.13f, 0.32f, 0.12f), tongue(0, 0.58f, 0.2f), tongue(0.14f, 0.26f, 0.11f) });
        if (d > 0) {
          col = d > 0.1f ? Color{ 255, 236, 150, 255 } : d > 0.05f ? Color{ 255, 150, 50, 255 } : d > 0.022f ? Color{ 232, 64, 36, 255 } : Color{ 60, 14, 10, 255 };   // dark rim
          if (d > 0.022f) glow = { 255, 140, 60, 190 };
        }
        break; }
      case 2: {   // poison: a venom drop with a highlight, two bubbles
        float cy = -0.14f, r = 0.28f;
        float dc = std::sqrt(x * x + (y - cy) * (y - cy));
        bool in = dc < r || (y > cy && y < 0.5f && std::abs(x) < r * (0.5f - y) / (0.5f - cy));
        bool rim = in && !(dc < r - 0.07f || (y > cy && y < 0.42f && std::abs(x) < (r - 0.07f) * (0.42f - y) / (0.42f - cy)));
        if (in) { col = rim ? Color{ 22, 54, 18, 255 } : Color{ 150, 226, 80, 255 }; if (!rim) glow = { 120, 230, 80, 150 }; }
        if (in && !rim && x < -0.05f && x > -0.13f && y > cy && y < cy + 0.12f) col = { 220, 244, 170, 255 };   // highlight
        float b1 = std::hypot(x - 0.3f, y - 0.25f), b2 = std::hypot(x + 0.28f, y - 0.36f);
        if (b1 < 0.06f || b2 < 0.045f) { col = { 160, 224, 96, 255 }; glow = { 120, 230, 80, 70 }; }
        break; }
      case 3: {   // exploding: an eight-point burst, white-hot centre, flying sparks
        float a = std::atan2(y, x), d = std::hypot(x, y);
        float rr = 0.2f + 0.24f * std::pow(std::abs(std::cos(a * 4)), 4);
        if (d < rr) {
          col = d < 0.1f ? Color{ 255, 248, 220, 255 } : d < rr * 0.7f ? Color{ 255, 214, 90, 255 } : d < rr - 0.035f ? Color{ 255, 128, 40, 255 } : Color{ 70, 24, 10, 255 };   // dark rim
          if (d < rr - 0.035f) glow = { 255, 180, 80, 190 };
        } else if (d < 0.5f && std::abs(std::cos(a * 4 + 0.39f)) > 0.985f && std::fmod(d * 20, 2.0f) < 0.8f) col = { 255, 190, 80, 255 };   // sparks
        break; }
      default: {   // the watch's flame
        float fx = x * 2.4f, fy = y * 1.9f;
        float r = std::sqrt(fx * fx + std::max(0.0f, -fy) * std::max(0.0f, -fy) * 1.2f);
        bool inF = fy < 0.55f && fy > -0.5f && std::abs(fx) < (0.45f - std::max(0.0f, fy) * 0.75f) && r < 0.5f;
        if (inF) { col = fy > 0.05f ? Color{ 255, 214, 120, 255 } : Color{ 255, 150, 70, 255 }; glow = { 255, 170, 80, 120 }; }
      }
    }
  };
  return m.mat(t);
}

// ---- shared pieces
void railing(Model& m, float z, float half, int wood, float postGap = 5) {   // square railing round a deck
  for (int side = 0; side < 4; side++) {
    for (float t = -half; t <= half + 0.01f; t += postGap) {
      Vector3 p = side == 0 ? V(t, -half, z) : side == 1 ? V(t, half, z) : side == 2 ? V(-half, t, z) : V(half, t, z);
      m.cone(p, V(p.x, p.y, z + 5), 0.55f, 0.5f, wood, 0);
    }
    if (side < 2) m.box(V(0, side == 0 ? -half : half, z + 5.3f), V(half + 0.6f, 0.6f, 0.55f), 0, wood);
    else m.box(V(side == 2 ? -half : half, 0, z + 5.3f), V(0.6f, half + 0.6f, 0.55f), 0, wood);
  }
}
void lantern(Model& m, Vector3 at, int iron, int flame, float flick) {
  m.cone(V(at.x, at.y, at.z + 3.2f), V(at.x, at.y, at.z + 1.6f), 0.25f, 0.25f, iron, 0);
  m.box(at, V(1.1f, 1.1f, 1.4f), 0.785f, iron);
  m.ball(V(at.x, at.y, at.z), V(0.9f * flick, 0.9f * flick, 1.1f * flick), flame, 0);
  m.cone(V(at.x, at.y, at.z + 1.4f), V(at.x, at.y, at.z + 2.6f), 1.4f, 0.2f, iron, 0);
}
void flag(Model& m, Vector3 top, int cloth, int pole, float ph) {   // a pennant on a pole, fluttering
  m.cone(V(top.x, top.y, top.z - 14), top, 0.5f, 0.35f, pole, 0);
  m.ball(top, V(0.8f, 0.8f, 0.8f), pole, 0);
  float w = std::sin(ph * TAU) * 0.6f;
  m.box(V(top.x + 3.6f, top.y, top.z - 2.6f), V(3.4f, 0.25f, 1.6f - 0.3f * std::abs(w)), w * 0.4f, cloth);
}
void crate(Model& m, Vector3 at, float s, int wood) { m.box(V(at.x, at.y, at.z + s), V(s, s, s), 0.3f, wood); }
void barrel(Model& m, Vector3 at, int wood, int iron) {
  m.cone(at, V(at.x, at.y, at.z + 5), 2.2f, 2.2f, wood, 0);
  m.cone(V(at.x, at.y, at.z + 1.2f), V(at.x, at.y, at.z + 1.6f), 2.35f, 2.35f, iron, 0);
  m.cone(V(at.x, at.y, at.z + 3.6f), V(at.x, at.y, at.z + 4.0f), 2.35f, 2.35f, iron, 0);
}

struct Kit {   // the materials every design draws from
  int wood, darkWood, stone, stoneDark, roof, cloth, clothB, iron, flame, moss, leaf, leafDark, bark, plaster, glass, gold, rune;
};
Kit kit(Model& m, const Palette& p) {
  Kit k;
  k.wood = planks(m, mix(p.trunk, rgb(0xa8784a), 0.3f));
  k.darkWood = m.mat(ramp(mix(p.trunk, rgb(0x3a2418), 0.4f)), 0.05f);
  k.stone = masonry(m, mix(p.rock[2], rgb(0xb8ac98), 0.3f));
  k.stoneDark = m.mat(ramp(p.rock[1]), 0.12f, 6);
  k.roof = shingles(m, rgb(0x8a4a38));
  k.cloth = banner(m, rgb(0x9a2f2a));
  k.clothB = m.mat(ramp(rgb(0x2f5a8a)));
  k.iron = m.mat(ramp(rgb(0x4a4650)));
  k.flame = glowMat(m, rgb(0xffc060));
  k.moss = m.mat(ramp(p.moss), 0.2f);
  k.leaf = m.mat(ramp(p.foliage[3]), 0.22f);
  k.leafDark = m.mat(ramp(p.foliage[4]), 0.22f);
  Mat bm; bm.ramp = ramp(p.trunk); bm.speck = 0.12f;
  bm.paint = [](const Hit& h, int&, Color& col, Color&) { if (std::abs(std::sin(h.local.y * 7 + h.p.z * 0.22f)) > 0.9f) col = dk(col, 0.72f); };
  k.bark = m.mat(bm);
  k.plaster = m.mat(ramp(rgb(0xe8dcc0)), 0.04f);
  k.glass = glowMat(m, rgb(0xffcf7a));
  k.gold = m.mat(ramp(rgb(0xd8a84a)));
  Mat rm; rm.ramp = ramp(rgb(0x7a7488)); rm.speck = 0.08f; rm.facets = 8;
  rm.paint = [](const Hit& h, int&, Color& col, Color& glow) {   // a band of glowing runes
    float z = h.p.z, a = h.local.y;
    if (z > 20 && z < 26) {
      int cell = (int)std::floor((a + 3.1416f) / 0.42f);
      float fu = std::fmod((a + 3.1416f) / 0.42f, 1.0f), fz = (z - 20) / 6;
      bool on = (cell % 3 == 0 && std::abs(fu - 0.5f) < 0.12f) || (cell % 3 == 1 && std::abs(fz - 0.5f) < 0.1f && fu > 0.2f && fu < 0.8f) || (cell % 3 == 2 && std::abs(fu - fz) < 0.12f);
      if (on) { col = { 140, 220, 255, 255 }; glow = { 120, 200, 255, 200 }; }
    }
  };
  k.rune = m.mat(rm);
  return k;
}

// ================================================================ the five base designs
// Model space: texels, foot at the origin, front faces -y (toward the camera at direction 0).

// 1. Timber Watchtower: stone plinth, four posts with cross-bracing, a plank deck with railing, a
//    shingled cone roof on corner posts, a ladder, a banner, a lantern, barrels and crates.
void watchtower(Model& m, const Palette& p, float ph) {
  Kit k = kit(m, p);
  const float flick = 0.9f + 0.1f * std::sin(ph * TAU * 2);
  m.cone(V(0, 0, 0), V(0, 0, 9), 18, 16, k.stone, 0);                                   // plinth
  m.cone(V(0, 0, 9), V(0, 0, 10), 16.5f, 16, k.stoneDark, 0);                            // cap stone
  for (int sx = -1; sx <= 1; sx += 2) for (int sy = -1; sy <= 1; sy += 2)                // corner posts, leaning in
    m.cone(V(sx * 11.5f, sy * 11.5f, 10), V(sx * 9.5f, sy * 9.5f, 52), 1.9f, 1.5f, k.darkWood, 0);
  for (int side = 0; side < 4; side++) {                                                   // X-bracing, two storeys
    auto P = [&](float t, float z) { float w = 11.5f - (z - 10) / 42 * 2; return side == 0 ? V(t * w, -w, z) : side == 1 ? V(t * w, w, z) : side == 2 ? V(-w, t * w, z) : V(w, t * w, z); };
    m.cone(P(-1, 12), P(1, 30), 0.8f, 0.8f, k.darkWood, 0); m.cone(P(1, 12), P(-1, 30), 0.8f, 0.8f, k.darkWood, 0);
    m.cone(P(-1, 31), P(1, 49), 0.8f, 0.8f, k.darkWood, 0); m.cone(P(1, 31), P(-1, 49), 0.8f, 0.8f, k.darkWood, 0);
    m.cone(P(-1, 30.5f), P(1, 30.5f), 0.9f, 0.9f, k.wood, 0);                             // girt
  }
  m.box(V(0, 0, 52.5f), V(16, 16, 1.4f), 0, k.wood);                                      // deck
  for (int s = -1; s <= 1; s += 2) m.box(V(s * 15.4f, 0, 51.2f), V(0.9f, 16.2f, 0.8f), 0, k.darkWood);   // joists
  railing(m, 53.9f, 15.2f, k.darkWood);
  for (int sx = -1; sx <= 1; sx += 2) for (int sy = -1; sy <= 1; sy += 2)                // roof posts
    m.cone(V(sx * 14, sy * 14, 54), V(sx * 13.4f, sy * 13.4f, 74), 0.9f, 0.8f, k.darkWood, 0);
  m.cone(V(0, 0, 73), V(0, 0, 76), 21, 20, k.darkWood, 0);                                // eave ring
  m.cone(V(0, 0, 75.5f), V(0, 0, 93), 21, 0.6f, k.roof, 0);                               // roof
  m.cone(V(0, 0, 92), V(0, 0, 96), 0.8f, 0.2f, k.gold, 0);                                // finial
  flag(m, V(0, 0, 104), k.cloth, k.darkWood, ph);
  for (float z = 12; z < 52; z += 4) m.cone(V(-3.4f, -13.6f + (z - 10) / 42 * 2.2f, z), V(3.4f, -13.6f + (z - 10) / 42 * 2.2f, z), 0.4f, 0.4f, k.wood, 0);   // ladder rungs
  for (int s = -1; s <= 1; s += 2) m.cone(V(s * 3.6f, -14.2f, 9), V(s * 3.6f, -11.6f, 54), 0.55f, 0.55f, k.darkWood, 0);   // ladder rails
  m.box(V(-8.5f, -16.6f, 45), V(4.2f, 0.35f, 6.5f), 0, k.cloth);                         // banner from the deck
  lantern(m, V(13.4f, -14.5f, 66), k.iron, k.flame, flick);
  barrel(m, V(14, -17, 0), k.wood, k.iron); barrel(m, V(17.5f, -12, 0), k.wood, k.iron);
  crate(m, V(-15.5f, -15.5f, 0), 2.6f, k.wood); crate(m, V(-17, -10.5f, 0), 2.0f, k.wood);
  for (int i = 0; i < 5; i++) { float a = i * 1.3f + 0.4f; m.ball(V(std::cos(a) * 17, std::sin(a) * 17, 2), V(3.2f, 3.2f, 2.2f), k.moss, 0); }   // moss at the foot
  m.height = 104; m.light = V(13.4f, -14.5f, 66);
}

// 2. Stone Keep (the chosen arrow tower): a round tower of coursed stone, a flared base, corbels and
//    crenellations, arrow slits, an arched door with torches, ivy, a banner down the front, a flag.
//    Level 2 (two archers): taller; a timber hoarding gallery under the parapet; an iron-banded door;
//    a second banner. Level 3 (three archers): taller again; four stone buttresses; a corbelled
//    corner turret with its own cone roof; braziers on the front merlons; a bigger flag and a
//    gilded finial. Specialisations keep the level-3 body and change the emblem on the banners,
//    the banner cloth and the colour of the brazier fire: 1 fire, 2 poison, 3 exploding.
float keepTop(int level) { return 58.0f + (std::clamp(level, 1, 3) - 1) * 6.0f; }

void keep(Model& m, const Palette& p, float ph, int level, int spec) {
  Kit k = kit(m, p);
  level = std::clamp(level, 1, 3); if (spec) level = 3;
  const float flick = 0.9f + 0.1f * std::sin(ph * TAU * 2);
  const float H = keepTop(level);
  static const unsigned CLOTH[4] = { 0x9a2f2a, 0x7a1c16, 0x4a2c5c, 0x34302e };   // watch red, fire crimson, poison violet, burst charcoal
  int cloth = banner(m, rgb(CLOTH[spec % 4]), spec, 0.54f);
  int cloth2 = banner(m, rgb(CLOTH[spec % 4]), spec, 0.52f);
  static const unsigned FIRE[4] = { 0xffc060, 0xff7a30, 0x9aff6a, 0xfff0b0 };
  int brazierFire = glowMat(m, rgb(FIRE[spec % 4]));

  int slit = m.mat(ramp(rgb(0x6a5a50)));   // arrow slits: a warm shadow, not a black hole
  m.cone(V(0, 0, 0), V(0, 0, 7), 19, 16, k.stone, 0);                                    // battered base
  m.cone(V(0, 0, 7), V(0, 0, H), 15.5f, 13.5f, k.stone, 0);                              // drum
  m.cone(V(0, 0, H * 0.52f), V(0, 0, H * 0.52f + 1.2f), 15, 15, k.stoneDark, 0);         // string course
  for (int i = 0; i < 14; i++) { float a = i / 14.0f * TAU; m.box(V(std::cos(a) * 14.6f, std::sin(a) * 14.6f, H - 0.5f), V(1.3f, 1.0f, 1.6f), a, k.stoneDark); }   // corbels
  m.cone(V(0, 0, H + 0.5f), V(0, 0, H + 5), 17, 17, k.stone, 0);                        // parapet wall
  m.cone(V(0, 0, H + 4.6f), V(0, 0, H + 5.4f), 16, 16, k.wood, 0);                      // walkway
  const int merlons = level >= 2 ? 12 : 10;
  for (int i = 0; i < merlons; i++) { float a = (i + 0.5f) / merlons * TAU; m.box(V(std::cos(a) * 16.4f, std::sin(a) * 16.4f, H + 7), V(2.0f, 1.2f, 2.0f), a + 1.5708f, k.stone); }   // merlons
  for (int i = 0; i < 4; i++) {                                                           // arrow slits
    float a = -1.5708f + (i - 1.5f) * 0.9f;
    for (float z : { H * 0.38f, H * 0.76f }) m.box(V(std::cos(a) * 14.6f, std::sin(a) * 14.6f, z), V(0.5f, 1.2f, 3.2f), a, slit);
  }
  m.box(V(0, -15.4f, 6), V(3.4f, 1.2f, 5.2f), 0, k.darkWood);                            // door
  m.cone(V(0, -15.6f, 11), V(0, -14.4f, 11), 3.6f, 3.6f, k.darkWood, 0);                 // its arch
  m.box(V(0, -16.8f, 12), V(4.6f, 0.6f, 0.7f), 0, k.stoneDark);                          // lintel
  for (int s = -1; s <= 1; s += 2) { m.cone(V(s * 6, -16, 9), V(s * 6.4f, -17.2f, 11.5f), 0.4f, 0.5f, k.iron, 0); m.ball(V(s * 6.4f, -17.4f, 12.6f), V(0.8f * flick, 0.8f * flick, 1.2f * flick), k.flame, 0); }   // torches
  for (int i = 0; i < 9; i++) { float a = 0.35f + i * 0.09f, z = 6 + i * (H - 10) / 9 + std::sin(i * 2.1f) * 2; m.ball(V(std::cos(a) * 14.8f, std::sin(a) * 14.8f, z), V(2.2f, 2.2f, 2.6f), i % 2 ? k.leaf : k.leafDark, 0); }   // ivy
  m.box(V(-6.8f, -15.4f, H - 10), V(4.6f, 0.35f, 8.5f), -0.42f, cloth);                  // banner
  for (int i = 0; i < 4; i++) { float a = 3.6f + i * 0.5f; m.ball(V(std::cos(a) * 18, std::sin(a) * 18, 1.5f), V(3, 3, 2), k.moss, 0); }

  if (level >= 2) {
    for (int i = 0; i < 12; i++) {                                                        // timber hoarding gallery
      float a = (i + 0.5f) / 12 * TAU;
      m.box(V(std::cos(a) * 16.9f, std::sin(a) * 16.9f, H - 3.2f), V(4.3f, 1.0f, 2.4f), a + 1.5708f, k.wood);
      m.cone(V(std::cos(a) * 14.8f, std::sin(a) * 14.8f, H - 7.5f), V(std::cos(a) * 17.2f, std::sin(a) * 17.2f, H - 5.4f), 0.5f, 0.5f, k.darkWood, 0);   // brackets
    }
    for (float z : { 3.0f, 6.5f, 10.0f }) m.box(V(0, -16.7f, z), V(3.5f, 0.3f, 0.35f), 0, k.iron);   // iron bands on the door
    m.box(V(7.0f, -15.0f, H - 12), V(4.2f, 0.35f, 8.0f), 0.42f, cloth2);                 // a second banner
  }
  if (level >= 3) {
    for (int i = 0; i < 4; i++) {                                                         // buttresses
      float a = i * 1.5708f + 0.785f;
      m.box(V(std::cos(a) * 15.8f, std::sin(a) * 15.8f, 11), V(2.6f, 3.2f, 11), a, k.stone);
      m.box(V(std::cos(a) * 15.2f, std::sin(a) * 15.2f, 23), V(2.2f, 2.4f, 2.2f), a, k.stone);
    }
    const float ta = -0.62f, tx = std::cos(ta) * 16.6f, ty = std::sin(ta) * 16.6f;      // corner turret (bartizan), front right
    m.cone(V(tx * 0.9f, ty * 0.9f, H - 12), V(tx, ty, H - 4), 0.6f, 4.0f, k.stone, 0);   // corbelled underside
    m.cone(V(tx, ty, H - 4), V(tx, ty, H + 9), 4.0f, 4.0f, k.stone, 0);
    m.box(V(tx + std::cos(ta) * 3.8f, ty + std::sin(ta) * 3.8f, H + 3), V(0.4f, 0.8f, 2.4f), ta, k.iron);   // its slit
    m.cone(V(tx, ty, H + 9), V(tx, ty, H + 10), 5.0f, 4.6f, k.darkWood, 0);
    m.cone(V(tx, ty, H + 10), V(tx, ty, H + 18), 5.0f, 0.3f, k.roof, 0);                 // its cone roof
    m.cone(V(tx, ty, H + 17.5f), V(tx, ty, H + 20), 0.5f, 0.1f, k.gold, 0);
    for (int s = -1; s <= 1; s += 2) {                                                    // braziers on the front merlons
      float a = -1.5708f + s * 0.95f;
      Vector3 at = V(std::cos(a) * 16.4f, std::sin(a) * 16.4f, H + 9);
      m.cone(at, V(at.x, at.y, at.z + 1.6f), 0.8f, 1.8f, k.iron, 0);
      m.ball(V(at.x, at.y, at.z + 2.4f), V(1.4f * flick, 1.4f * flick, 1.9f * flick), brazierFire, 0);
    }
    int big = banner(m, rgb(CLOTH[spec % 4]), spec, 0.56f);
    m.box(V(0, -18.0f, H - 15.5f), V(6.2f, 0.4f, 11.0f), 0, big);                          // the great banner: its emblem says what the keep shoots
    m.box(V(0, -18.3f, H - 4.2f), V(7.0f, 0.6f, 0.5f), 0, k.darkWood);                     // its pole
    flag(m, V(-7, 7, H + 30), cloth, k.darkWood, ph);
    m.ball(V(-7, 7, H + 30.6f), V(0.9f, 0.9f, 0.9f), k.gold, 0);
  } else flag(m, V(8, 6, H + 24), k.cloth, k.darkWood, ph);
  m.height = H + 30; m.light = V(0, -17.4f, 12.6f);
}

// 3. Hollow Oak: a living oak with the watch's platform built round it, a spiral of steps, roots,
//    a door in the trunk, lanterns hung from its branches, a crown of leaves above the archers.
void oak(Model& m, const Palette& p, float ph) {
  Kit k = kit(m, p);
  const float flick = 0.9f + 0.1f * std::sin(ph * TAU * 2);
  for (int i = 0; i < 6; i++) { float a = i / 6.0f * TAU + 0.3f; m.limb({ V(std::cos(a) * 6, std::sin(a) * 6, 9), V(std::cos(a) * 13, std::sin(a) * 13, 3), V(std::cos(a) * 19, std::sin(a) * 19, 0) }, 3.2f, 1.0f, k.bark, 0); }   // roots
  m.cone(V(0, 0, 0), V(0, 0, 66), 11.5f, 7.5f, k.bark, 0);                               // trunk
  m.box(V(0, -10.8f, 6), V(2.6f, 1.2f, 4.6f), 0, k.darkWood);                            // door in the trunk
  m.ball(V(0, -10.9f, 10.4f), V(2.6f, 1.2f, 1.4f), k.darkWood, 0);
  lantern(m, V(4.6f, -12.4f, 10), k.iron, k.flame, flick);
  for (int i = 0; i < 9; i++) {                                                           // spiral steps up the trunk
    float a = -2.2f + i * 0.62f, z = 6 + i * 4.4f, r = 12.2f - i * 0.25f;
    m.box(V(std::cos(a) * r, std::sin(a) * r, z), V(2.6f, 1.6f, 0.6f), a, k.wood);
  }
  m.box(V(0, 0, 44), V(17, 17, 1.4f), 0.0f, k.wood);                                     // platform
  for (int sx = -1; sx <= 1; sx += 2) m.limb({ V(sx * 7, 0, 30), V(sx * 14, 0, 42.6f) }, 1.4f, 1.0f, k.bark, 0);   // braces from the trunk
  railing(m, 45.4f, 16.2f, k.darkWood);
  for (int i = 0; i < 5; i++) {                                                           // branches to the crown
    float a = i / 5.0f * TAU + 0.6f;
    m.limb({ V(0, 0, 60), V(std::cos(a) * 9, std::sin(a) * 9, 70), V(std::cos(a) * 16, std::sin(a) * 16, 74) }, 2.0f, 0.8f, k.bark, 0);
  }
  struct Leaf { float x, y, z, r; };
  const Leaf L[] = { { 0, 0, 82, 14 }, { -12, -4, 76, 10 }, { 12, 3, 77, 10 }, { 4, -11, 75, 9 }, { -5, 11, 78, 10 }, { 9, 10, 84, 8 }, { -10, 8, 86, 8 } };
  for (int i = 0; i < 7; i++) m.ball(V(L[i].x, L[i].y, L[i].z), V(L[i].r, L[i].r, L[i].r * 0.72f), i % 2 ? k.leaf : k.leafDark, 0);
  lantern(m, V(-14, -6, 64), k.iron, k.flame, flick); m.cone(V(-14, -6, 67.2f), V(-13, -5, 71), 0.2f, 0.2f, k.iron, 0);
  lantern(m, V(13, -9, 63), k.iron, k.flame, flick); m.cone(V(13, -9, 66.2f), V(12, -8, 71), 0.2f, 0.2f, k.iron, 0);
  m.box(V(7.5f, -17.6f, 37), V(3.6f, 0.35f, 6.2f), 0, k.cloth);                          // banner from the platform
  for (int i = 0; i < 4; i++) { float a = 0.8f + i * 1.4f; m.ball(V(std::cos(a) * 15, std::sin(a) * 15, 0.8f), V(1.2f, 1.2f, 1.6f), k.flame, 0); }   // glow-caps at the roots
  m.height = 92; m.light = V(-14, -6, 64);
}

// 4. Hearth Outpost: a stone ground floor, a jettied half-timbered upper floor with lit windows,
//    a wraparound balcony for the archers, a tiled roof on posts, a chimney with embers.
void outpost(Model& m, const Palette& p, float ph) {
  Kit k = kit(m, p);
  const float flick = 0.9f + 0.1f * std::sin(ph * TAU * 2);
  int wall = blocks(m, mix(p.rock[2], rgb(0xc8bca8), 0.4f));
  Mat tm; tm.ramp = ramp(rgb(0xe6d8b8)); tm.speck = 0.03f;   // plaster with a timber frame painted on
  tm.paint = [](const Hit& h, int&, Color& col, Color&) {
    float u = h.local.x, w = h.local.y, v = h.local.z;
    float a = std::abs(std::abs(u) > 0.98f ? w : u);
    bool beam = std::abs(v) > 0.82f || a > 0.9f || std::abs(a - 0.33f) < 0.06f || std::abs(std::abs(v) - std::abs(a * 1.7f - 0.6f)) < 0.07f;
    if (beam) col = { 92, 62, 44, 255 };
  };
  int timber = m.mat(tm);
  m.box(V(0, 0, 12), V(14, 14, 12), 0, wall);                                            // ground floor
  m.box(V(0, -14.4f, 6.5f), V(3.2f, 0.6f, 6), 0, k.darkWood);                            // door
  m.box(V(0, -15.2f, 13.6f), V(4.2f, 1.2f, 0.6f), 0, k.darkWood);                        // porch beam
  for (int s = -1; s <= 1; s += 2) m.cone(V(s * 4, -15.5f, 0), V(s * 4, -15.5f, 13), 0.5f, 0.5f, k.darkWood, 0);
  m.box(V(0, 0, 25), V(15.6f, 15.6f, 1.2f), 0, k.darkWood);                              // jetty
  m.box(V(0, 0, 36), V(15.6f, 15.6f, 10), 0, timber);                                    // upper floor
  for (int s = -1; s <= 1; s += 2) { m.box(V(s * 7, -15.8f, 37), V(2.2f, 0.4f, 2.8f), 0, k.glass); m.box(V(-15.8f, s * 7, 37), V(0.4f, 2.2f, 2.8f), 0, k.glass); }   // lit windows
  m.box(V(0, 0, 47), V(19, 19, 1.2f), 0, k.wood);                                        // balcony
  for (int sx = -1; sx <= 1; sx += 2) for (int sy = -1; sy <= 1; sy += 2) m.cone(V(sx * 17, sy * 17, 30), V(sx * 18, sy * 18, 46), 0.8f, 0.8f, k.darkWood, 0);   // brackets
  railing(m, 48.2f, 18.2f, k.darkWood);
  for (int sx = -1; sx <= 1; sx += 2) for (int sy = -1; sy <= 1; sy += 2) m.cone(V(sx * 16, sy * 16, 48), V(sx * 16, sy * 16, 70), 0.9f, 0.9f, k.darkWood, 0);   // roof posts
  m.box(V(0, 0, 70.5f), V(20.5f, 20.5f, 1.0f), 0, k.darkWood);                           // wall plate
  for (int i = 0; i < 6; i++) { float s = 22 - i * 3.6f; m.box(V(0, 0, 72 + i * 3.0f), V(s, s, 1.6f), 0, k.roof); }   // stepped tiled roof
  m.box(V(10, 7, 82), V(2.4f, 2.4f, 8), 0, wall);                                        // chimney
  m.ball(V(10, 7, 90.5f), V(1.6f * flick, 1.6f * flick, 1.0f), k.flame, 0);
  m.box(V(0, -19.4f, 43), V(4.2f, 0.35f, 5.6f), 0, k.cloth);                             // banner from the balcony
  lantern(m, V(-16, -16, 62), k.iron, k.flame, flick);
  flag(m, V(0, 0, 100), k.cloth, k.darkWood, ph);
  barrel(m, V(-17, -12, 0), k.wood, k.iron); crate(m, V(16.5f, -15, 0), 2.6f, k.wood); crate(m, V(16.5f, -15, 5.2f), 1.8f, k.wood);
  m.height = 100; m.light = V(-16, -16, 62);
}

// 5. Rune Spire: an octagonal plinth, a pillar ringed with glowing runes, a tiered eave, a round
//    deck for the archers, a pagoda roof with upturned corners, hanging lanterns and a crystal.
void spire(Model& m, const Palette& p, float ph) {
  Kit k = kit(m, p);
  const float flick = 0.9f + 0.1f * std::sin(ph * TAU * 2), pulse = 0.85f + 0.15f * std::sin(ph * TAU);
  int crystal = glowMat(m, rgb(0x9ad8ff));
  m.cone(V(0, 0, 0), V(0, 0, 4), 19, 18, k.stoneDark, 0);                                // steps
  m.cone(V(0, 0, 4), V(0, 0, 11), 16, 14, k.stone, 0);                                   // plinth
  m.cone(V(0, 0, 11), V(0, 0, 46), 9.5f, 8.5f, k.rune, 0);                               // rune pillar
  for (int i = 0; i < 8; i++) { float a = i / 8.0f * TAU; m.cone(V(std::cos(a) * 12, std::sin(a) * 12, 11), V(std::cos(a) * 9.2f, std::sin(a) * 9.2f, 40), 1.2f, 0.9f, k.stone, 0); }   // flying ribs
  m.cone(V(0, 0, 31), V(0, 0, 35), 19, 10, k.roof, 0);                                   // lower eave
  for (int i = 0; i < 4; i++) { float a = i * 1.5708f + 0.785f; m.cone(V(std::cos(a) * 17, std::sin(a) * 17, 31.5f), V(std::cos(a) * 20.5f, std::sin(a) * 20.5f, 34), 0.9f, 0.3f, k.roof, 0); }
  m.cone(V(0, 0, 45), V(0, 0, 47), 16, 16, k.wood, 0);                                   // deck
  m.cone(V(0, 0, 44), V(0, 0, 45), 15, 13, k.darkWood, 0);
  for (int i = 0; i < 16; i++) { float a = i / 16.0f * TAU; m.cone(V(std::cos(a) * 15.3f, std::sin(a) * 15.3f, 47), V(std::cos(a) * 15.3f, std::sin(a) * 15.3f, 51), 0.45f, 0.45f, k.darkWood, 0); }   // railing posts
  for (int i = 0; i < 24; i++) { float a = (i + 0.5f) / 24 * TAU; m.box(V(std::cos(a) * 15.3f, std::sin(a) * 15.3f, 51.4f), V(0.5f, 2.1f, 0.45f), a, k.gold); }   // gilded rail (segments: a capped cone would lid the deck)
  for (int i = 0; i < 4; i++) { float a = i * 1.5708f + 0.785f; m.cone(V(std::cos(a) * 13.5f, std::sin(a) * 13.5f, 47), V(std::cos(a) * 13.5f, std::sin(a) * 13.5f, 71), 0.9f, 0.8f, k.darkWood, 0); }   // roof posts
  m.cone(V(0, 0, 70), V(0, 0, 86), 22, 1.0f, k.roof, 0);                                 // pagoda roof
  for (int i = 0; i < 4; i++) {                                                           // upturned corners + lanterns
    float a = i * 1.5708f + 0.785f;
    m.cone(V(std::cos(a) * 18, std::sin(a) * 18, 72), V(std::cos(a) * 24, std::sin(a) * 24, 76), 1.2f, 0.3f, k.roof, 0);
    lantern(m, V(std::cos(a) * 21, std::sin(a) * 21, 66), k.iron, k.flame, flick);
    m.cone(V(std::cos(a) * 21, std::sin(a) * 21, 69.2f), V(std::cos(a) * 21, std::sin(a) * 21, 73), 0.2f, 0.2f, k.iron, 0);
  }
  m.cone(V(0, 0, 85), V(0, 0, 90), 1.2f, 0.6f, k.gold, 0);
  m.ball(V(0, 0, 93), V(2.2f * pulse, 2.2f * pulse, 3.4f * pulse), crystal, 0);          // crystal finial
  m.box(V(0, -10.2f, 22), V(3.0f, 0.35f, 7), 0, k.cloth);                                // banner on the pillar
  m.height = 96; m.light = V(0, 0, 93);
}

// ================================================================ the archer
// A hooded bowman: boots, trousers, tunic and belt, a cloak and hood, a quiver of arrows on the
// back, a longbow in the left hand. Frames: 0-1 idle (breathing), 2-4 nock and draw to the cheek,
// 5 release (string snaps forward, arrow gone).
void archer(Model& m, const Palette& p, int f) {
  const Col skin = rgb(0xe8b088), tunic = rgb(0x7a9a48), cloak = rgb(0x9a4e2e), trouser = rgb(0x5a4632), boot = rgb(0x3a2a20), leather = rgb(0x8a5a32);
  int sk = m.mat(ramp(skin)), tu = m.mat(ramp(tunic), 0.04f), cl = m.mat(ramp(cloak), 0.05f), tr = m.mat(ramp(trouser)), bo = m.mat(ramp(boot)), le = m.mat(ramp(leather));
  int bow = m.mat(ramp(rgb(0xc08a4a))), str = m.mat(ramp(rgb(0xe8e0d0))), fl = m.mat(ramp(rgb(0xf0ece0))), tip = m.mat(ramp(rgb(0x9a9aa6)));
  (void)p;
  const float breathe = (f <= 1) ? f * 0.15f : 0;
  float draw = f == 2 ? 0.2f : f == 3 ? 0.6f : f == 4 ? 1.0f : 0;   // how far the string is pulled
  const bool loosed = f == 5;
  // legs (archer's stance: feet apart, left foot forward)
  m.cone(V(-1.3f, -0.6f, 0.6f), V(-1.1f, -0.2f, 7), 1.05f, 1.2f, tr, 0);
  m.cone(V(1.3f, 0.6f, 0.6f), V(1.1f, 0.2f, 7), 1.05f, 1.2f, tr, 0);
  m.ball(V(-1.3f, -1.2f, 0.7f), V(1.0f, 1.5f, 0.8f), bo, 0); m.ball(V(1.3f, 0.0f, 0.7f), V(1.0f, 1.5f, 0.8f), bo, 0);
  // body
  m.cone(V(0, 0, 6.6f), V(0, 0, 13 + breathe), 2.7f, 2.3f, tu, 0);
  m.cone(V(0, 0, 8.4f), V(0, 0, 9.2f), 2.85f, 2.8f, le, 0);                                // belt
  m.cone(V(0, 1.3f, 13.2f), V(0, 2.3f, 5), 2.5f, 3.3f, cl, 0);                              // cloak down the back
  m.cone(V(1.2f, 2.5f, 8.6f), V(1.8f, 3.1f, 15.2f), 0.95f, 1.05f, le, 0);                   // quiver
  for (int i = 0; i < 3; i++) m.ball(V(1.5f + i * 0.35f, 3.0f + (i % 2) * 0.3f, 15.8f + i * 0.2f), V(0.4f, 0.4f, 0.7f), fl, 0);   // fletchings
  // head and hood
  m.ball(V(0, -0.3f, 15.4f + breathe), V(1.7f, 1.7f, 1.9f), sk, 0);
  m.ball(V(0, 0.5f, 16.0f + breathe), V(2.4f, 2.3f, 2.4f), cl, 0);                          // hood (face shows in front)
  m.cone(V(0, 1.4f, 17.2f + breathe), V(0, 3.0f, 15.0f), 1.0f, 0.2f, cl, 0);                // hood point
  // bow arm (left, -x) held out in front; the bow upright in that hand
  Vector3 bowHand = V(-3.2f, -4.6f, 12.4f);
  m.limb({ V(-2.3f, -0.2f, 12.6f), V(-2.9f, -2.6f, 12.5f), bowHand }, 0.8f, 0.65f, tu, 0);
  std::vector<Vector3> bowPts;
  for (int i = 0; i <= 8; i++) { float t = i / 8.0f, a = (t - 0.5f) * 2.4f; bowPts.push_back(V(bowHand.x, bowHand.y - 0.6f + (1 - std::cos(a)) * 2.0f * (0.6f + draw * 0.4f), bowHand.z + std::sin(a) * 6.8f)); }
  m.limb(bowPts, 0.5f, 0.4f, bow, 0);
  // draw arm (right, +x): from resting at the quiver to the cheek as the string is pulled
  Vector3 drawHand = loosed ? V(1.6f, 1.6f, 13.4f) : V(-2.8f + draw * 3.0f, -4.2f + draw * 4.0f, 12.4f + draw * 1.4f);
  if (f <= 1) drawHand = V(2.4f, -1.4f, 9.6f);   // idle: hand down by the belt
  m.limb({ V(2.3f, -0.2f, 12.6f), V(2.2f, -1.6f + draw * 1.5f, 11.4f), drawHand }, 0.75f, 0.6f, tu, 0);
  m.ball(drawHand, V(0.6f, 0.6f, 0.6f), sk, 0);
  m.ball(bowHand, V(0.6f, 0.6f, 0.6f), sk, 0);
  // bowstring: top tip -> drawing hand -> bottom tip (straight when not drawn)
  Vector3 top = bowPts.front(), bot = bowPts.back();
  Vector3 mid = (f >= 2 && f <= 4) ? drawHand : V(bowHand.x, bowHand.y + 2.4f, bowHand.z);
  m.cone(top, mid, 0.15f, 0.15f, str, 0); m.cone(mid, bot, 0.15f, 0.15f, str, 0);
  if (f >= 2 && f <= 4) {   // the nocked arrow along the bow hand
    m.cone(drawHand, V(bowHand.x, bowHand.y - 3.2f, bowHand.z), 0.2f, 0.2f, str, 0);
    m.cone(V(bowHand.x, bowHand.y - 3.2f, bowHand.z), V(bowHand.x, bowHand.y - 4.4f, bowHand.z), 0.45f, 0.05f, tip, 0);
  }
  m.height = 20; m.light = V(0, 0, 14);
}

} // namespace

// The keep's yard: the clutter of a working watch post round its foot, all at true scale (after the
// tower's height is halved). The tower turns its door to the road, so the yard keeps to the sides
// and the back corners (never the front, which would put it on the road), each piece with room
// round it: the left side holds the archery gear, the right side the stores, the back the wood.
//   Level 1: a straw archery butt with arrows in it, a barrel, a crate.
//   Level 2: + a rack of spare bows and arrow sheaves, a hay bale, a second crate.
//   Level 3: + a wood pile, a lantern post, a banner standard in the ground.
//   Fire: a brazier and coal sacks. Poison: a bubbling green cauldron and phials. Exploding: powder
//   kegs with fuses and a warning flag.
void yard(Model& m, const Palette& p, float ph, int level, int spec) {
  Kit k = kit(m, p);
  level = std::clamp(level, 1, 3); if (spec) level = 3;
  const float flick = 0.9f + 0.1f * std::sin(ph * TAU * 2);
  int straw = m.mat(ramp(rgb(0xd8b45a)), 0.25f), sack = m.mat(ramp(rgb(0x9a8462)), 0.08f);
  Mat tg; tg.ramp = ramp(rgb(0xe8dcc0));   // target face: red and white rings with a gold centre
  tg.paint = [](const Hit& h, int&, Color& col, Color&) {
    float r = h.local.z; if (h.local.x < 0.85f) return;
    col = r < 0.25f ? Color{ 236, 190, 70, 255 } : r < 0.55f ? Color{ 200, 50, 40, 255 } : r < 0.8f ? Color{ 240, 232, 214, 255 } : Color{ 190, 46, 36, 255 };
  };
  int target = m.mat(tg);
  // ---- level 1: archery butt (front left), barrel and crate (front right)
  {
    Vector3 c = V(-27, 0, 0);
    m.cone(V(c.x - 1.5f, c.y + 1.5f, 0), V(c.x - 0.6f, c.y + 0.6f, 7), 0.5f, 0.5f, k.darkWood, 0);   // its stand
    m.cone(V(c.x + 1.2f, c.y + 1.5f, 0), V(c.x + 0.4f, c.y + 0.6f, 7), 0.5f, 0.5f, k.darkWood, 0);
    m.cone(V(c.x, c.y + 0.8f, 7.5f), V(c.x, c.y - 1.4f, 7.5f), 4.2f, 4.2f, target, 0);             // the butt, facing the camera
    for (int i = 0; i < 3; i++) m.cone(V(c.x - 1 + i * 1.1f, c.y - 1.2f, 7 + (i % 2) * 1.6f), V(c.x - 1.4f + i * 1.3f, c.y - 4.2f, 8 + (i % 2) * 1.2f), 0.18f, 0.18f, k.wood, 0);   // arrows in it
  }
  barrel(m, V(26, -1, 0), k.wood, k.iron);
  crate(m, V(27, 8, 0), 2.6f, k.wood);
  if (level >= 2) {
    // a rack of spare bows and arrow sheaves (left side)
    Vector3 r = V(-25, 13, 0);
    m.cone(V(r.x, r.y - 4, 0), V(r.x, r.y - 4, 8), 0.5f, 0.5f, k.darkWood, 0);
    m.cone(V(r.x, r.y + 4, 0), V(r.x, r.y + 4, 8), 0.5f, 0.5f, k.darkWood, 0);
    m.box(V(r.x, r.y, 7.6f), V(0.5f, 4.6f, 0.4f), 0, k.darkWood);
    for (int i = 0; i < 3; i++) m.limb({ V(r.x - 0.6f, r.y - 2.5f + i * 2.4f, 1), V(r.x - 1.6f, r.y - 2.5f + i * 2.4f, 4.5f), V(r.x - 0.8f, r.y - 2.5f + i * 2.4f, 8) }, 0.3f, 0.25f, k.gold, 0);   // bows
    for (int i = 0; i < 2; i++) { Vector3 s = V(r.x + 2.6f, r.y - 2 + i * 4, 0); m.cone(s, V(s.x, s.y, 5), 1.0f, 1.4f, k.wood, 0); m.ball(V(s.x, s.y, 5.6f), V(1.3f, 1.3f, 0.8f), m.mat(ramp(rgb(0xf0ece0))), 0); }   // arrow sheaves
    m.box(V(-14, 22, 2.2f), V(3.6f, 2.4f, 2.2f), 0.2f, straw);                             // hay bale (back left)
    m.box(V(-14, 22, 2.2f), V(3.7f, 0.25f, 2.3f), 0.2f, k.darkWood);                       // its twine
    crate(m, V(22, 16, 0), 2.0f, k.wood); crate(m, V(27, 8, 5.2f), 1.6f, k.wood);
  }
  if (level >= 3) {
    for (int i = 0; i < 5; i++) { float z = 1 + (i < 3 ? 0 : 2) , y = 14 + (i % 3) * 2.2f + (i < 3 ? 0 : 1.1f); m.cone(V(8, y + 8, z), V(15, y + 8, z), 1.1f, 1.1f, k.bark, 0); }   // wood pile (back right)
    m.cone(V(-29, -9, 0), V(-29, -9, 14), 0.5f, 0.45f, k.darkWood, 0);                     // lantern post (front left corner, wide of the door)
    m.box(V(-27.6f, -9, 13.8f), V(1.6f, 0.3f, 0.3f), 0, k.darkWood);
    lantern(m, V(-26.4f, -9, 11), k.iron, k.flame, flick);
  }
  // ---- specialisation gear (front centre-right, beside the door)
  if (spec == 1) {   // fire: a brazier and sacks of coal
    Vector3 b = V(28, -11, 0);
    for (int i = 0; i < 3; i++) { float a = i * TAU / 3; m.cone(V(b.x + std::cos(a) * 2.2f, b.y + std::sin(a) * 2.2f, 0), V(b.x + std::cos(a) * 1.4f, b.y + std::sin(a) * 1.4f, 4), 0.35f, 0.3f, k.iron, 0); }
    m.cone(V(b.x, b.y, 4), V(b.x, b.y, 6), 1.4f, 2.6f, k.iron, 0);
    int fire = glowMat(m, rgb(0xff7a30));
    m.ball(V(b.x, b.y, 7.4f), V(2.0f * flick, 2.0f * flick, 2.8f * flick), fire, 0);
    for (int i = 0; i < 2; i++) { m.ball(V(33.5f, -7 + i * 3, 2), V(2, 1.8f, 2.4f), sack, 0); m.ball(V(33.5f, -7 + i * 3, 4.4f), V(1.2f, 1.1f, 0.6f), m.mat(ramp(rgb(0x2a2420))), 0); }
  } else if (spec == 2) {   // poison: a cauldron bubbling green, phials on a crate
    Vector3 b = V(28, -11, 0);
    m.cone(V(b.x, b.y, 0.5f), V(b.x, b.y, 4.5f), 2.4f, 3.0f, k.iron, 0);
    int venom = glowMat(m, rgb(0x8aff5a));
    m.cone(V(b.x, b.y, 4.2f), V(b.x, b.y, 4.6f), 2.6f, 2.6f, venom, 0);
    m.ball(V(b.x + 0.8f, b.y - 0.5f, 5.0f + 0.6f * std::sin(ph * TAU)), V(0.7f, 0.7f, 0.7f), venom, 0);   // a bubble
    crate(m, V(33, -6, 0), 2.0f, k.wood);
    int glass = glowMat(m, rgb(0x6ad84a));
    for (int i = 0; i < 3; i++) m.cone(V(32 + i * 1.2f, -6.6f, 4), V(32 + i * 1.2f, -6.6f, 6), 0.45f, 0.25f, glass, 0);
  } else if (spec == 3) {   // exploding: powder kegs with fuses and a warning flag
    for (int i = 0; i < 3; i++) {
      Vector3 b = i < 2 ? V(27 + i * 4.6f, -11, 0) : V(29.3f, -11, 5);
      m.cone(b, V(b.x, b.y, b.z + 4.4f), 1.9f, 1.9f, m.mat(ramp(rgb(0x3a3230))), 0);
      m.cone(V(b.x, b.y, b.z + 1.1f), V(b.x, b.y, b.z + 1.5f), 2.0f, 2.0f, k.iron, 0);
      m.box(V(b.x, b.y - 1.95f, b.z + 2.6f), V(0.9f, 0.1f, 0.9f), 0, m.mat(ramp(rgb(0xe8c040))));   // a yellow mark
      m.cone(V(b.x, b.y, b.z + 4.4f), V(b.x + 0.8f, b.y, b.z + 6), 0.15f, 0.15f, m.mat(ramp(rgb(0xd8c8a0))), 0);   // fuse
    }
    flag(m, V(34, -5, 14), banner(m, rgb(0x34302e), 3, 0.6f), k.darkWood, ph);
  }
  // trodden earth and a few tufts round it all
  for (int i = 0; i < 6; i++) { float a = 0.4f + i * 1.05f; m.ball(V(std::cos(a) * 26, std::sin(a) * 26, 0.6f), V(1.6f, 1.6f, 1.4f), k.leaf, 0); }
}

// Every tower keeps its footprint (radius) and is brought down to the standard tower height
// (TOWER_SCALE): heights halve, widths stay, so the walls and crew stay readable. Round parts
// that are not built along the vertical (balls, horizontal cones) keep their shape.
void scaleModel(Model& m, float k) {
  for (auto& pr : m.prims) {
    pr.a.z *= k; pr.b.z *= k;
    if (pr.kind == Kind::Box) pr.r.z *= k;
  }
  for (auto& o : m.overlays) o.at.z *= k;
  m.height *= k; m.light.z *= k;
}

// ================================================================ the Cinder Mortar
// Five designs to choose from (base and gun go together):
//   0 Furnace Drum:  a squat brick drum with a furnace mouth; a black iron mortar on a turntable
//   1 Beehive Kiln:  a domed brick kiln with a chimney; a bronze mortar seated in its crown
//   2 Coal Sling:    the brick drum with a timber deck; a little sling-arm engine that flings coal
//   3 Bombard Bastion: a square stone bastion; a long banded bronze bombard on a sled
//   4 Ember Drake:   the brick drum; a cast-bronze drake's head that spits the coal
// The gun is a separate sprite that turns on the deck (frames: loaded, firing, settling). Levels
// and specialisations build on the chosen design (more hoops, a chimney, braziers, two barrels).
const char* mortarDesignName(int d) {
  static const char* N[] = { "Furnace Drum", "Beehive Kiln", "Coal Sling", "Bombard Bastion", "Ember Drake" };
  return N[((d % MORTAR_DESIGNS) + MORTAR_DESIGNS) % MORTAR_DESIGNS];
}
float mortarTop(int level, int design) {
  const float base = design == 1 ? 40.0f : design == 3 ? 36.0f : 28.0f;   // the Furnace Drum: a short drum
  return base + (std::clamp(level, 1, 3) - 1) * 4.0f;
}

namespace {
struct MortarKit { Kit k; int fire, brick, soot, coal, bronze; };
MortarKit mortarKit(Model& m, const Palette& p, int spec) {
  MortarKit q{ kit(m, p), 0, 0, 0, 0, 0 };
  static const unsigned FIRE[3] = { 0xff8a3c, 0xffc458, 0xff4a1c };
  q.fire = glowMat(m, rgb(FIRE[spec % 3]));
  q.brick = masonry(m, mix(rgb(0x9a5a40), p.rock[2], 0.2f), 4.0f);
  q.soot = m.mat(ramp(rgb(0x3a3232)), 0.06f);
  q.coal = m.mat(ramp(rgb(0x2e2a2a)), 0.08f, 6);
  q.bronze = m.mat(ramp(rgb(0xa8743a)), 0.02f);
  return q;
}
// A furnace mouth on the front wall at radius r: a sooty arch over a glowing grate.
void furnaceMouth(Model& m, const MortarKit& q, float r, float flick) {
  m.box(V(0, -r + 0.9f, 7.5f), V(5.0f, 1.6f, 6.0f), 0, q.soot);
  m.cone(V(0, -r + 0.6f, 13.4f), V(0, -r + 2.3f, 13.4f), 5.0f, 5.0f, q.soot, 0);
  m.box(V(0, -r + 0.0f, 7.4f), V(3.8f, 0.6f, 4.6f), 0, q.fire);
  m.ball(V(0, -r - 0.3f, 5.0f), V(3.0f * flick, 0.8f, 2.0f * flick), q.fire, 0);
  for (int i = -2; i <= 2; i++) m.box(V(i * 1.5f, -r - 0.8f, 7.4f), V(0.35f, 0.45f, 5.0f), 0, q.k.iron);
  m.box(V(0, -r - 1.0f, 1.2f), V(6.0f, 2.0f, 1.2f), 0, q.k.stoneDark);
}
void chimney(Model& m, const MortarKit& q, Vector3 at, float h, float flick) {
  m.cone(at, V(at.x, at.y, at.z + h), 3.4f, 3.0f, q.brick, 0);
  m.cone(V(at.x, at.y, at.z + h), V(at.x, at.y, at.z + h + 1), 3.6f, 3.6f, q.k.stoneDark, 0);
  m.ball(V(at.x, at.y, at.z + h + 1.2f), V(1.8f * flick, 1.8f * flick, 0.9f), q.fire, 0);
}
} // namespace

void mortarBody(Model& m, const Palette& p, float ph, int level, int spec, int design) {
  MortarKit q = mortarKit(m, p, spec);
  const Kit& k = q.k;
  level = std::clamp(level, 1, 3); if (spec) level = 3;
  const float flick = 0.88f + 0.12f * std::sin(ph * TAU * 2);
  const float H = mortarTop(level, design);
  if (design == 1) {                                                                       // ---- Beehive Kiln
    m.cone(V(0, 0, 0), V(0, 0, 7), 21, 19.5f, k.stone, 0);
    m.ball(V(0, 0, 7), V(18.5f, 18.5f, H - 7), q.brick, 0);                                // the dome
    m.cone(V(0, 0, H - 3.5f), V(0, 0, H + 0.6f), 8.6f, 8.0f, k.iron, 0);                   // the crown collar the gun sits in
    m.cone(V(0, 0, 11), V(0, 0, 12.2f), 18.9f, 18.6f, k.iron, 0);                          // an iron hoop round its waist
    furnaceMouth(m, q, 18.6f, flick);
    chimney(m, q, V(-11, 9, 12), H - 4, flick);
    for (int i = 0; i < 3; i++) { float a = 0.4f + i * 0.5f; m.box(V(std::cos(a) * 18, std::sin(a) * 18, 2.5f), V(2.4f, 1.2f, 2.5f), a, k.wood); }   // a stack of firewood behind
  } else if (design == 3) {                                                                // ---- Bombard Bastion
    m.box(V(0, 0, 4), V(19, 19, 4), 0.785f, k.stone);                                     // battered plinth (set diamond-wise: a corner to the front)
    m.box(V(0, 0, 4 + (H - 4) / 2), V(16.5f, 16.5f, (H - 4) / 2), 0.785f, blocks(m, mix(rgb(0xa89a86), p.rock[2], 0.3f)));
    m.box(V(0, 0, H + 1), V(17.4f, 17.4f, 1), 0.785f, k.stoneDark);                       // the parapet's base
    for (int i = 0; i < 8; i++) {                                                         // merlons at the corners and between
      float a = i / 8.0f * TAU, rr = i % 2 ? 22.0f : 16.0f;
      m.box(V(std::cos(a) * rr, std::sin(a) * rr, H + 3.4f), V(2.0f, 2.0f, 1.6f), 0.785f, k.stone);
    }
    m.cone(V(0, 0, H + 2), V(0, 0, H + 2.6f), 13, 13, q.soot, 0);                          // sooty deck
    furnaceMouth(m, q, 23.0f, flick);                                                      // at the front corner
    m.box(V(-9, -15.4f, H - 12), V(3.2f, 0.4f, 6.0f), -0.785f, banner(m, rgb(0x8a3a1c), 1, 0.55f));   // a banner on the front-left face
  } else {                                                                                  // ---- the brick drum (Furnace Drum, Coal Sling, Ember Drake)
    m.cone(V(0, 0, 0), V(0, 0, 8), 21, 18.5f, k.stone, 0);
    m.cone(V(0, 0, 8), V(0, 0, H), 17.5f, 16, q.brick, 0);
    m.cone(V(0, 0, H * 0.55f), V(0, 0, H * 0.55f + 1.6f), 17.6f, 17.6f, design == 4 ? q.bronze : k.iron, 0);
    m.cone(V(0, 0, H), V(0, 0, H + 2.4f), 18.2f, 18.2f, design == 4 ? q.bronze : k.iron, 0);
    m.cone(V(0, 0, H + 2.4f), V(0, 0, H + 3.0f), 16.6f, 16.6f, design == 2 ? k.wood : q.soot, 0);   // the deck (the sling's is planked)
    furnaceMouth(m, q, 17.5f, flick);
    if (design == 2) for (int i = 0; i < 8; i++) { float a = i / 8.0f * TAU; m.cone(V(std::cos(a) * 16.4f, std::sin(a) * 16.4f, H + 2.4f), V(std::cos(a) * 16.4f, std::sin(a) * 16.4f, H + 6), 0.5f, 0.45f, k.darkWood, 0); }   // a timber rail
    if (design == 4) for (int i = 0; i < 6; i++) { float a = i / 6.0f * TAU + 0.5f; m.ball(V(std::cos(a) * 17.8f, std::sin(a) * 17.8f, H + 1.2f), V(1.0f, 1.0f, 1.0f), q.bronze, 0); }   // bronze studs on the rim
  }
  const float R = design == 3 ? 17.0f : design == 1 ? 18.0f : 17.0f;
  if (level >= 2) {
    if (design != 0 && design != 1 && design != 3) for (float z : { H * 0.3f, H * 0.82f }) m.cone(V(0, 0, z), V(0, 0, z + 1.2f), 17.4f, 17.2f, k.iron, 0);   // more hoops
    if (design != 0) {                                                                    // bellows by the furnace
      m.box(V(-9.5f, -R - 1.4f, 4.5f), V(3.2f, 0.4f, 2.0f), 0.2f, k.wood);
      m.ball(V(-9.5f, -R, 4.5f), V(3.0f, 1.4f, 1.8f), m.mat(ramp(rgb(0x6a4a34)), 0.05f), 0);
    }
    if (design != 1) chimney(m, q, V(-8, 10, H - 4), 16, flick);
  }
  if (level >= 3) {
    if (design != 3) for (int i = 0; i < 4; i++) { float a = i * 1.5708f + 0.785f; m.box(V(std::cos(a) * (R + 0.2f), std::sin(a) * (R + 0.2f), 10), V(2.6f, 3.4f, 10), a, k.stone); }   // buttresses
    for (int s = -1; s <= 1; s += 2) {                                                    // braziers on the rim
      float a = -1.5708f + s * 1.05f;
      Vector3 at = V(std::cos(a) * R, std::sin(a) * R, H + (design == 1 ? -6.0f : 2.4f));
      m.cone(at, V(at.x, at.y, at.z + 1.6f), 0.8f, 1.8f, k.iron, 0);
      m.ball(V(at.x, at.y, at.z + 2.4f), V(1.4f * flick, 1.4f * flick, 1.9f * flick), q.fire, 0);
    }
  }
  static const unsigned CLOTH[3] = { 0x8a3a1c, 0x9a7a2a, 0x6a1a14 };
  if (design != 3) flag(m, V(10, 9, H + 22), banner(m, rgb(CLOTH[spec % 3]), 1, 0.6f), k.darkWood, ph);
  m.height = H + 26; m.light = V(0, -R - 0.6f, 7);
}

// The yard (built at true size, after the body is brought to the standard height): a coal bunker,
// a shovel, a pyramid of shot; specialisation gear.
void mortarYard(Model& m, const Palette& p, float ph, int level, int spec, int design) {
  Kit k = kit(m, p);
  level = std::clamp(level, 1, 3); if (spec) level = 3;
  const float flick = 0.88f + 0.12f * std::sin(ph * TAU * 2);
  const int coal = m.mat(ramp(rgb(0x2e2a2a)), 0.08f, 6);
  const int live = glowMat(m, rgb(0xff7a30));
  const float push = design == 3 ? 3.0f : 0;   // the bastion is wider at its corners
  Vector3 b = V(19 + push, -13 - push * 0.5f, 0);                                          // coal bunker (front right)
  m.box(V(b.x, b.y, 2.6f), V(4.6f, 3.6f, 2.6f), 0.45f, k.wood);
  for (int i = 0; i < 8; i++) m.ball(V(b.x - 2.6f + (i % 4) * 1.7f, b.y - 1.4f + (i / 4) * 2.4f, 5.4f + (i % 3) * 0.5f), V(1.5f, 1.5f, 1.2f), coal, 0);
  m.ball(V(b.x + 0.4f, b.y - 0.6f, 6.6f), V(0.8f * flick, 0.8f * flick, 0.7f), live, 0);
  m.cone(V(b.x - 6, b.y - 3.4f, 0.4f), V(b.x - 5.4f, b.y - 4.0f, 9.5f), 0.3f, 0.3f, k.darkWood, 0);   // a shovel leaning on it
  m.box(V(b.x - 6.1f, b.y - 3.3f, 1.4f), V(1.1f, 0.2f, 1.4f), 0.45f, k.iron);
  Vector3 s = V(-20 - push, -11 - push * 0.5f, 0);                                          // a pyramid of shot (front left)
  for (int row = 0; row < 3; row++)
    for (int i = 0; i < 3 - row; i++) m.ball(V(s.x - 2 + i * 2.2f + row * 1.1f, s.y, 1.6f + row * 2.6f), V(1.5f, 1.5f, 1.5f), coal, 0);
  if (level >= 2 && design != 0) for (int i = 0; i < 5; i++) m.ball(V(-22 + (i % 3) * 2.4f, 4 + (i / 3) * 2.4f, 1.4f), V(1.6f, 1.6f, 1.3f), coal, 0);   // a second heap
  if (spec == 1) {   // Cluster Shell: racks of round, polished shot
    int polish = m.mat(ramp(rgb(0x4a4450)), 0.0f);
    for (int r = 0; r < 2; r++) {
      m.box(V(24, 2 + r * 6, 3.0f), V(1.6f, 2.8f, 0.3f), 0, k.darkWood);
      for (int i = 0; i < 3; i++) m.ball(V(24, 0.4f + r * 6 + i * 1.6f, 4.2f), V(0.9f, 0.9f, 0.9f), polish, 0);
    }
  } else if (spec == 2) {   // Slag Pit: a stone trough of cooling slag
    m.box(V(12, -24, 1.6f), V(4.2f, 2.4f, 1.6f), 0.2f, k.stoneDark);
    m.box(V(12, -24, 3.1f), V(3.4f, 1.7f, 0.2f), 0.2f, glowMat(m, rgb(0xd8481a)));
  }
  if (design == 0) {   // the Furnace Drum's yard, kept simple: two banners flanking the furnace
    static const unsigned CLOTH[3] = { 0x9a3420, 0xa8842a, 0x6a1a14 };
    const int flagCloth = banner(m, rgb(CLOTH[spec % 3]), 1, 0.5f);
    for (int s2 = -1; s2 <= 1; s2 += 2) {
      Vector3 at = V(s2 * 13.5f, -21, 0);
      m.cone(at, V(at.x, at.y, 17), 0.45f, 0.4f, k.darkWood, 0);
      m.box(V(at.x, at.y, 16.4f), V(3.0f, 0.3f, 0.3f), 0, k.darkWood);
      m.ball(V(at.x, at.y, 17.4f), V(0.6f, 0.6f, 0.6f), k.gold, 0);
      const float sway = 0.12f * std::sin(ph * TAU + s2);
      m.box(V(at.x, at.y - 0.4f, 11.6f), V(2.6f, 0.25f, 4.6f), sway, flagCloth);
    }
  }
  for (int i = 0; i < 3; i++) { float a = 0.6f + i * 1.1f; m.ball(V(std::cos(a) * 27, std::sin(a) * 27, 0.6f), V(1.6f, 1.6f, 1.4f), k.leaf, 0); }   // tufts behind, never in front of the furnace
}

// The guns. Model space: the gun's foot at the origin, aiming toward -y. Frames: 0 loaded,
// 1 firing (thrown back, a puff), 2 settling. Level 3 (and the specialisations) doubles the barrel.
void mortarGun(Model& m, const Palette& p, int level, int spec, int f, int design) {
  MortarKit q = mortarKit(m, p, spec);
  const Kit& k = q.k;
  level = std::clamp(level, 1, 3); if (spec) level = 3;
  const float recoil = f == 1 ? 2.4f : f == 2 ? 1.0f : 0;
  const int smoke = m.mat(ramp(rgb(0x8a8480)), 0.0f);
  const int n = level >= 3 ? 2 : 1;
  const int iron = m.mat(ramp(rgb(level >= 2 ? 0x34323a : 0x403c46)), 0.02f);
  const int band = level >= 2 ? k.gold : k.iron;
  // a tube: from its pivot P, tilted up by `pitch` toward -y; returns points along it
  auto tube = [&](float bx, float pitch, float len, float r, float rMouth, int mat, int bandMat, bool chamber) {
    const float cs = std::cos(pitch), sn = std::sin(pitch);
    const Vector3 P = V(bx, 1.2f + recoil * cs, 6.0f - recoil * sn);
    auto along = [&](float d) { return V(P.x, P.y - cs * d, P.z + sn * d); };
    m.cone(V(bx - r - 1.2f, P.y, P.z), V(bx + r + 1.2f, P.y, P.z), 0.9f, 0.9f, k.iron, 0); // trunnions
    if (chamber) m.cone(along(-3.0f), along(0.5f), r * 0.8f, r * 1.1f, mat, 0);            // a narrower powder chamber
    else m.ball(along(-0.6f), V(r + 0.5f, r + 0.5f, r + 0.5f), mat, 0);                    // a round breech
    m.cone(along(0), along(len), r, r * 0.92f, mat, 0);
    m.cone(along(len - 1.6f), along(len + 0.4f), rMouth, rMouth, mat, 0);                  // the mouth
    for (float d : { len * 0.35f, len * 0.7f }) m.cone(along(d), along(d + 0.9f), r + 0.35f, r + 0.35f, bandMat, 0);
    m.ball(along(len - 0.6f), V(rMouth * 0.7f, rMouth * 0.7f, rMouth * 0.5f), q.coal, 0);   // a black coal in its mouth
    m.ball(along(len - 0.2f), V(rMouth * 0.25f, rMouth * 0.25f, rMouth * 0.2f), q.fire, 0);// a single ember showing on it
    if (f == 1) { m.ball(along(len + 3.0f), V(rMouth * 1.2f, rMouth * 1.2f, rMouth), smoke, 0); m.ball(along(len + 1.2f), V(rMouth * 0.6f, rMouth * 0.6f, rMouth * 0.5f), q.fire, 0); }   // a puff and a flash
    if (f == 2) m.ball(along(len + 5.0f), V(rMouth * 1.4f, rMouth * 1.4f, rMouth * 1.1f), smoke, 0);
  };
  auto turntable = [&](float r, int mat) { m.cone(V(0, 0, 0), V(0, 0, 1.8f), r, r, mat, 0); m.cone(V(0, 0, 1.8f), V(0, 0, 2.4f), r - 0.7f, r - 0.7f, k.iron, 0); };
  switch (design % MORTAR_DESIGNS) {
    case 1: {   // Beehive Kiln: a bronze mortar seated in the crown, steep
      m.cone(V(0, 0, 0), V(0, 0, 2.2f), 7.6f, 7.2f, q.bronze, 0);
      for (int b = 0; b < n; b++) tube(n == 2 ? (b ? 3.4f : -3.4f) : 0, 1.05f, 10.5f, 3.2f, 4.0f, q.bronze, band, false);
      m.height = 22; break; }
    case 2: {   // Coal Sling: a timber frame and a throwing arm with a cup
      turntable(9.5f, k.darkWood);
      for (int s = -1; s <= 1; s += 2) {                                                    // two A-frames
        m.cone(V(s * 4.5f, -4, 2.4f), V(s * 4.5f, 0, 12), 0.6f, 0.5f, k.wood, 0);
        m.cone(V(s * 4.5f, 4, 2.4f), V(s * 4.5f, 0, 12), 0.6f, 0.5f, k.wood, 0);
      }
      m.cone(V(-5.5f, 0, 12), V(5.5f, 0, 12), 0.7f, 0.7f, k.iron, 0);                     // the axle
      const int arms = n;
      for (int b = 0; b < arms; b++) {
        const float bx = arms == 2 ? (b ? 1.8f : -1.8f) : 0;
        // the arm's angle from upright: cocked back (0), thrown forward (1), coming back (2)
        const float a = f == 0 ? 2.2f : f == 1 ? -0.5f : 0.9f, ca = std::cos(a), sa = std::sin(a);
        Vector3 hub = V(bx, 0, 12), tip = V(bx, sa * 11, 12 + ca * 11), tail = V(bx, -sa * 4, 12 - ca * 4);
        m.cone(tail, tip, 0.7f, 0.5f, k.wood, 0);
        m.box(V(tail.x, tail.y, tail.z), V(1.6f, 1.6f, 1.6f), a, k.iron);                    // the counterweight
        m.ball(tip, V(1.8f, 1.8f, 1.0f), k.darkWood, 0);                                      // the cup
        if (f == 0) { m.ball(V(tip.x, tip.y, tip.z + 0.8f), V(1.5f, 1.5f, 1.4f), q.coal, 0); m.ball(V(tip.x, tip.y - 0.6f, tip.z + 1.6f), V(0.4f, 0.4f, 0.4f), q.fire, 0); }
        (void)hub;
      }
      m.height = 26; break; }
    case 3: {   // Bombard Bastion: a long banded bombard on a wooden sled, low and level
      turntable(10, k.darkWood);
      m.box(V(0, 2, 3.4f), V(5.5f, 7, 1.2f), 0, k.wood);                                   // the sled
      for (int b = 0; b < n; b++) tube(n == 2 ? (b ? 3.8f : -3.8f) : 0, 0.55f, 16, 2.8f, 3.6f, q.bronze, k.iron, true);
      m.height = 20; break; }
    case 4: {   // Ember Drake: a cast-bronze drake's head on a curling neck, jaws open
      turntable(9.5f, k.darkWood);
      for (int b = 0; b < n; b++) {
        const float bx = n == 2 ? (b ? 4.2f : -4.2f) : 0, back = recoil * 0.6f;
        m.limb({ V(bx, 3 + back, 2.4f), V(bx, 2.6f + back, 8), V(bx, -1 + back, 12.5f), V(bx, -4.5f + back, 14) }, 3.0f, 2.4f, q.bronze, 0);   // the neck
        Vector3 hd = V(bx, -6.5f + back, 15);
        m.ball(hd, V(3.0f, 4.2f, 2.6f), q.bronze, 0);                                        // the head
        m.ball(V(bx, hd.y - 4.0f, hd.z + 0.4f), V(2.2f, 2.6f, 1.2f), q.bronze, 0);           // the upper jaw (snout)
        m.ball(V(bx, hd.y - 3.4f, hd.z - 2.2f), V(1.9f, 2.4f, 0.9f), q.bronze, 0);           // the lower jaw, dropped open
        m.ball(V(bx, hd.y - 3.6f, hd.z - 0.9f), V(1.3f, 1.6f, 0.8f), q.soot, 0);             // the dark of its mouth
        m.ball(V(bx, hd.y - 4.0f, hd.z - 0.9f), V(0.7f, 0.7f, 0.5f), q.fire, 0);             // an ember on its tongue
        for (int s = -1; s <= 1; s += 2) {
          m.cone(V(bx + s * 1.8f, hd.y + 1, hd.z + 1.8f), V(bx + s * 2.6f, hd.y + 4.6f, hd.z + 4.4f), 0.8f, 0.15f, k.darkWood, 0);   // horns swept back
          m.ball(V(bx + s * 2.0f, hd.y - 1.8f, hd.z + 1.2f), V(0.5f, 0.5f, 0.5f), q.fire, 0); // eyes
        }
        if (f == 1) { m.ball(V(bx, hd.y - 8, hd.z), V(2.6f, 2.6f, 2.2f), smoke, 0); m.ball(V(bx, hd.y - 6.4f, hd.z - 0.6f), V(1.4f, 1.4f, 1.2f), q.fire, 0); }
        if (f == 2) m.ball(V(bx, hd.y - 10, hd.z + 1.5f), V(3.0f, 3.0f, 2.4f), smoke, 0);
      }
      m.height = 26; break; }
    default: {  // Furnace Drum: a black iron mortar on a turntable, with a bronze lip
      turntable(9.5f, k.darkWood);
      for (int b = 0; b < n; b++) {
        const float bx = n == 2 ? (b ? 3.6f : -3.6f) : 0;
        for (int s = -1; s <= 1; s += 2) m.box(V(bx + s * 4.2f, 1.0f, 4.6f), V(0.8f, 3.8f, 2.4f), 0, k.wood);   // carriage cheeks
        tube(bx, 0.87f, 11.0f, level >= 2 ? 3.4f : 3.0f, level >= 2 ? 4.2f : 3.7f, iron, band, false);
      }
      m.height = 24; break; }
  }
  m.light = V(0, -6, 14);
}

TowerMounts mortarMount(int level, int design) {
  const float deck = design == 1 ? mortarTop(level, design) - 1.0f : design == 3 ? mortarTop(level, design) + 2.6f : mortarTop(level, design) + 3.0f;
  return { { V(0, 0, deck * TOWER_SCALE), V(0, 0, 0), V(0, 0, 0) } };
}

Sheet mortarSheet(const Palette& p, Vector3 sun, int level, int spec, int design, int dirs) {
  struct Keep1 { int was = pix3::detail; Keep1() { pix3::detail = 1; } ~Keep1() { pix3::detail = was; } } keep1;
  Sheet sh = make(0x3C0A1 + level * 4 + spec + design * 64, TOWER_FRAMES, [&](Model& m, Rng&, int f, int n) {
    float ph = (float)f / n;
    mortarBody(m, p, ph, level, spec, design);
    scaleModel(m, TOWER_SCALE);
    for (auto& pr : m.prims) { pr.a.x *= MORTAR_WIDTH; pr.a.y *= MORTAR_WIDTH; pr.b.x *= MORTAR_WIDTH; pr.b.y *= MORTAR_WIDTH; pr.r.x *= MORTAR_WIDTH; pr.r.y *= MORTAR_WIDTH; }   // narrower
    m.light.x *= MORTAR_WIDTH; m.light.y *= MORTAR_WIDTH;
    const size_t bodyPrims = m.prims.size();
    m.smooth = true;
    mortarYard(m, p, ph, level, spec, design);
    for (size_t i = bodyPrims; i < m.prims.size(); i++) { auto& pr = m.prims[i]; pr.a.x *= 0.86f; pr.a.y *= 0.86f; pr.b.x *= 0.86f; pr.b.y *= 0.86f; }   // the yard draws in round it
    const float D = MORTAR_DETAIL;
    for (auto& pr : m.prims) { pr.a = { pr.a.x * D, pr.a.y * D, pr.a.z * D }; pr.b = { pr.b.x * D, pr.b.y * D, pr.b.z * D }; pr.r = { pr.r.x * D, pr.r.y * D, pr.r.z * D }; }
    m.height *= D; m.light = { m.light.x * D, m.light.y * D, m.light.z * D };
  }, sun, dirs, (int)(TOWER_SIZE * MORTAR_DETAIL / TOWER_DETAIL));
  sh.texel = pix::TEXEL / MORTAR_DETAIL;
  return sh;
}

Sheet mortarGunSheet(const Palette& p, Vector3 sun, int level, int spec, int design) {
  struct Keep1 { int was = pix3::detail; Keep1() { pix3::detail = 1; } ~Keep1() { pix3::detail = was; } } keep1;
  Sheet sh = make(0x6A0B + level * 4 + spec + design * 64, GUN_FRAMES, [&](Model& m, Rng&, int f, int) {
    mortarGun(m, p, level, spec, f, design);
    m.smooth = true;
    const float G = MORTAR_DETAIL * GUN_SCALE;   // the gun is the tower's face: built big
    for (auto& pr : m.prims) { pr.a = { pr.a.x * G, pr.a.y * G, pr.a.z * G }; pr.b = { pr.b.x * G, pr.b.y * G, pr.b.z * G }; pr.r = { pr.r.x * G, pr.r.y * G, pr.r.z * G }; }
    m.height *= G; m.light = { m.light.x * G, m.light.y * G, m.light.z * G };
  }, sun, pix3::DIRS, (int)(160 * MORTAR_DETAIL / TOWER_DETAIL));
  sh.texel = pix::TEXEL / MORTAR_DETAIL;
  return sh;
}

// A coal in flight: a faceted black lump with glowing cracks, tumbling (4 frames).
Sheet coalSheet(Vector3 sun) {
  return make(0xC0A1, COAL_FRAMES, [&](Model& m, Rng&, int f, int n) {
    const int coal = m.mat(ramp(rgb(0x34302e)), 0.05f, 5);
    const int hot = glowMat(m, rgb(0xff8a3c));
    const float a = (float)f / n * TAU;
    m.ball(V(0, 0, 4), V(3.6f, 3.2f, 3.4f), coal, 0);
    for (int i = 0; i < 3; i++) {   // glowing cracks, turning with the lump
      float b = a + i * 2.1f;
      m.ball(V(std::cos(b) * 2.6f, std::sin(b) * 2.0f, 4 + std::sin(b * 1.7f) * 1.8f), V(0.9f, 0.9f, 0.9f), hot, 0);
    }
    m.smooth = true; m.height = 9;
  }, sun, 1, 32);
}

// Dev tool: the Furnace Drum through its levels and specialisations, the crown turned three ways.
static void exportDrumLine(const char* dir) {
  Palette p = emberwood();
  Vector3 sun = sunFromShadow(p.light.sunShadow);
  const char* NAMES[5] = { "Level 1", "Level 2", "Level 3", "Cluster Shell", "Slag Pit" };
  const int lv[5] = { 1, 2, 3, 3, 3 }, sp[5] = { 0, 0, 0, 1, 2 };
  const int S = 2, cw = 256 * S, ch = 208 * S, pad = 30, label = 50;
  const int rows[3][2] = { { 0, 0 }, { 0, 5 }, { 2, 13 } };   // (body view, crown aim)
  Image sheet = GenImageColor(5 * cw + 6 * pad, 3 * (ch + pad) + label + pad, { 34, 44, 30, 255 });
  auto blit = [&](const Frame& fr, Vector2 at, Vector2 piv, int ox, int oy) {
    for (int y = 0; y < fr.h; y++) for (int x = 0; x < fr.w; x++) {
      Color c = fr.col[fr.idx(x, y)]; if (!c.a) continue;
      int X = (int)std::lround((at.x + x - piv.x) * S), Y = (int)std::lround((at.y + y - piv.y) * S);
      if (X < 0 || Y < 0 || X >= cw || Y >= ch) continue;
      ImageDrawRectangle(&sheet, ox + X, oy + Y, S, S, c);
    }
  };
  for (int c = 0; c < 5; c++) {
    Sheet t = mortarSheet(p, sun, lv[c], sp[c], 0), g = mortarGunSheet(p, sun, lv[c], sp[c], 0);
    const int ox = pad + c * (cw + pad);
    ImageDrawText(&sheet, NAMES[c], ox, pad, 30, { 246, 236, 214, 255 });
    for (int r = 0; r < 3; r++) {
      const int dd = rows[r][0], aim = rows[r][1], oy = pad + label + r * (ch + pad);
      ImageDrawRectangle(&sheet, ox, oy, cw, ch, { 70, 98, 52, 255 });
      Vector2 piv = { t.dirs[dd].pivot.x, t.dirs[dd].pivot.y - 70 };
      blit(t.dirs[dd].frames[0], piv, t.dirs[dd].pivot, ox, oy);
      Vector2 off = projectModel(mortarMount(lv[c], 0).at[0], dd);
      blit(g.dirs[aim].frames[r == 1 ? 1 : 0], { piv.x + off.x * MORTAR_DETAIL, piv.y + off.y * MORTAR_DETAIL }, g.dirs[aim].pivot, ox, oy);
    }
  }
  ExportImage(sheet, (std::string(dir) + "/mortar_line.png").c_str());
  UnloadImage(sheet);
}

// Dev tool: the five designs (base with its gun), four views each, side by side.
int exportMortarDesigns(const char* dir) {
  exportDrumLine(dir);
  std::filesystem::create_directories(dir);
  Palette p = emberwood();
  Vector3 sun = sunFromShadow(p.light.sunShadow);
  const int views[4] = { 0, 2, 13, 4 };
  const int S = 2, cellW = TOWER_SIZE * S, cellH = TOWER_SIZE * S * 3 / 4, pad = 30, label = 50;
  Image sheet = GenImageColor(4 * cellW + 5 * pad, MORTAR_DESIGNS * (cellH + label + pad) + pad, { 34, 44, 30, 255 });
  auto blit = [&](const Frame& fr, Vector2 pivotAt, Vector2 framePivot, int ox, int oy) {
    for (int y = 0; y < fr.h; y++)
      for (int x = 0; x < fr.w; x++) {
        Color c = fr.col[fr.idx(x, y)];
        if (!c.a) continue;
        int X = (int)std::lround((pivotAt.x + (x - framePivot.x)) * S), Y = (int)std::lround((pivotAt.y + (y - framePivot.y)) * S);
        if (ox + X < ox || oy + Y < oy || X >= cellW || Y >= cellH) continue;
        ImageDrawRectangle(&sheet, ox + X, oy + Y, S, S, c);
      }
  };
  for (int d = 0; d < MORTAR_DESIGNS; d++) {
    Sheet t = mortarSheet(p, sun, 1, 0, d);
    Sheet g = mortarGunSheet(p, sun, 1, 0, d);
    int y0 = pad + d * (cellH + label + pad);
    ImageDrawText(&sheet, TextFormat("%d  %s", d + 1, mortarDesignName(d)), pad, y0, 30, { 246, 236, 214, 255 });
    for (int vi = 0; vi < 4; vi++) {
      int dd = views[vi], ox = pad + vi * (cellW + pad), oy = y0 + label;
      ImageDrawRectangle(&sheet, ox, oy, cellW, cellH, { 70, 98, 52, 255 });
      Vector2 piv = { t.dirs[dd].pivot.x, t.dirs[dd].pivot.y - TOWER_SIZE * 0.4f * MORTAR_DETAIL / TOWER_DETAIL };   // the frame's top is sky: crop it
      blit(t.dirs[dd].frames[0], piv, t.dirs[dd].pivot, ox, oy);
      Vector2 off = projectModel(mortarMount(1, d).at[0], dd);
      const int gdir = (dd + (vi == 3 ? 12 : 0)) % pix3::DIRS;   // in the last view the gun turns to aim aside
      blit(g.dirs[gdir].frames[0], { piv.x + off.x * MORTAR_DETAIL, piv.y + off.y * MORTAR_DETAIL }, g.dirs[gdir].pivot, ox, oy);
    }
  }
  ExportImage(sheet, (std::string(dir) + "/mortar_designs.png").c_str());
  UnloadImage(sheet);
  return MORTAR_DESIGNS;
}

const char* arrowDesignName(int d) {
  static const char* N[] = { "Timber Watchtower", "Stone Keep", "Hollow Oak", "Hearth Outpost", "Rune Spire" };
  return N[d % ARROW_DESIGNS];
}

static TowerMounts mountsFull(int d, int level);
TowerMounts arrowMounts(int d, int level) {
  TowerMounts t = mountsFull(d, level);
  for (auto& a : t.at) a.z *= TOWER_SCALE;
  return t;
}
static TowerMounts mountsFull(int d, int level) {
  switch ((ArrowDesign)(d % ARROW_DESIGNS)) {
    case ArrowDesign::Watchtower: return { { V(0, -6, 54), V(-7, 1, 54), V(7, 1, 54) } };
    case ArrowDesign::Keep: { float z = keepTop(level) + 5.4f; return { { V(0, -8, z), V(-8, -2, z), V(8, -2, z) } }; }
    case ArrowDesign::Oak: return { { V(2, -13, 45.4f), V(-11, -9, 45.4f), V(12, -5, 45.4f) } };
    case ArrowDesign::Outpost: return { { V(0, -17, 48.2f), V(-16.5f, -9, 48.2f), V(16.5f, -9, 48.2f) } };
    default: return { { V(0, -12.5f, 47), V(-10.5f, -6, 47), V(10.5f, -6, 47) } };
  }
}

Sheet arrowTowerSheet(int design, const Palette& p, Vector3 sun, int dirs, int level, int spec) {
  struct Keep1 { int was = pix3::detail; Keep1() { pix3::detail = 1; } ~Keep1() { pix3::detail = was; } } keep1;   // towers carry their own detail
  Sheet sh = make(0x70E2 + design * 16 + level * 4 + spec, TOWER_FRAMES, [&](Model& m, Rng&, int f, int n) {
    float ph = (float)f / n;
    switch ((ArrowDesign)(design % ARROW_DESIGNS)) {
      case ArrowDesign::Watchtower: watchtower(m, p, ph); break;
      case ArrowDesign::Keep: keep(m, p, ph, level, spec); break;
      case ArrowDesign::Oak: oak(m, p, ph); break;
      case ArrowDesign::Outpost: outpost(m, p, ph); break;
      default: spire(m, p, ph); break;
    }
    scaleModel(m, TOWER_SCALE);   // the standard height; the yard below is built at its true size
    m.smooth = true;              // clean shading, no grain
    if (design == ARROW_CHOSEN) yard(m, p, ph, level, spec);
    for (auto& pr : m.prims) { pr.a = { pr.a.x * TOWER_DETAIL, pr.a.y * TOWER_DETAIL, pr.a.z * TOWER_DETAIL }; pr.b = { pr.b.x * TOWER_DETAIL, pr.b.y * TOWER_DETAIL, pr.b.z * TOWER_DETAIL }; pr.r = { pr.r.x * TOWER_DETAIL, pr.r.y * TOWER_DETAIL, pr.r.z * TOWER_DETAIL }; }
    for (auto& o : m.overlays) o.at = { o.at.x * TOWER_DETAIL, o.at.y * TOWER_DETAIL, o.at.z * TOWER_DETAIL };
    m.height *= TOWER_DETAIL; m.light = { m.light.x * TOWER_DETAIL, m.light.y * TOWER_DETAIL, m.light.z * TOWER_DETAIL };
  }, sun, dirs, TOWER_SIZE);
  sh.texel = pix::TEXEL / TOWER_DETAIL;
  return sh;
}

Sheet archerSheet(const Palette& p, Vector3 sun, int dirs) {
  struct NoSnow { int was = snow; NoSnow() { snow = 0; } ~NoSnow() { snow = was; } } noSnow;
  return make(0xA7C4, ARCHER_FRAMES, [&](Model& m, Rng&, int f, int) { archer(m, p, f); m.smooth = true; }, sun, dirs, ARCHER_SIZE);
}

Sheet arrowSheet(Vector3 sun) {
  // Frame f = pitch (ARROW_PITCHES steps from nose-down to nose-up): the arrow tilts along its arc.
  // Its middle sits ARROW_MID texels above the sprite's foot so it can tip either way inside the frame.
  return make(0xA770, ARROW_PITCHES, [&](Model& m, Rng&, int f, int) {
    int shaft = m.mat(ramp(rgb(0xc8955a))), head = m.mat(ramp(rgb(0xb8b8c8))), fl = m.mat(ramp(rgb(0xf4f0e4)));
    const float pitch = arrowPitchOf(f), c = std::cos(pitch), s = std::sin(pitch);
    auto P = [&](float y, float z) { return V(0, y * c, ARROW_MID + z - y * s); };   // nose (-y) rises when pitch > 0
    m.cone(P(6, 0), P(-6, 0), 0.6f, 0.6f, shaft, 0);                                   // thick enough to read as one line
    m.cone(P(-6, 0), P(-9, 0), 1.1f, 0.1f, head, 0);
    m.cone(P(3.6f, 0), P(6.6f, 0), 1.3f, 0.5f, fl, 0);                                 // fletching
    m.smooth = true;
  }, sun, DIRS, 48);
}

Vector2 projectModel(Vector3 q, int d, int dirs) {
  float yaw = d * TAU / dirs, c = std::cos(yaw), s = std::sin(yaw);
  Vector3 v = { q.x * c - q.y * s, q.x * s + q.y * c, q.z };
  return { v.x, -v.z - K * v.y };
}

// ---------------------------------------------------------------- dev tool: the design sheet
int exportTowerDesigns(const char* dir) {
  std::filesystem::create_directories(dir);
  Palette p = emberwood();
  Vector3 sun = sunFromShadow(p.light.sunShadow);
  Sheet arch = archerSheet(p, sun);
  const int views[4] = { 0, 2, 13, 6 };   // front, front-right, front-left, side
  const int S = 2, cellW = TOWER_SIZE * S, cellH = TOWER_SIZE * S, pad = 30, label = 50;   // S output px per tower texel
  Image sheet = GenImageColor(4 * cellW + 5 * pad, ARROW_DESIGNS * (cellH + label + pad) + pad, { 34, 44, 30, 255 });
  // f: tower texels per frame texel (towers 1, archers TOWER_DETAIL)
  auto blit = [&](const Frame& fr, Vector2 pivotAt, Vector2 framePivot, int ox, int oy, float f = 1) {
    const int B = (int)std::lround(S * f);
    for (int y = 0; y < fr.h; y++)
      for (int x = 0; x < fr.w; x++) {
        Color c = fr.col[fr.idx(x, y)];
        if (!c.a) continue;
        int X = (int)std::lround((pivotAt.x + (x - framePivot.x) * f) * S), Y = (int)std::lround((pivotAt.y + (y - framePivot.y) * f) * S);
        ImageDrawRectangle(&sheet, ox + X, oy + Y, B, B, c);
      }
  };
  for (int d = 0; d < ARROW_DESIGNS; d++) {
    Sheet t = arrowTowerSheet(d, p, sun);
    Image one = GenImageColor(cellW, cellH, BLANK);
    int y0 = pad + d * (cellH + label + pad);
    ImageDrawText(&sheet, TextFormat("%d  %s", d + 1, arrowDesignName(d)), pad, y0, 30, { 246, 236, 214, 255 });
    for (int vi = 0; vi < 4; vi++) {
      int dd = views[vi], ox = pad + vi * (cellW + pad), oy = y0 + label;
      ImageDrawRectangle(&sheet, ox, oy, cellW, cellH, { 70, 98, 52, 255 });   // a patch of grass to stand on
      const Frame& tf = t.dirs[dd].frames[0];
      Vector2 piv = t.dirs[dd].pivot;
      blit(tf, piv, piv, ox, oy);
      Vector3 mount = arrowMounts(d).at[0];
      Vector2 off = projectModel(mount, dd);
      int adir = (dd + 0) % pix3::DIRS;   // the archer faces the same way as the view's front
      const Frame& af = arch.dirs[adir].frames[3];
      blit(af, { piv.x + off.x * TOWER_DETAIL, piv.y + off.y * TOWER_DETAIL }, arch.dirs[adir].pivot, ox, oy, TOWER_DETAIL);
    }
    // the archer on its own, larger, for the closer look (first design row only)
    if (d == 0) {}
    UnloadImage(one);
  }
  ExportImage(sheet, (std::string(dir) + "/tower_designs.png").c_str());
  UnloadImage(sheet);
  {   // the chosen keep through its levels and specialisations, with its crew
    const char* NAMES[6] = { "Level 1", "Level 2", "Level 3", "Fire arrows", "Poison arrows", "Exploding" };
    const int lv[6] = { 1, 2, 3, 3, 3, 3 }, sp[6] = { 0, 0, 0, 1, 2, 3 }, vd[2] = { 0, 3 };
    const int cw = TOWER_SIZE * S, ch = TOWER_SIZE * S;
    sheet = GenImageColor(6 * cw + 7 * pad, 2 * (ch + pad) + label + pad, { 34, 44, 30, 255 });   // blit() draws into `sheet`
    for (int c = 0; c < 6; c++) {
      Sheet t = arrowTowerSheet(ARROW_CHOSEN, p, sun, pix3::DIRS, lv[c], sp[c]);
      int ox = pad + c * (cw + pad);
      ImageDrawText(&sheet, NAMES[c], ox, pad, 30, { 246, 236, 214, 255 });
      for (int r = 0; r < 2; r++) {
        int dd = vd[r], oy = pad + label + r * (ch + pad);
        ImageDrawRectangle(&sheet, ox, oy, cw, ch, { 70, 98, 52, 255 });
        Vector2 piv = t.dirs[dd].pivot;
        blit(t.dirs[dd].frames[0], piv, piv, ox, oy);
        TowerMounts mt = arrowMounts(ARROW_CHOSEN, lv[c]);
        for (int a = 0; a < lv[c]; a++) {   // the crew: one drawing, the others at rest or loosing
          Vector2 off = projectModel(mt.at[a], dd);
          int adir = (dd + (a == 1 ? 15 : a == 2 ? 1 : 0)) % pix3::DIRS, fr = a == 0 ? 3 : a == 1 ? 1 : 4;
          blit(arch.dirs[adir].frames[fr], { piv.x + off.x * TOWER_DETAIL, piv.y + off.y * TOWER_DETAIL }, arch.dirs[adir].pivot, ox, oy, TOWER_DETAIL);
        }
      }
    }
    ExportImage(sheet, (std::string(dir) + "/keep_line.png").c_str());
    UnloadImage(sheet);
  }
  // the archer's frames, front view, big
  Image ai = GenImageColor(ARCHER_FRAMES * ARCHER_SIZE * 6, ARCHER_SIZE * 6, { 34, 44, 30, 255 });
  for (int f = 0; f < ARCHER_FRAMES; f++) {
    const Frame& fr = arch.dirs[3].frames[f];
    for (int y = 0; y < fr.h; y++) for (int x = 0; x < fr.w; x++) { Color c = fr.col[fr.idx(x, y)]; if (c.a) ImageDrawRectangle(&ai, f * ARCHER_SIZE * 6 + x * 6, y * 6, 6, 6, c); }
  }
  ExportImage(ai, (std::string(dir) + "/archer_frames.png").c_str());
  {   // arrows: a row per heading (side-on, three-quarter, toward the camera), a column per pitch
    Sheet ar = arrowSheet(sun);
    const int Z = 6, cs = 48, hd[3] = { 4, 2, 0 };
    Image img = GenImageColor(ARROW_PITCHES * cs * Z, 3 * cs * Z, { 34, 44, 30, 255 });
    for (int r = 0; r < 3; r++)
      for (int f = 0; f < ARROW_PITCHES; f++) {
        const Frame& fr = ar.dirs[hd[r]].frames[f];
        for (int y = 0; y < fr.h; y++) for (int x = 0; x < fr.w; x++) { Color c = fr.col[fr.idx(x, y)]; if (c.a) ImageDrawRectangle(&img, (f * cs + x) * Z, (r * cs + y) * Z, Z, Z, c); }
      }
    ExportImage(img, (std::string(dir) + "/arrow_pitches.png").c_str());
    UnloadImage(img);
  }
  UnloadImage(ai);
  return ARROW_DESIGNS;
}

} // namespace ew
