// 3D pixel-art stone: rocks and terrain features of both worlds (16 directions, 1 frame).
#include "game/art/pix3d_art.h"
#include <algorithm>
#include <cmath>

namespace ew::pix3 {
namespace {

using pix::ramp;
using pix::rgba;
Vector3 V(float x, float y, float z) { return { x, y, z }; }

Ramp hexRamp(std::initializer_list<uint32_t> hex) { Ramp r; int i = 0; for (uint32_t h : hex) r.c[i++] = rgba(rgb(h)); return r; }

/** Stone material: faceted; optional moss on up-facing texels. */
int stoneMat(Model& m, const Ramp& r, int facets = 8, const Palette* moss = nullptr) {
  Mat s; s.ramp = r; s.facets = facets; s.speck = 0.05f;
  if (moss) { Ramp mr = ramp(moss->moss); s.paint = [mr](const Hit& h, int& sh, Color& col, Color&) {
      if (h.n.z > 0.55f && pix::hashf((int)std::floor(h.p.x), (int)std::floor(h.p.y) * 31, 7) < 0.8f) col = mr.c[std::clamp(sh, 1, 4)]; }; }
  return m.mat(s);
}
/** A rune glyph carved on a face: glowing strokes in local box coordinates (front face = -y). */
std::function<void(const Hit&, int&, Color&, Color&)> runes(Color glow, uint32_t salt) {
  return [=](const Hit& h, int&, Color& col, Color& g) {
    if (std::abs(h.n.z) > 0.6f) return;
    float u = h.local.x * 3, v = h.local.z * 5;
    bool stroke = std::abs(u - std::round(u)) < 0.12f && pix::hashf((int)std::round(u), (int)std::floor(v), salt) < 0.5f;
    stroke = stroke || (std::abs(v - std::round(v)) < 0.1f && pix::hashf((int)std::floor(u), (int)std::round(v) + 50, salt) < 0.35f);
    if (stroke && std::abs(h.local.x) < 0.75f && h.local.z > -0.7f && h.local.z < 0.6f) { col = glow; g = glow; }
  };
}
/** Standing stone / monolith: a slab with a rounded or pointed top. */
void standing(Model& m, Vector3 base, float w, float d, float h, int mat, bool pointed = false) {
  m.box({ base.x, base.y, base.z + h * 0.5f }, { w, d, h * 0.5f }, 0.12f, mat);
  if (pointed) m.cone({ base.x, base.y, base.z + h }, { base.x, base.y, base.z + h + w * 1.2f }, w * 1.25f, 0.05f, mat, 0);
  else m.ball({ base.x, base.y, base.z + h }, { w * 1.02f, d * 1.1f, w * 0.6f }, mat, 0);
}
void mound(Model& m, float rx, float ry, float h, int mat) { m.ball(V(0, 0, 0), V(rx, ry, h), mat, 0); }
/** Grass cap on up-facing texels of a mound. */
std::function<void(const Hit&, int&, Color&, Color&)> grassTop(const Ramp& g, float spec = 0, Color flower = BLANK) {
  return [=](const Hit& h, int& sh, Color& col, Color&) {
    if (h.n.z > 0.3f) { col = g.c[std::clamp(sh + (pix::hashf((int)std::floor(h.p.x), (int)std::floor(h.p.y) * 7, 2) < 0.25f ? 1 : 0), 0, 4)]; }
    if (flower.a && h.n.z > 0.3f && pix::hashf((int)std::floor(h.p.x * 1.3f), (int)std::floor(h.p.y * 1.3f) * 13, 9) < spec) col = flower;
  };
}
/** Log lying along x with a ringed cut face at each end. */
void log(Model& m, float len, float rad, const Ramp& bark, const Ramp& wood, bool hollow = false, uint32_t mossSalt = 0, const Palette* p = nullptr) {
  Mat b; b.ramp = bark; b.speck = 0.12f;
  b.paint = [=](const Hit& h, int& sh, Color& col, Color&) {
    float along = h.local.x;
    if (h.local.x < 0.02f || h.local.x > 0.98f) {                                // cut faces: rings
      float d = h.local.z / rad; col = hollow && d < 0.55f ? Color{ 14, 8, 18, 255 } : wood.c[d > 0.85f ? 1 : (((int)(d * 4)) % 2 ? 3 : 4)]; return; }
    if (std::abs(std::sin(h.local.y * 5)) > 0.94f) sh = std::max(0, sh - 1);    // furrows
    if (p && mossSalt && h.n.z > 0.5f && pix::hashf((int)std::floor(h.p.x), (int)std::floor(h.p.y), mossSalt) < 0.75f) col = ramp(p->moss).c[std::clamp(sh, 1, 4)];
    col = col.a ? col : bark.c[sh]; (void)along;
  };
  int bm = m.mat(b);
  m.cone(V(-len * 0.5f, 0, rad * 0.72f), V(len * 0.5f, 0, rad * 0.72f), rad, rad, bm, 0);   // settled into the earth
}

/** Weathered stone: flat facets, soft horizontal strata, a few hairline cracks, lichen in small
 *  rosettes on the sides and moss on the up-facing tops (moss / lichen: 0..1 coverage). */
int rockMat(Model& m, const Ramp& r, int facets, const Palette& p, float moss, float lichen, bool dark) {
  Mat s; s.ramp = r; s.facets = facets; s.speck = 0.03f;
  if (dark) moss = 0;   // obsidian stays bare: only lichen
  const Ramp mr = dark ? hexRamp({ 0x1a1626, 0x24203a, 0x302a4c, 0x3e3660, 0x544a7a }) : ramp(p.moss);
  const Color li = dark ? rgba(rgb(0x5e5280)) : rgba(rgb(0xc4c492)), li2 = dark ? rgba(rgb(0x4a4068)) : rgba(rgb(0xa8ac7a));
  s.paint = [=](const Hit& h, int& sh, Color& col, Color&) {
    const float x = h.p.x, y = h.p.y, z = h.p.z;
    // strata: gently wavy bands a shade darker on the sides
    const float band = std::fmod(z * 0.42f + std::sin(x * 0.23f + y * 0.17f) * 0.5f + 40, 1.0f);
    if (band < 0.12f && h.n.z < 0.55f) { sh = std::max(0, sh - 1); col = r.c[sh]; }
    // hairline cracks, only in some cells
    if (std::abs(std::sin(x * 0.8f + z * 0.5f + std::sin(y * 0.6f) * 1.8f)) < 0.06f && pix::hashf((int)std::floor(x / 4), (int)std::floor(z / 4) * 13 + (int)std::floor(y / 4), 41) < 0.4f && h.n.z < 0.8f) {
      sh = std::max(0, sh - 2); col = r.c[sh];
    }
    // moss: a soft cap on the up-facing tops, its edge a slow wave (no speckle)
    const float wave = std::sin(x * 0.31f + y * 0.17f) * std::sin(y * 0.27f - z * 0.21f + 1.3f);
    if (moss > 0 && h.n.z + wave * 0.22f > 1.02f - moss * 0.6f) { col = mr.c[std::clamp(sh + (h.n.z > 0.9f ? 1 : 0), 1, 4)]; return; }
    // lichen: a few small round rosettes on the sides
    const float cs = 5.0f; const int ix = (int)std::floor(x / cs), iy = (int)std::floor(y / cs), iz = (int)std::floor(z / cs);
    if (h.n.z < 0.7f && pix::hashf(ix, iy * 19 + iz * 5, 23) < lichen * 0.6f) {
      const float cx = (ix + 0.3f + 0.4f * pix::hashf(ix, iy, 31)) * cs, cy = (iy + 0.5f) * cs, cz = (iz + 0.3f + 0.4f * pix::hashf(iz, ix, 37)) * cs;
      const float d = std::hypot(std::hypot(x - cx, y - cy), z - cz);
      if (d < 1.5f) col = d < 0.8f ? li2 : li;
    }
  };
  return m.mat(s);
}
/** The foot of a rock: a few pebbles half sunk round it and tufts of grass growing at its edge. */
void skirt(Model& m, Rng& r, float rx, float ry, int pebble, int tuft, int pebbles, int tufts) {
  for (int i = 0; i < pebbles; i++) {
    const float a = r.range(0, TAU), d = r.range(1.0f, 1.35f), sz = r.range(0.9f, 2.0f);
    m.ball(V(std::cos(a) * rx * d, std::sin(a) * ry * d, sz * 0.15f), V(sz, sz * 0.8f, sz * 0.6f), pebble, 0);
  }
  for (int i = 0; i < tufts; i++) {
    const float a = r.range(0, TAU), d = r.range(0.85f, 1.12f), x = std::cos(a) * rx * d, y = std::sin(a) * ry * d, h = r.range(2.2f, 4.0f);
    for (int b = -1; b <= 1; b++) {
      const float ba = a + b * 0.7f;
      m.cone(V(x, y, 0), V(x + std::cos(ba) * 1.2f, y + std::sin(ba) * 0.8f, h * (b ? 0.75f : 1.0f)), 0.65f, 0.05f, tuft, 1);
    }
  }
}

void rock(Model& m, Rng& r, const Palette& p, World w, int st) {
  m.ground = true;
  if (w == World::Light) {
    Ramp c = ramp(p.rock[0]);
    const int peb = m.mat(ramp(mix(p.rock[0], p.earth[0], 0.25f)), 0, 4);
    const int tuft = m.mat(ramp(mix(p.grass[3], p.earth[2], 0.15f)));
    switch (st) {
      default:
      case 0: {   // a boulder settled deep in the turf, a smaller one leaning on it
        int s = rockMat(m, c, 9, p, 0.35f, 0.25f, false);
        m.ball(V(0, 0, 3.5f), V(14, 11, 11), s); m.ball(V(10, -6, 1), V(6, 5, 5), s);
        skirt(m, r, 13, 10, peb, tuft, 5, 6); break; }
      case 1: {   // a cairn: flat stones stacked by hand on a sunk base
        int s = rockMat(m, c, 6, p, 0.04f, 0.35f, false);
        m.ball(V(0, 0, 0.5f), V(10, 8, 3), s);
        float x = 0, y = 0;
        for (int i = 0; i < 5; i++) { x += r.range(-0.8f, 0.8f); y += r.range(-0.6f, 0.6f); m.ball(V(x, y, 3.5f + i * 3.6f), V(8 - i * 1.3f, 6.5f - i * 1.0f, 2.0f), s); }
        skirt(m, r, 10, 8, peb, tuft, 6, 4); break; }
      case 2: {   // arcane crystals breaking out of a split rock
        int s = rockMat(m, c, 6, p, 0.2f, 0.2f, false);
        m.ball(V(0, 0, 0), V(13, 9, 7), s); m.ball(V(-9, 4, 0), V(6, 5, 4), s);
        Mat cr; cr.ramp = ramp(rgb(0x8ad0e8)); cr.facets = 6; cr.glow = rgba(rgb(0xc8f4ff), 0.25f); int cm = m.mat(cr);
        for (int i = 0; i < 4; i++) { float a = i * 1.6f, d = 3 + (i % 2) * 2, h = r.range(12, 20); Vector3 b = { std::cos(a) * d, std::sin(a) * d * 0.7f, 3 };
          Vector3 t = { b.x * 1.5f, b.y * 1.5f, h }; m.cone(b, t, 2.6f, 2.4f, cm, 0); m.cone(t, { t.x * 1.05f, t.y * 1.05f, t.z + 4 }, 2.4f, 0.05f, cm, 0); }
        skirt(m, r, 12, 8, peb, tuft, 4, 4); break; }
      case 3: {   // a flat slab barely above the turf, cracked, a chip beside it
        int s = rockMat(m, c, 7, p, 0.22f, 0.3f, false);
        m.ball(V(0, 0, -1.5f), V(18, 13, 5.5f), s); m.ball(V(15, 7, -0.5f), V(5, 4, 2.2f), s);
        skirt(m, r, 17, 12, peb, tuft, 4, 8); break; }
      case 4: {   // a mossy cluster: three stones of different sizes grown over
        int s = rockMat(m, c, 7, p, 0.5f, 0.2f, false);
        m.ball(V(-7, 1, 2.5f), V(10, 9, 9), s); m.ball(V(6, 3, 1.5f), V(7.5f, 7, 7), s); m.ball(V(3, -7, 0.5f), V(5, 4.5f, 4), s);
        skirt(m, r, 14, 10, peb, tuft, 3, 9); break; }
      case 5: {   // a jagged spire: a bent, faceted shard with two smaller ones and rubble at its foot
        int s = rockMat(m, c, 5, p, 0.1f, 0.3f, false);
        m.cone(V(0, 0, -2), V(-1, 1, 20), 9, 4.5f, s, 0); m.cone(V(-1, 1, 20), V(1, 0, 38), 4.5f, 0.3f, s, 0);
        m.cone(V(8, -3, -1), V(10, -4, 14), 4.5f, 0.3f, s, 0); m.cone(V(-7, 4, -1), V(-9, 5, 9), 3.5f, 0.3f, s, 0);
        skirt(m, r, 10, 8, peb, tuft, 8, 4); break; }
      case 6: {   // a rune stone rising from the earth, its foot packed with stones
        Mat rs = m.mats[rockMat(m, c, 0, p, 0.2f, 0.3f, false)]; auto base = rs.paint; auto glyph = runes(rgba(rgb(0x8ae8ff)), 3);
        rs.paint = [base, glyph](const Hit& h, int& sh, Color& col, Color& g) { base(h, sh, col, g); glyph(h, sh, col, g); };
        int s = m.mat(rs); standing(m, V(0, 0, -3), 6.5f, 3.2f, 25, s);
        skirt(m, r, 7, 4.5f, peb, tuft, 7, 4); break; }
      case 7: {   // a scree pile: a low heap with stones lying on it
        int s = rockMat(m, c, 4, p, 0.1f, 0.2f, false);
        m.ball(V(0, 0, -2), V(13, 9, 6), m.mat(ramp(mix(p.rock[0], p.earth[0], 0.45f)), 0, 5));
        for (int i = 0; i < 12; i++) { float a = r.range(0, TAU), d = std::sqrt(r.f()) * 0.85f, x = std::cos(a) * 13 * d, y = std::sin(a) * 9 * d, z = -2 + 6 * std::sqrt(std::max(0.0f, 1 - d * d)); float sz = r.range(2.2f, 3.8f);
          m.ball(V(x, y, z), V(sz, sz * 0.8f, sz * 0.6f), s); }
        skirt(m, r, 13, 9, peb, tuft, 6, 5); break; }
      case 8: {   // a split rock: two halves with a gap where grass grows
        int s = rockMat(m, c, 8, p, 0.4f, 0.25f, false);
        m.ball(V(-8, 0, 3), V(8, 11, 11), s); m.ball(V(8, 0, 2.5f), V(8, 10, 10), s);
        for (int b = -1; b <= 1; b++) m.cone(V(0, b * 3.0f, 0), V(b * 0.6f, b * 3.5f, 5 + (b ? 0 : 2)), 0.7f, 0.05f, tuft, 1);
        skirt(m, r, 15, 10, peb, tuft, 4, 6); break; }
      case 9: {   // an old arch: sunk pillars, a fallen block, moss along the top
        int s = rockMat(m, c, 0, p, 0.5f, 0.35f, false);
        m.box(V(-12, 0, 14), V(3.5f, 3.5f, 16), 0, s); m.box(V(12, 0, 14), V(3.5f, 3.5f, 16), 0, s);
        for (int i = 0; i <= 10; i++) { float t = i / 10.0f * PIF; m.box(V(-12 * std::cos(t), 0, 30 + 9 * std::sin(t)), V(3, 3.5f, 2.5f), 0, s); }
        m.box(V(5, -7, 1), V(3, 2.4f, 2), 0.6f, s);
        skirt(m, r, 15, 5, peb, tuft, 6, 6); break; }
    }
    return;
  }
  Ramp ob = hexRamp({ 0x0b0912, 0x17131f, 0x252036, 0x3d3658, 0x9a8cd0 }), bone = ramp(rgb(0xcfc6b4), 0.8f);
  Color vio = rgba(p.flowers[3]), teal = rgba(p.flowers[1]);
  const int peb = m.mat(hexRamp({ 0x100c18, 0x1c1828, 0x2a2438, 0x3a3450, 0x5a5078 }), 0, 4);
  const int tuft = m.mat(hexRamp({ 0x1e1a28, 0x2a2438, 0x38304a, 0x463e5c, 0x5a5070 }));
  switch (st) {
    default:
    case 0: { int s = rockMat(m, ob, 10, p, 0.2f, 0.2f, true); m.ball(V(0, 0, 3.5f), V(15, 12, 11), s); m.ball(V(-11, 5, 0.5f), V(5, 4, 4), s); skirt(m, r, 14, 11, peb, tuft, 5, 4); break; }
    case 1: { m.ball(V(0, 0, 0), V(10, 8, 4), rockMat(m, ob, 6, p, 0, 0.2f, true));
      Mat cr; cr.ramp = ramp(p.foliage[1]); cr.facets = 6; cr.glow = rgba(p.flowers[3], 0.3f); int cm = m.mat(cr);
      for (int i = 0; i < 3; i++) { float a = i * 2.1f, h = r.range(14, 22); Vector3 b = { std::cos(a) * 4, std::sin(a) * 3, 1 }; m.cone(b, { b.x * 1.4f, b.y * 1.4f, h }, 3.2f, 3, cm, 0); m.cone({ b.x * 1.4f, b.y * 1.4f, h }, { b.x * 1.5f, b.y * 1.5f, h + 5 }, 3, 0.05f, cm, 0); }
      skirt(m, r, 10, 8, peb, tuft, 5, 3); break; }
    case 2: { int b = m.mat(bone); for (int i = 0; i < 7; i++) { float a = r.range(0, TAU), x = r.range(-10, 10), y = r.range(-7, 7);
        m.cone(V(x - std::cos(a) * 5, y - std::sin(a) * 5, 1.0f), V(x + std::cos(a) * 5, y + std::sin(a) * 5, 1.0f), 1.1f, 1.1f, b, 0); }
      Mat sk; sk.ramp = bone; sk.paint = [](const Hit& h, int&, Color& col, Color&) { if (h.local.y < -0.6f && std::abs(std::abs(h.local.x) - 0.38f) < 0.2f && h.local.z > -0.1f && h.local.z < 0.4f) col = { 20, 12, 28, 255 }; };
      m.ball(V(0, -2, 3), V(5, 4.5f, 4.5f), m.mat(sk)); skirt(m, r, 11, 8, peb, tuft, 3, 5); break; }
    case 3: { Mat em = m.mats[rockMat(m, ob, 9, p, 0, 0.1f, true)]; auto base = em.paint;
      em.paint = [base](const Hit& h, int& sh, Color& col, Color& g) { base(h, sh, col, g); if (std::abs(std::sin(h.p.x * 0.6f + h.p.z * 0.9f) * 3 - h.p.y * 0.2f) < 0.25f && h.n.z < 0.8f) { col = { 255, 122, 48, 255 }; g = { 255, 110, 40, 230 }; } };
      m.ball(V(0, 0, 3.5f), V(15, 12, 11), m.mat(em)); skirt(m, r, 14, 11, peb, tuft, 6, 2); break; }
    case 4: { int s = rockMat(m, ob, 6, p, 0.1f, 0.3f, true); m.ball(V(0, 0, 0.5f), V(10, 8, 3), s); float x = 0;
      for (int i = 0; i < 4; i++) { x += r.range(-0.8f, 0.8f); m.ball(V(x, r.range(-0.6f, 0.6f), 3.5f + i * 3.6f), V(8 - i * 1.4f, 6.5f - i * 1.1f, 2.0f), s); }
      skirt(m, r, 10, 8, peb, tuft, 6, 3); break; }
    case 5: { m.ball(V(0, 0, 0), V(10, 8, 3.5f), rockMat(m, ob, 5, p, 0, 0.2f, true)); Mat sh; sh.ramp = ob; sh.facets = 4; int s = m.mat(sh); Mat g; g.ramp = ramp(p.flowers[3]); g.emissive = true; int gm = m.mat(g);
      const float X[3] = { -8, 1, 9 }, Z[3] = { 16, 24, 14 };
      for (int i = 0; i < 3; i++) { m.cone(V(X[i], 0, Z[i]), V(X[i], 0, Z[i] + 7), 3, 0.05f, s, 0); m.cone(V(X[i], 0, Z[i]), V(X[i], 0, Z[i] - 5), 3, 0.05f, s, 0); m.ball(V(X[i], 0, Z[i] - 7), V(0.8f, 0.8f, 0.6f), gm, 0); m.prims.back().shadow = false; }
      skirt(m, r, 10, 8, peb, tuft, 5, 2); break; }
    case 6: { Mat rs = m.mats[rockMat(m, ob, 0, p, 0.1f, 0.2f, true)]; auto base = rs.paint; auto glyph = runes(vio, 5);
      rs.paint = [base, glyph](const Hit& h, int& sh, Color& col, Color& g) { base(h, sh, col, g); glyph(h, sh, col, g); };
      standing(m, V(0, 0, -3), 6, 3, 25, m.mat(rs)); skirt(m, r, 7, 4.5f, peb, tuft, 7, 3); break; }
    case 7: { m.cone(V(2, 0, 0), V(2, 0, 0.3f), 15, 15, m.mat(hexRamp({ 0x06040a, 0x0a0612, 0x100a1a, 0x1a1028, 0x2a1e3a })), 0);
      Mat iw; iw.ramp = ob; iw.facets = 8; iw.paint = [teal](const Hit& h, int&, Color& col, Color& g) {
        if (std::abs(h.n.z) < 0.7f && (std::abs(h.p.x - 4) < 0.7f || std::abs(h.p.x + 3) < 0.7f) && h.p.y < 0) { col = { 10, 6, 18, 255 }; if (h.p.z < 2) g = teal; } };
      m.ball(V(0, 0, 6), V(12, 10, 11), m.mat(iw)); skirt(m, r, 13, 11, peb, tuft, 4, 2); break; }
    case 8: { Mat sk; sk.ramp = bone; sk.paint = [vio](const Hit& h, int&, Color& col, Color& g) {
        if (h.local.y < -0.5f && std::abs(std::abs(h.local.x) - 0.38f) < 0.2f && h.local.z > -0.05f && h.local.z < 0.4f) { col = { 16, 10, 22, 255 }; g = vio; }
        if (h.local.y < -0.6f && h.local.z < -0.45f && std::abs(h.local.x) < 0.35f && ((int)std::floor(h.p.x)) % 2 == 0) col = { 30, 20, 40, 255 }; };
      m.ball(V(0, 0, 4.5f), V(8, 7.5f, 7), m.mat(sk)); skirt(m, r, 8, 7, peb, tuft, 5, 4); break; }   // half buried
    case 9: { Mat ms = m.mats[rockMat(m, ob, 0, p, 0, 0.15f, true)]; auto base = ms.paint;
      ms.paint = [base, vio](const Hit& h, int& sh, Color& col, Color& g) { base(h, sh, col, g); if (std::abs(h.local.x - std::sin(h.local.z * 4) * 0.3f) < 0.08f && std::abs(h.n.z) < 0.6f) { col = vio; g = vio; } };
      standing(m, V(-2, 0, -3), 7, 3.5f, 35, m.mat(ms), true); m.ball(V(11, -2, 1), V(4.5f, 3.5f, 3), rockMat(m, ob, 5, p, 0, 0.2f, true));
      skirt(m, r, 8, 5, peb, tuft, 6, 2); break; }
  }
}

void feature(Model& m, Rng& r, const Palette& p, World w, int st) {
  m.ground = true;
  if (w == World::Light) {
    const int peb = m.mat(ramp(mix(p.rock[0], p.earth[0], 0.25f)), 0, 4), tuft = m.mat(ramp(mix(p.grass[3], p.earth[2], 0.15f)));
    switch (st) {   // what grows and lies at each one's foot
      case 1: skirt(m, r, 20, 15, peb, tuft, 4, 0); break;
      case 2: skirt(m, r, 10, 10, peb, tuft, 2, 6); break;
      case 3: case 9: skirt(m, r, 21, 5, peb, tuft, 3, 7); break;
      case 6: skirt(m, r, 20, 6, peb, tuft, 3, 6); break;
      case 7: skirt(m, r, 8, 8, peb, tuft, 3, 6); break;
      case 5: skirt(m, r, 20, 13, peb, tuft, 6, 4); break;
      default: break;
    }
    Ramp bark = ramp(p.trunk), wood = ramp(p.earth[2]), earth = ramp(p.earth[0]), stone = ramp(p.rock[2]), grass = ramp(p.grass[1]), grassHi = ramp(p.grass[3]);
    switch (st) {
      default:
      case 0: { Mat g; g.ramp = grass; g.paint = grassTop(grassHi); mound(m, 22, 16, 11, m.mat(g)); break; }
      case 1: { Mat g; g.ramp = grass; g.paint = grassTop(grassHi); mound(m, 20, 15, 10, m.mat(g)); int s = stoneMat(m, ramp(p.rock[0]), 6); m.ball(V(-5, 0, 9), V(8, 6, 6), s); m.ball(V(7, -4, 7), V(6, 5, 5), s); break; }
      case 2: { Mat b; b.ramp = bark; b.speck = 0.1f; b.paint = [wood](const Hit& h, int&, Color& col, Color&) { if (h.n.z > 0.9f) { float d = std::sqrt(h.p.x * h.p.x + h.p.y * h.p.y); col = d > 7.2f ? wood.c[1] : wood.c[((int)(d * 0.55f)) % 2 ? 2 : 4]; } };
        int bm = m.mat(b); m.cone(V(0, 0, 0), V(0, 0, 13), 8.5f, 8, bm, 0);
        for (int i = 0; i < 4; i++) { float a = i * TAU / 4 + 0.5f; m.cone(V(std::cos(a) * 6, std::sin(a) * 6, 3), V(std::cos(a) * 12, std::sin(a) * 12, 0), 2.4f, 1.2f, bm, 0); } break; }
      case 3: log(m, 40, 5, bark, wood); break;
      case 4: { Mat g; g.ramp = grass; g.paint = grassTop(grassHi, 0.16f, rgba(p.flowers[r.rangei(0, 3)])); mound(m, 20, 15, 10, m.mat(g)); break; }
      case 5: { Mat rk; rk.ramp = ramp(mix(p.rock[0], p.earth[0], 0.35f)); rk.facets = 7; rk.paint = grassTop(grassHi); int s = m.mat(rk); m.ball(V(-8, 0, 7), V(14, 12, 13), s); m.ball(V(9, -2, 6), V(12, 10, 11), s); break; }
      case 6: { int bm = m.mat(bark, 0.1f); m.limb({ V(-22, 0, 0), V(-16, 0, 14), V(-6, 0, 18), V(4, 0, 0) }, 3.6f, 2, bm); m.limb({ V(-4, 4, 0), V(4, 4, 10), V(14, 3, 13), V(22, 2, 0) }, 3.2f, 1.6f, bm); break; }
      case 7: { int s = stoneMat(m, stone, 0, &p); m.box(V(0, 0, 0.5f), V(7, 7, 1.5f), 0.3f, s); m.cone(V(0, 0, 3), V(0, 0, 26), 4.5f, 4.2f, s, 0);
        m.ball(V(0, 0, 26), V(4.4f, 4.4f, 1.6f), s); m.ball(V(12, -3, 2), V(4, 3, 2), s); m.ball(V(-9, 5, 1.5f), V(3, 2.5f, 1.5f), s); break; }
      case 8: { Mat a; a.ramp = earth; a.paint = [](const Hit& h, int&, Color& col, Color&) { if (pix::hashf((int)std::floor(h.p.x * 0.7f), (int)std::floor(h.p.y * 0.7f) * 9, 4) < 0.08f) col = { 30, 20, 20, 255 }; if (h.n.z > 0.97f) col = { 20, 12, 10, 255 }; };
        mound(m, 14, 11, 10, m.mat(a)); break; }
      case 9: log(m, 40, 5, bark, wood, false, 77, &p); break;
    }
    return;
  }
  {
    const int peb = m.mat(hexRamp({ 0x100c18, 0x1c1828, 0x2a2438, 0x3a3450, 0x5a5078 }), 0, 4), tuft = m.mat(hexRamp({ 0x1e1a28, 0x2a2438, 0x38304a, 0x463e5c, 0x5a5070 }));
    if (st == 1 || st == 4) skirt(m, r, 18, 5, peb, tuft, 3, 5);
    else if (st == 5) skirt(m, r, 10, 10, peb, tuft, 3, 5);
    else if (st == 6 || st == 7) skirt(m, r, 21, 5, peb, tuft, 3, 5);
    else if (st == 2 || st == 8) skirt(m, r, 12, 6, peb, tuft, 5, 3);
  }
  Ramp ob = hexRamp({ 0x0b0912, 0x17131f, 0x252036, 0x3d3658, 0x9a8cd0 }), bark = ramp(mix(p.trunk, p.rock[1], 0.4f), 0.9f), wood = ramp(rgb(0x5a4a5a)), bone = ramp(rgb(0xcfc6b4), 0.8f);
  Color vio = rgba(p.flowers[3]), teal = rgba(p.flowers[1]);
  switch (st) {
    default:
    case 0: { Mat g; g.ramp = ramp(p.grass[0], 0.9f); g.paint = [teal](const Hit& h, int&, Color& col, Color& gl) { float d = std::sqrt((h.p.x - 2) * (h.p.x - 2) + h.p.y * h.p.y); if (h.n.z > 0.85f && d < 7) { col = d > 5.5f ? Color{ 40, 30, 60, 255 } : Color{ 10, 6, 18, 255 }; if (d < 2) gl = teal; } };
      mound(m, 22, 16, 9, m.mat(g)); break; }
    case 1: { int bm = m.mat(bark, 0.1f); m.limb({ V(-17, 0, 0), V(-14, 0, 20), V(-2, 0, 30), V(10, 0, 22), V(17, 0, 0) }, 4, 2.4f, bm);
      for (int i = 0; i < 8; i++) { float t = (i + 0.5f) / 8, x = -17 + 34 * t, z = std::sin(t * PIF) * 28; m.cone(V(x, 0, z), V(x + 1, -2.5f, z + 2), 0.8f, 0.05f, bm, 0); } break; }
    case 2: { int s = stoneMat(m, ramp(rgb(0x8a8498)), 0, &p); m.cone(V(-16, 0, 4.5f), V(6, 2, 4.5f), 4.5f, 4, s, 0); m.ball(V(11, 2, 5), V(4.8f, 4.8f, 4.8f), s);
      m.cone(V(-4, 0, 8), V(0, -2, 14), 1.6f, 1.4f, s, 0); break; }
    case 3: { Mat fs; fs.ramp = hexRamp({ 0x06040a, 0x0a0612, 0x100a1a, 0x1a1028, 0x2a1e3a }); fs.paint = [vio](const Hit& h, int&, Color& col, Color& g) { if (std::abs(h.local.y) < 0.25f) { col = vio; g = vio; } };
      m.box(V(0, 0, 0.3f), V(18, 2.5f, 0.3f), 0.25f, m.mat(fs)); break; }
    case 4: { int b = m.mat(bone); m.cone(V(-18, 0, 1.5f), V(18, 0, 1.5f), 1.6f, 1.4f, b, 0);
      for (int i = 0; i < 6; i++) { float x = -14 + i * 5.6f, h = 18 - std::abs(i - 2.5f) * 3; for (int sgn = -1; sgn <= 1; sgn += 2)
          m.limb({ V(x, 0, 1.5f), V(x, sgn * 4.0f, h * 0.6f), V(x + 1, sgn * 2.0f, h) }, 1.0f, 0.7f, b, 0); } break; }
    case 5: { Mat bm; bm.ramp = bark; bm.paint = [teal](const Hit& h, int&, Color& col, Color& g) { if (h.n.z > 0.9f) { float d = std::sqrt(h.p.x * h.p.x + h.p.y * h.p.y); col = d < 5 ? Color{ 10, 6, 16, 255 } : col; if (d < 1.5f) g = teal; } };
      m.cone(V(0, 0, 0), V(0, 0, 16), 8.5f, 8, m.mat(bm), 0); break; }
    case 6: { log(m, 40, 5, bark, wood, true); Ramp fr = ramp(rgb(0xb8a8c8)); int f = m.mat(fr); for (int i = 0; i < 3; i++) m.ball(V(-10 + i * 9.0f, -3, 8.9f), V(3, 3, 1.4f), f, 0); break; }
    case 7: { log(m, 40, 5, bark, wood); Mat c; c.ramp = ramp(p.flowers[1]); c.glow = rgba(p.flowers[1], 0.75f); int cm = m.mat(c); int stemm = m.mat(ramp(rgb(0x9a90b0)));
      for (int i = 0; i < 5; i++) { float x = -15 + i * 7.0f; m.cone(V(x, -2, 7.6f), V(x, -2, 10.6f), 0.6f, 0.5f, stemm, 0); m.ball(V(x, -2, 11.1f), V(2.8f, 2.8f, 1.5f), cm, 0); } break; }
    case 8: { Mat rs; rs.ramp = ob; rs.paint = runes(vio, 9); int s = m.mat(rs); standing(m, V(-4, 0, 0), 6, 3, 22, s); m.cone(V(9, 0, 0), V(10, 0, 12), 4, 0.5f, stoneMat(m, ob, 4), 0); break; }
    case 9: { Mat g; g.ramp = ramp(rgb(0x2a2440), 1.0f); g.paint = grassTop(ramp(rgb(0x3a3458))); mound(m, 22, 16, 10, m.mat(g)); break; }
  }
}

} // namespace

Sheet stone(Element e, World w, int style, const Palette& p, uint64_t seed, Vector3 sun, int dirs) {
  // on the tile grid at the standard pixel size (see TILED)
  return make(seed, 1, [&](Model& m, Rng& r, int, int) {
    if (e == Element::Rock) rock(m, r, p, w, style);
    else feature(m, r, p, w, style);
  }, sun, dirs, TILED);
}

} // namespace ew::pix3
