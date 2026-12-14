// 3D pixel-art wild plants (Element::Wild, 2026-12-13): the undergrowth that gives each realm its
// own character. Light: 0 ivy-clad snag, 1 flowering creeper over a boulder, 2 prickly pear,
// 3 barrel cacti, 4 tree fern, 5 foxgloves, 6 bulrushes, 7 thistles, 8 pampas plumes, 9 bramble.
// The dark world grows the same shapes, blackened, with faint glowing buds. 5 wind frames.
#include "game/art/pix3d_art.h"
#include <cmath>

namespace ew::pix3 {
namespace {

using pix::ramp;
using pix::rgba;
Vector3 V(float x, float y, float z) { return { x, y, z }; }
int glowMat(Model& m, Col c) { Mat g; g.ramp = ramp(c); g.emissive = true; g.glow = rgba(c, 0.8f); return m.mat(g); }

void wildModel(Model& m, Rng& r, const Palette& p, World w, int st) {
  const bool dark = w == World::Dark;
  // light: soft natural tones; dark: the same shape in ash and ink, buds that glow
  auto C = [&](uint32_t light, uint32_t darkC) { return rgb(dark ? darkC : light); };
  auto flower = [&](uint32_t light, uint32_t darkC) { return dark ? glowMat(m, rgb(darkC)) : m.mat(ramp(rgb(light))); };
  const Col leafC = dark ? mix(p.foliage[3], rgb(0x1c1426), 0.5f) : mix(p.foliage[3], p.foliage[4], 0.4f);
  switch (st) {
    default:
    case 0: {   // ivy-clad snag: a dead trunk, two broken limbs, ivy climbing it and trailing from the limbs
      int bark = m.mat(ramp(C(0x8a7a66, 0x2e2830), 0.8f), 0.08f), ivy = m.mat(ramp(C(0x3e6a34, 0x2a2040)), 0.12f), ivy2 = m.mat(ramp(C(0x56844a, 0x3a2c58)), 0.1f);
      m.cone(V(0, 0, 0), V(0, 0, 30), 4.2f, 2.4f, bark, 0);
      m.cone(V(0, 0, 18), V(-9, 1, 26), 1.6f, 0.8f, bark, 0.2f); m.cone(V(0, 0, 24), V(8, -1, 31), 1.4f, 0.7f, bark, 0.2f);
      for (int i = 0; i < 26; i++) { float t = i / 26.0f, a = t * 9.5f + r.range(-0.4f, 0.4f), rr = 4.2f - t * 1.8f;
        m.ball(V(std::cos(a) * rr, std::sin(a) * rr, 1 + t * 28), V(2.2f, 2.2f, 1.8f), i % 3 ? ivy : ivy2, 0.3f); }
      for (Vector3 tip : { V(-9, 1, 26), V(8, -1, 31), V(-5, 0, 22) }) {   // trailing strands
        int len = 4 + r.rangei(0, 3);
        for (int k = 0; k < len; k++) m.ball(V(tip.x + r.range(-0.6f, 0.6f), tip.y, tip.z - 1.5f - k * 2.6f), V(1.5f, 1.5f, 1.6f), k % 2 ? ivy : ivy2, 0.6f + k * 0.1f);
      }
      if (dark) { int g = glowMat(m, rgb(0xb07aff)); for (int i = 0; i < 4; i++) m.ball(V(r.range(-3, 3), -3.5f, r.range(8, 26)), V(0.8f, 0.8f, 0.8f), g, 0.3f); }
      m.swayAmp = 0.8f; m.height = 32; break; }
    case 1: {   // creeper over a boulder: vines draped across the stone, trumpet flowers open on them
      int stone = m.mat(ramp(dark ? rgb(0x22202a) : p.rock[1], 0.9f), 0, 5), vine = m.mat(ramp(C(0x4a7a3c, 0x2e2238)), 0.1f);
      int fl = flower(0x8fa8e8, 0xff6a5a), fl2 = flower(0xf2eee4, 0xd0a0ff);
      m.ball(V(0, 0, 5), V(13, 10, 9), stone, 0);
      for (int s = 0; s < 6; s++) {   // each strand arcs over the top and spills down the sides
        float a = s * TAU / 6 + r.range(-0.3f, 0.3f);
        for (int k = 0; k <= 7; k++) { float t = k / 7.0f, ang = a + (t - 0.5f) * 1.6f, h = std::sin(t * PIF);
          Vector3 q = V(std::cos(ang) * 12 * (1.05f - h * 0.55f), std::sin(ang) * 9 * (1.05f - h * 0.55f), 2 + h * 11.5f);
          m.ball(q, V(1.9f, 1.9f, 1.4f), vine, 0.2f);
          if (k % 3 == 1) m.ball(V(q.x, q.y, q.z + 1.0f), V(1.2f, 1.2f, 0.9f), (s + k) % 3 ? fl : fl2, 0.2f); }
      }
      m.swayAmp = 0.4f; m.height = 15; break; }
    case 2: {   // prickly pear: flat oval pads grown on each other's rims, fruit along the top edges
      int pad = m.mat(ramp(C(0x6e9a5a, 0x2a2a3e)), 0.14f), fr = flower(0xc04a78, 0xff7a3a);
      m.mats[pad].paint = [](const Hit& h, int&, Color& col, Color&) {   // areoles: tiny pale tufts in a lattice
        if (std::fmod(std::fabs(h.p.x * 0.9f + h.p.z * 0.7f) + 50, 2.6f) < 0.45f && std::fmod(std::fabs(h.p.z * 0.9f - h.p.x * 0.5f) + 50, 2.6f) < 0.45f) col = pix::mixC(col, { 236, 230, 200, 255 }, 0.6f); };
      struct P { Vector3 c; bool face; };
      std::vector<P> pads = { { V(0, 0, 6), true }, { V(-5, 0.5f, 15), false }, { V(5, -0.5f, 16), true }, { V(-2, 0, 24), true }, { V(9, 0, 23), false }, { V(-9, 0, 9), false } };
      for (auto& q : pads) {
        m.ball(q.c, q.face ? V(5.6f, 2.6f, 6.4f) : V(2.6f, 5.6f, 6.4f), pad, 0.1f);
        if (q.c.z > 14) for (int k = 0; k < 3; k++) { float off = (k - 1) * 2.6f; m.ball(q.face ? V(q.c.x + off, q.c.y, q.c.z + 6.4f) : V(q.c.x, q.c.y + off, q.c.z + 6.4f), V(1.3f, 1.3f, 1.6f), fr, 0.1f); }
      }
      m.swayAmp = 0.2f; m.height = 30; break; }
    case 3: {   // barrel cacti: three ribbed barrels, a crown of flowers on each
      int body = m.mat(ramp(C(0x5e8a56, 0x2c3440)), 0.06f), fl = flower(0xf2c04a, 0x9ff0ff), fl2 = flower(0xe87a9a, 0xd8b0ff);
      m.mats[body].paint = [](const Hit& h, int&, Color& col, Color&) {   // ribs: darker furrows, pale spines on the ridges
        float a = std::atan2(h.local.y, h.local.x) * 6.0f / PIF; float f = a - std::floor(a);
        if (f < 0.16f) col = pix::mulC(col, 0.72f); else if (f > 0.46f && f < 0.54f && h.local.z > -0.6f) col = pix::mixC(col, { 236, 226, 190, 255 }, 0.5f); };
      const Vector3 B[3] = { V(0, 0, 0), V(-8, 3, 0), V(6, 4, 0) };
      const float S[3] = { 1.0f, 0.75f, 0.6f };
      for (int i = 0; i < 3; i++) {
        float s = S[i]; m.ball(V(B[i].x, B[i].y, 7 * s), V(6 * s, 6 * s, 8 * s), body, 0);
        for (int k = 0; k < 5; k++) { float a = k * TAU / 5; m.ball(V(B[i].x + std::cos(a) * 2.2f * s, B[i].y + std::sin(a) * 2.2f * s, 14.6f * s), V(1.4f, 1.4f, 1.0f), i == 1 ? fl2 : fl, 0); }
      }
      m.swayAmp = 0; m.height = 16; break; }
    case 4: {   // tree fern: a shaggy trunk, a crown of long arching fronds
      int trunk = m.mat(ramp(C(0x6a4e36, 0x231c26), 0.9f), 0.25f), rib = m.mat(ramp(C(0x7a9a4a, 0x3a3048))), leaf = m.mat(ramp(dark ? leafC : rgb(0x5a8e42)), 0.08f);
      m.cone(V(0, 0, 0), V(1, 0, 20), 2.4f, 2.0f, trunk, 0.15f);
      for (int i = 0; i < 9; i++) {
        float a = i * TAU / 9 + r.range(-0.15f, 0.15f), len = r.range(15, 19); const Vector3 d = V(std::cos(a), std::sin(a), 0), side = V(-d.y, d.x, 0);
        std::vector<Vector3> pts; for (int k = 0; k <= 6; k++) { float t = k / 6.0f; pts.push_back(V(1 + d.x * len * t, d.y * len * t, 20 + std::sin(t * PIF * 0.75f) * 6 - t * t * 8)); }
        m.limb(pts, 0.5f, 0.25f, rib, 1);
        for (int k = 1; k <= 6; k++) { float wdt = 3.2f * (1 - k / 7.5f); for (int s = -1; s <= 1; s += 2) { Vector3 q = pts[k]; m.cone(q, V(q.x + side.x * wdt * s, q.y + side.y * wdt * s, q.z - wdt * 0.4f), 0.8f, 0.3f, leaf, 1); } }
      }
      if (dark) { int g = glowMat(m, rgb(0x7ff0e6)); m.ball(V(1, 0, 21), V(1.4f, 1.4f, 1.2f), g, 0.2f); }
      m.swayAmp = 1.8f; m.height = 30; break; }
    case 5: {   // foxgloves: tall spikes of hanging bells, pinker at the foot, paler toward the tip
      int stem = m.mat(ramp(C(0x5e8a4a, 0x2a2436))), leaf = m.mat(ramp(dark ? leafC : rgb(0x5a8a48)), 0.1f);
      int b1 = flower(0xb85a9a, 0xc09aff), b2 = flower(0xd88ab8, 0xe0c8ff), b3 = flower(0xf0d0e0, 0xf4ecff);
      for (int i = 0; i < 6; i++) { float a = i * TAU / 6; m.ball(V(std::cos(a) * 5, std::sin(a) * 4, 1.2f), V(4.2f, 3.2f, 1.2f), leaf, 0.1f); }
      for (int s = 0; s < 5; s++) {
        float a = s * TAU / 5 + r.range(-0.3f, 0.3f), d = s == 0 ? 0 : r.range(4, 8), h = r.range(16, 26); Vector3 b = V(std::cos(a) * d, std::sin(a) * d * 0.7f, 0);
        m.cone(b, V(b.x, b.y, h), 0.7f, 0.35f, stem, 1);
        for (float z = h * 0.4f; z < h - 1; z += 1.8f) { float t = (z - h * 0.4f) / (h * 0.6f), side = std::fmod(z * 1.3f, 2.0f) < 1 ? -1.0f : 1.0f;
          m.ball(V(b.x + side * 0.9f, b.y - 1.0f, z), V(1.3f - t * 0.4f, 1.2f, 1.5f - t * 0.4f), t < 0.4f ? b1 : t < 0.75f ? b2 : b3, 1); }
      }
      m.swayAmp = 1.6f; m.height = 26; break; }
    case 6: {   // bulrushes: a dense clump of reed blades, brown velvet cattails on stiff stems
      int blade = m.mat(ramp(C(0x6a8e4a, 0x2e3038))), stalk = m.mat(ramp(C(0x7a9050, 0x34303a))), head = dark ? glowMat(m, rgb(0xff8a3a)) : m.mat(ramp(rgb(0x6a4228)), 0.05f);
      for (int i = 0; i < 16; i++) { float a = r.range(0, TAU), d = r.range(1, 8), h = r.range(14, 24), lean = r.range(2, 6);
        Vector3 b = V(std::cos(a) * d, std::sin(a) * d * 0.7f, 0); m.limb({ b, V(b.x + std::cos(a) * lean * 0.3f, b.y + std::sin(a) * lean * 0.3f, h * 0.55f), V(b.x + std::cos(a) * lean, b.y + std::sin(a) * lean, h) }, 0.7f, 0.25f, blade, 1); }
      for (int i = 0; i < 6; i++) { float a = i * TAU / 6 + r.range(-0.3f, 0.3f), d = r.range(2.5f, 7), h = r.range(18, 28); Vector3 b = V(std::cos(a) * d, std::sin(a) * d * 0.7f, 0);
        m.cone(b, V(b.x, b.y, h + 3), 0.45f, 0.3f, stalk, 0.8f); m.ball(V(b.x, b.y, h - 1.5f), V(1.1f, 1.1f, 2.8f), head, 0.8f); }
      m.swayAmp = 2.0f; m.height = 28; break; }
    case 7: {   // thistles: spiny leaves at the foot, branched stems, purple brush heads on green cups
      int stem = m.mat(ramp(C(0x7a9a6a, 0x3a3640))), leaf = m.mat(ramp(C(0x6e9070, 0x2e2c38)), 0.12f), cup = m.mat(ramp(C(0x6a8a54, 0x2a2a34)), 0.2f);
      int head = flower(0xa05ab0, 0xff5a8a);
      for (int i = 0; i < 7; i++) { float a = i * TAU / 7; m.cone(V(0, 0, 1), V(std::cos(a) * 8, std::sin(a) * 6, 2.5f), 2.2f, 0.2f, leaf, 0.1f); }
      for (int s = 0; s < 4; s++) {
        float a = s * TAU / 4 + r.range(-0.3f, 0.3f), d = r.range(3, 6), h = r.range(12, 19); Vector3 b = V(std::cos(a) * d, std::sin(a) * d, 0), t = V(b.x + std::cos(a) * 2, b.y + std::sin(a) * 2, h);
        m.cone(b, t, 0.8f, 0.5f, stem, 1); m.ball(t, V(1.8f, 1.8f, 1.6f), cup, 1); m.ball(V(t.x, t.y, t.z + 1.6f), V(1.6f, 1.6f, 1.4f), head, 1);
        Vector3 bt = V(t.x + std::cos(a + 1.2f) * 3, t.y + std::sin(a + 1.2f) * 3, h - 4);   // a side branch, a smaller head
        m.cone(V((b.x + t.x) * 0.5f, (b.y + t.y) * 0.5f, h * 0.55f), bt, 0.5f, 0.4f, stem, 1); m.ball(bt, V(1.3f, 1.3f, 1.2f), cup, 1); m.ball(V(bt.x, bt.y, bt.z + 1.2f), V(1.1f, 1.1f, 1.0f), head, 1);
      }
      m.swayAmp = 1.2f; m.height = 20; break; }
    case 8: {   // pampas plumes: a fountain of fine blades, tall stems of soft cream plumes
      int blade = m.mat(ramp(C(0x8a9a6a, 0x3a3644))), stalk = m.mat(ramp(C(0xa8a078, 0x4a4256))), plume = dark ? glowMat(m, rgb(0xc8b0ff)) : m.mat(ramp(rgb(0xeee2c4)), 0.1f);
      for (int i = 0; i < 28; i++) { float a = r.range(0, TAU), h = r.range(9, 15), out = r.range(6, 12);
        m.limb({ V(0, 0, 0), V(std::cos(a) * out * 0.4f, std::sin(a) * out * 0.4f, h), V(std::cos(a) * out, std::sin(a) * out, h * 0.55f) }, 1.0f, 0.35f, blade, 1); }
      for (int i = 0; i < 6; i++) { float a = i * TAU / 6 + r.range(-0.3f, 0.3f), lean = r.range(5, 9), h = r.range(24, 34); Vector3 t = V(std::cos(a) * lean, std::sin(a) * lean, h);
        m.cone(V(0, 0, 0), t, 0.5f, 0.35f, stalk, 1); m.ball(V(t.x + std::cos(a) * 0.8f, t.y + std::sin(a) * 0.8f, t.z + 3), V(1.7f, 1.7f, 4.8f), plume, 1); }
      m.swayAmp = 2.4f; m.height = 36; break; }
    case 9: {   // bramble: arching canes, leafy clumps, blackberries (red ones not yet ripe) and white flowers
      int cane = m.mat(ramp(C(0x7a4a4a, 0x2a1a22))), leaf = m.mat(ramp(dark ? leafC : rgb(0x4e7a3e)), 0.14f), leaf2 = m.mat(ramp(dark ? mix(leafC, rgb(0x000000), 0.3f) : rgb(0x3e6632)), 0.12f);
      int berry = m.mat(ramp(C(0x3a1e3a, 0x14081a))), red = flower(0xb8343a, 0xff3a4a), fl = flower(0xf4f0e6, 0xff9ad0);
      m.ball(V(0, 0, 6), V(10, 8, 6), leaf2, 0.2f);
      for (int i = 0; i < 7; i++) {
        float a = i * TAU / 7 + r.range(-0.3f, 0.3f), len = r.range(11, 16); std::vector<Vector3> pts;
        for (int k = 0; k <= 5; k++) { float t = k / 5.0f; pts.push_back(V(std::cos(a) * len * t, std::sin(a) * len * t * 0.8f, 3 + std::sin(t * PIF) * 10)); }
        m.limb(pts, 0.7f, 0.4f, cane, 0.7f);
        for (int k = 1; k <= 5; k++) { Vector3 q = pts[k]; m.ball(V(q.x, q.y, q.z + 0.8f), V(2.6f, 2.6f, 1.8f), k % 2 ? leaf : leaf2, 0.7f);
          if (k == 3) m.ball(V(q.x, q.y - 1.6f, q.z - 0.6f), V(1.3f, 1.3f, 1.2f), (i % 3) ? berry : red, 0.7f);
          if (k == 4 && i % 2 == 0) m.ball(V(q.x + 0.8f, q.y - 1.4f, q.z + 1.4f), V(1.1f, 1.1f, 0.7f), fl, 0.7f); }
      }
      m.swayAmp = 0.7f; m.height = 16; break; }
  }
}

} // namespace

Sheet wild(World w, int style, const Palette& p, uint64_t seed, Vector3 sun, int dirs) {
  return make(seed, pix::WIND_FRAMES, [&](Model& m, Rng& r, int, int) { wildModel(m, r, p, w, style % VARIANTS); }, sun, dirs, TILED);
}

} // namespace ew::pix3
