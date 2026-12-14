// Grass tufts: a fan of pixel blades per grass style, 5-frame wind strips.
#include "game/art/pix_art.h"
#include "game/world/grass_styles.h"
#include <algorithm>
#include <cmath>

namespace ew::pix {

Strip tuft(World w, int style, const Palette& p, uint64_t seed) {
  // A fan of pixel blades from one root: 3 tone bands (dark base, mid, light tip), the tip leaning
  // with the wind frame, an occasional flower. Sizes follow the style (scale-capped like the field).
  const GrassStyle gs = grassStyle(w, style);
  Col base, tip;
  if (gs.custom) { base = gs.base; tip = gs.tip; }
  else {
    Col g = mix(p.grass[1], gs.tint, gs.tintAmt);
    base = scale(g, 0.82f); tip = mix(mix(g, { 1, 0.97f, 0.86f, 1 }, 0.08f), p.grassHi, gs.tipLight * 0.55f);   // tips only a step lighter than the blade
  }
  Ramp rb = ramp(base, 0.7f), rt = ramp(tip, 0.6f);
  auto capH = [](float h) { return h > 10 ? 10 + (h - 10) * 0.45f : h; };   // same cap as the blade field
  // Twice the resolution of the other pixel art (TUFT_Q texels per standard texel): finer blades,
  // tapering from two texels at the root to one at the tip; same size on the ground.
  const float Q = TUFT_Q;
  const int TW = (int)(TUFT_W * Q), TH = (int)(TUFT_H * Q);
  Strip s = make(seed, WIND_FRAMES, [&](Frame& f, Rng& r, int fi, int n) {
    float lean = leanOf(fi, n);
    const float cx = TW / 2.0f, foot = TH - 1.0f;
    int nb = std::max(4, (int)std::lround((gs.perClump[0] + gs.perClump[1]) * 0.5f * 1.1f));
    for (int b = 0; b < nb; b++) {
      float x0 = cx + r.range(-gs.spread, gs.spread) * 0.9f * Q;
      float h = std::min(foot - 1.0f, capH(r.range(gs.hMin, gs.hMax)) / TEXEL * Q * r.range(0.75f, 1.05f));
      float rest = ((x0 - cx) * 0.45f + (gs.bias * 0.25f + r.range(-1.0f, 1.0f)) * Q);   // fan outward
      bool flower = r.chance(gs.flower * 0.8f);
      Col fc = p.flowers[r.rangei(0, 3)];
      bool back = b < nb / 2;
      for (int j = 0; j <= (int)h; j++) {
        float t = j / std::max(1.0f, h);
        float x = x0 + (rest + lean * 2.4f * Q) * t * t, y = foot - j;
        int band = t < 0.35f ? 1 : t < 0.7f ? 2 : 3;
        Color c = band == 1 ? rb.c[back ? 2 : 3] : band == 2 ? mixC(rb.c[3], rt.c[1], 0.5f) : rt.c[back ? 2 : 3];
        f.put((int)std::floor(x), (int)std::floor(y), c, { 0, 0.62f, 0.78f }, 0.2f);
        if (t < 0.3f && gs.wMax > 3.5f) f.put((int)std::floor(x) + 1, (int)std::floor(y), rb.c[back ? 2 : 3], { 0, 0.62f, 0.78f }, 0.2f);   // broad base
      }
      if (flower) {
        int fx = (int)std::floor(x0 + rest + lean * 2.4f * Q), fy = (int)std::floor(foot - h);
        f.put(fx, fy, rgba(fc)); f.put(fx + 1, fy, rgba(fc)); f.put(fx, fy - 1, rgba(mix(fc, { 1, 1, 1, 1 }, 0.15f)));
      }
      if (gs.custom && gs.tipLight > 0.45f) f.glowPx((int)std::floor(x0 + rest + lean * 2.4f * Q), (int)std::floor(foot - h), rgba(tip, 0.6f));   // glowing tips (dark world)
    }
  }, { TW / 2.0f, TH - 1.0f }, TW, TH);
  return s;
}

} // namespace ew::pix
