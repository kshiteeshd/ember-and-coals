// Particle art. Shaped particles are tiny 3D models rendered by pix3d like everything else:
// 16 headings (yaw) × 4 frames, where the frames are a tumble (pitch steps of 45°) for leaves,
// petals, needles and shards, or a wing-flap cycle for moths and butterflies. Each frame carries its
// baked shadow. Glowing particles (fireflies, embers, spores, sparks) are round pixel blobs.
#include "game/art/pix3d_fx.h"
#include <algorithm>
#include <cmath>

namespace ew::pix3 {
namespace {

using pix::ramp;
using pix::rgba;

Vector3 tilt(Vector3 v, float pitch) {   // rotate about the x axis
  float c = std::cos(pitch), s = std::sin(pitch);
  return { v.x, v.y * c - v.z * s, v.y * s + v.z * c };
}

/** A flat disc (leaf, petal) of radius r, tilted by `pitch`, as a very short cone. */
void disc(Model& m, float r, float pitch, int mat, Vector3 at = { 0, 0, 0 }, float stretch = 1) {
  Vector3 n = tilt({ 0, 0, 0.35f }, pitch);
  m.cone({ at.x - n.x, at.y - n.y, at.z - n.z }, { at.x + n.x, at.y + n.y, at.z + n.z }, r, r * 0.9f, mat, 0);
  if (stretch > 1) {   // elongate: a second disc offset along the leaf's length
    Vector3 d = tilt({ 0, r * (stretch - 1), 0 }, pitch);
    m.cone({ at.x + d.x - n.x, at.y + d.y - n.y, at.z + d.z - n.z }, { at.x + d.x + n.x, at.y + d.y + n.y, at.z + d.z + n.z }, r * 0.75f, r * 0.65f, mat, 0);
  }
}

Sheet tumble(uint64_t seed, Vector3 sun, const std::function<void(Model&, float pitch)>& b) {
  return make(seed, 4, [&](Model& m, Rng&, int f, int) { b(m, f * PIF / 4); }, sun);
}

/** Round glowing blob, `r` texels, dithered halo: an emissive sprite. */
int blob(Atlas& at, Col c, float r, bool emissive, bool halo = true) {
  if (emissive) { r = 0.5f; halo = false; }   // every glowing particle is one bright pixel: no cross-shaped halo
  const int S = (int)std::ceil(r) * 2 + 5;
  Frame f(S, S);
  float cx = S / 2.0f, cy = S / 2.0f;
  for (int y = 0; y < S; y++)
    for (int x = 0; x < S; x++) {
      float d = std::hypot(x + 0.5f - cx, y + 0.5f - cy);
      if (d <= r) f.put(x, y, rgba(d < r * 0.5f ? mix(c, { 1, 1, 1, 1 }, 0.5f) : c));
      else if (emissive && halo && d <= r + 2 && pix::bayer(x, y) + 0.5f > (d - r) / 2.5f) f.put(x, y, rgba(c, 0.45f));
    }
  Image img = GenImageColor(S, S, BLANK);
  std::copy(f.col.begin(), f.col.end(), (Color*)img.data);
  Image nrm = GenImageColor(S, S, { 128, 200, 30, 0 });
  for (int i = 0; i < S * S; i++) if (f.col[i].a) ((Color*)nrm.data)[i].a = 255;
  int id = at.addImages(img, emissive ? nullptr : &nrm, { cx, cy }, emissive ? SPR_EMISSIVE : SPR_LIT, pix::TEXEL);
  UnloadImage(img); UnloadImage(nrm);
  return id;
}

// A coal lump from a mortar burst: an irregular 3 x 3 nugget with a core pixel. Hot and warm ones
// glow (no halo); a cold one is a lit, dark lump.
int coalBlob(Atlas& at, Col body, Col core, bool emissive, int shape = 0) {
  static const char* SH[4][3] = { { "xx.", "xcx", ".xx" }, { ".xx", "xcx", "xx." }, { ".x.", "xcx", "xx." }, { "xx.", "xcx", ".x." } };
  const char* const* L = SH[shape & 3];
  Image img = GenImageColor(3, 3, BLANK), nrm = GenImageColor(3, 3, { 128, 200, 30, 0 });
  for (int y = 0; y < 3; y++) for (int x = 0; x < 3; x++) {
    if (L[y][x] == '.') continue;
    ((Color*)img.data)[y * 3 + x] = rgba(L[y][x] == 'c' ? core : body);
    ((Color*)nrm.data)[y * 3 + x].a = 255;
  }
  int id = at.addImages(img, emissive ? nullptr : &nrm, { 1.5f, 2.6f }, emissive ? SPR_EMISSIVE : SPR_LIT, pix::TEXEL);   // pivot at its base: it rests on the ground
  UnloadImage(img); UnloadImage(nrm);
  return id;
}

} // namespace

// A rune mandala lying on the ground: drawn as a circle in ground space, squashed by the camera's
// ground factor (the ellipse rule), rings and a band of rune cells rotating one way, a hexagram the
// other; 8 frames loop seamlessly (one rune cell of rotation per loop).
int makeMandala(Atlas& at, Col glowC, int& frames) {
  const float R = 26, K = 44.0f / 64.0f;   // ~52 world px radius: a spawn circle wider than the road
  const int W = (int)(R * 2) + 4, H = (int)(R * 2 * K) + 4;
  pix::Strip st; st.pivot = { W / 2.0f, H / 2.0f };
  frames = 8;
  Color g = rgba(glowC), gd = rgba(glowC, 0.55f);
  // frames 0..7: the turning loop; then MANDALA_FORM frames of it forming (outer ring sweeps round,
  // inner ring, rune band, then the hexagram draws itself; played backwards it unravels)
  for (int f = 0; f < frames + MANDALA_FORM; f++) {
    pix::Frame fr(W, H);
    const bool forming = f >= frames;
    const float q = forming ? (f - frames + 1) / (float)MANDALA_FORM : 1.0f;   // reveal 0..1
    auto sweep = [&](float a, float q0, float q1) {   // a stroke drawn round from the top, over [q0, q1]
      float k = std::clamp((q - q0) / (q1 - q0), 0.0f, 1.0f);
      float u = (a + PIF / 2) / TAU; u -= std::floor(u);
      return u <= k;
    };
    float rot = forming ? 0 : (float)f / frames * (TAU / 12);
    for (int y = 0; y < H; y++)
      for (int x = 0; x < W; x++) {
        float u = x + 0.5f - W / 2.0f, v = (y + 0.5f - H / 2.0f) / K;
        float r = std::sqrt(u * u + v * v), a = std::atan2(v, u);
        bool on = false, dim = false;
        if (std::abs(r - R) < 0.7f && sweep(a, 0.0f, 0.35f)) on = true;                         // rings
        if (std::abs(r - (R - 4.5f)) < 0.6f && sweep(-a, 0.15f, 0.5f)) on = true;
        if (r > R - 4 && r < R - 0.8f && q > 0.4f && sweep(a, 0.4f, 0.75f)) {                  // rune band
          float cell = (a - rot) / (TAU / 12), fc = cell - std::floor(cell);
          if (std::abs(fc - 0.5f) < 0.08f || (std::abs(r - (R - 2.4f)) < 0.5f && fc > 0.25f && fc < 0.75f && ((int)std::floor(cell) % 2))) on = true;
        }
        if (r < R - 5) {                                                                       // hexagram, counter-rotating
          for (int t = 0; t < 2; t++) for (int k = 0; k < 3; k++) {
            float a0 = -rot * 2 + t * PIF / 3 + k * TAU / 3, a1 = a0 + TAU / 3, rr = R - 5.5f;
            Vector2 p0 = { std::cos(a0) * rr, std::sin(a0) * rr }, p1 = { std::cos(a1) * rr, std::sin(a1) * rr };
            Vector2 ab = { p1.x - p0.x, p1.y - p0.y }; float l2 = ab.x * ab.x + ab.y * ab.y;
            float tt = std::clamp(((u - p0.x) * ab.x + (v - p0.y) * ab.y) / l2, 0.0f, 1.0f);
            if (tt <= std::clamp((q - 0.62f) / 0.33f, 0.0f, 1.0f) && std::hypot(u - (p0.x + ab.x * tt), v - (p0.y + ab.y * tt)) < 0.6f) dim = true;
          }
          if (r < 1.6f && q > 0.9f) on = true;
        }
        if (on) { fr.put(x, y, g); fr.glowPx(x, y, g); }
        else if (dim) { fr.put(x, y, gd); fr.glowPx(x, y, gd); }
      }
    st.frames.push_back(std::move(fr));
  }
  // emissive sprites: their glow layer is the image
  for (auto& fr : st.frames) fr.col = fr.glow;
  return pix::addStrip(at, st, SPR_EMISSIVE);
}

FxArt makeFxArt(Atlas& at, const Palette& p, World w, uint64_t seed, Vector3 sun, std::vector<std::pair<std::string, Sheet>>* out) {
  FxArt fx;
  auto add = [&](const Sheet& sh) { static const char* NAMES[] = { "leaf_a", "leaf_b", "leaf_c", "petal", "needle", "crumb", "shard", "critter", "fish", "ash", "rain", "bird" };
    if (out) out->push_back({ NAMES[std::min<size_t>(out->size(), 11)], sh });
    return pix3::addSheet(at, sh); };
  const bool dark = w == World::Dark;
  // Leaves in three foliage colours of the realm.
  const Col LEAF[3] = { dark ? p.foliage[1] : p.foliage[0], dark ? p.foliage[5] : p.foliage[1], dark ? p.flowers[3] : mix(p.foliage[3], p.foliage[5], 0.5f) };   // falling leaves turn: warm tones that read against green canopies
  for (int i = 0; i < 3; i++) {
    Col c = LEAF[i];
    Sheet s = tumble(subSeed(seed, 10 + i), sun, [&](Model& m, float pitch) { Mat lm; lm.ramp = ramp(c); int l = m.mat(lm); disc(m, 3.0f, pitch, l, { 0, 0, 0 }, 1.5f); });
    fx.leaf[i] = add(s);
  }
  {
    Col c = dark ? p.flowers[2] : mix(p.flowers[2], p.flowers[0], 0.35f);
    Sheet s = tumble(subSeed(seed, 20), sun, [&](Model& m, float pitch) { Mat pm; pm.ramp = ramp(c); disc(m, 2.4f, pitch, m.mat(pm)); });
    fx.petal = add(s);
  }
  {
    Col c = dark ? p.pine[0] : mix(p.pine[0], p.dirt[1], 0.5f);
    Sheet s = tumble(subSeed(seed, 30), sun, [&](Model& m, float pitch) { Vector3 a = tilt({ 0, -2, 0 }, pitch), b = tilt({ 0, 2, 0 }, pitch); m.cone(a, b, 0.5f, 0.4f, m.mat(ramp(c)), 0); });
    fx.needle = add(s);
  }
  {
    Ramp rc = ramp(dark ? rgb(0x3d3658) : p.earth[0]);
    Sheet s = tumble(subSeed(seed, 40), sun, [&](Model& m, float pitch) { Mat cm; cm.ramp = rc; cm.facets = 5; m.ball({ 0, 0, 0 }, { 1.6f + std::sin(pitch) * 0.3f, 1.3f, 1.2f }, m.mat(cm), 0); });
    fx.crumb = add(s);
  }
  {
    Ramp rs = ramp(dark ? p.foliage[1] : rgb(0x6a40c0));
    Sheet s = tumble(subSeed(seed, 50), sun, [&](Model& m, float pitch) { Mat sm; sm.ramp = rs; sm.facets = 4; sm.glow = rgba(rgb(0xa060ff), 0.5f); int k = m.mat(sm);
      Vector3 a = tilt({ 0, 0, -2 }, pitch), b = tilt({ 0, 0, 2.5f }, pitch); m.cone(a, { 0, 0, 0 }, 0.1f, 1.4f, k, 0); m.cone({ 0, 0, 0 }, b, 1.4f, 0.05f, k, 0); });
    fx.shard = add(s);
  }
  // Winged critters: 16 headings × 4 flap frames.
  auto wings = [&](Col body, Col wing, float span) {
    return make(subSeed(seed, (uint64_t)(span * 100)), 4, [&](Model& m, Rng&, int f, int) {
      float flap = std::sin(f * PIF / 2) * 1.1f;   // wing angle up/down
      int bm = m.mat(ramp(body)); Mat wm; wm.ramp = ramp(wing); int wmi = m.mat(wm);
      m.cone({ 0, -2.0f, 0 }, { 0, 2.0f, 0.3f }, 0.8f, 0.6f, bm, 0);
      for (int s = -1; s <= 1; s += 2) {
        Vector3 c = { s * span * 0.5f * std::cos(flap), 0, span * 0.5f * std::sin(flap) };
        Vector3 n = Vector3Normalize({ -std::sin(flap) * s, 0, std::cos(flap) });
        m.cone({ c.x - n.x * 0.15f, c.y, c.z - n.z * 0.15f }, { c.x + n.x * 0.15f, c.y, c.z + n.z * 0.15f }, span * 0.5f, span * 0.45f, wmi, 0);
      }
    }, sun);
  };
  fx.critter = add(dark ? wings(rgb(0x3a3448), rgb(0xd8d0e0), 4.6f) : wings(rgb(0x3a2a20), mix(p.flowers[1], p.foliage[0], 0.4f), 5.2f));
  // Fish: 16 headings × 4 body-bend frames (they leap out of ponds).
  {
    Col body = dark ? rgb(0xb8c8e8) : rgb(0xf08a3a), belly = dark ? rgb(0xe8f0ff) : rgb(0xfff0d8);
    Sheet s = make(subSeed(seed, 60), 4, [&](Model& m, Rng&, int f, int) {
      float bend = std::sin(f * PIF / 2) * 0.6f;
      Mat bm; bm.ramp = ramp(body); if (dark) bm.glow = rgba(rgb(0x9ad8ff), 0.35f);
      bm.paint = [belly](const Hit& h, int& sh, Color& col, Color&) { if (h.n.z < -0.2f) col = rgba(belly); (void)sh; };
      int b = m.mat(bm);
      m.ball({ 0, 0.5f, 0 }, { 1.5f, 3.4f, 1.3f }, b, 0);
      m.cone({ 0, -2.6f, 0 }, { std::sin(bend) * 2.6f, -5.6f, 0 }, 1.0f, 0.2f, b, 0);
      m.cone({ std::sin(bend) * 2.6f, -5.6f, 0 }, { std::sin(bend) * 3.4f, -6.4f, 0 }, 1.8f, 0.1f, b, 0);   // tail fin
    }, sun);
    fx.fish = add(s);
  }
  // Ash: grey tumbling flakes.
  {
    Col c = rgb(0x8a8494);
    Sheet s = tumble(subSeed(seed, 70), sun, [&](Model& m, float pitch) { Mat am; am.ramp = ramp(c, 0.7f); disc(m, 1.5f, pitch, m.mat(am)); });
    fx.ash = add(s);
  }
  // Rain: a thin streak, 4 frames of wind slant (one direction: the streak is symmetric).
  {
    Sheet s = make(subSeed(seed, 80), 4, [&](Model& m, Rng&, int f, int) {
      float a = f * 0.22f;
      Mat rm; rm.ramp = ramp(dark ? rgb(0x8a9ad8) : rgb(0xc8dcf0)); rm.bias = 1;
      m.outline = false;
      m.cone({ -std::sin(a) * 7, 0, -std::cos(a) * 7 }, { std::sin(a) * 7, 0, std::cos(a) * 7 }, 0.3f, 0.3f, m.mat(rm), 0);
      m.prims.back().shadow = false;
    }, sun, 1);
    fx.rain = add(s);
  }
  // 2D strips: ripple rings (6 frames), splash crown (4), mist wisp, bubble, wind streak.
  {
    auto strip = [&](int n, int w, int h, const std::function<void(pix::Frame&, int)>& draw, uint8_t flags) {
      pix::Strip st; st.pivot = { w / 2.0f, h / 2.0f };
      for (int i = 0; i < n; i++) { pix::Frame f(w, h); draw(f, i); st.frames.push_back(std::move(f)); }
      return pix::addStrip(at, st, flags);
    };
    Color wl = rgba(dark ? rgb(0x9aa8e8) : rgb(0xe8f6ff));
    fx.ripple = strip(6, 32, 16, [&](pix::Frame& f, int i) {
      float r = 3 + i * 2.4f, ry = r * (44.0f / 64.0f), keep = 1 - i / 6.0f;
      for (int k = 0; k < 64; k++) { float a = k / 64.0f * TAU; int x = (int)std::floor(16 + std::cos(a) * r), y = (int)std::floor(8 + std::sin(a) * ry);
        if (pix::bayer(x, y) + 0.5f < keep + 0.1f) f.put(x, y, wl, { 0, 0.9f, 0.4f }, 0.1f); }
    }, SPR_LIT);
    fx.splash = strip(4, 12, 12, [&](pix::Frame& f, int i) {
      const float H[4] = { 1, 3, 3.5f, 1.5f }, Wd[4] = { 1, 2, 3, 4 };
      for (int k = -1; k <= 1; k++) { int x = 6 + (int)(k * Wd[i]), y = 10 - (int)(H[i] * (k == 0 ? 1.3f : 1)); f.put(x, y, wl); if (i < 2) f.put(x, y + 1, wl); }
      if (i == 0) { f.put(5, 10, wl); f.put(7, 10, wl); }
    }, SPR_LIT);
    fx.mist = strip(1, 34, 12, [&](pix::Frame& f, int) {
      Color mc = rgba(dark ? rgb(0x7a6aa8) : rgb(0xf0f4ff));
      for (int y = 0; y < 12; y++) for (int x = 0; x < 34; x++) { float u = (x + 0.5f - 17) / 17, v = (y + 0.5f - 6) / 6, d = u * u + v * v;
        if (d < 1 && pix::bayer(x, y) + 0.5f < (1 - d) * 0.9f) f.put(x, y, mc); }
    }, SPR_EMISSIVE);
    // Build site: a patch of bare, trodden earth cleared in the grass (no stone): a ragged round edge
    // where the grass thins out (dithered), darker packed soil in the middle, a few pebbles and
    // tufts; seen at the ground tilt (ellipse rule). Its ring glows when you hover / select it.
    {
      const int SW = 44, SH = 32; const float RX = 20, RY = RX * (44.0f / 64.0f);
      Col e0 = dark ? rgb(0x4a3e58) : p.dirt[1], e1 = dark ? rgb(0x3a3048) : p.earth[0], e2 = dark ? rgb(0x5a4e68) : p.dirt[0];
      Col peb = dark ? rgb(0x7a7290) : p.pebble[0], tuft = dark ? rgb(0x5a4a7a) : p.grass[2];
      fx.site = strip(1, SW, SH, [&](pix::Frame& f, int) {
        for (int y = 0; y < SH; y++) for (int x = 0; x < SW; x++) {
          float u = (x + 0.5f - SW / 2.0f) / RX, v = (y + 0.5f - SH / 2.0f) / RY, d = std::sqrt(u * u + v * v), a = std::atan2(v, u);
          float edge = 0.86f + 0.1f * std::sin(a * 5 + 1.3f) + 0.05f * std::sin(a * 11);   // ragged rim
          if (d > edge + 0.12f) continue;
          if (d > edge && pix::bayer(x, y) + 0.5f > 1 - (d - edge) / 0.12f) continue;      // grass creeping in
          float n = pix::hashf(x / 2, y / 2, 5);
          Col c = d < 0.55f ? mix(e1, e0, 0.3f + n * 0.3f) : mix(e0, e2, n * 0.4f);         // packed middle, looser rim
          if (n > 0.97f && d < edge - 0.1f) c = mix(peb, e0, 0.55f);                         // a few soft pebbles
          if (d > edge - 0.08f && pix::hashf(x, y, 9) > 0.8f) c = tuft;                      // tufts at the edge
          f.put(x, y, rgba(c), { 0, 0.9f, 0.4f }, 0.1f);
        }
      }, SPR_LIT);
      Color gold = rgba(dark ? rgb(0xc8a0ff) : rgb(0xffd890));
      fx.siteRing = strip(1, SW + 6, SH + 6, [&](pix::Frame& f, int) {
        for (int k = 0; k < 200; k++) { float a = k / 200.0f * TAU; int x = (int)std::floor((SW + 6) / 2.0f + std::cos(a) * (RX + 1.2f)), y = (int)std::floor((SH + 6) / 2.0f + std::sin(a) * (RY + 0.9f)); f.put(x, y, gold); f.glowPx(x, y, gold); }
        for (auto& c : f.col) (void)c;
      }, SPR_EMISSIVE);
    }
    // emissive strips: glow layer -> albedo for SPR_EMISSIVE strips (addStrip copies `col`)
    fx.bubble = strip(1, 5, 5, [&](pix::Frame& f, int) { Color bc = rgba(dark ? rgb(0xb8ff8a) : rgb(0xe8f6ff)); for (int k = 0; k < 8; k++) { float a = k / 8.0f * TAU; f.put((int)std::floor(2.5f + std::cos(a) * 1.6f), (int)std::floor(2.5f + std::sin(a) * 1.6f), bc); } }, SPR_LIT);
    fx.streak = strip(1, 20, 1, [&](pix::Frame& f, int) { for (int x = 0; x < 20; x++) if (x > 2 && x < 18) f.put(x, 0, rgba({ 1, 1, 1, 1 }, x < 6 || x > 14 ? 0.5f : 1)); }, SPR_EMISSIVE);
  }
  // Glow blobs
  fx.blob[FX_FIREFLY] = blob(at, dark ? rgb(0x7ff0e6) : rgb(0xe8ff8a), 0.8f, true);
  fx.blob[FX_EMBER_HOT] = blob(at, rgb(0xffe08a), 0.9f, true);
  fx.blob[FX_EMBER_MID] = blob(at, rgb(0xff8a3a), 0.8f, true);
  fx.blob[FX_EMBER_COOL] = blob(at, rgb(0xa83a2a), 0.6f, true);
  fx.blob[FX_SPORE] = blob(at, rgb(0xb88aff), 0.8f, true);
  fx.blob[FX_MOTE_HOT] = blob(at, rgb(0xfff6d8), 0.5f, true, false);   // Heartflame embers: one bright art pixel
  fx.blob[FX_MOTE_MID] = blob(at, rgb(0xffc060), 0.5f, true, false);
  fx.blob[FX_DROP] = blob(at, rgb(0xffffff), 0.7f, false);           // fluids: white, tinted per creature
  fx.blob[FX_DROP_GLOW] = blob(at, rgb(0xffffff), 0.6f, true);
  fx.blob[FX_STAIN] = blob(at, rgb(0xffffff), 1.6f, false);
  fx.blob[FX_COAL_HOT] = coalBlob(at, rgb(0xd84a18), rgb(0xffa040), true);
  fx.blob[FX_COAL_WARM] = coalBlob(at, rgb(0x6a2014), rgb(0xc8401a), true);
  fx.blob[FX_COAL_COLD] = coalBlob(at, rgb(0x34302e), rgb(0x5a3a30), false);
  for (int k = 0; k < 4; k++) {
    fx.coal[0][k] = coalBlob(at, rgb(0xd84a18), rgb(0xffa040), true, k);
    fx.coal[1][k] = coalBlob(at, rgb(0x6a2014), rgb(0xc8401a), true, k);
    fx.coal[2][k] = coalBlob(at, rgb(0x34302e), rgb(0x5a3a30), false, k);
  }
  fx.blob[FX_SPARK] = blob(at, rgb(0xfff4d0), 0.5f, true);
  fx.blob[FX_POLLEN] = blob(at, dark ? rgb(0x8a84a8) : rgb(0xfff8e0), 0.5f, false);
  fx.blob[FX_WISP] = blob(at, dark ? rgb(0xc8a0ff) : rgb(0xffd890), 1.0f, true);
  fx.blob[FX_SNOW] = blob(at, rgb(0xf4f8ff), 1.0f, false);
  fx.blob[FX_GLINT] = blob(at, dark ? rgb(0xc8d8ff) : rgb(0xffffff), 0.5f, true);
  fx.blob[FX_FROST] = blob(at, rgb(0xd8f0ff), 0.5f, true);
  fx.blob[FX_INK] = blob(at, rgb(0x1a0e2a), 1.4f, false);
  fx.bird = add(dark ? wings(rgb(0x0e0a14), rgb(0x1e1828), 8.0f) : wings(rgb(0x4a3828), rgb(0x8a6a4a), 7.0f));   // crows / songbirds
  fx.ok = true;
  return fx;
}

} // namespace ew::pix3
