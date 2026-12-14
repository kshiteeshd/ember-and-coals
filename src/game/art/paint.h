#pragma once
// Shared painting vocabulary for the cel look: flat tones, hard edges, three-tone blobs.
#include "engine/core/rng.h"
#include "engine/render/atlas.h"
#include "game/art/palette.h"
#include <vector>

namespace ew::paint {

inline Brush B(Col c, float hard = 0.92f, HeightMode hm = HeightMode::Keep, float h = 0, float base = 0) {
  Brush b; b.color = c; b.hardness = hard; b.hmode = hm; b.height = h; b.heightBase = base; return b;
}
inline Brush BN(Col c, Vector3 n, float hard = 0.92f, HeightMode hm = HeightMode::Keep, float h = 0, float base = 0) {
  Brush b = B(c, hard, hm, h, base); b.setNormal = true; b.normal = n; return b;
}
inline Col jit(Rng& r, Col c, float a) {
  float k = 1 + r.range(-a, a);
  return { c.r * k * (1 + r.range(-a, a) * 0.4f), c.g * k, c.b * k * (1 + r.range(-a, a) * 0.4f), c.a };
}
inline Col withA(Col c, float a) { c.a = a; return c; }
inline Col shade(Col c, float k) { return { c.r * k, c.g * k * 0.97f, c.b * std::min(1.0f, k * 1.12f), c.a }; }   // cool shadows
inline Col lighten(Col c, float k) { return mix(c, { 1.0f, 0.97f, 0.86f, c.a }, k); }                               // warm lights

/** Soft cast shadow on the ground under an object. */
inline void groundShadow(Canvas& c, float x, float y, float rx, float ry, float a = 0.35f) {
  c.dab(x, y, rx, ry, BN({ 0.03f, 0.03f, 0.07f, a }, N::top(), 0.55f, HeightMode::Flat, 0));
}

/**
 * Cel blob: a dome in three flat tones. Shadow (whole shape), mid (shifted toward the sun, upper
 * left), light (small, further toward the sun). Height is a dome so lighting and outlines work.
 */
inline void celBlob(Canvas& c, float x, float y, float rx, float ry, Col mid, float height, float base = 0, float lightAmt = 0.3f, Vector3 n = N::up()) {
  c.dab(x, y, rx, ry, BN(shade(mid, 0.72f), n, 0.94f, HeightMode::Dome, height, base));
  c.dab(x - rx * 0.1f, y - ry * 0.12f, rx * 0.84f, ry * 0.82f, B(mid, 0.95f));
  // Highlight hugs the sunlit upper-left rim (a crescent, not a centred "bubble").
  c.dab(x - rx * 0.34f, y - ry * 0.4f, rx * 0.4f, ry * 0.26f, B(lighten(mid, lightAmt), 0.96f), -0.5f);
}

/** Leafy silhouette: a ring of small hard dabs around a blob edge (breaks the perfect circle). */
inline void leafFringe(Canvas& c, Rng& r, float x, float y, float rx, float ry, Col col, int n, float size) {
  for (int i = 0; i < n; i++) {
    float a = r.range(0, TAU), k = r.range(0.85f, 1.02f);
    c.dab(x + std::cos(a) * rx * k, y + std::sin(a) * ry * k, size * r.range(0.7f, 1.2f), B(col, 0.95f));
  }
}

/** Tapered polygon trunk/stem from base (bx,by) up `h`, widths w0 -> w1, optional bend. */
inline void trunk(Canvas& c, float bx, float by, float h, float w0, float w1, float bend, Col col) {
  c.poly({ { bx - w0, by + 2 }, { bx + w0, by + 2 }, { bx + w1 + bend, by - h }, { bx - w1 + bend, by - h } }, BN(col, N::up(), 0.95f, HeightMode::Dome, w0 * 0.9f, 4), 1.0f);
  c.poly({ { bx + w0 * 0.15f, by + 2 }, { bx + w0, by + 2 }, { bx + w1 + bend, by - h }, { bx + w1 * 0.2f + bend, by - h } }, B(shade(col, 0.7f), 0.95f), 0.8f);
}

} // namespace ew::paint
