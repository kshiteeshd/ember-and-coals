// 3D pixel-art plants of other lands and giant trees (Element::Plant), and relics of old
// civilisations (Element::Relic: Greek, Egyptian, Hindu), for both worlds. Plants sway with the
// wind (5 lean frames); relics with fire or glowing glyphs loop by time (4 frames), the rest are
// still. Model space as everywhere: x east, y north (front faces -y), z up, texels.
#include "game/art/pix3d_art.h"
#include <algorithm>
#include <cmath>

namespace ew::pix3 {
namespace {

using pix::ramp;
using pix::rgba;
Vector3 V(float x, float y, float z) { return { x, y, z }; }
Ramp hexRamp(std::initializer_list<uint32_t> hex) { Ramp r; int i = 0; for (uint32_t h : hex) r.c[i++] = rgba(rgb(h)); return r; }
int glowMat(Model& m, Col c) { Mat g; g.ramp = ramp(c); g.emissive = true; g.glow = rgba(c); return m.mat(g); }

// ---- plant pieces
/** A frond / big leaf: a midrib arching out and drooping, leaflets on both sides. */
void frond(Model& m, Vector3 base, float ang, float len, float lift, float droop, int rib, int leaf, float lw, int n = 7, float taper = 0.6f) {
  std::vector<Vector3> pts;
  const float ca = std::cos(ang), sa = std::sin(ang);
  for (int i = 0; i <= n; i++) {
    float t = (float)i / n;
    pts.push_back(V(base.x + ca * len * t, base.y + sa * len * t, base.z + lift * t * len - droop * t * t * len));
  }
  m.limb(pts, 0.55f, 0.25f, rib, 1);
  const Vector3 side = V(-sa, ca, 0);
  for (int i = 1; i <= n; i++) {
    float t = (float)i / n, w = lw * (1 - t * taper);
    for (int s = -1; s <= 1; s += 2) {
      Vector3 a = pts[i], b = V(a.x + side.x * w * s + ca * w * 0.4f, a.y + side.y * w * s + sa * w * 0.4f, a.z - w * 0.45f);
      m.cone(a, b, 0.9f, 0.3f, leaf, 1);
    }
  }
}
/** Bark with horizontal rings (palms, bamboo). */
int ringed(Model& m, Col c, float every, float dark = 0.75f) {
  Mat t; t.ramp = ramp(c); t.speck = 0.04f;
  t.paint = [every, dark](const Hit& h, int&, Color& col, Color&) {
    if (std::fmod(h.p.z + 100, every) < 0.8f) col = { (unsigned char)(col.r * dark), (unsigned char)(col.g * dark), (unsigned char)(col.b * dark), col.a };
  };
  return m.mat(t);
}
/** Bark with vertical furrows (oaks, redwoods). */
int furrowed(Model& m, Col c, float k = 0.72f) {
  Mat t; t.ramp = ramp(c); t.speck = 0.08f;
  t.paint = [k](const Hit& h, int&, Color& col, Color&) {
    if (std::abs(std::sin(h.local.y * 9 + h.p.z * 0.12f)) > 0.86f) col = { (unsigned char)(col.r * k), (unsigned char)(col.g * k), (unsigned char)(col.b * k), col.a };
  };
  return m.mat(t);
}
void clump(Model& m, Rng& r, Vector3 c, Vector3 rad, int n, int leaf, int dark) {   // a leafy mass of balls
  m.ball(V(c.x, c.y, c.z - rad.z * 0.2f), V(rad.x * 0.85f, rad.y * 0.85f, rad.z * 0.8f), dark);
  for (int i = 0; i < n; i++) {
    float a = r.range(0, TAU), d = r.range(0.3f, 0.75f), z = r.range(-0.3f, 0.7f);
    float s = r.range(0.4f, 0.6f);
    m.ball(V(c.x + std::cos(a) * rad.x * d, c.y + std::sin(a) * rad.y * d, c.z + rad.z * z), V(rad.x * s, rad.y * s, rad.z * s * 0.8f), i % 3 ? leaf : dark);
  }
}

// ---- plants: light world
void plantLight(Model& m, Rng& r, const Palette& p, int st) {
  const Col leafC = mix(p.foliage[3], p.foliage[4], 0.4f);
  switch (st) {
    default:
    case 0: {   // banana: a soft pseudostem, broad drooping paddle leaves, a hanging bunch
      int stem = m.mat(ramp(rgb(0x8a9a5a)), 0.05f), rib = m.mat(ramp(rgb(0x9ab86a))), leaf = m.mat(ramp(rgb(0x7ab04e)), 0.04f);
      m.cone(V(0, 0, 0), V(0, 0, 24), 2.8f, 2.0f, stem, 0.3f);
      for (int i = 0; i < 7; i++) frond(m, V(0, 0, 22 + (i % 2) * 2), i * TAU / 7 + 0.3f, 15 + (i % 3) * 2, 0.55f, 0.75f, rib, leaf, 3.4f, 7, 0.25f);
      int fruit = m.mat(ramp(rgb(0xb8c04a))), bud = m.mat(ramp(rgb(0x8a3a5a)));
      for (int i = 0; i < 6; i++) m.ball(V(2.6f + (i % 2) * 0.9f, -1.5f, 19 - i * 1.3f), V(1.2f, 1.2f, 1.0f), fruit, 0.2f);
      m.cone(V(3, -1.5f, 12), V(3, -1.5f, 9), 1.0f, 0.2f, bud, 0.2f);
      m.swayAmp = 2.4f; m.height = 36; break; }
    case 1: {   // coconut palm: a long leaning ringed trunk, a crown of long fronds, coconuts
      int bark = ringed(m, rgb(0x9a8264), 2.2f), rib = m.mat(ramp(rgb(0x8aa84a))), leaf = m.mat(ramp(rgb(0x5f9a3a)), 0.05f), nut = m.mat(ramp(rgb(0x6a4a2a)));
      std::vector<Vector3> tr; for (int i = 0; i <= 8; i++) { float t = i / 8.0f; tr.push_back(V(t * t * 14, 0, t * 74)); }
      m.limb(tr, 2.8f, 1.8f, bark, 0.4f);
      Vector3 top = tr.back();
      for (int i = 0; i < 10; i++) frond(m, top, i * TAU / 10, 22 + r.range(-2, 2), 0.35f, 0.9f, rib, leaf, 3.0f, 8);
      for (int i = 0; i < 4; i++) m.ball(V(top.x + std::cos(i * 1.6f) * 2.2f, top.y + std::sin(i * 1.6f) * 2.2f, top.z - 2.5f), V(1.6f, 1.6f, 1.8f), nut, 0.3f);
      m.swayAmp = 4; m.height = 84; break; }
    case 2: {   // date palm: a straight trunk with crossed leaf-scars, a dense round crown, orange dates
      Mat tm; tm.ramp = ramp(rgb(0x8a6a4a)); tm.paint = [](const Hit& h, int&, Color& col, Color&) {
        float u = h.local.y * 3 + h.p.z * 0.35f, v = h.local.y * 3 - h.p.z * 0.35f;
        if (std::fmod(std::abs(u) + 50, 1.0f) < 0.2f || std::fmod(std::abs(v) + 50, 1.0f) < 0.2f) col = { (unsigned char)(col.r * 0.72f), (unsigned char)(col.g * 0.72f), (unsigned char)(col.b * 0.72f), col.a }; };
      int bark = m.mat(tm), rib = m.mat(ramp(rgb(0x8aa060))), leaf = m.mat(ramp(rgb(0x6a9a52)), 0.05f), date = m.mat(ramp(rgb(0xd8842e)));
      m.cone(V(0, 0, 0), V(0, 0, 50), 3.4f, 3.0f, bark, 0.3f);
      for (int i = 0; i < 14; i++) frond(m, V(0, 0, 50), i * TAU / 14 + (i % 2) * 0.2f, 15 + (i % 3) * 2, i % 2 ? 0.7f : 0.25f, 0.6f, rib, leaf, 2.4f, 6);
      for (int s = -1; s <= 1; s += 2) for (int i = 0; i < 5; i++) m.ball(V(s * 3.2f, -1.6f, 46.5f - i * 1.1f), V(0.9f, 0.9f, 0.8f), date, 0.2f);
      m.swayAmp = 3; m.height = 64; break; }
    case 3: {   // giant oak: a massive furrowed trunk, roots, great limbs, a vast crown
      int bark = furrowed(m, mix(p.trunk, rgb(0x7a5a40), 0.3f)), leaf = m.mat(ramp(leafC), 0.12f), dark = m.mat(ramp(leafC), 0.12f, 0, -1.2f);
      for (int i = 0; i < 6; i++) { float a = i * TAU / 6 + 0.2f; m.limb({ V(std::cos(a) * 4, std::sin(a) * 4, 7), V(std::cos(a) * 10, std::sin(a) * 10, 2), V(std::cos(a) * 15, std::sin(a) * 15, 0) }, 2.6f, 0.8f, bark, 0); }
      m.cone(V(0, 0, 0), V(0, 0, 40), 8, 5.5f, bark, 0.1f);
      for (int i = 0; i < 5; i++) { float a = i * TAU / 5 + 0.5f; m.limb({ V(0, 0, 34), V(std::cos(a) * 12, std::sin(a) * 12, 46), V(std::cos(a) * 22, std::sin(a) * 20, 54) }, 3.0f, 1.2f, bark, 0.6f); }
      clump(m, r, V(0, 0, 62), V(34, 30, 18), 18, leaf, dark);
      m.swayAmp = 2.5f; m.height = 82; break; }
    case 4: {   // baobab: a swollen bottle trunk, a crown of short stubby branches with leaf tufts
      int bark = furrowed(m, rgb(0xa08a76), 0.85f), leaf = m.mat(ramp(mix(leafC, p.foliage[5], 0.3f)), 0.1f);
      m.ball(V(0, 0, 18), V(11, 11, 18), bark, 0);
      m.cone(V(0, 0, 30), V(0, 0, 44), 7, 5, bark, 0);
      for (int i = 0; i < 7; i++) { float a = i * TAU / 7; Vector3 tip = V(std::cos(a) * 14, std::sin(a) * 12, 52 + r.range(-2, 4));
        m.limb({ V(0, 0, 42), V(std::cos(a) * 7, std::sin(a) * 6, 48), tip }, 2.2f, 1.0f, bark, 0.3f);
        m.ball(tip, V(4.5f, 4.5f, 3), leaf, 1); }
      m.swayAmp = 1.2f; m.height = 58; break; }
    case 5: {   // bamboo grove: tall ringed culms leaning apart, leaf tufts
      int culm = ringed(m, rgb(0x8ab04a), 4.5f, 0.6f), leaf = m.mat(ramp(rgb(0x6aa848)), 0.08f);
      for (int i = 0; i < 9; i++) {
        float a = i * 2.4f, d = 1 + (i % 3) * 2.2f, h = 40 + (i % 4) * 6;
        Vector3 b = V(std::cos(a) * d, std::sin(a) * d, 0), t = V(b.x + std::cos(a) * 4, b.y + std::sin(a) * 4, h);
        m.cone(b, t, 1.1f, 0.8f, culm, 1);
        for (int k = 0; k < 3; k++) m.ball(V(t.x + std::cos(a + k * 2) * 2.5f, t.y + std::sin(a + k * 2) * 2.5f, t.z - 3 - k * 6), V(3.5f, 3.5f, 1.6f), leaf, 1);
      }
      m.swayAmp = 4; m.height = 64; break; }
    case 6: {   // elephant ears: big heart leaves on tall stalks, low and lush
      int stalk = m.mat(ramp(rgb(0x7a9a4a))), leaf = m.mat(ramp(rgb(0x4f8a3e)), 0.05f);
      for (int i = 0; i < 7; i++) {
        float a = i * TAU / 7, h = 10 + (i % 3) * 4;
        Vector3 t = V(std::cos(a) * 5, std::sin(a) * 5, h);
        m.cone(V(0, 0, 0), t, 0.6f, 0.5f, stalk, 1);
        frond(m, t, a, 9, 0.2f, 0.9f, stalk, leaf, 4.2f, 5, 0.75f);
      }
      m.swayAmp = 1.6f; m.height = 22; break; }
    case 7: {   // saguaro cactus: a ribbed column with arms, a flower crown
      Mat cm; cm.ramp = ramp(rgb(0x5f8a4a)); cm.paint = [](const Hit& h, int&, Color& col, Color&) { if (std::fmod(std::abs(h.local.y) * 4 + 10, 1.0f) < 0.25f) col = { (unsigned char)(col.r * 0.8f), (unsigned char)(col.g * 0.8f), (unsigned char)(col.b * 0.8f), col.a }; };
      int cac = m.mat(cm), flower = m.mat(ramp(rgb(0xf0e0c0)));
      m.cone(V(0, 0, 0), V(0, 0, 38), 3.6f, 3.2f, cac, 0); m.ball(V(0, 0, 38), V(3.2f, 3.2f, 2.5f), cac, 0);
      m.limb({ V(0, 0, 16), V(-7, 0, 17), V(-7, 0, 28) }, 2.4f, 2.2f, cac, 0); m.ball(V(-7, 0, 28), V(2.2f, 2.2f, 1.8f), cac, 0);
      m.limb({ V(0, 0, 22), V(6, 0, 23), V(6, 0, 31) }, 2.2f, 2.0f, cac, 0); m.ball(V(6, 0, 31), V(2.0f, 2.0f, 1.6f), cac, 0);
      for (int i = 0; i < 3; i++) m.ball(V(std::cos(i * 2.1f) * 1.6f, std::sin(i * 2.1f) * 1.6f, 40.5f), V(0.9f, 0.9f, 0.7f), flower, 0);
      m.swayAmp = 0; m.height = 42; break; }
    case 8: {   // giant redwood: a tall red furrowed trunk, foliage only high up
      int bark = furrowed(m, rgb(0x9a5a3e)), needle = m.mat(ramp(mix(p.pine[0], p.pine[1], 0.4f)), 0.1f), dark = m.mat(ramp(p.pine[0]), 0.1f, 0, -1.1f);
      m.cone(V(0, 0, 0), V(0, 0, 104), 6.5f, 2.0f, bark, 0.05f);
      for (int i = 0; i < 4; i++) { float a = i * 1.7f; m.limb({ V(std::cos(a) * 5, std::sin(a) * 5, 4), V(std::cos(a) * 11, std::sin(a) * 11, 0) }, 2.2f, 0.8f, bark, 0); }
      for (int i = 0; i < 7; i++) { float z = 58 + i * 7.5f, w = 16 - i * 1.8f; m.ball(V(std::sin(i * 2.3f) * 2, std::cos(i * 2.3f) * 2, z), V(w, w, 4.5f), i % 2 ? needle : dark, 0.6f); }
      m.cone(V(0, 0, 104), V(0, 0, 114), 4, 0.3f, needle, 0.8f);
      m.swayAmp = 2; m.height = 114; break; }
    case 9: {   // great weeping willow: a broad crown pouring long strands to the ground
      int bark = furrowed(m, rgb(0x6a5a46)), leaf = m.mat(ramp(mix(p.foliage[3], p.foliage[5], 0.25f)), 0.1f);
      m.cone(V(0, 0, 0), V(0, 0, 36), 5, 3.5f, bark, 0.1f);
      clump(m, r, V(0, 0, 52), V(26, 22, 12), 10, leaf, leaf);
      for (int i = 0; i < 26; i++) { float a = i * TAU / 26 + r.range(-0.1f, 0.1f), d = r.range(14, 26);
        Vector3 t = V(std::cos(a) * d, std::sin(a) * d * 0.85f, 50 + r.range(-4, 4));
        m.limb({ t, V(t.x * 1.08f, t.y * 1.08f, t.z - 18), V(t.x * 1.12f, t.y * 1.12f, r.range(6, 14)) }, 1.6f, 0.9f, leaf, 1.2f); }
      m.swayAmp = 4; m.height = 64; break; }
  }
}

// ---- plants: dark world
void plantDark(Model& m, Rng& r, const Palette& p, int st) {
  (void)p;
  switch (st) {
    default:
    case 0: {   // dead palm: a grey ringed trunk, black fronds hanging broken
      int bark = ringed(m, rgb(0x6a6470), 2.2f), rib = m.mat(ramp(rgb(0x2a2430))), leaf = m.mat(ramp(rgb(0x3a3240)));
      std::vector<Vector3> tr; for (int i = 0; i <= 8; i++) { float t = i / 8.0f; tr.push_back(V(t * t * 10, 0, t * 70)); }
      m.limb(tr, 2.6f, 1.6f, bark, 0.3f);
      for (int i = 0; i < 7; i++) frond(m, tr.back(), i * TAU / 7, 16, -0.2f, 1.6f, rib, leaf, 2.0f, 7);
      m.swayAmp = 2.5f; m.height = 78; break; }
    case 1: {   // ink banana: violet paddles, a glowing bud
      int stem = m.mat(ramp(rgb(0x4a3a5a))), rib = m.mat(ramp(rgb(0x6a4a8a))), leaf = m.mat(ramp(rgb(0x5a3a7a)), 0.05f), bud = glowMat(m, rgb(0xc88aff));
      m.cone(V(0, 0, 0), V(0, 0, 24), 2.8f, 2.0f, stem, 0.3f);
      for (int i = 0; i < 7; i++) frond(m, V(0, 0, 22 + (i % 2) * 2), i * TAU / 7 + 0.3f, 15 + (i % 3) * 2, 0.5f, 0.85f, rib, leaf, 3.4f, 7, 0.25f);
      m.cone(V(3, -1.5f, 14), V(3, -1.5f, 10), 1.3f, 0.3f, bud, 0.2f);
      m.swayAmp = 2.4f; m.height = 36; break; }
    case 2: {   // giant gnarled oak: dead, twisted, huge
      int bark = furrowed(m, rgb(0x3a3038), 0.65f);
      for (int i = 0; i < 6; i++) { float a = i * TAU / 6; m.limb({ V(std::cos(a) * 4, std::sin(a) * 4, 7), V(std::cos(a) * 11, std::sin(a) * 11, 2), V(std::cos(a) * 16, std::sin(a) * 16, 0) }, 2.6f, 0.6f, bark, 0); }
      m.limb({ V(0, 0, 0), V(2, 1, 20), V(-2, 0, 40), V(1, -1, 54) }, 8, 4, bark, 0.1f);
      for (int i = 0; i < 7; i++) { float a = i * TAU / 7 + 0.3f, z = 44 + (i % 3) * 6;
        m.limb({ V(0, 0, z), V(std::cos(a) * 12, std::sin(a) * 12, z + 10), V(std::cos(a + 0.6f) * 22, std::sin(a + 0.6f) * 20, z + 16), V(std::cos(a + 1.1f) * 28, std::sin(a + 1.1f) * 25, z + 26) }, 2.6f, 0.4f, bark, 0.4f); }
      m.swayAmp = 1; m.height = 96; break; }
    case 3: {   // void baobab: a black bottle trunk split by glowing violet cracks
      Mat bm; bm.ramp = ramp(rgb(0x2a2432)); bm.paint = [](const Hit& h, int&, Color& col, Color& g) {
        if (std::abs(std::sin(h.local.y * 3 + h.p.z * 0.2f + std::sin(h.p.z * 0.4f))) > 0.96f) { col = { 200, 140, 255, 255 }; g = { 180, 120, 255, 200 }; } };
      int bark = m.mat(bm), leaf = m.mat(ramp(rgb(0x4a2a5a)), 0.1f);
      m.ball(V(0, 0, 18), V(11, 11, 18), bark, 0); m.cone(V(0, 0, 30), V(0, 0, 44), 7, 5, bark, 0);
      for (int i = 0; i < 7; i++) { float a = i * TAU / 7; Vector3 tip = V(std::cos(a) * 14, std::sin(a) * 12, 52);
        m.limb({ V(0, 0, 42), V(std::cos(a) * 7, std::sin(a) * 6, 48), tip }, 2.2f, 1.0f, bark, 0.3f); m.ball(tip, V(3.5f, 3.5f, 2.4f), leaf, 1); }
      m.swayAmp = 1; m.height = 58; break; }
    case 4: {   // black thorn bamboo: obsidian culms with spikes
      int culm = ringed(m, rgb(0x2e2a36), 4.5f, 1.6f), thorn = m.mat(ramp(rgb(0x8a7aa0)));
      for (int i = 0; i < 8; i++) {
        float a = i * 2.4f, d = 1 + (i % 3) * 2.2f, h = 38 + (i % 4) * 6;
        Vector3 b = V(std::cos(a) * d, std::sin(a) * d, 0), t = V(b.x + std::cos(a) * 3, b.y + std::sin(a) * 3, h);
        m.cone(b, t, 1.2f, 0.4f, culm, 0.6f);
        for (int k = 1; k < 5; k++) { Vector3 q = V(b.x + (t.x - b.x) * k / 5, b.y + (t.y - b.y) * k / 5, h * k / 5); m.cone(q, V(q.x + std::cos(a + k) * 2.5f, q.y + std::sin(a + k) * 2.5f, q.z + 1), 0.4f, 0.05f, thorn, 0.6f); }
      }
      m.swayAmp = 2; m.height = 62; break; }
    case 5: {   // pitcher plant: bulbous cups brimming with glowing green
      int skin = m.mat(ramp(rgb(0x5a3a4a)), 0.08f), juice = glowMat(m, rgb(0x9aff6a)), leaf = m.mat(ramp(rgb(0x3a4a3a)));
      for (int i = 0; i < 5; i++) {
        float a = i * TAU / 5, d = 5 + (i % 2) * 3, h = 6 + (i % 3) * 4;
        Vector3 c = V(std::cos(a) * d, std::sin(a) * d, h);
        m.cone(V(0, 0, 0), V(c.x, c.y, c.z - 4), 0.6f, 0.5f, leaf, 0.5f);
        m.cone(V(c.x, c.y, c.z - 4), V(c.x, c.y, c.z + 3), 2.4f, 1.8f, skin, 0.3f);
        m.ball(V(c.x, c.y, c.z + 3), V(1.6f, 1.6f, 0.4f), juice, 0.3f);
      }
      m.swayAmp = 0.8f; m.height = 20; break; }
    case 6: {   // ghost willow: pale and drooping, the strands faintly glowing at their tips
      int bark = furrowed(m, rgb(0xb0a8c0)), strand = m.mat(ramp(rgb(0xd0cce0)), 0.06f), tip = glowMat(m, rgb(0xb8d0ff));
      m.cone(V(0, 0, 0), V(0, 0, 34), 4.5f, 3, bark, 0.1f);
      clump(m, r, V(0, 0, 48), V(22, 18, 9), 8, strand, strand);
      for (int i = 0; i < 22; i++) { float a = i * TAU / 22, d = r.range(12, 22);
        Vector3 t = V(std::cos(a) * d, std::sin(a) * d * 0.85f, 46), e = V(t.x * 1.1f, t.y * 1.1f, r.range(8, 16));
        m.limb({ t, V(t.x * 1.06f, t.y * 1.06f, t.z - 16), e }, 1.4f, 0.7f, strand, 1.2f); m.ball(e, V(0.8f, 0.8f, 0.8f), tip, 1.2f); }
      m.swayAmp = 3.5f; m.height = 58; break; }
    case 7: {   // obsidian cactus: faceted black glass with glowing spines
      Mat om; om.ramp = hexRamp({ 0x0e0a14, 0x1a1424, 0x2a2238, 0x443a5a, 0x8a7ab8 }); om.facets = 6; int ob = m.mat(om);
      int spine = glowMat(m, rgb(0xff8a5a));
      m.cone(V(0, 0, 0), V(0, 0, 34), 3.6f, 2.6f, ob, 0);
      m.limb({ V(0, 0, 14), V(-7, 0, 15), V(-7, 0, 25) }, 2.4f, 1.6f, ob, 0); m.limb({ V(0, 0, 20), V(6, 0, 21), V(6, 0, 28) }, 2.2f, 1.4f, ob, 0);
      for (int i = 0; i < 10; i++) { float z = 4 + i * 3.2f, a = i * 2.1f; m.cone(V(std::cos(a) * 3, std::sin(a) * 3, z), V(std::cos(a) * 5, std::sin(a) * 5, z + 0.6f), 0.3f, 0.05f, spine, 0); }
      m.swayAmp = 0; m.height = 38; break; }
    case 8: {   // skull-fruit palm: a pale crooked palm hung with little skulls
      int bark = ringed(m, rgb(0x7a7060), 2.4f), rib = m.mat(ramp(rgb(0x3a4a3a))), leaf = m.mat(ramp(rgb(0x2e3e32)), 0.06f), bone = m.mat(ramp(rgb(0xd8d0bc)));
      std::vector<Vector3> tr; for (int i = 0; i <= 8; i++) { float t = i / 8.0f; tr.push_back(V(std::sin(t * 3) * 6, 0, t * 66)); }
      m.limb(tr, 2.6f, 1.6f, bark, 0.3f);
      for (int i = 0; i < 9; i++) frond(m, tr.back(), i * TAU / 9, 18, 0.25f, 1.1f, rib, leaf, 2.6f, 7);
      for (int i = 0; i < 5; i++) { Vector3 s = V(tr.back().x + std::cos(i * 1.3f) * 3, tr.back().y + std::sin(i * 1.3f) * 3, 62 - (i % 2) * 2); m.ball(s, V(1.4f, 1.3f, 1.5f), bone, 0.3f); }
      m.swayAmp = 2.5f; m.height = 76; break; }
    case 9: {   // tentacle tree: a writhing violet trunk splitting into curling arms
      int flesh = m.mat(ramp(rgb(0x5a2a5a)), 0.06f), sucker = glowMat(m, rgb(0xff6ab0));
      m.cone(V(0, 0, 0), V(0, 0, 24), 5, 3.5f, flesh, 0.2f);
      for (int i = 0; i < 7; i++) {
        float a = i * TAU / 7; std::vector<Vector3> pts;
        for (int k = 0; k <= 6; k++) { float t = k / 6.0f; pts.push_back(V(std::cos(a + t * 1.8f) * (4 + t * 16), std::sin(a + t * 1.8f) * (4 + t * 14), 24 + t * 22 - t * t * 14)); }
        m.limb(pts, 2.4f, 0.4f, flesh, 1.2f);
        m.ball(pts[3], V(0.6f, 0.6f, 0.6f), sucker, 1.2f);
      }
      m.swayAmp = 3; m.height = 50; break; }
  }
}

// ---- relic pieces
int marble(Model& m, Col c, float speck = 0.04f) { Mat s; s.ramp = ramp(c); s.speck = speck; return m.mat(s); }
/** A fluted column shaft (Greek): vertical grooves round it. */
int fluted(Model& m, Col c) {
  Mat s; s.ramp = ramp(c);
  s.paint = [](const Hit& h, int&, Color& col, Color&) { if (std::fmod(std::abs(h.local.y) * 3.2f + 10, 1.0f) < 0.3f) col = { (unsigned char)(col.r * 0.82f), (unsigned char)(col.g * 0.82f), (unsigned char)(col.b * 0.82f), col.a }; };
  return m.mat(s);
}
/** Glyph bands (hieroglyphs / temple carving): strokes on a box face; glowing when `glow`. */
int carved(Model& m, Col c, Color ink, Color glow, float pulse) {
  Mat s; s.ramp = ramp(c);
  s.paint = [ink, glow, pulse](const Hit& h, int&, Color& col, Color& g) {
    if (std::abs(h.n.z) > 0.6f) return;
    float u = h.local.x * 4 + h.local.y * 4, v = h.p.z * 0.45f;
    bool stroke = (std::abs(u - std::round(u)) < 0.14f && pix::hashf((int)std::round(u), (int)std::floor(v), 17) < 0.55f)
               || (std::abs(v - std::round(v)) < 0.12f && pix::hashf((int)std::floor(u), (int)std::round(v) + 40, 17) < 0.4f);
    if (stroke) { col = ink; if (glow.a) g = { glow.r, glow.g, glow.b, (unsigned char)(glow.a * pulse) }; }
  };
  return m.mat(s);
}
void column(Model& m, Vector3 at, float h, float r, int shaft, int stone, bool broken = false) {
  m.box(V(at.x, at.y, at.z + 1), V(r + 1.6f, r + 1.6f, 1), 0, stone);                         // base
  m.cone(V(at.x, at.y, at.z + 2), V(at.x, at.y, at.z + h), r, r * 0.88f, shaft, 0);
  if (!broken) { m.cone(V(at.x, at.y, at.z + h), V(at.x, at.y, at.z + h + 1.5f), r * 0.9f, r + 1.4f, stone, 0); m.box(V(at.x, at.y, at.z + h + 2.2f), V(r + 1.8f, r + 1.8f, 0.8f), 0, stone); }
}
void flameAt(Model& m, Vector3 at, int fire, float ph, float s = 1) {
  float k = 0.85f + 0.15f * std::sin(ph * TAU * 2 + at.x);
  m.ball(V(at.x, at.y, at.z + 1.2f * s), V(0.9f * s * k, 0.9f * s * k, 1.6f * s * k), fire, 0);
}

// ---- relics: light world (Greek 0-3, Egyptian 4-6, Hindu 7-9)
void relicLight(Model& m, Rng& r, const Palette& p, int st, float ph) {
  (void)r; (void)p;
  const Col MARBLE = rgb(0xe6e0d2), SAND = rgb(0xd8bc84), TEMPLE = rgb(0xc89a6a);
  int fire = glowMat(m, rgb(0xffb050));
  switch (st) {
    default:
    case 0: {   // Greek doric columns: three standing, one fallen in drums
      int sh = fluted(m, MARBLE), st0 = marble(m, mix(MARBLE, rgb(0xb8b0a0), 0.3f));
      for (int i = 0; i < 3; i++) column(m, V(-10 + i * 10, 2, 0), 22 - (i == 2 ? 6 : 0), 2.6f, sh, st0, i == 2);
      for (int i = 0; i < 3; i++) m.cone(V(-6 + i * 4.6f, -9, 2.4f), V(-2 + i * 4.6f, -9, 2.4f), 2.4f, 2.4f, sh, 0);
      m.height = 28; break; }
    case 1: {   // Greek temple front: columns under an architrave and pediment
      int sh = fluted(m, MARBLE), stn = marble(m, mix(MARBLE, rgb(0xc8c0b0), 0.4f));
      m.box(V(0, 0, 1.5f), V(17, 7, 1.5f), 0, stn); m.box(V(0, 0, 3.6f), V(15.5f, 6, 0.8f), 0, stn);
      for (int i = 0; i < 4; i++) column(m, V(-12 + i * 8, -3, 4.4f), 20, 2.2f, sh, stn);
      m.box(V(0, -2, 28.5f), V(16, 4.5f, 1.6f), 0, stn);
      for (int i = 0; i < 6; i++) { float w = 15.5f - i * 2.6f; m.box(V(0, -2, 31 + i * 1.2f), V(w, 4, 0.6f), 0, stn); }   // the pediment, stepped
      m.height = 40; break; }
    case 2: {   // Greek statue on a plinth: a robed figure holding a spear
      int stn = marble(m, MARBLE, 0.02f), base = marble(m, rgb(0xb8b0a0));
      m.box(V(0, 0, 3), V(5, 5, 3), 0, base); m.box(V(0, 0, 6.5f), V(5.6f, 5.6f, 0.6f), 0, base);
      m.cone(V(0, 0, 7), V(0, 0, 19), 3.6f, 2.2f, stn, 0);                                     // robe
      m.ball(V(0, 0, 21), V(2.2f, 2.2f, 2.0f), stn, 0); m.ball(V(0, -0.3f, 23.5f), V(1.6f, 1.6f, 1.8f), stn, 0);   // shoulders, head
      m.limb({ V(2.2f, 0, 20), V(3.4f, -1, 17), V(3.6f, -1.6f, 14) }, 0.8f, 0.6f, stn, 0);
      m.limb({ V(-2.2f, 0, 20), V(-3.4f, -1, 22), V(-3.6f, -1.2f, 25) }, 0.8f, 0.6f, stn, 0);
      m.cone(V(-3.6f, -1.2f, 8), V(-3.6f, -1.2f, 32), 0.35f, 0.35f, stn, 0); m.cone(V(-3.6f, -1.2f, 32), V(-3.6f, -1.2f, 34.5f), 0.8f, 0.05f, stn, 0);
      m.height = 35; break; }
    case 3: {   // amphorae: tall painted jars with black figures, one tipped over
      Mat jm; jm.ramp = ramp(rgb(0xc8703e)); jm.paint = [](const Hit& h, int&, Color& col, Color&) {
        if (h.p.z > 4 && h.p.z < 9 && std::fmod(std::abs(h.local.y) * 2 + 10, 1.0f) < 0.45f) col = { 40, 28, 24, 255 };
        if (std::fmod(h.p.z + 10, 4.0f) < 0.5f) col = { 40, 28, 24, 255 }; };
      int jar = m.mat(jm);
      for (int i = 0; i < 2; i++) { float x = -4 + i * 7, s = i ? 0.85f : 1;
        m.ball(V(x, 0, 7 * s), V(3.6f * s, 3.6f * s, 5 * s), jar, 0); m.cone(V(x, 0, 11 * s), V(x, 0, 14 * s), 1.2f * s, 1.6f * s, jar, 0);
        m.cone(V(x, 0, 1.5f), V(x, 0, 3 * s), 1.4f * s, 2 * s, jar, 0);
        for (int k = -1; k <= 1; k += 2) m.limb({ V(x + k * 1.4f * s, 0, 13 * s), V(x + k * 3 * s, 0, 13.5f * s), V(x + k * 2.8f * s, 0, 10.5f * s) }, 0.4f, 0.4f, jar, 0); }
      m.ball(V(3, -8, 3), V(5, 3.2f, 3.2f), jar, 0); m.cone(V(8, -8, 3), V(10.5f, -8, 3), 1.4f, 1.6f, jar, 0);
      m.height = 16; break; }
    case 4: {   // Egyptian obelisk: a tall tapering shaft carved with hieroglyphs, a gilded tip
      int stn = carved(m, rgb(0xc8a478), { 110, 80, 50, 255 }, BLANK, 0), gold = m.mat(ramp(rgb(0xe0b04a)));
      m.box(V(0, 0, 2), V(5, 5, 2), 0, marble(m, rgb(0xb89a70)));
      for (int i = 0; i < 9; i++) { float w = 3.2f - i * 0.22f; m.box(V(0, 0, 5 + i * 4.2f), V(w, w, 2.1f), 0, stn); }
      m.cone(V(0, 0, 42.8f), V(0, 0, 47), 1.6f, 0.1f, gold, 0);
      m.height = 48; break; }
    case 5: {   // sphinx: a lion body lying on a plinth, a headdressed human head
      int stn = marble(m, SAND, 0.06f), dark = marble(m, mix(SAND, rgb(0x8a6a4a), 0.4f));
      m.box(V(0, 0, 1.5f), V(9, 16, 1.5f), 0, dark);
      m.ball(V(0, 4, 6), V(5.5f, 10, 4.2f), stn, 0);                                            // body
      for (int s = -1; s <= 1; s += 2) m.box(V(s * 3.4f, -8, 4), V(1.4f, 4.5f, 1.2f), 0, stn);   // forepaws
      m.ball(V(0, -5, 11.5f), V(3.6f, 3.6f, 4), stn, 0);                                       // head
      Mat nm; nm.ramp = ramp(rgb(0x4a6ab0)); nm.paint = [](const Hit& h, int&, Color& col, Color&) { if (std::fmod(h.p.z + 10, 1.4f) < 0.6f) col = { 220, 180, 80, 255 }; };
      int nemes = m.mat(nm);
      m.cone(V(0, -4, 10), V(0, -3, 17), 4.6f, 1.2f, nemes, 0);                                 // headdress
      for (int s = -1; s <= 1; s += 2) m.box(V(s * 4.2f, -4.6f, 9), V(0.8f, 1.4f, 3.2f), 0, nemes);
      m.ball(V(0, -7.4f, 12), V(2.4f, 1.2f, 2.6f), stn, 0);                                      // face
      m.height = 18; break; }
    case 6: {   // stepped pyramid with a gilded capstone
      int stn = marble(m, SAND, 0.08f), gold = m.mat(ramp(rgb(0xf0c050)));
      for (int i = 0; i < 6; i++) { float w = 16 - i * 2.6f; m.box(V(0, 0, 1.6f + i * 3.2f), V(w, w, 1.6f), 0, stn); }
      m.cone(V(0, 0, 19.2f), V(0, 0, 24), 2.4f, 0.1f, gold, 0);
      m.box(V(0, -15.6f, 3), V(2, 0.6f, 3), 0, marble(m, rgb(0x6a5040)));                       // the entrance
      m.height = 24; break; }
    case 7: {   // Hindu temple: a curved shikhara tower over a small sanctum, a kalasha finial
      int stn = carved(m, TEMPLE, { 130, 90, 60, 255 }, BLANK, 0), plain = marble(m, mix(TEMPLE, rgb(0xa07a52), 0.3f)), gold = m.mat(ramp(rgb(0xe8b84a)));
      m.box(V(0, 0, 2), V(11, 11, 2), 0, plain); m.box(V(0, 0, 9), V(8, 8, 5), 0, stn);
      m.box(V(0, -8.6f, 8), V(2.4f, 0.6f, 4), 0, marble(m, rgb(0x5a3a2a)));                      // the doorway
      for (int i = 0; i < 9; i++) { float t = i / 9.0f, w = 7.5f * (1 - t * t * 0.85f); m.box(V(0, 0, 15 + i * 3.4f), V(w, w, 1.7f), 0.785f * 0, stn); m.box(V(0, 0, 16.6f + i * 3.4f), V(w * 1.06f, w * 1.06f, 0.3f), 0, plain); }
      m.ball(V(0, 0, 46), V(2.8f, 2.8f, 1.4f), plain, 0);                                       // the amalaka
      m.cone(V(0, 0, 47), V(0, 0, 51), 1.3f, 0.2f, gold, 0);
      m.height = 51; break; }
    case 8: {   // deepa stambha: a tall lamp pillar ringed with burning lamps (animated)
      int stn = marble(m, rgb(0x8a8078), 0.05f), brass = m.mat(ramp(rgb(0xd0a048)));
      m.box(V(0, 0, 2), V(6, 6, 2), 0, stn); m.cone(V(0, 0, 4), V(0, 0, 40), 2.6f, 1.8f, stn, 0);
      for (int k = 0; k < 6; k++) {
        float z = 9 + k * 5.6f, ring = 4.6f - k * 0.4f;
        m.cone(V(0, 0, z), V(0, 0, z + 0.6f), ring, ring, brass, 0);
        int n = 6 - (k / 2);
        for (int i = 0; i < n; i++) { float a = i * TAU / n + k * 0.3f; flameAt(m, V(std::cos(a) * ring, std::sin(a) * ring, z + 0.6f), fire, ph + i * 0.13f, 0.7f); }
      }
      m.cone(V(0, 0, 40), V(0, 0, 43), 2.2f, 0.4f, brass, 0); flameAt(m, V(0, 0, 43), fire, ph, 1.2f);
      m.light = V(0, 0, 30); m.height = 46; break; }
    case 9: {   // Nandi: the seated bull on a carved platform, a garland, a small lamp
      int stn = marble(m, rgb(0x5a5a62), 0.04f), plat = carved(m, rgb(0xb8986a), { 120, 90, 60, 255 }, BLANK, 0), flower = m.mat(ramp(rgb(0xf0a040)));
      m.box(V(0, 0, 2.5f), V(8, 12, 2.5f), 0, plat);
      m.ball(V(0, 2, 8.5f), V(4.6f, 8, 4), stn, 0);                                             // body
      m.ball(V(0, 3, 12), V(3.4f, 3.6f, 3), stn, 0);                                            // hump
      m.ball(V(0, -6.2f, 11), V(2.4f, 2.8f, 2.6f), stn, 0);                                      // head
      for (int s = -1; s <= 1; s += 2) { m.cone(V(s * 1.6f, -6, 13.4f), V(s * 3, -6.2f, 15.4f), 0.6f, 0.15f, stn, 0); m.box(V(s * 2.6f, -4, 5.6f), V(1.2f, 3, 0.8f), 0, stn); }
      for (int i = 0; i < 8; i++) { float a = i * TAU / 8; m.ball(V(std::cos(a) * 3, -4.6f + std::sin(a) * 1.4f, 9.6f + std::sin(a) * 0.6f), V(0.7f, 0.7f, 0.7f), flower, 0); }   // garland
      m.cone(V(5, -10, 5), V(5, -10, 5.8f), 1, 1.3f, m.mat(ramp(rgb(0xb08040))), 0); flameAt(m, V(5, -10, 5.8f), fire, ph, 0.7f);
      m.height = 17; break; }
  }
}

// ---- relics: dark world (cursed mirrors of the same civilisations)
void relicDark(Model& m, Rng& r, const Palette& p, int st, float ph) {
  (void)r; (void)p;
  const float pulse = 0.55f + 0.45f * std::sin(ph * TAU);
  const Col OBS = rgb(0x2a2632);
  int violet = glowMat(m, rgb(0xb88aff)), ghost = glowMat(m, rgb(0x7ac8ff));
  Mat cr; cr.ramp = hexRamp({ 0x14101a, 0x201a2a, 0x2e2638, 0x433a52, 0x6a5e80 }); cr.facets = 5;
  cr.paint = [pulse](const Hit& h, int&, Color& col, Color& g) {   // cracks glowing violet
    if (std::abs(std::sin(h.local.y * 5 + h.p.z * 0.6f + std::sin(h.p.z * 0.9f) * 2)) > 0.97f) { col = { 200, 150, 255, 255 }; g = { 170, 110, 255, (unsigned char)(220 * pulse) }; } };
  switch (st) {
    default:
    case 0: {   // shattered columns, cracks glowing, shards floating above
      int sh = m.mat(cr), shard = m.mat(cr);
      for (int i = 0; i < 3; i++) column(m, V(-10 + i * 10, 2, 0), 20 - i * 5, 2.6f, sh, sh, true);
      for (int i = 0; i < 4; i++) m.box(V(-8 + i * 5, 2, 24 + std::sin(ph * TAU + i) * 1.2f), V(1.4f, 1.4f, 2), i * 0.7f, shard);
      m.height = 28; break; }
    case 1: {   // collapsed temple hung with chains
      int stn = m.mat(cr), iron = m.mat(ramp(rgb(0x4a4652)));
      m.box(V(0, 0, 1.5f), V(17, 7, 1.5f), 0, stn);
      column(m, V(-12, -3, 3), 22, 2.2f, stn, stn); column(m, V(-4, -3, 3), 14, 2.2f, stn, stn, true); column(m, V(12, -3, 3), 22, 2.2f, stn, stn);
      m.box(V(0, -3, 27), V(16, 3.5f, 1.4f), 0.06f, stn);
      for (int i = 0; i < 2; i++) for (int k = 0; k < 6; k++) m.ball(V(-6 + i * 10, -3, 25 - k * 1.8f), V(0.6f, 0.4f, 0.9f), iron, 0.6f);
      m.height = 30; break; }
    case 2: {   // weeping statue: black marble, glowing tears running down
      int stn = marble(m, rgb(0x2e2a34), 0.02f), base = m.mat(cr);
      m.box(V(0, 0, 3), V(5, 5, 3), 0, base);
      m.cone(V(0, 0, 6), V(0, 0, 19), 3.6f, 2.2f, stn, 0); m.ball(V(0, 0, 21), V(2.2f, 2.2f, 2), stn, 0); m.ball(V(0, -0.3f, 23.5f), V(1.6f, 1.6f, 1.8f), stn, 0);
      m.limb({ V(2.2f, 0, 20), V(2, -1.4f, 22), V(0.9f, -1.6f, 23.6f) }, 0.8f, 0.6f, stn, 0); m.limb({ V(-2.2f, 0, 20), V(-2, -1.4f, 22), V(-0.9f, -1.6f, 23.6f) }, 0.8f, 0.6f, stn, 0);   // hands over the face
      for (int s = -1; s <= 1; s += 2) { float dz = std::fmod(ph * 4, 1.0f) * 8; m.cone(V(s * 0.7f, -1.7f, 23), V(s * 0.9f, -1.9f, 15), 0.25f, 0.2f, violet, 0); m.ball(V(s * 0.9f, -2, 22 - dz), V(0.4f, 0.4f, 0.6f), violet, 0); }
      m.height = 26; break; }
    case 3: {   // cursed urns oozing ink
      int jar = marble(m, rgb(0x3a2a3a)), ink = glowMat(m, rgb(0x8a4aff));
      for (int i = 0; i < 2; i++) { float x = -4 + i * 7, s = i ? 0.85f : 1;
        m.ball(V(x, 0, 7 * s), V(3.6f * s, 3.6f * s, 5 * s), jar, 0); m.cone(V(x, 0, 11 * s), V(x, 0, 14 * s), 1.2f * s, 1.6f * s, jar, 0);
        m.cone(V(x + 1, -2.6f * s, 12 * s), V(x + 1.2f, -3.4f * s, 4), 0.5f, 0.3f, ink, 0); }
      m.ball(V(0, -6, 0.3f), V(7, 3.5f, 0.4f), ink, 0);                                          // a pool of it
      m.height = 15; break; }
    case 4: {   // black obelisk: violet hieroglyphs pulsing (animated)
      int stn = carved(m, OBS, { 90, 60, 140, 255 }, { 190, 130, 255, 230 }, pulse), cap = glowMat(m, rgb(0xd0a8ff));
      m.box(V(0, 0, 2), V(5, 5, 2), 0, m.mat(cr));
      for (int i = 0; i < 9; i++) { float w = 3.2f - i * 0.22f; m.box(V(0, 0, 5 + i * 4.2f), V(w, w, 2.1f), 0, stn); }
      m.cone(V(0, 0, 42.8f), V(0, 0, 47), 1.6f, 0.1f, cap, 0);
      m.light = V(0, 0, 44); m.height = 48; break; }
    case 5: {   // jackal guardian (Anubis): a black jackal on a plinth, glowing eyes
      int stn = marble(m, rgb(0x1e1a22), 0.03f), gold = m.mat(ramp(rgb(0xb08a3a)));
      m.box(V(0, 0, 2.5f), V(6, 10, 2.5f), 0, m.mat(cr));
      m.ball(V(0, 2, 9), V(3.8f, 6.5f, 4), stn, 0);                                             // crouched body
      m.cone(V(0, -3, 9), V(0, -4, 17), 2.6f, 1.8f, stn, 0);                                     // chest
      m.ball(V(0, -4.6f, 19), V(2.2f, 2.8f, 2.2f), stn, 0); m.cone(V(0, -6.4f, 18.6f), V(0, -9, 18), 1.1f, 0.4f, stn, 0);   // head, snout
      for (int s = -1; s <= 1; s += 2) { m.cone(V(s * 1.2f, -4.4f, 20.6f), V(s * 1.6f, -4.2f, 25), 0.9f, 0.1f, stn, 0); m.ball(V(s * 1.0f, -6.6f, 19.6f), V(0.45f, 0.3f, 0.35f), violet, 0); }
      m.cone(V(0, -3.2f, 15), V(0, -3.2f, 15.8f), 2.9f, 2.9f, gold, 0);                         // collar
      m.height = 25; break; }
    case 6: {   // obsidian pyramid with a watching eye at its apex (animated)
      Mat om; om.ramp = hexRamp({ 0x0c0a12, 0x18141f, 0x262030, 0x3a3248, 0x6a5e86 }); om.facets = 4; int ob = m.mat(om);
      for (int i = 0; i < 6; i++) { float w = 16 - i * 2.6f; m.box(V(0, 0, 1.6f + i * 3.2f), V(w, w, 1.6f), 0, ob); }
      m.ball(V(0, -1.2f, 21.5f), V(2.4f, 1.4f, 1.6f), m.mat(ramp(rgb(0xd8d0e8))), 0);
      m.ball(V(std::sin(ph * TAU) * 0.8f, -2.4f, 21.5f), V(0.9f, 0.6f, 0.9f), violet, 0);
      m.light = V(0, 0, 22); m.height = 24; break; }
    case 7: {   // forsaken temple: a black shikhara lit by violet lamps
      int stn = carved(m, OBS, { 70, 50, 100, 255 }, { 170, 110, 255, 160 }, pulse), plain = m.mat(cr);
      m.box(V(0, 0, 2), V(11, 11, 2), 0, plain); m.box(V(0, 0, 9), V(8, 8, 5), 0, stn);
      m.box(V(0, -8.6f, 8), V(2.4f, 0.6f, 4), 0, violet);
      for (int i = 0; i < 9; i++) { float t = i / 9.0f, w = 7.5f * (1 - t * t * 0.85f); m.box(V(0, 0, 15 + i * 3.4f), V(w, w, 1.7f), 0, stn); }
      m.ball(V(0, 0, 46), V(2.8f, 2.8f, 1.4f), plain, 0); m.cone(V(0, 0, 47), V(0, 0, 51), 1.3f, 0.2f, violet, 0);
      m.height = 51; break; }
    case 8: {   // ghost-lamp pillar: blue spirit flames that flicker (animated)
      int stn = m.mat(cr);
      m.box(V(0, 0, 2), V(6, 6, 2), 0, stn); m.cone(V(0, 0, 4), V(0, 0, 40), 2.6f, 1.8f, stn, 0);
      for (int k = 0; k < 6; k++) {
        float z = 9 + k * 5.6f, ring = 4.6f - k * 0.4f;
        m.cone(V(0, 0, z), V(0, 0, z + 0.6f), ring, ring, stn, 0);
        int n = 6 - (k / 2);
        for (int i = 0; i < n; i++) { float a = i * TAU / n + k * 0.3f; flameAt(m, V(std::cos(a) * ring, std::sin(a) * ring, z + 0.6f), ghost, ph + i * 0.17f, 0.7f); }
      }
      flameAt(m, V(0, 0, 40), ghost, ph, 1.3f);
      m.light = V(0, 0, 30); m.height = 46; break; }
    case 9: {   // bone altar: a ribcage arch over a slab, candles of violet fire
      int bone = m.mat(ramp(rgb(0xcfc6b0))), slab = m.mat(cr), wax = m.mat(ramp(rgb(0xd8d0c0)));
      m.box(V(0, 0, 2.5f), V(9, 6, 2.5f), 0, slab);
      for (int i = 0; i < 5; i++) { float x = -6 + i * 3; for (int s = -1; s <= 1; s += 2) m.limb({ V(x, s * 5.6f, 5), V(x, s * 6.4f, 12), V(x, s * 3, 18), V(x, 0, 19) }, 0.7f, 0.5f, bone, 0); }
      m.cone(V(-8, 0, 19), V(8, 0, 19), 0.9f, 0.9f, bone, 0);                                   // spine
      m.ball(V(0, -3, 6.6f), V(1.8f, 1.6f, 1.6f), bone, 0);                                     // a skull on the slab
      for (int i = 0; i < 3; i++) { Vector3 c = V(-6 + i * 6, 4, 5); m.cone(c, V(c.x, c.y, c.z + 2.4f), 0.6f, 0.6f, wax, 0); flameAt(m, V(c.x, c.y, c.z + 2.4f), violet, ph + i * 0.3f, 0.6f); }
      m.height = 22; break; }
  }
}

constexpr float RELIC_SCALE = 1.8f;
bool relicAnimated(World w, int st) { return w == World::Light ? (st == 8 || st == 9) : (st == 0 || st == 2 || st == 4 || st == 6 || st == 8 || st == 9); }

} // namespace

Sheet plant(World w, int style, const Palette& p, uint64_t seed, Vector3 sun, int dirs) {
  return make(seed, pix::WIND_FRAMES, [&](Model& m, Rng& r, int, int) {
    if (w == World::Dark) plantDark(m, r, p, style % VARIANTS); else plantLight(m, r, p, style % VARIANTS);
  }, sun, dirs, TILED);   // on the tile grid
}

Sheet relic(World w, int style, const Palette& p, uint64_t seed, Vector3 sun, int dirs) {
  const int st = style % VARIANTS, frames = relicAnimated(w, st) ? 4 : 1;
  return make(seed, frames, [&](Model& m, Rng& r, int f, int n) {
    float ph = (float)f / std::max(1, n);
    if (w == World::Dark) relicDark(m, r, p, st, ph); else relicLight(m, r, p, st, ph);
    // relics are landmarks: built 1.8x the prop scale, so they claim real blocks of tiles
    const float k = RELIC_SCALE;
    for (auto& pr : m.prims) { pr.a = { pr.a.x * k, pr.a.y * k, pr.a.z * k }; pr.b = { pr.b.x * k, pr.b.y * k, pr.b.z * k }; pr.r = { pr.r.x * k, pr.r.y * k, pr.r.z * k }; }
    m.height *= k; m.light = { m.light.x * k, m.light.y * k, m.light.z * k };
  }, sun, dirs, TILED);
}

bool relicLoops(World w, int style) { return relicAnimated(w, style % VARIANTS); }

} // namespace ew::pix3
