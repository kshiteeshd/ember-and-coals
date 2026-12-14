// 3D pixel-art light props of both worlds: Heartflames, lanterns, rifts (16 directions × 8-frame
// loops). Flames and sparks are view-independent 2D overlays anchored at 3D points; orbs, rings
// and portals are geometry (they turn with the object).
#include "game/art/pix3d_art.h"
#include <algorithm>
#include <cmath>

namespace ew::pix3 {
namespace {

using pix::ramp;
using pix::rgba;
Vector3 V(float x, float y, float z) { return { x, y, z }; }
Ramp hexRamp(std::initializer_list<uint32_t> hex) { Ramp r; int i = 0; for (uint32_t h : hex) r.c[i++] = rgba(rgb(h)); return r; }

/** 2D pixel flame of height h rising from (x, y), phase ph. */
void flame2d(Frame& f, float x, float y, float h, float w, float ph, Col hot, Col mid, Col rim, uint32_t salt) {
  for (int j = 0; j < (int)h; j++) {
    float t = j / h;
    float wob = std::sin(ph * TAU + t * 5.0f) * t * 1.6f + std::sin(ph * TAU * 2 + t * 9) * t * 0.6f;
    float hw = w * std::pow(1 - t, 0.75f) * (1 + 0.15f * std::sin(ph * TAU + j));
    for (int i = (int)std::floor(-hw); i <= (int)std::ceil(hw); i++) {
      float u = std::abs(i) / std::max(0.5f, hw);
      if (u > 1) continue;
      float heat = (1 - u) * (1 - t * 0.8f) + pix::hashf(i, j + (int)(ph * 8) * 7, salt) * 0.25f;
      Col c = heat > 0.75f ? hot : heat > 0.4f ? mid : rim;
      int px = (int)std::floor(x + wob + i), py = (int)std::floor(y - j);
      f.put(px, py, rgba(c)); f.glowPx(px, py, rgba(c, heat > 0.4f ? 1.0f : 0.7f));
    }
  }
  for (int k = 0; k < 2; k++) { float sp = std::fmod(ph + k * 0.5f, 1.0f); f.glowPx((int)(x + std::sin((k + 1) * 3.1f + sp * 4) * 3), (int)(y - h - sp * 8), rgba(mid, 1 - sp)); }
}
struct Fire { Col hot, mid, rim; };
const Fire FIRE_WARM{ rgb(0xfff6d0), rgb(0xffb347), rgb(0xe8622a) };
const Fire FIRE_PALE{ rgb(0xf4f8ff), rgb(0xb8d0ff), rgb(0x6a7aff) };
const Fire FIRE_VIOLET{ rgb(0xffffff), rgb(0xc8a0ff), rgb(0x7a4aff) };
void fire(Model& m, Vector3 at, float h, float w, float ph, Fire c, uint32_t salt) {
  m.overlay(at, [=](Frame& f, float x, float y) { flame2d(f, x, y, h, w, ph, c.hot, c.mid, c.rim, salt); });
}
int glowMat(Model& m, Col c, float alpha = 1) { Mat g; g.ramp = ramp(c); g.emissive = true; g.glow = rgba(c, alpha); return m.mat(g); }
/** Orb (emissive sphere) that pulses with the phase. */
void orb(Model& m, Vector3 c, float r, float ph, Col col) { float rr = r * (1 + 0.12f * std::sin(ph * TAU)); m.ball(c, { rr, rr, rr }, glowMat(m, col), 0); m.prims.back().shadow = false; }
/** Ring of beads (orbits, halos, chains) around a centre, tilted by `tilt` (0 = horizontal). */
void beads(Model& m, Vector3 c, float rx, float ry, int n, float rot, float size, int mat, float tilt = 0) {
  for (int i = 0; i < n; i++) { float a = i * TAU / n + rot; m.ball({ c.x + std::cos(a) * rx, c.y + std::sin(a) * ry * std::cos(tilt), c.z + std::sin(a) * ry * std::sin(tilt) }, { size, size, size }, mat, 0); }
}
/** Flagstone disc the Heartflames stand on. */
void flags(Model& m, const Ramp& stone, float r) {
  // The plaza is part of the painted ground (the road network paints it, so roads pour into it);
  // the model carries no disc of its own (it would be clipped by the frame and doubled).
  if (true) { (void)m; (void)stone; (void)r; return; }
  Mat f; f.ramp = stone; f.paint = [](const Hit& h, int& sh, Color& col, Color&) {
    float a = std::atan2(h.p.y, h.p.x), d = std::sqrt(h.p.x * h.p.x + h.p.y * h.p.y);
    if (std::abs(std::sin(a * 5 + (d > 12 ? 0.6f : 0))) > 0.96f || std::abs(d - 12) < 0.5f) sh = std::max(0, sh - 2);
    (void)col; };
  int fm = m.mat(f);
  m.cone(V(0, 0, 0), V(0, 0, 1.2f), r, r * 0.97f, fm, 0);
}
/** Swirling portal surface: a pattern for a disc / box in local coordinates. */
std::function<void(const Hit&, int&, Color&, Color&)> swirlPaint(float ph, int arms, Col arm, Col ink, Col rim, bool vertical) {
  return [=](const Hit& h, int& sh, Color& col, Color& g) {
    float u = vertical ? h.local.x : h.local.x, v = vertical ? h.local.z : h.local.y;
    float d = std::sqrt(u * u + v * v), a = std::atan2(v, u);
    if (d > 1.0f) d = 1.0f;
    float s = std::sin(a * arms + d * 8 - ph * TAU);
    col = d > 0.86f ? rgba(rim) : s > 0.5f ? rgba(arm) : rgba(ink);
    if (s > 0.5f && d < 0.86f) g = rgba(arm, 0.9f * (1 - d * 0.7f));
    if (d < 0.18f) g = rgba(arm);
    (void)sh;
  };
}
Mat paintMat(Ramp r, std::function<void(const Hit&, int&, Color&, Color&)> pt) { Mat m; m.ramp = r; m.paint = std::move(pt); return m; }

// ---------------------------------------------------------------- Heartflames
void heartLight(Model& m, Rng& r, const Palette& p, int st, float ph) {
  Ramp stone = ramp(p.rock[2]), stoneD = ramp(p.rock[0]), iron = ramp(rgb(0x4a4450)), gold = ramp(rgb(0xd8a848)), wood = ramp(p.trunk);
  int S = m.mat(stone, 0.05f), SD = m.mat(stoneD, 0.05f), I = m.mat(iron), G = m.mat(gold);
  switch (st) {
    default:
    case 0: flags(m, stone, 21); m.cone(V(0, 0, 1), V(0, 0, 14), 5, 4.5f, S, 0); m.cone(V(0, 0, 14), V(0, 0, 18), 6, 11, I, 0); fire(m, V(0, 0, 18), 22, 7, ph, FIRE_WARM, 21); m.light = V(0, 0, 30); break;
    case 1: { flags(m, stone, 19); m.box(V(0, 0, 4), V(10, 10, 3), 0, SD); for (int i = 0; i < 4; i++) { float a = i * TAU / 4 + PIF / 4; m.cone(V(std::cos(a) * 8, std::sin(a) * 8, 7), V(std::cos(a) * 8, std::sin(a) * 8, 26), 1.1f, 1.1f, m.mat(wood), 0); }
      orb(m, V(0, 0, 18), 4.5f, ph, rgb(0xfff2c0)); m.cone(V(0, 0, 26), V(0, 0, 34), 15, 0.4f, m.mat(ramp(rgb(0x8a4a3a))), 0); m.light = V(0, 0, 20); break; }
    case 2: { flags(m, stone, 17); m.cone(V(0, 0, 1), V(0, 0, 6), 7, 6.5f, SD, 0); Mat cr; cr.ramp = ramp(rgb(0x9ad8f0)); cr.facets = 6; cr.glow = rgba(rgb(0xe0faff), 0.2f + 0.25f * (0.5f + 0.5f * std::sin(ph * TAU))); int c = m.mat(cr);
      m.cone(V(0, 0, 6), V(0, 0, 30), 5, 4, c, 0); m.cone(V(0, 0, 30), V(0, 0, 38), 4, 0.05f, c, 0);
      for (int k = 0; k < 3; k++) { float a = ph * TAU + k * TAU / 3; Vector3 q = { std::cos(a) * 11, std::sin(a) * 11, 22 }; m.cone(q, { q.x, q.y, q.z + 3 }, 1.4f, 1.4f, c, 0); m.cone({ q.x, q.y, q.z + 3 }, { q.x, q.y, q.z + 5 }, 1.4f, 0.05f, c, 0); }
      m.light = V(0, 0, 26); break; }
    case 3: { flags(m, stone, 19); int bark = m.mat(ramp(rgb(0xd8c8a0))); Mat lf; lf.ramp = ramp(rgb(0xffe8a0)); lf.speck = 0.06f;
      lf.paint = [ph](const Hit& h, int&, Color&, Color& g) { if (pix::hashf((int)std::floor(h.p.x), (int)std::floor(h.p.y) * 13 + (int)std::floor(h.p.z), (uint32_t)(ph * 8)) < 0.08f) g = { 255, 246, 208, 255 }; };
      int lm = m.mat(lf);
      m.limb({ V(0, 0, 0), V(1, 0, 14), V(0, 0, 26) }, 3, 2, bark, 0); m.cone(V(0, 0, 20), V(-9, 2, 28), 1.4f, 0.9f, bark, 0); m.cone(V(0, 0, 22), V(9, -2, 30), 1.4f, 0.9f, bark, 0);
      const float X[5] = { -10, 10, 0, -4, 5 }, Y[5] = { 2, -2, 0, -6, 6 }, Z[5] = { 30, 32, 37, 28, 29 }, R[5] = { 7, 7, 9, 6, 6 };
      for (int i = 0; i < 5; i++) m.ball(V(X[i], Y[i], Z[i]), V(R[i], R[i], R[i] * 0.85f), lm, 0); m.light = V(0, 0, 34); break; }
    case 4: { flags(m, stone, 17); m.cone(V(0, 0, 1), V(0, 0, 18), 3.5f, 3.2f, S, 0); m.cone(V(0, 0, 18), V(0, 0, 20), 5, 5, G, 0);
      orb(m, V(0, 0, 28), 5.5f, ph, rgb(0xfff2c0)); int gb = glowMat(m, rgb(0xf0c060), 0.8f);
      beads(m, V(0, 0, 28), 13, 13, 22, ph * TAU / 4, 0.7f, gb, 0.35f); beads(m, V(0, 0, 28), 10, 10, 18, -ph * TAU / 3, 0.7f, gb, 1.3f); m.light = V(0, 0, 28); break; }
    case 5: { flags(m, stone, 25); for (int i = 0; i < 7; i++) { float a = i * TAU / 7 + 0.3f; m.box(V(std::cos(a) * 21, std::sin(a) * 21, 7), V(2.5f, 1.6f, 6 + (i % 3)), a, S); }
      m.cone(V(0, 0, 1), V(0, 0, 6), 6, 5, SD, 0); fire(m, V(0, 0, 6), 20, 5, ph, FIRE_WARM, 11); m.light = V(0, 0, 18); break; }
    case 6: { flags(m, stone, 24); m.box(V(-16, 0, 22), V(3, 3, 21), 0, S); m.box(V(16, 0, 22), V(3, 3, 21), 0, S); m.box(V(0, 0, 45), V(21, 4, 2.5f), 0, S);
      orb(m, V(0, 0, 26), 7, ph, rgb(0xfff6d0)); int ray = glowMat(m, rgb(0xffb347), 0.8f);
      for (int k = 0; k < 8; k++) { float a = k * TAU / 8 + ph * TAU / 8; m.ball(V(std::cos(a) * 11, 0, 26 + std::sin(a) * 11), V(1, 1, 1), ray, 0); }
      fire(m, V(0, 0, 3), 8, 3, ph, FIRE_WARM, 7); m.light = V(0, 0, 26); break; }
    case 7: { flags(m, stone, 21); m.cone(V(0, 0, 1), V(0, 0, 12), 5, 4.5f, S, 0);
      for (int s = -1; s <= 1; s += 2) for (int k = 0; k < 4; k++) { float a = 0.25f + k * 0.28f, len = 16 - k * 2.0f; m.cone(V(s * 5.0f, 0, 16), V(s * (5 + std::cos(a) * len), 0, 16 + std::sin(a) * len), 1.6f, 0.9f, S, 0); }
      m.cone(V(0, 0, 12), V(0, 0, 16), 5, 9, G, 0); fire(m, V(0, 0, 16), 18, 5, ph, FIRE_WARM, 23); m.light = V(0, 0, 26); break; }
    case 8: { flags(m, stone, 19); int wax = m.mat(ramp(rgb(0xf4e8cc)));
      const float X[7] = { -9, -4, 1, 6, 10, -2, 4 }, Y[7] = { 2, 4, 5, 3, 1, -3, -4 }, H[7] = { 9, 14, 18, 12, 8, 7, 10 };
      for (int i = 0; i < 7; i++) { m.cone(V(X[i], Y[i], 1), V(X[i], Y[i], 1 + H[i]), 1.7f, 1.6f, wax, 0); fire(m, V(X[i], Y[i], 1 + H[i]), 4, 1.2f, std::fmod(ph + i * 0.13f, 1.0f), FIRE_WARM, 30 + i); }
      m.light = V(0, 0, 18); break; }
    case 9: { flags(m, stone, 19); Mat mn = paintMat(ramp(mix(p.rock[1], rgb(0x4a4060), 0.4f)), [ph](const Hit& h, int&, Color& col, Color& g) {
        if (h.local.y < -0.6f && (std::abs(h.local.x) < 0.12f || (std::abs(h.local.z - 0.1f) < 0.06f && std::abs(h.local.x) < 0.5f))) { float pl = 0.6f + 0.4f * std::sin(ph * TAU); col = { 255, 180, 80, 255 }; g = rgba(rgb(0xffb347), pl); } });
      m.box(V(0, 0, 18), V(6, 3.5f, 17), 0, m.mat(mn)); m.cone(V(0, 0, 35), V(0, 0, 41), 6.5f, 0.05f, m.mat(mn), 0); orb(m, V(0, 0, 47 + std::sin(ph * TAU)), 3.5f, ph, rgb(0xfff6d0)); m.light = V(0, 0, 46); break; }
  }
  (void)r;
}

void heartDark(Model& m, Rng& r, const Palette& p, int st, float ph) {
  Ramp ob = hexRamp({ 0x0b0912, 0x17131f, 0x252036, 0x3d3658, 0x9a8cd0 }), silver = ramp(rgb(0xb8b4d0)), bone = ramp(rgb(0xcfc6b4), 0.8f), iron = ramp(rgb(0x3a3448));
  int O = m.mat(ob, 0.04f), SV = m.mat(silver), B = m.mat(bone), I = m.mat(iron);
  switch (st) {
    default:
    case 0: flags(m, ob, 21); m.cone(V(0, 0, 1), V(0, 0, 14), 5, 4.5f, O, 0); m.cone(V(0, 0, 14), V(0, 0, 18), 6, 11, SV, 0); fire(m, V(0, 0, 18), 20, 6, ph, FIRE_PALE, 41);
      for (int k = 0; k < 6; k++) { float a = k * TAU / 6; m.ball(V(std::cos(a) * 18, std::sin(a) * 18, 1.4f), V(0.8f, 0.8f, 0.4f), glowMat(m, rgb(0xb8d0ff), std::fmod(ph + k / 6.0f, 1.0f) < 0.5f ? 1.0f : 0.3f), 0); }
      m.light = V(0, 0, 30); break;
    case 1: { flags(m, ob, 17); m.cone(V(0, 0, 1), V(0, 0, 8), 8, 7, O, 0);
      for (int i = 0; i < 9; i++) { float a = i * TAU / 9; m.cone(V(std::cos(a) * 10, std::sin(a) * 10, 8), V(std::cos(a) * 10, std::sin(a) * 10, 40), 0.7f, 0.7f, I, 0); }
      m.cone(V(0, 0, 40), V(0, 0, 44), 11, 4, I, 0); m.cone(V(0, 0, 44), V(0, 0, 50), 0.8f, 0.8f, I, 0);
      float s = 1 + 0.25f * std::sin(ph * TAU); orb(m, V(0, 0, 24), 4.5f * s, ph, rgb(0xffffff)); int sp = glowMat(m, rgb(0xc8a0ff), 0.8f);
      for (int k = 0; k < 4; k++) { float a = k * PIF / 2 + ph * PIF / 2; m.cone(V(0, 0, 24), V(std::cos(a) * 9 * s, 0, 24 + std::sin(a) * 9 * s), 0.6f, 0.05f, sp, 0); }
      m.light = V(0, 0, 24); break; }
    case 2: flags(m, ob, 17); m.box(V(0, 0, 17), V(6.5f, 3.5f, 16), 0, O); m.cone(V(0, 0, 33), V(0, 0, 39), 6.5f, 0.05f, O, 0); orb(m, V(0, 0, 46 + std::sin(ph * TAU) * 1.5f), 4.5f, ph, rgb(0xf4f8ff)); m.light = V(0, 0, 46); break;
    case 3: { flags(m, ob, 17); int wd = m.mat(ramp(mix(p.trunk, p.rock[1], 0.3f))); m.cone(V(0, 0, 0), V(0, 0, 28), 1.6f, 1.6f, wd, 0); m.cone(V(-9, 0, 28), V(9, 0, 28), 1.1f, 1.1f, wd, 0);
      int fb = glowMat(m, rgb(0xff9a40)), fh = glowMat(m, rgb(0xfff0c0)); float flap = std::sin(ph * TAU);
      m.ball(V(0, 0, 33), V(2.8f, 2.4f, 4.5f), fb, 0); m.ball(V(0, -1, 38), V(1.6f, 1.6f, 1.6f), fh, 0);
      for (int s = -1; s <= 1; s += 2) m.limb({ V(s * 1.5f, 0, 34), V(s * 8.0f, 1, 36 + flap * 4), V(s * 15.0f, 2, 40 + flap * 7) }, 2.2f, 0.4f, fb, 0);
      fire(m, V(0, 1, 30), 6, 1.5f, ph, FIRE_WARM, 5); m.light = V(0, 0, 34); break; }
    case 4: { flags(m, ob, 19); m.limb({ V(0, 0, 0), V(0, 0, 16), V(0, 0, 28) }, 3, 2, B, 0); int lt = glowMat(m, rgb(0xe8f0c8), 0.9f);
      const float BX[4] = { -14, -8, 8, 14 }, BY[4] = { 3, -6, 6, -3 }, BZ[4] = { 34, 40, 41, 33 };
      for (int i = 0; i < 4; i++) { m.cone(V(0, 0, 24 + i * 1.5f), V(BX[i], BY[i], BZ[i]), 1.2f, 0.7f, B, 0); float sw = std::sin(ph * TAU + i) * 0.8f; m.ball(V(BX[i] + sw, BY[i], BZ[i] - 5), V(2, 2, 2.8f), lt, 0); }
      m.light = V(0, 0, 32); break; }
    case 5: { flags(m, ob, 25); for (int i = 0; i < 6; i++) { float a = i * TAU / 6 + 0.4f; bool lit = std::fmod(ph * 6 - i + 6, 6.0f) < 2;
        Mat rs = paintMat(ob, [lit](const Hit& h, int&, Color& col, Color& g) { if (std::abs(h.local.x) < 0.25f && std::abs(h.local.z - 0.1f) < 0.4f && std::abs(h.n.z) < 0.5f) { col = { 200, 160, 255, 255 }; g = { 200, 160, 255, (unsigned char)(lit ? 255 : 80) }; } });
        m.box(V(std::cos(a) * 21, std::sin(a) * 21, 6), V(2.5f, 1.6f, 6), a, m.mat(rs)); }
      fire(m, V(0, 0, 10 + std::sin(ph * TAU) * 1.5f), 16, 4, ph, FIRE_VIOLET, 51); m.light = V(0, 0, 20); break; }
    case 6: { flags(m, ob, 17); m.cone(V(0, 0, 1), V(0, 0, 18), 3.5f, 3, O, 0); orb(m, V(0, 0, 30), 8, ph * 0.5f, rgb(0xffe8c0)); int sh = glowMat(m, rgb(0xffb070), 0.7f);
      for (int k = 0; k < 5; k++) { float a = k * TAU / 5 + ph * TAU; m.box(V(std::cos(a) * 15, std::sin(a) * 15, 30), V(2, 1, 2.6f), a, sh); } m.light = V(0, 0, 30); break; }
    case 7: { flags(m, ob, 23); const float PX[4] = { -17, 17, -17, 17 }, PY[4] = { -10, -10, 10, 10 };
      for (int i = 0; i < 4; i++) { m.box(V(PX[i], PY[i], 11), V(1.6f, 1.6f, 11), 0, I); for (int k = 1; k < 9; k++) { float t = k / 9.0f; m.ball(V(PX[i] * (1 - t), PY[i] * (1 - t), 22 - std::sin(t * PIF) * 5 - t * 2), V(0.6f, 0.6f, 0.6f), SV, 0); } }
      fire(m, V(0, 0, 18), 18, 5, ph, FIRE_VIOLET, 61); m.light = V(0, 0, 26); break; }
    case 8: { flags(m, ob, 17); m.cone(V(0, 0, 1), V(0, 0, 14), 5, 4.5f, O, 0); Mat gm; gm.ramp = ramp(rgb(0xc8a0ff)); gm.facets = 5; gm.glow = rgba(rgb(0xc8a0ff), 0.45f);
      gm.paint = [ph](const Hit& h, int& sh, Color& col, Color&) { static const uint32_t FC[4] = { 0xc8a0ff, 0x7ff0e6, 0xff7ab0, 0xa0c8ff }; int f = ((int)((std::atan2(h.n.y, h.n.x) + PIF) / TAU * 4) + (int)(ph * 4)) % 4; col = rgba(rgb(FC[f])); if (sh >= 4) col = { 255, 255, 255, 255 }; };
      int g = m.mat(gm); float bob = std::sin(ph * TAU) * 1.5f; m.cone(V(0, 0, 24 + bob), V(0, 0, 34 + bob), 7, 0.05f, g, 0); m.cone(V(0, 0, 24 + bob), V(0, 0, 16 + bob), 7, 0.05f, g, 0); m.light = V(0, 0, 26); break; }
    case 9: { flags(m, ob, 21); m.box(V(-14, 0, 15), V(2.5f, 2.5f, 15), 0, O); m.box(V(14, 0, 15), V(2.5f, 2.5f, 15), 0, O);
      for (int i = 0; i <= 10; i++) { float t = i / 10.0f * PIF; m.box(V(-14 * std::cos(t), 0, 30 + 10 * std::sin(t)), V(2.5f, 2.5f, 2), 0, O); }
      int wax = m.mat(ramp(rgb(0xd8d0e8))); const float X[5] = { -8, -4, 0, 4, 8 }, H[5] = { 8, 12, 16, 11, 7 };
      for (int i = 0; i < 5; i++) { m.cone(V(X[i], 2, 1), V(X[i], 2, 1 + H[i]), 1.6f, 1.5f, wax, 0); fire(m, V(X[i], 2, 1 + H[i]), 4, 1.2f, std::fmod(ph + i * 0.17f, 1.0f), FIRE_VIOLET, 70 + i); }
      m.light = V(0, 0, 16); break; }
  }
  (void)r; (void)bone; (void)B;
}

// ---------------------------------------------------------------- lanterns
void lanternAny(Model& m, const Palette& p, World w, int st, float ph) {
  const bool dark = w == World::Dark;
  Ramp wood = dark ? ramp(mix(p.trunk, p.rock[1], 0.4f), 0.9f) : ramp(p.trunk), iron = ramp(dark ? rgb(0x3a3448) : rgb(0x4a4450)), stone = ramp(p.rock[2]);
  Ramp silver = ramp(rgb(0xb8b4d0)), bone = ramp(rgb(0xcfc6b4), 0.8f), ob = hexRamp({ 0x0b0912, 0x17131f, 0x252036, 0x3d3658, 0x9a8cd0 });
  int Wd = m.mat(wood, 0.1f), I = m.mat(iron), S = m.mat(stone, 0.05f);
  auto post = [&](float h, int mat, float x = 0) { m.cone(V(x, 0, 0), V(x, 0, h), 1.2f, 1.0f, mat, 0); m.cone(V(x, 0, 0), V(x, 0, 1), 2.4f, 1.6f, mat, 0); };
  auto box = [&](Vector3 c, float wdt, float h, Col glass) { m.box(c, V(wdt, wdt, h), 0, glowMat(m, glass, 0.85f + 0.15f * std::sin(ph * TAU))); m.box(V(c.x, c.y, c.z + h + 0.6f), V(wdt + 0.8f, wdt + 0.8f, 0.6f), 0, I); m.box(V(c.x, c.y, c.z - h - 0.5f), V(wdt + 0.5f, wdt + 0.5f, 0.5f), 0, I); };
  float sw = std::sin(ph * TAU) * 0.8f;
  if (!dark) switch (st) {
    default:
    case 0: post(36, Wd, -5); m.limb({ V(-5, 0, 36), V(-4, 0, 41), V(2, 0, 40) }, 1, 0.8f, Wd, 0); box(V(2 + sw, 0, 31), 2.6f, 3.2f, rgb(0xffd890)); m.light = V(2, 0, 31); break;
    case 1: m.box(V(0, 0, 1.5f), V(6, 6, 1.5f), 0.785f, S); m.cone(V(0, 0, 3), V(0, 0, 15), 2.2f, 2.2f, S, 0); m.box(V(0, 0, 16), V(5, 5, 1), 0.785f, S);
      m.box(V(0, 0, 20.5f), V(3.6f, 3.6f, 3.5f), 0.785f, m.mat(paintMat(stone, [ph](const Hit& h, int&, Color& col, Color& g) { if (std::abs(h.n.z) < 0.5f && std::abs(h.local.z) < 0.5f && std::abs(std::max(std::abs(h.local.x), std::abs(h.local.y)) - 1) < 0.05f) {} if (std::abs(h.n.z) < 0.5f && std::abs(h.local.z) < 0.55f) { float l = std::min(std::abs(h.local.x), std::abs(h.local.y)); if (l < 0.55f) { col = { 255, 216, 144, 255 }; g = { 255, 216, 144, (unsigned char)(220 + 30 * std::sin(ph * TAU)) }; } } })));
      m.cone(V(0, 0, 24), V(0, 0, 30), 8, 0.3f, S, 0); m.light = V(0, 0, 20); break;
    case 2: post(38, Wd); { Mat cr; cr.ramp = ramp(rgb(0x8ad0e8)); cr.facets = 6; cr.glow = rgba(rgb(0xe0faff), 0.3f + 0.3f * std::sin(ph * TAU)); int c = m.mat(cr); m.cone(V(0, 0, 38), V(0, 0, 43), 2.2f, 2, c, 0); m.cone(V(0, 0, 43), V(0, 0, 47), 2, 0.05f, c, 0); } m.light = V(0, 0, 43); break;
    case 3: post(26, Wd); m.cone(V(0, 0, 26), V(0, 0, 27), 4.5f, 4.5f, I, 0); m.cone(V(0, 0, 27), V(0, 0, 33), 1.6f, 1.5f, m.mat(ramp(rgb(0xf4e8cc))), 0); fire(m, V(0, 0, 33), 4, 1.2f, ph, FIRE_WARM, 81); m.light = V(0, 0, 34); break;
    case 4: post(34, Wd, -5); m.cone(V(-5, 0, 34), V(3, 0, 34), 0.8f, 0.8f, Wd, 0); m.box(V(3, 0, 26), V(3.5f, 3.5f, 5), 0, glowMat(m, rgb(0xb8d8e0), 0.4f));
      for (int k = 0; k < 4; k++) { float a = ph * TAU + k * 1.7f; m.ball(V(3 + std::cos(a) * 2, std::sin(a) * 2, 26 + std::sin(a * 1.3f) * 3), V(0.6f, 0.6f, 0.6f), glowMat(m, rgb(0xd8ff7a)), 0); }
      m.light = V(3, 0, 26); break;
    case 5: post(40, Wd, -6); m.cone(V(-6, 0, 40), V(6, 0, 41), 0.8f, 0.8f, Wd, 0); { Mat pp; pp.ramp = ramp(rgb(0xe8503a)); pp.glow = rgba(rgb(0xffa060), 0.55f); pp.paint = [](const Hit& h, int& sh, Color& col, Color&) { if (std::abs(std::sin(h.local.z * 9)) > 0.9f) col = { 120, 30, 20, 255 }; (void)sh; };
        m.ball(V(5 + sw, 0, 31), V(4.5f, 4.5f, 6), m.mat(pp), 0); } m.light = V(5, 0, 31); break;
    case 6: m.box(V(0, 0, 1.5f), V(3.5f, 3.5f, 1.5f), 0, I); m.cone(V(0, 0, 3), V(0, 0, 38), 1, 1, I, 0); box(V(0, 0, 43), 3, 4, rgb(0xffd890)); m.light = V(0, 0, 43); break;
    case 7: post(38, Wd); m.cone(V(0, 0, 38), V(0, 0, 40), 1.8f, 1.8f, I, 0); orb(m, V(0, 0, 44), 4, ph, rgb(0x9ad8ff)); beads(m, V(0, 0, 44), 8, 8, 12, ph * TAU, 0.6f, glowMat(m, rgb(0x9ad8ff), 0.6f), 0.4f); m.light = V(0, 0, 44); break;
    case 8: { int tw = m.mat(ramp(rgb(0x9a6a46)), 0.05f); for (int i = 0; i < 3; i++) m.box(V(0, 0, 4.5f + i * 9.0f), V(4.5f, 4.5f, 4.5f), 0.785f * (i % 2), tw);
      m.cone(V(0, 0, 27), V(0, 0, 30), 3, 6, I, 0); fire(m, V(0, 0, 30), 11, 3.5f, ph, FIRE_WARM, 83); m.light = V(0, 0, 34); break; }
    case 9: for (int i = 0; i < 3; i++) { float a = i * TAU / 3; m.cone(V(std::cos(a) * 6, std::sin(a) * 6, 0), V(std::cos(a) * 2, std::sin(a) * 2, 16), 0.9f, 0.9f, I, 0); }
      m.cone(V(0, 0, 16), V(0, 0, 20), 5, 9, I, 0); fire(m, V(0, 0, 20), 14, 4, ph, FIRE_WARM, 3); m.light = V(0, 0, 26); break;
  }
  else switch (st) {
    default:
    case 0: m.limb({ V(-6, 0, 0), V(-5, 1, 12), V(-7, 0, 24), V(-6, 0, 34) }, 1.3f, 1, Wd, 0); m.cone(V(-6, 0, 34), V(3, 0, 35), 0.8f, 0.8f, Wd, 0);
      m.box(V(3 + sw, 0, 26), V(3.5f, 3.5f, 5), 0, glowMat(m, rgb(0x304050), 0.3f)); for (int j = 0; j < 6; j++) m.ball(V(3 + sw + std::sin(ph * TAU + j) * 1.2f, 0, 23 + j), V(0.6f, 0.6f, 0.6f), glowMat(m, rgb(0x7ff0e6)), 0);
      m.light = V(3, 0, 26); break;
    case 1: post(30, m.mat(bone)); m.ball(V(0, 0, 36), V(5, 4.5f, 4.5f), m.mat(paintMat(bone, [ph](const Hit& h, int&, Color& col, Color& g) { if (h.local.y < -0.55f && std::abs(std::abs(h.local.x) - 0.38f) < 0.2f && h.local.z > -0.05f && h.local.z < 0.4f) { col = { 127, 240, 230, 255 }; g = { 127, 240, 230, (unsigned char)(160 + 90 * std::sin(ph * TAU)) }; } })), 0); m.light = V(0, 0, 36); break;
    case 2: { int sv = m.mat(silver); m.box(V(0, 0, 1.5f), V(3.5f, 3.5f, 1.5f), 0, sv); m.cone(V(0, 0, 3), V(0, 0, 34), 1, 1, sv, 0);
      for (int s = -1; s <= 1; s += 2) m.limb({ V(0, 0, 34), V(s * 6.0f, 0, 37), V(s * 4.0f, 0, 45) }, 0.8f, 0.6f, sv, 0); orb(m, V(0, 0, 41), 3.5f, ph, rgb(0xf8f4ff)); m.light = V(0, 0, 41); break; }
    case 3: post(34, Wd, -4); m.cone(V(-4, 0, 34), V(5, 0, 34), 0.8f, 0.8f, Wd, 0); m.box(V(5, 0, 28), V(3.5f, 3.5f, 4.5f), 0, glowMat(m, rgb(0xe8d8a0), 0.7f));
      for (int k = 0; k < 3; k++) { float a = ph * TAU * (k % 2 ? 1 : -1) + k * 2.1f; m.ball(V(5 + std::cos(a) * 8, std::sin(a) * 6, 30 + std::sin(a * 2) * 3), V(1, 0.5f, 0.6f), m.mat(ramp(rgb(0xd8d0e0))), 0); m.prims.back().shadow = false; }
      m.light = V(5, 0, 28); break;
    case 4: { m.cone(V(-3, 0, 0), V(-1, 0, 20), 0.9f, 0.9f, I, 0); m.cone(V(3, 0, 0), V(1, 0, 20), 0.9f, 0.9f, I, 0); Mat cr; cr.ramp = ramp(p.foliage[1]); cr.facets = 4; cr.glow = rgba(rgb(0xc8a0ff), 0.4f + 0.4f * std::sin(ph * TAU)); int c = m.mat(cr);
      m.cone(V(0, 0, 20), V(0, 0, 33), 4, 0.05f, c, 0); m.cone(V(0, 0, 20), V(0, 0, 16), 4, 0.05f, c, 0); m.light = V(0, 0, 26); break; }
    case 5: m.box(V(0, 0, 1), V(3.5f, 3.5f, 1), 0, I); m.cone(V(0, 0, 2), V(0, 0, 22), 1, 0.8f, I, 0); m.cone(V(0, 0, 22), V(0, 0, 23), 3.5f, 3.5f, I, 0); m.cone(V(0, 0, 23), V(0, 0, 31), 1.6f, 1.5f, m.mat(ramp(rgb(0xd8d0e8))), 0);
      for (int j = 0; j < 7; j++) { float t = j / 7.0f; m.ball(V(std::sin(ph * TAU + t * 5) * 1.5f * t, 0, 34 + std::sin(ph * TAU) * 2 + j), V(0.7f, 0.7f, 0.7f), glowMat(m, rgb(0x7ff0e6), 1 - t * 0.6f), 0); m.prims.back().shadow = false; }
      m.light = V(0, 0, 36); break;
    case 6: post(44, I, -8); m.cone(V(-8, 0, 44), V(3, 0, 46), 0.8f, 0.8f, I, 0); { float s2 = std::sin(ph * TAU) * 2.5f; for (int k = 0; k < 8; k++) m.ball(V(3 + s2 * k / 8.0f, 0, 45 - k * 1.2f), V(0.5f, 0.5f, 0.6f), m.mat(silver), 0);
        m.box(V(3 + s2, 0, 31), V(3, 3, 4.5f), 0, glowMat(m, rgb(0xc8a0ff), 0.8f)); m.light = V(3 + s2, 0, 31); } break;
    case 7: { Mat rp = paintMat(ob, [ph](const Hit& h, int&, Color& col, Color& g) { if (std::abs(h.n.z) < 0.5f && std::abs(h.local.x) < 0.35f) { int k = (int)std::floor((h.local.z + 1) * 3); bool lit = std::fmod(ph * 6 - k + 6, 6.0f) < 1.5f; if (std::abs(std::fmod((h.local.z + 1) * 3, 1.0f) - 0.5f) < 0.18f) { col = { 200, 160, 255, 255 }; g = { 200, 160, 255, (unsigned char)(lit ? 255 : 70) }; } } });
      m.box(V(0, 0, 16), V(4.5f, 4.5f, 16), 0.785f, m.mat(rp)); m.cone(V(0, 0, 32), V(0, 0, 37), 6.4f, 0.05f, m.mat(ob), 0); m.ball(V(0, 0, 38), V(1, 1, 1), glowMat(m, rgb(0xffffff)), 0); m.light = V(0, 0, 36); break; }
    case 8: post(42, I, -5); m.limb({ V(-5, 0, 42), V(1, 0, 45), V(3, 0, 40) }, 0.8f, 0.7f, I, 0); m.ball(V(3 + sw, 0, 34), V(4.5f, 4, 4), m.mat(paintMat(bone, [](const Hit& h, int&, Color& col, Color& g) { if (h.local.y < -0.55f && std::abs(std::abs(h.local.x) - 0.38f) < 0.2f && h.local.z > -0.05f && h.local.z < 0.4f) { col = { 200, 160, 255, 255 }; g = { 200, 160, 255, 255 }; } })), 0);
      fire(m, V(3 + sw, 0, 38), 6, 1.8f, ph, FIRE_VIOLET, 91); m.light = V(3, 0, 36); break;
    case 9: post(42, I); { float s = 1 + 0.3f * std::sin(ph * TAU); int st2 = glowMat(m, rgb(0xf8f4ff)); for (int k = 0; k < 4; k++) { float a = k * PIF / 2; m.cone(V(0, 0, 46), V(std::cos(a) * 6 * s, 0, 46 + std::sin(a) * 6 * s), 0.8f, 0.05f, st2, 0); } orb(m, V(0, 0, 46), 2.5f, ph, rgb(0xffffff)); } m.light = V(0, 0, 46); break;
  }
}

// ---------------------------------------------------------------- rifts
void riftAny(Model& m, Rng& r, const Palette& p, World w, int st, float ph) {
  const Col vio = rgb(0xa060ff), ink = rgb(0x120a1e), dim = rgb(0x3a2850), teal = rgb(0x7ff0e6);
  Ramp stone = ramp(p.rock[2]), ob = hexRamp({ 0x0b0912, 0x17131f, 0x252036, 0x3d3658, 0x9a8cd0 }), bone = ramp(rgb(0xcfc6b4), 0.8f);
  Ramp bark = ramp(w == World::Dark ? mix(p.trunk, p.rock[1], 0.4f) : p.trunk);
  int S = m.mat(stone, 0.05f), O = m.mat(ob, 0.04f), B = m.mat(bone), BK = m.mat(bark, 0.1f);
  auto pool = [&](float rx, float ry, int arms, Col arm) { m.box(V(0, 0, 0.3f), V(rx, ry, 0.3f), 0, m.mat(paintMat(ramp(ink), [=](const Hit& h, int& sh, Color& col, Color& g) {
      float u = h.local.x, v = h.local.y, d = u * u + v * v; if (d > 1) { col = BLANK; return; } swirlPaint(ph, arms, arm, ink, dim, false)(h, sh, col, g); }))); m.prims.back().shadow = false; };
  auto portal = [&](Vector3 c, float rx, float rz, int arms, Col arm, Col rim) { m.box(c, V(rx, 0.6f, rz), 0, m.mat(paintMat(ramp(ink), [=](const Hit& h, int& sh, Color& col, Color& g) {
      float u = h.local.x, v = h.local.z; if (u * u + v * v > 1) { col = BLANK; return; } if (std::abs(h.n.z) > 0.5f) { col = rgba(rim); return; } swirlPaint(ph, arms, arm, ink, rim, true)(h, sh, col, g); }))); };
  if (w == World::Light) switch (st) {
    default:
    case 0: portal(V(0, 0, 20), 12, 17, 3, vio, dim); for (int k = 0; k < 24; k++) { float a = k * TAU / 24; m.box(V(std::cos(a) * 13.5f, 0, 20 + std::sin(a) * 18.5f), V(1.6f, 1.6f, 1.6f), 0, S); } m.box(V(0, 0, 1.5f), V(10, 5, 1.5f), 0, S); m.light = V(0, 0, 20); break;
    case 1: { m.box(V(0, 0, 0.2f), V(22, 3, 0.2f), 0.2f, m.mat(paintMat(ramp(ink), [ph, vio](const Hit& h, int&, Color& col, Color& g) { float y = h.local.y - std::sin(h.local.x * 6) * 0.35f; if (std::abs(y) > 0.55f) { col = BLANK; return; } col = std::abs(y) < 0.2f ? rgba(vio) : Color{ 18, 10, 30, 255 }; if (std::abs(y) < 0.2f) g = rgba(vio, 0.55f + 0.45f * std::sin(ph * TAU)); })));
      m.prims.back().shadow = false; m.light = V(0, 0, 4); break; }
    case 2: { pool(11, 8, 2, vio); float h = 20 + std::sin(ph * TAU) * 6; Mat ic = paintMat(ramp(ink), [vio](const Hit& h2, int&, Color& col, Color& g) { if (h2.local.z > 2.5f) { col = rgba(vio); g = rgba(vio, 0.7f); } });
      m.cone(V(0, 0, 0), V(0, 0, h), 3.5f, 1.8f, m.mat(ic), 0); for (int k = 0; k < 5; k++) { float sp = std::fmod(ph + k * 0.2f, 1.0f), a = k * 1.3f; m.ball(V(std::cos(a) * 8 * sp, std::sin(a) * 8 * sp, h - sp * sp * h), V(0.8f, 0.8f, 0.8f), glowMat(m, vio, 0.7f), 0); m.prims.back().shadow = false; }
      m.light = V(0, 0, 18); break; }
    case 3: m.box(V(-12, 0, 15), V(3, 3, 15), 0, S); m.box(V(12, 0, 9), V(3, 3, 9), 0, S); for (int i = 0; i <= 5; i++) { float t = i / 10.0f * PIF; m.box(V(-12 * std::cos(t), 0, 30 + 9 * std::sin(t)), V(2.6f, 3, 2.4f), 0, S); }
      m.ball(V(15, -4, 2), V(4, 3, 2.5f), S); portal(V(0, 0, 18), 8, 13, 2, vio, dim); m.light = V(0, 0, 18); break;
    case 4: { float open = std::max(0.0f, std::sin(ph * TAU)) * 0.8f + 0.2f, look = std::sin(ph * TAU * 2) * 0.4f;
      m.box(V(0, 0, 0.3f), V(16, 7, 0.3f), 0, m.mat(paintMat(ramp(dim), [=](const Hit& h, int&, Color& col, Color& g) { float u = h.local.x, v = h.local.y; if (u * u + v * v > 1) { col = BLANK; return; } if (std::abs(v) < (1 - u * u) * open * 0.9f) { col = { 232, 220, 208, 255 }; float du = u - look, dd = du * du + v * v; if (dd < 0.06f) { col = rgba(vio); g = rgba(vio, 0.8f); } if (dd < 0.012f) col = rgba(ink); } else col = rgba(dim); })));
      m.prims.back().shadow = false; m.light = V(0, 0, 6); break; }
    case 5: { pool(14, 10, 1, mix(vio, ink, 0.5f)); for (int i = 0; i < 12; i++) { float a = i * TAU / 12; m.cone(V(std::cos(a) * 16, std::sin(a) * 11, 0), V(std::cos(a) * 11, std::sin(a) * 7.5f, 5), 1.6f, 0.05f, BK, 0); } m.light = V(0, 0, 6); break; }
    case 6: pool(24, 16, 3, vio); m.light = V(0, 0, 6); break;
    case 7: { m.ball(V(0, 0, 1), V(10, 8, 3), O); Mat sp = paintMat(ob, [ph, vio](const Hit& h, int&, Color& col, Color& g) { if (std::abs(h.local.y - 0.4f * std::sin(h.local.x * 9)) < 0.12f) { col = rgba(vio); g = rgba(vio, 0.5f + 0.5f * std::sin(ph * TAU)); } }); sp.facets = 5;
      m.cone(V(0, 0, 0), V(0, 0, 34), 6, 0.3f, m.mat(sp), 0); for (int k = 0; k < 3; k++) { float a = ph * TAU + k * TAU / 3; m.cone(V(std::cos(a) * 11, std::sin(a) * 11, 18), V(std::cos(a) * 11, std::sin(a) * 11, 22), 1.4f, 0.05f, O, 0); } m.light = V(0, 0, 26); break; }
    case 8: { m.box(V(0, 0, 0.3f), V(11, 9, 0.3f), 0, m.mat(paintMat(ramp(ink), [](const Hit& h, int&, Color& col, Color&) { if (h.local.x * h.local.x + h.local.y * h.local.y > 1) col = BLANK; }))); m.prims.back().shadow = false;
      for (int k = 0; k < 6; k++) { float a = PIF * (0.05f + 0.9f * k / 5.0f); m.limb({ V(std::cos(a) * 9, std::sin(a) * 7, 0), V(std::cos(a) * 13, std::sin(a) * 9, 10), V(std::cos(a) * 6, std::sin(a) * 4, 18) }, 2.6f, 1.2f, BK, 0); }
      for (int k = 0; k < 5; k++) { float sp = std::fmod(ph + k * 0.2f, 1.0f); m.ball(V(std::sin(k * 2.3f) * 5, 0, 2 + sp * 22), V(0.6f, 0.6f, 0.6f), glowMat(m, vio, 1 - sp), 0); m.prims.back().shadow = false; }
      m.light = V(0, 0, 12); break; }
    case 9: m.box(V(0, 0, 18), V(10, 1, 16), 0, m.mat(ramp(rgb(0x5a4030)))); portal(V(0, -1, 18), 8, 14, 1, mix(vio, ink, 0.4f), rgb(0x2a1e3a)); m.cone(V(-6, 0, 0), V(-4, 0, 4), 1.2f, 1.2f, m.mat(ramp(rgb(0x5a4030))), 0); m.light = V(0, 0, 18); break;
  }
  else switch (st) {
    default:
    case 0: m.ball(V(0, 0, 20), V(15, 3, 20), B); portal(V(0, -2, 20), 11, 16, 3, vio, rgb(0x5a1a3a)); for (int k = 0; k < 14; k++) { float a = k * TAU / 14; m.cone(V(std::cos(a) * 12, -3, 20 + std::sin(a) * 17), V(std::cos(a) * 8.5f, -3, 20 + std::sin(a) * 12.5f), 1.3f, 0.05f, B, 0); } m.light = V(0, 0, 20); break;
    case 1: { m.ball(V(0, 0, 40), V(13, 10, 6), m.mat(ob, 0.05f, 8)); m.prims.back().shadow = true; pool(14, 9, 2, vio);
      Mat fall = paintMat(ramp(ink), [ph, vio, ink](const Hit& h, int&, Color& col, Color& g) { bool s = ((int)std::floor(h.p.z * 0.5f - ph * 16 + h.local.y * 3)) % 4 == 0; col = s ? rgba(vio) : rgba(ink); if (s) g = rgba(vio, 0.6f); });
      m.box(V(0, 0, 18), V(4, 1.5f, 18), 0, m.mat(fall)); m.light = V(0, 0, 20); break; }
    case 2: { int th = m.mat(ramp(mix(p.trunk, p.foliage[2], 0.3f))); portal(V(0, 0, 18), 9, 14, 2, vio, dim);
      m.limb({ V(-14, 0, 0), V(-15, 0, 20), V(-8, 0, 36), V(0, 0, 38) }, 3.5f, 1.8f, th, 0); m.limb({ V(14, 0, 0), V(15, 0, 22), V(8, 0, 34), V(0, 0, 36) }, 3.5f, 1.8f, th, 0);
      for (int k = 0; k < 10; k++) { float z = 5 + k * 3.2f, x = (k % 2 ? 1 : -1) * 16.5f; m.cone(V(x * 0.95f, 0, z), V(x * 1.15f, -1, z + 1.5f), 0.7f, 0.05f, th, 0); } m.light = V(0, 0, 18); break; }
    case 3: { m.box(V(0, 0, 0.3f), V(20, 9, 0.3f), 0, m.mat(paintMat(ramp(dim), [ph, teal](const Hit& h, int&, Color& col, Color& g) {
        if (h.local.x * h.local.x + h.local.y * h.local.y > 1) { col = BLANK; return; }
        const float EX[5] = { -0.6f, -0.15f, 0.35f, 0.65f, 0.0f }, EY[5] = { 0.1f, 0.4f, 0.2f, -0.3f, -0.4f };
        for (int i = 0; i < 5; i++) { float open = std::max(0.0f, std::sin(ph * TAU + i * 1.3f)) * 0.8f + 0.2f, du = (h.local.x - EX[i]) * 4, dv = (h.local.y - EY[i]) * 4; if (du * du + dv * dv / (open * open + 0.01f) < 1) { col = { 232, 220, 208, 255 }; if (du * du + dv * dv < 0.15f && open > 0.4f) { col = rgba(teal); g = rgba(teal); } } } })));
      m.prims.back().shadow = false; m.light = V(0, 0, 6); break; }
    case 4: pool(24, 16, 2, rgb(0x6a40c0)); for (int k = 0; k < 7; k++) { float a = k * TAU / 7 + ph * PIF, rr = 22 - std::fmod(ph * 6 + k, 6.0f) * 2.5f; m.ball(V(std::cos(a) * rr, std::sin(a) * rr * 0.7f, 1), V(1, 1, 0.8f), O, 0); } m.light = V(0, 0, 6); break;
    case 5: for (int i = 0; i < 5; i++) { float x = -14 + i * 7.0f; m.limb({ V(x, 0, 0), V(x - 3, 0, 18), V((i - 2) * 2.0f, 0, 32 - std::abs(i - 2) * 3.0f) }, 1.8f, 1.1f, B, 0); }
      portal(V(0, 1, 16), 8, 13, 2, vio, dim); m.light = V(0, 0, 16); break;
    case 6: portal(V(0, 0, 22), 7, 11, 2, vio, dim); for (int k = 0; k < 7; k++) { float a = ph * PIF + k / 7.0f * TAU; m.box(V(std::cos(a) * 15, 0, 22 + std::sin(a) * 15), V(2, 0.5f, 3), a, m.mat(ramp(rgb(0xa8b4d8)))); }
      m.box(V(0, 0, 1.5f), V(7, 4, 1.5f), 0, O); m.light = V(0, 0, 22); break;
    case 7: { Mat bs = paintMat(hexRamp({ 0x020104, 0x040208, 0x06030c, 0x0a0614, 0x2a1840 }), [](const Hit& h, int& sh, Color& col, Color&) { (void)h; col = sh >= 3 ? Color{ 42, 24, 64, 255 } : Color{ 5, 3, 10, 255 }; });
      m.ball(V(0, 0, 30), V(11, 11, 11), m.mat(bs), 0); int cor = glowMat(m, vio, 0.9f);
      for (int k = 0; k < 16; k++) { float a = k / 16.0f * TAU + ph * TAU / 16, len = 4 + 3 * std::sin(k * 1.7f + ph * TAU); m.cone(V(std::cos(a) * 11, 0, 30 + std::sin(a) * 11), V(std::cos(a) * (11 + len), 0, 30 + std::sin(a) * (11 + len)), 0.6f, 0.05f, cor, 0); m.prims.back().shadow = false; }
      m.light = V(0, 0, 30); break; }
    case 8: { pool(16, 11, 1, mix(vio, ink, 0.5f)); int tr = m.mat(ramp(rgb(0x3a2a48)));
      for (int k = 0; k < 5; k++) { float a = k * TAU / 5, sway = std::sin(ph * TAU + k * 1.4f) * 5, h = 16 + (k % 2) * 6; Vector3 b = { std::cos(a) * 8, std::sin(a) * 5, 0 };
        m.limb({ b, { b.x - sway * 0.5f, b.y, h * 0.6f }, { b.x + sway, b.y, h } }, 1.6f, 0.5f, tr, 0); m.ball(V(b.x + sway, b.y, h), V(0.7f, 0.7f, 0.7f), glowMat(m, vio), 0); }
      m.light = V(0, 0, 14); break; }
    case 9: pool(26, 18, 4, mix(vio, teal, 0.3f)); for (int k = 0; k < 6; k++) { float sp = std::fmod(ph + k / 6.0f, 1.0f), a = k + sp * 4, rr = 24 * (1 - sp); m.ball(V(std::cos(a) * rr, std::sin(a) * rr * 0.7f, 1), V(0.8f, 0.8f, 0.6f), O, 0); } m.light = V(0, 0, 6); break;
  }
  (void)r; (void)teal; (void)O;
}

Sheet loop(uint64_t seed, Vector3 sun, int dirs, const std::function<void(Model&, Rng&, float)>& b) {
  return make(seed, pix::FX_FRAMES, [&](Model& m, Rng& r, int f, int n) { b(m, r, (float)f / n); }, sun, dirs, TILED);   // structures: on the tile grid
}

} // namespace

Sheet heart(World w, int style, const Palette& p, uint64_t seed, Vector3 sun, int dirs) {
  return loop(seed, sun, dirs, [&](Model& m, Rng& r, float ph) { if (w == World::Light) heartLight(m, r, p, style, ph); else heartDark(m, r, p, style, ph); });
}
Sheet lantern(World w, int style, const Palette& p, uint64_t seed, Vector3 sun, int dirs) {
  return loop(seed, sun, dirs, [&](Model& m, Rng&, float ph) { lanternAny(m, p, w, style, ph); });
}

Sheet rift(World w, int style, const Palette& p, uint64_t seed, Vector3 sun, bool& flat, int dirs) {
  float lz = 0;
  Sheet s = loop(seed, sun, dirs, [&](Model& m, Rng& r, float ph) { riftAny(m, r, p, w, style, ph); lz = m.light.z; });
  flat = lz < 8;
  return s;
}

} // namespace ew::pix3
