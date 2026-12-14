// 3D pixel-art flora: broadleaf trees, conifers and bushes of both worlds as procedural models
// (rendered from 16 directions with 5 wind-lean frames each by pix3d).
#include "game/art/pix3d_art.h"
#include <algorithm>
#include <cmath>

namespace ew::pix3 {
namespace {

using pix::ramp;
using pix::rgba;

Col pick(Rng& r, std::initializer_list<Col> cs) { return *(cs.begin() + r.rangei(0, (int)cs.size() - 1)); }
Vector3 V(float x, float y, float z) { return { x, y, z }; }

/** A leafy surface: small leaf-shaped cells, each a shade lighter or darker than its neighbours,
 *  so a crown reads as many leaves, not one soft ball (clean bands: no noise). */
int leafy(Model& m, Col c, float speck = 0.08f, float bias = 0, float contrast = 1.0f) {
  Mat t; t.ramp = ramp(c, contrast); t.speck = speck; t.bias = bias;
  const pix::Ramp R = t.ramp;
  t.paint = [R](const Hit& h, int& sh, Color& col, Color&) {
    const float k = 0.42f;   // cells per unit: about two or three pixels a leaf
    const int cx = (int)std::floor(h.p.x * k + h.p.z * k * 0.5f), cy = (int)std::floor(h.p.y * k), cz = (int)std::floor(h.p.z * k * 1.6f);
    const float v = pix::hashf(cx, cy * 131 + cz * 7, 313);
    const int d = v < 0.17f ? -1 : v > 0.8f ? 1 : 0;
    if (d) { sh = std::clamp(sh + d, 0, 4); col = R.c[sh]; }
  };
  return m.mat(t);
}
/** Needles: short horizontal strokes, alternately lit and shaded. */
int needly(Model& m, Col c, float contrast = 1.0f, int facets = 0) {
  Mat t; t.ramp = ramp(c, contrast); t.speck = 0.12f; t.facets = facets;
  const pix::Ramp R = t.ramp;
  t.paint = [R](const Hit& h, int& sh, Color& col, Color&) {
    const int row = (int)std::floor(h.p.z * 0.55f), seg = (int)std::floor((std::atan2(h.p.y, h.p.x) * 6.0f) + row * 0.5f);
    const float v = pix::hashf(row, seg, 517);
    const int d = v < 0.2f ? -1 : v > 0.82f ? 1 : 0;
    if (d) { sh = std::clamp(sh + d, 0, 4); col = R.c[sh]; }
  };
  return m.mat(t);
}
/** Leafy crown: a dark core, then many leaf clumps hugging its surface (the lower ones in shade,
 *  a few on top in full sun) for a lumpy, leafy silhouette; a few branches show in the gaps. */
void crown(Model& m, Rng& r, Vector3 c, Vector3 rad, int n, float rmin, float rmax, int leaf, int leafDark) {
  m.ball(c, { rad.x * 0.82f, rad.y * 0.82f, rad.z * 0.78f }, leafDark);
  const int clumps = n * 2 + 4;
  for (int i = 0; i < clumps; i++) {
    float a = r.range(0, TAU), e = r.range(-0.55f, 1.0f), d = r.range(0.55f, 0.92f);
    Vector3 p = { c.x + std::cos(a) * std::cos(e) * rad.x * d, c.y + std::sin(a) * std::cos(e) * rad.y * d, c.z + std::sin(e) * rad.z * d };
    float rr = r.range(rmin * 0.65f, rmax * 0.82f);
    m.ball(p, { rr, rr, rr * 0.86f }, e < -0.2f ? leafDark : leaf);
  }
  for (int i = 0; i < 3; i++) {   // sunlit clumps on the crown's top
    float a = r.range(0, TAU), d = r.range(0.1f, 0.5f);
    Vector3 p = { c.x + std::cos(a) * rad.x * d, c.y + std::sin(a) * rad.y * d, c.z + rad.z * r.range(0.6f, 0.85f) };
    float rr = r.range(rmin * 0.6f, rmax * 0.7f);
    m.ball(p, { rr, rr, rr * 0.8f }, leaf);
  }
}
/** Branches from the trunk's top out toward the crown's edge: they show in the gaps. */
void branches(Model& m, Rng& r, Vector3 top, Vector3 rad, int bark) {
  for (int i = 0; i < 4; i++) {
    float a = i * TAU / 4 + r.range(-0.4f, 0.4f);
    Vector3 q = { top.x + std::cos(a) * rad.x * 0.7f, top.y + std::sin(a) * rad.y * 0.7f, top.z + rad.z * r.range(0.1f, 0.45f) };
    m.cone(top, q, 1.1f, 0.5f, bark, 0.6f);
  }
}
/** Trunk from the foot to `top`, with a bend and three roots. */
void trunk(Model& m, Vector3 top, float r0, float r1, int bark, Vector3 bend = { 0, 0, 0 }) {
  std::vector<Vector3> pts;
  for (int i = 0; i <= 3; i++) {
    float t = i / 3.0f;
    pts.push_back({ top.x * t + bend.x * std::sin(t * PIF), top.y * t + bend.y * std::sin(t * PIF), top.z * t });
  }
  m.limb(pts, r0, r1, bark);
  for (int i = 0; i < 3; i++) { float a = i * TAU / 3 + 0.4f; m.cone({ 0, 0, 2.5f }, { std::cos(a) * r0 * 2.2f, std::sin(a) * r0 * 2.2f, 0 }, r0 * 0.7f, r0 * 0.35f, bark, 0); }
}
/** Bare branching limbs in 3D; tip(p) at every twig end. */
void bare(Model& m, Rng& r, Vector3 p, Vector3 dir, float len, float rad, int depth, int bark, const std::function<void(Vector3)>& tip, float spread = 0.6f) {
  Vector3 q = { p.x + dir.x * len, p.y + dir.y * len, p.z + dir.z * len };
  m.cone(p, q, rad, std::max(0.6f, rad * 0.65f), bark);
  if (depth <= 0) { tip(q); return; }
  int n = r.rangei(2, 3);
  for (int i = 0; i < n; i++) {
    Vector3 d = Vector3Normalize({ dir.x + r.range(-spread, spread), dir.y + r.range(-spread, spread), dir.z + r.range(-0.1f, 0.3f) });
    bare(m, r, q, d, len * r.range(0.6f, 0.78f), std::max(0.6f, rad * 0.65f), depth - 1, bark, tip, spread);
  }
}
/** Conifer: n cone tiers from zBot to zTop, radius w0 (bottom) -> w1 (top). */
void tiers(Model& m, int n, float zBot, float zTop, float w0, float w1, int mat, float tierH = -1) {
  for (int i = 0; i < n; i++) {
    float t = n == 1 ? 0 : (float)i / (n - 1);
    float zb = zBot + (zTop - zBot) * t * 0.78f, h = tierH > 0 ? tierH : (zTop - zBot) * 0.42f, w = w0 + (w1 - w0) * t;
    m.cone({ 0, 0, zb }, { 0, 0, std::min(zTop, zb + h) }, w, 0.3f, mat);
    const int fr = 7 + (int)(w * 0.4f);                // a ragged skirt: fronds drooping past the tier's rim
    for (int k = 0; k < fr; k++) {
      float a = (k + 0.5f * (i % 2)) / fr * TAU;
      Vector3 in = { std::cos(a) * w * 0.55f, std::sin(a) * w * 0.55f, zb + h * 0.18f }, out = { std::cos(a) * (w + 1.6f), std::sin(a) * (w + 1.6f), zb - 1.2f };
      m.cone(in, out, 1.6f, 0.4f, mat, 1);
    }
  }
}
/** Spot / speck pattern helper: recolours a fraction of texels by a hash of the model position. */
std::function<void(const Hit&, int&, Color&, Color&)> spots(Color c, float chance, float scale = 0.9f, Color glow = BLANK) {
  return [=](const Hit& h, int& sh, Color& col, Color& g) {
    float v = pix::hashf((int)std::floor(h.p.x * scale), (int)std::floor(h.p.y * scale) * 97 + (int)std::floor(h.p.z * scale), 991);
    if (v < chance) { col = c; if (glow.a) g = glow; (void)sh; }
  };
}

// ---------------------------------------------------------------- broadleaf trees
void tree(Model& m, Rng& r, const Palette& p, World w, int st) {
  m.swayAmp = 3; m.height = 50;
  int bark;
  { Mat b; b.ramp = ramp(p.trunk); b.speck = 0.1f; const pix::Ramp R = b.ramp;   // bark: vertical furrows
    b.paint = [R](const Hit& h, int& sh, Color& col, Color&) { if (std::fmod(std::abs(h.local.y * 7.0f + h.p.z * 0.05f), 1.0f) < 0.22f) { sh = std::max(0, sh - 1); col = R.c[sh]; } };
    bark = m.mat(b); }
  auto leafPair = [&](Col c, float sp = 0.08f) { int a = leafy(m, c, sp); int b = leafy(m, c, sp, -1.2f); return std::pair<int, int>{ a, b }; };
  if (w == World::Light) {
    switch (st) {
      default:
      case 0: { auto [l, d] = leafPair(pick(r, { p.foliage[3], p.foliage[4] })); trunk(m, V(0, 0, 24), 2.6f, 1.6f, bark); branches(m, r, V(0, 0, 24), V(17, 15, 13), bark); crown(m, r, V(0, 0, 33), V(17, 15, 13), 10, 6, 8.5f, l, d); break; }
      case 1: { auto [l, d] = leafPair(pick(r, { p.foliage[4], p.foliage[3] })); trunk(m, V(0, 0, 26), 2.2f, 1.5f, bark); crown(m, r, V(0, 0, 35), V(11, 11, 18), 10, 5, 7, l, d); break; }
      case 2: { auto [l, d] = leafPair(p.foliage[4]); trunk(m, V(0, 0, 44), 2.2f, 1, bark);
        for (int i = 0; i < 3; i++) crown(m, r, V(0, 0, 18 + i * 11.0f), V(17 - i * 4.0f, 17 - i * 4.0f, 4.5f), 6, 4, 5.5f, l, d); break; }
      case 3: { auto [l, d] = leafPair(p.foliage[3]); trunk(m, V(2, 0, 34), 2.4f, 1.6f, bark, V(2, 0, 0)); crown(m, r, V(2, 0, 38), V(22, 22, 6), 12, 4, 6.5f, l, d); break; }
      case 4: { auto [l, d] = leafPair(p.foliage[4]); trunk(m, V(0, 0, 28), 2.6f, 1.6f, bark); crown(m, r, V(0, 0, 34), V(16, 16, 11), 9, 5, 7.5f, l, d);
        for (int i = 0; i < 16; i++) { float a = i * TAU / 16 + r.range(-0.1f, 0.1f), rr = r.range(11, 15), len = r.range(10, 20);
          Vector3 top = { std::cos(a) * rr, std::sin(a) * rr, 32 + r.range(-2, 2) };
          m.limb({ top, { top.x * 1.08f, top.y * 1.08f, top.z - len * 0.5f }, { top.x * 1.1f, top.y * 1.1f, top.z - len } }, 0.8f, 0.6f, d, 1.4f); }
        break; }
      case 5: { auto [l, d] = leafPair(pick(r, { p.foliage[2], p.foliage[0], p.foliage[3] }), 0.05f); trunk(m, V(0, 0, 27), 1.8f, 1.4f, bark); crown(m, r, V(0, 0, 37), V(13, 13, 13), 4, 8, 10, l, d); break; }
      case 6: { auto [l, d] = leafPair(pick(r, { p.foliage[3], p.foliage[4] })); trunk(m, V(0, 0, 26), 2.4f, 1.6f, bark);
        m.cone(V(0, 0, 22), V(-12, 3, 30), 1.4f, 0.8f, bark); m.cone(V(0, 0, 24), V(12, -3, 33), 1.4f, 0.8f, bark);
        crown(m, r, V(-12, 3, 31), V(9, 9, 7), 5, 4, 6, l, d); crown(m, r, V(12, -3, 34), V(9, 9, 7), 5, 4, 6, l, d); crown(m, r, V(0, 0, 42), V(10, 10, 8), 5, 4, 6.5f, l, d); break; }
      case 7: { auto [l, d] = leafPair(pick(r, { p.foliage[1], p.foliage[5], p.foliage[4] })); trunk(m, V(0, 0, 18), 1.8f, 1.4f, bark); crown(m, r, V(0, 0, 32), V(7, 7, 21), 9, 4, 6, l, d); break; }
      case 8: { auto [l, d] = leafPair(p.foliage[4]); trunk(m, V(8, 0, 30), 2.6f, 1.6f, bark, V(-3, 0, 0)); crown(m, r, V(10, 0, 34), V(16, 10, 9), 9, 4, 7, l, d); break; }
      case 9: { Col pc = pick(r, { p.flowers[2], mix(p.flowers[2], p.flowers[0], 0.4f) }); int l = leafy(m, pc, 0.06f), d = leafy(m, pc, 0.06f, -1.2f);
        m.mats[l].paint = spots(rgba(p.flowers[0]), 0.07f, 1.4f);
        trunk(m, V(0, 0, 26), 2.4f, 1.6f, bark, V(1, 0, 0)); branches(m, r, V(0, 0, 26), V(17, 16, 13), bark); crown(m, r, V(0, 0, 34), V(17, 16, 13), 10, 6, 8, l, d); break; }
    }
    return;
  }
  bark = m.mat(ramp(mix(p.trunk, p.rock[1], 0.4f), 0.9f), 0.1f);
  auto none = [](Vector3) {};
  switch (st) {
    default:
    case 0: { bare(m, r, V(0, 0, 0), V(0, 0, 1), 18, 3, 3, bark, none); int hole = m.mat(pix::Ramp{ { { 8, 5, 12, 255 }, { 10, 6, 16, 255 }, { 12, 8, 18, 255 }, { 14, 9, 20, 255 }, { 16, 10, 22, 255 } } }); m.ball(V(0, -2.2f, 10), V(1.6f, 1.2f, 3), hole, 0); break; }
    case 1: { int th = m.mat(ramp(mix(p.trunk, p.foliage[2], 0.3f))); bare(m, r, V(0, 0, 0), V(0, 0, 1), 17, 2.6f, 3, th, [&](Vector3 q) { m.cone(q, { q.x, q.y, q.z + 2.5f }, 0.7f, 0.1f, th); }, 0.8f); break; }
    case 2: { auto [l, d] = leafPair(p.foliage[2]); trunk(m, V(0, 0, 28), 2.6f, 1.6f, bark); crown(m, r, V(0, 0, 34), V(16, 16, 10), 8, 5, 7, l, d);
      Mat drip; drip.ramp = pix::Ramp{ { { 10, 6, 18, 255 }, { 14, 8, 24, 255 }, { 18, 10, 30, 255 }, { 22, 14, 36, 255 }, { 28, 18, 44, 255 } } }; int dm = m.mat(drip);
      Mat tipm; tipm.ramp = ramp(p.flowers[1]); tipm.emissive = true; int tm = m.mat(tipm);
      for (int i = 0; i < 14; i++) { float a = i * TAU / 14, rr = r.range(10, 14), len = r.range(8, 18); Vector3 top = { std::cos(a) * rr, std::sin(a) * rr, 31 };
        m.cone(top, { top.x, top.y, top.z - len }, 0.7f, 0.5f, dm, 1.3f); m.ball({ top.x, top.y, top.z - len - 0.6f }, { 0.8f, 0.8f, 0.8f }, tm, 1.3f); }
      break; }
    case 3: { Mat cr; cr.ramp = ramp(p.foliage[5]); cr.facets = 6; cr.glow = rgba(p.foliage[5], 0.35f); int cm = m.mat(cr);
      bare(m, r, V(0, 0, 0), V(0, 0, 1), 16, 2.6f, 2, bark, [&](Vector3 q) { float h = 6 + r.f() * 5; m.cone(q, { q.x, q.y, q.z + h }, 1.8f, 1.8f, cm); m.cone({ q.x, q.y, q.z + h }, { q.x, q.y, q.z + h + 3 }, 1.8f, 0.05f, cm); }, 0.7f); break; }
    case 4: { int bone = m.mat(ramp(rgb(0xcfc6b8), 0.8f)); bare(m, r, V(0, 0, 0), V(0, 0, 1), 17, 2.6f, 3, bone, none, 0.65f); break; }
    case 5: { int stem = m.mat(ramp(rgb(0xb8b0c8)));                                                        // giant fungus
      Mat capm; capm.ramp = ramp(pick(r, { p.foliage[1], p.foliage[0] })); Color lip = rgba(mix(p.flowers[3], p.flowers[1], 0.5f), 0.8f); Color spot = rgba(p.flowers[0]);
      capm.paint = [=](const Hit& h, int& sh, Color& col, Color& g) {
        if (h.local.z < -0.15f) { col = mixC_(col, lip); g = lip; sh = 1; return; }          // glowing gills / lip under the dome
        float v = pix::hashf((int)std::floor(h.p.x * 0.5f), (int)std::floor(h.p.y * 0.5f) * 97 + (int)std::floor(h.p.z * 0.5f), 5);
        if (v < 0.09f) { col = spot; g = rgba(p.flowers[0], 0.6f); }
      };
      int cap = m.mat(capm);
      m.cone(V(0, 0, 0), V(0, 0, 24), 5.5f, 4.5f, stem, 0.4f); m.cone(V(0, 0, 0), V(0, 0, 2), 7.5f, 5.5f, stem, 0);
      m.ball(V(0, 0, 27), V(22, 22, 10), cap, 0.6f); break; }
    case 6: { Mat pod; pod.ramp = ramp(rgb(0x6f8fa0)); pod.glow = rgba(p.flowers[1], 0.85f); int pm = m.mat(pod);
      bare(m, r, V(0, 0, 0), V(0, 0, 1), 16, 2.6f, 2, bark, [&](Vector3 q) { m.ball({ q.x, q.y, q.z - 2.5f }, { 2, 2, 3 }, pm, 1.3f); }); break; }
    case 7: { auto [l, d] = leafPair(p.foliage[1], 0.06f);                                                // spiral twist: two trunks winding
      std::vector<Vector3> a, b;
      for (int i = 0; i <= 8; i++) { float t = i / 8.0f, ang = t * 4.5f; a.push_back({ std::cos(ang) * 1.6f, std::sin(ang) * 1.6f, t * 28 }); b.push_back({ -std::cos(ang) * 1.6f, -std::sin(ang) * 1.6f, t * 28 }); }
      m.limb(a, 2.4f, 1.4f, bark); m.limb(b, 2.2f, 1.2f, bark);
      crown(m, r, V(-7, 2, 32), V(7, 7, 5), 4, 3, 5, l, d); crown(m, r, V(8, -2, 31), V(7, 7, 5), 4, 3, 5, l, d); crown(m, r, V(0, 0, 37), V(9, 9, 6), 5, 3, 5, l, d);
      Mat g; g.ramp = ramp(p.flowers[3]); g.emissive = true; int gm = m.mat(g); m.ball(V(-6, -6, 32), V(0.8f, 0.8f, 0.8f), gm); m.ball(V(7, -7, 31), V(0.8f, 0.8f, 0.8f), gm); break; }
    case 8: { Mat em; em.ramp = ramp(rgb(0x2a2026), 0.7f);                                                 // ember veins
      em.paint = [](const Hit& h, int&, Color& col, Color& g) { float v = std::sin(h.p.z * 1.3f + h.local.y * 3.0f); if (v > 0.93f) { col = { 255, 120, 50, 255 }; g = { 255, 110, 40, 230 }; } };
      int e = m.mat(em); Mat tp; tp.ramp = ramp(rgb(0xff8a3a)); tp.emissive = true; int tm = m.mat(tp);
      bare(m, r, V(0, 0, 0), V(0, 0, 1), 18, 3, 3, e, [&](Vector3 q) { m.ball(q, { 0.8f, 0.8f, 0.8f }, tm); }, 0.6f); break; }
    case 9: { int l = m.mat(ramp(mix(p.foliage[2], p.foliage[0], 0.3f), 0.9f), 0.06f), d = m.mat(ramp(mix(p.foliage[2], p.foliage[0], 0.3f), 0.9f), 0.06f, 0, -1.2f);
      m.mats[l].paint = spots(rgba(p.flowers[2]), 0.08f, 1.2f, rgba(p.flowers[2], 0.8f));
      trunk(m, V(0, 0, 27), 2.4f, 1.6f, bark, V(1, 0, 0)); crown(m, r, V(0, 0, 34), V(17, 16, 13), 10, 6, 8, l, d); break; }
  }
}

// ---------------------------------------------------------------- conifers
void conifer(Model& m, Rng& r, const Palette& p, World w, int st) {
  m.swayAmp = 2.2f; m.height = 54;
  int bark = m.mat(ramp(p.trunk), 0.1f);
  auto needles = [&](Col c, float contrast = 1.0f, int facets = 0) { return needly(m, c, contrast, facets); };
  auto stem = [&](float top) { m.cone(V(0, 0, 0), V(0, 0, top), 2.2f, 1.2f, bark); };
  if (w == World::Light) {
    switch (st) {
      default:
      case 0: stem(12); tiers(m, 4, 6, 54, 15, 6, needles(p.pine[0])); break;
      case 1: stem(10); tiers(m, 5, 5, 57, 12, 4, needles(mix(p.pine[0], p.pine[1], 0.3f))); break;
      case 2: { int n = needles(p.pine[1]); stem(10); m.ball(V(0, 0, 12), V(15, 15, 9), n); m.cone(V(0, 0, 16), V(0, 0, 40), 12, 0.3f, n); m.cone(V(0, 0, 30), V(0, 0, 54), 8, 0.3f, n); break; }
      case 3: { int n = needles(p.pine[0]); stem(6); for (int i = 0; i < 9; i++) m.ball(V(r.range(-2, 2), r.range(-2, 2), 10 + i * 5.0f), V(6.5f - i * 0.45f, 6.5f - i * 0.45f, 5), n); break; }
      case 4: { int n = needles(p.pine[1]); stem(50); for (int i = 0; i < 4; i++) m.ball(V(0, 0, 12 + i * 11.0f), V(14 - i * 2.5f, 14 - i * 2.5f, 3.5f), n); break; }
      case 5: { int n = needles(p.pine[0]); stem(52); for (int i = 0; i < 4; i++) { float a = i * 2.1f; m.cone(V(std::cos(a) * 3, std::sin(a) * 3, 40 - i * 10.0f), V(std::cos(a) * 3, std::sin(a) * 3, 50 - i * 10.0f), 8 + i * 1.5f, 0.3f, n); } break; }
      case 6: stem(12); tiers(m, 4, 5, 55, 15, 5, needles(mix(p.pine[0], rgb(0x6fa2b8), 0.55f))); break;
      case 7: stem(12); tiers(m, 5, 4, 55, 17, 5, needles(mix(p.pine[0], p.pine[1], 0.5f)), 10); break;
      case 8: { int n = needles(p.pine[0]); stem(46); for (int i = 0; i < 4; i++) { float a = i * 2.4f; m.ball(V(std::cos(a) * 4, std::sin(a) * 4, 14 + i * 10.0f), V(16 - i * 2.0f, 12 - i * 1.5f, 3.5f), n); } break; }
      case 9: { int n = needles(p.pine[1]); m.limb({ V(0, 0, 0), V(-4, 0, 12), V(4, 1, 22), V(6, 0, 30) }, 2.6f, 1.4f, bark); m.cone(V(-2, 0, 14), V(-13, 2, 20), 1.2f, 0.7f, bark);
        m.ball(V(-13, 2, 21), V(9, 7, 3.5f), n); m.ball(V(6, 0, 31), V(11, 9, 4.5f), n); break; }
    }
    return;
  }
  bark = m.mat(ramp(mix(p.trunk, p.rock[1], 0.4f), 0.9f), 0.1f);
  switch (st) {
    default:
    case 0: { Mat ch; ch.ramp = ramp(rgb(0x2c2630), 0.8f); ch.speck = 0.1f;                                        // charred: embers at the skirts
      ch.paint = [](const Hit& h, int&, Color& col, Color& g) { if (h.local.x < 0.08f && pix::hashf((int)(h.local.y * 9), 0, 3) < 0.5f) { col = { 255, 120, 60, 255 }; g = { 255, 110, 50, 220 }; } };
      stem(12); tiers(m, 4, 6, 54, 14, 5, m.mat(ch)); break; }
    case 1: stem(10); tiers(m, 6, 4, 58, 11, 3, needles(mix(p.foliage[2], p.foliage[1], 0.35f))); break;
    case 2: { Mat gl; gl.ramp = pix::Ramp{ { rgba(rgb(0x0a0812)), rgba(rgb(0x15121f)), rgba(rgb(0x221d33)), rgba(rgb(0x3a3358)), rgba(rgb(0xa494dc)) } }; gl.facets = 7; stem(12); tiers(m, 4, 5, 55, 15, 5, m.mat(gl)); break; }
    case 3: { int n = needles(rgb(0x6a7a8e), 0.8f); m.mats[n].paint = spots(rgba(rgb(0xdde8f8)), 0.12f, 1.3f); stem(12); tiers(m, 4, 6, 55, 14, 5, n); break; }
    case 4: { int n = needles(rgb(0x4a2632), 0.9f); stem(12); tiers(m, 5, 4, 55, 15, 4, n); int sp = m.mat(ramp(rgb(0xd8c8b0)));
      for (int i = 0; i < 14; i++) { float a = r.range(0, TAU), z = r.range(10, 50), rr = (55 - z) * 0.26f; m.cone(V(std::cos(a) * rr * 0.8f, std::sin(a) * rr * 0.8f, z), V(std::cos(a) * (rr + 2.5f), std::sin(a) * (rr + 2.5f), z), 0.6f, 0.05f, sp); } break; }
    case 5: { int n = needles(p.foliage[3], 0.9f); stem(12); tiers(m, 4, 6, 54, 15, 5, n);                         // ink-drip pine
      int dm = m.mat(pix::Ramp{ { { 10, 6, 18, 255 }, { 14, 8, 24, 255 }, { 18, 10, 30, 255 }, { 22, 14, 36, 255 }, { 28, 18, 44, 255 } } });
      Mat t; t.ramp = ramp(p.flowers[1]); t.emissive = true; int tm = m.mat(t);
      for (int i = 0; i < 10; i++) { float a = r.range(0, TAU), z = r.range(14, 46), rr = (55 - z) * 0.27f, len = r.range(3, 7); Vector3 q = { std::cos(a) * rr, std::sin(a) * rr, z };
        m.cone(q, { q.x, q.y, q.z - len }, 0.6f, 0.4f, dm); m.ball({ q.x, q.y, q.z - len - 0.5f }, { 0.7f, 0.7f, 0.7f }, tm); } break; }
    case 6: { int bone = m.mat(ramp(rgb(0xbdb6a8), 0.8f)); m.cone(V(0, 0, 0), V(0, 0, 54), 2.2f, 0.6f, bone);         // skeleton pine: whorls of bare limbs
      for (int i = 0; i < 7; i++) { float z = 46 - i * 6.0f, len = 4 + i * 1.6f; for (int k = 0; k < 4; k++) { float a = k * TAU / 4 + i * 0.7f; m.cone(V(0, 0, z), V(std::cos(a) * len, std::sin(a) * len, z - 3), 0.8f, 0.5f, bone); } } break; }
    case 7: { int n = needles(p.foliage[1], 0.9f); m.mats[n].paint = spots(rgba(rgb(0xff8a4a)), 0.05f, 1.2f, rgba(rgb(0xff8a4a), 0.9f)); stem(12); tiers(m, 4, 6, 54, 15, 5, n); break; }
    case 8: { Mat sh; sh.ramp = ramp(mix(p.pine[1], p.foliage[5], 0.35f), 1.1f); sh.facets = 4; sh.glow = BLANK; int s = m.mat(sh);   // shard tiers
      stem(12); tiers(m, 4, 6, 54, 15, 5, s); Mat g; g.ramp = ramp(p.foliage[5]); g.emissive = true; int gm = m.mat(g); for (int i = 0; i < 4; i++) m.ball(V(0, 0, 6 + (54 - 6) * i / 3.0f * 0.78f + 20.5f), V(0.8f, 0.8f, 0.8f), gm); break; }
    case 9: { int n = needles(mix(p.foliage[3], p.trunk, 0.35f), 0.85f); m.limb({ V(0, 0, 0), V(-4, 0, 12), V(4, 1, 22), V(6, 0, 30) }, 2.6f, 1.2f, bark); m.cone(V(-2, 0, 14), V(-13, 2, 20), 1.2f, 0.7f, bark);
      m.ball(V(-13, 2, 21), V(8, 6, 3), n); m.ball(V(6, 0, 31), V(10, 8, 4), n); break; }
  }
}

// ---------------------------------------------------------------- bushes
void bush(Model& m, Rng& r, const Palette& p, World w, int st) {
  m.swayAmp = 1.3f; m.height = 20;
  auto leaves = [&](Col c, float contrast = 1.0f) { int l = leafy(m, c, 0.08f, 0, contrast), d = leafy(m, c, 0.08f, -1.2f, contrast); return std::pair<int, int>{ l, d }; };
  auto blades = [&](int n, float hmin, float hmax, int mat, float spread, const std::function<void(Vector3, int)>& tip = nullptr) {
    for (int i = 0; i < n; i++) {
      float a = r.range(0, TAU), d = r.range(0, spread), h = std::min(r.range(hmin, hmax), 13.0f);
      Vector3 b = { std::cos(a) * d, std::sin(a) * d, 0 }, t = { b.x * 1.6f + std::cos(a) * 2, b.y * 1.6f + std::sin(a) * 2, h };
      m.limb({ b, { (b.x + t.x) * 0.5f, (b.y + t.y) * 0.5f, h * 0.55f }, t }, 0.75f, 0.45f, mat);
      if (tip) tip(t, i);
    }
  };
  auto fern = [&](int mat, int lm, int n) {
    for (int i = 0; i < n; i++) {
      float a = i * TAU / n + r.range(-0.2f, 0.2f), len = r.range(15, 20);
      Vector3 d = { std::cos(a), std::sin(a), 0 };
      std::vector<Vector3> pts;
      for (int k = 0; k <= 4; k++) { float t = k / 4.0f; pts.push_back({ d.x * len * t, d.y * len * t, 2 + std::sin(t * PIF * 0.9f) * 9 - t * t * 3 }); }
      m.limb(pts, 0.7f, 0.4f, mat);
      for (int k = 1; k < 5; k++) { float t = k / 5.0f; Vector3 q = { d.x * len * t, d.y * len * t, 2 + std::sin(t * PIF * 0.9f) * 9 - t * t * 3 }; float s = 2.6f * (1 - t) + 1; m.ball(q, { s, s, 0.8f }, lm); }
    }
  };
  if (w == World::Light) {
    switch (st) {
      default:
      case 0: { auto [l, d] = leaves(p.foliage[4]); crown(m, r, V(0, 0, 9), V(14, 14, 9), 8, 4, 6, l, d); break; }
      case 1: { auto [l, d] = leaves(p.foliage[3]); m.mats[l].paint = spots(rgba(pick(r, { p.flowers[2], p.flowers[1], p.flowers[0] })), 0.12f, 1.2f); crown(m, r, V(0, 0, 9), V(14, 14, 9), 8, 4, 6, l, d); break; }
      case 2: { auto [l, d] = leaves(p.foliage[4]); m.mats[l].paint = spots(rgba(rgb(0xd8324a)), 0.08f, 1.3f); crown(m, r, V(0, 0, 9), V(14, 14, 9), 8, 4, 6, l, d); break; }
      case 3: { auto [l, d] = leaves(p.foliage[3]); fern(d, l, 9); break; }
      case 4: { int h = m.mat(ramp(p.foliage[4]), 0.18f); m.box(V(0, 0, 6.5f), V(15, 6, 6.5f), 0, h, 0.2f); break; }
      case 5: { int a = m.mat(ramp(mix(p.foliage[4], rgb(0x7fb0a0), 0.5f)));                                       // agave rosette
        for (int i = 0; i < 12; i++) { float an = i * TAU / 12 + (i % 2) * 0.25f, len = r.range(13, 19), up = (i % 2) ? 0.9f : 0.5f;
          m.cone(V(0, 0, 1), V(std::cos(an) * len * (1.1f - up * 0.5f), std::sin(an) * len * (1.1f - up * 0.5f), len * up), 1.8f, 0.1f, a); } break; }
      case 6: blades(18, 6, 13, m.mat(ramp(p.grass[1])), 6); break;
      case 7: { int stemm = m.mat(ramp(p.flowers[0])); for (int i = 0; i < 6; i++) { float a = i * TAU / 6, x = std::cos(a) * 12, y = std::sin(a) * 9;   // mushroom ring
          int cap = m.mat(ramp(i % 2 ? p.flowers[2] : rgb(0xb06a58))); m.mats[cap].paint = spots(rgba(p.flowers[0]), 0.12f, 1.6f);
          m.cone(V(x, y, 0), V(x, y, 4), 1.2f, 1.0f, stemm, 0); m.ball(V(x, y, 4.5f), V(3.6f, 3.6f, 2.2f), cap, 0); } break; }
      case 8: { int s = m.mat(ramp(p.foliage[4])); int lv = m.mat(ramp(p.flowers[3])); blades(16, 9, 13, s, 7, [&](Vector3 t, int) { m.ball({ t.x, t.y, t.z + 1.2f }, { 1.0f, 1.0f, 2.4f }, lv); }); break; }
      case 9: { int pot = m.mat(ramp(rgb(0xb86a4a))); int soil = m.mat(pix::Ramp{ { rgba(rgb(0x2a1a10)), rgba(rgb(0x3a2418)), rgba(rgb(0x4a3020)), rgba(rgb(0x5a3a26)), rgba(rgb(0x6a442c)) } });
        m.cone(V(0, 0, 0), V(0, 0, 8), 4.6f, 5.8f, pot, 0); m.cone(V(0, 0, 7.8f), V(0, 0, 8.1f), 5.2f, 5.2f, soil, 0);
        m.cone(V(0, 0, 8), V(0, 0, 20), 1, 1, m.mat(ramp(p.trunk)), 0.5f); m.ball(V(0, 0, 27), V(10.5f, 10.5f, 10), m.mat(ramp(p.foliage[4]), 0.12f)); break; }
    }
    return;
  }
  switch (st) {
    default:
    case 0: { int th = m.mat(ramp(mix(p.trunk, p.foliage[2], 0.25f))); for (int i = 0; i < 8; i++) { float a = r.range(0, TAU);
        bare(m, r, V(std::cos(a) * 3, std::sin(a) * 3, 0), Vector3Normalize(V(std::cos(a), std::sin(a), 0.9f)), r.range(7, 10), 1.4f, 2, th, [&](Vector3 q) { m.cone(q, { q.x, q.y, q.z + 1.6f }, 0.5f, 0.05f, th); }, 0.9f); } break; }
    case 1: { int s = m.mat(ramp(rgb(0x3a4650))); Mat fl; fl.ramp = ramp(p.flowers[0]); fl.glow = rgba(p.flowers[0], 0.6f); int f = m.mat(fl);
      blades(10, 8, 13, s, 6, [&](Vector3 t, int) { m.ball(t, { 1.4f, 1.4f, 1.0f }, f); }); break; }
    case 2: { auto [l, d] = leaves(p.foliage[4], 0.9f); m.mats[l].paint = spots(rgba(p.flowers[1]), 0.07f, 1.3f, rgba(p.flowers[1], 0.8f)); crown(m, r, V(0, 0, 9), V(14, 14, 9), 8, 4, 6, l, d); break; }
    case 3: { auto [l, d] = leaves(mix(p.foliage[4], p.foliage[2], 0.4f), 0.9f); fern(d, l, 9); Mat g; g.ramp = ramp(p.flowers[1]); g.emissive = true; int gm = m.mat(g);
      for (int i = 0; i < 5; i++) { float a = i * TAU / 5; m.ball(V(std::cos(a) * 15, std::sin(a) * 15, 4), V(0.8f, 0.8f, 0.8f), gm); } break; }
    case 4: { Mat cr; cr.ramp = ramp(p.foliage[5]); cr.facets = 6; cr.glow = rgba(p.foliage[5], 0.3f); int c = m.mat(cr);
      for (int i = 0; i < 6; i++) { float a = r.range(0, TAU), d = r.range(0, 9), h = r.range(9, 17); Vector3 b = { std::cos(a) * d, std::sin(a) * d, 0 };
        Vector3 t = { b.x + std::cos(a) * 3, b.y + std::sin(a) * 3, h }; m.cone(b, t, 2.4f, 1.6f, c, 0); m.cone(t, { t.x + std::cos(a), t.y + std::sin(a), t.z + 3 }, 1.6f, 0.05f, c, 0); } break; }
    case 5: blades(16, 7, 12, m.mat(ramp(rgb(0xc8c0b0), 0.8f)), 6); break;
    case 6: { int s = m.mat(ramp(rgb(0x9a90b0))); Mat cm; cm.ramp = ramp(p.flowers[1]); cm.glow = rgba(p.flowers[1], 0.55f); int c = m.mat(cm);
      for (int i = 0; i < 6; i++) { float a = r.range(0, TAU), d = r.range(2, 10), h = r.range(5, 10); Vector3 b = { std::cos(a) * d, std::sin(a) * d, 0 };
        m.cone(b, { b.x, b.y, h }, 1.1f, 0.9f, s); m.ball({ b.x, b.y, h + 0.6f }, { 4.2f, 4.2f, 2.6f }, c); } break; }
    case 7: { int s = m.mat(ramp(rgb(0x3a3450))); Mat lv; lv.ramp = ramp(p.flowers[3]); lv.glow = rgba(p.flowers[3], 0.7f); int lm = m.mat(lv);
      blades(15, 9, 13, s, 7, [&](Vector3 t, int) { m.ball({ t.x, t.y, t.z + 1.2f }, { 1.0f, 1.0f, 2.4f }, lm); }); break; }
    case 8: { int tg = m.mat(ramp(mix(p.trunk, rgb(0x6a5a50), 0.5f), 0.8f)); for (int i = 0; i < 9; i++) { float a = r.range(0, TAU);
        bare(m, r, V(std::cos(a) * 3, std::sin(a) * 3, 0), Vector3Normalize(V(std::cos(a), std::sin(a), 0.7f)), r.range(5, 8), 1.0f, 2, tg, [](Vector3) {}, 1.0f); }
      auto [l, d] = leaves(mix(p.foliage[4], p.trunk, 0.5f), 0.8f); crown(m, r, V(0, 0, 4), V(10, 10, 4), 4, 2, 3, l, d); break; }
    case 9: { auto [l, d] = leaves(p.foliage[4], 0.9f); crown(m, r, V(0, 0, 9), V(13, 13, 8), 7, 4, 6, l, d);
      Mat eye; eye.ramp = ramp(rgb(0xe8e0d0)); eye.paint = [](const Hit& h, int&, Color& col, Color& g) { if (h.local.y < -0.75f) { col = { 20, 10, 30, 255 }; g = { 255, 120, 180, 230 }; } };
      int em = m.mat(eye); for (int i = 0; i < 4; i++) { float a = -PIF / 2 + r.range(-1.3f, 1.3f); m.ball(V(std::cos(a) * 12, std::sin(a) * 11, r.range(6, 13)), V(2.4f, 2.4f, 2.0f), em); } break; }
  }
}

} // namespace

Color mixC_(Color a, Color b) { return pix::mixC(a, b, 0.6f); }

Sheet flora(Element e, World w, int style, const Palette& p, uint64_t seed, Vector3 sun, int dirs) {
  // on the tile grid at the standard pixel size (see TILED)
  return make(seed, pix::WIND_FRAMES, [&](Model& m, Rng& r, int, int) {
    if (e == Element::Tree) tree(m, r, p, w, style);
    else if (e == Element::Conifer) conifer(m, r, p, w, style);
    else bush(m, r, p, w, style);
  }, sun, dirs, TILED);
}

} // namespace ew::pix3
