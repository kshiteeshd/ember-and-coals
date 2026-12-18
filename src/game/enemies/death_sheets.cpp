#include "game/enemies/death_sheets.h"
#include "engine/render/atlas.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace ew {

namespace {
struct Img { int w = 0, h = 0; float px = 0, py = 0; std::vector<Color> a, n, g; bool glow = false; };

// the packed normal (r, g = n.xy with y up) turned with the texels by `th` (clockwise on screen)
Color turn(Color n, float th) {
  if (th == 0) return n;
  const float x = n.r / 127.5f - 1, y = n.g / 127.5f - 1, c = std::cos(th), s = std::sin(th);
  const float X = x * c + y * s, Y = -x * s + y * c;
  return { (unsigned char)std::clamp(std::lround((X + 1) * 127.5f), 0L, 255L), (unsigned char)std::clamp(std::lround((Y + 1) * 127.5f), 0L, 255L), n.b, n.a };
}
Vector2 rot(Vector2 v, float th) { const float c = std::cos(th), s = std::sin(th); return { v.x * c - v.y * s, v.x * s + v.y * c }; }
}

int bakeDeathSheet(Atlas& at, int first, int fpd, DeathSheet style) {
  std::vector<Img> out;
  float texel = 1;
  for (int d = 0; d < 16; d++) {
    const int src = first + d * fpd;
    const Sprite sp = at[src];   // a copy: adding sprites below may move the list
    texel = sp.texel;
    const int w = (int)sp.src.width, h = (int)sp.src.height;
    const float px = sp.pivot.x, py = sp.pivot.y;
    std::vector<Color> A(w * h), N(w * h), G(w * h, Color{ 0, 0, 0, 0 });
    int top = h, minx = w, maxx = -1;
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++) {
        A[y * w + x] = at.albedoAt(src, x, y); N[y * w + x] = at.normalAt(src, x, y);
        if (sp.glow >= 0) G[y * w + x] = at.albedoAt(sp.glow, x, y);
        if (A[y * w + x].a) { top = std::min(top, y); minx = std::min(minx, x); maxx = std::max(maxx, x); }
      }
    const float bodyH = std::max(4.0f, py - top), halfW = std::max(2.0f, (maxx - minx) * 0.5f);
    const float sig = d < 8 ? 1.0f : -1.0f;   // which way it goes down: half the facings to each side
    const int R = (int)std::ceil(std::hypot(std::max(px, w - px), std::max(py, (float)h - py))) + 3;
    const int CW = 2 * R + 1, CH = R + 10;
    const float cx = (float)R, cy = (float)R;   // the foot in the canvas
    // the source texel under rel (from the foot); false where clear
    auto at0 = [&](Vector2 rel, int& i) { const int x = (int)std::floor(px + rel.x), y = (int)std::floor(py + rel.y); if (x < 0 || y < 0 || x >= w || y >= h) return false; i = y * w + x; return A[i].a > 0; };
    const float hc = bodyH * 0.5f, m = sig * 0.35f;
    auto lineY = [&](float x) { return -hc + m * x; };   // the cut, rel y (down) at rel x
    const Vector2 dv = { sig / std::sqrt(1 + m * m), sig * m / std::sqrt(1 + m * m) };   // down the cut's slope
    for (int f = 0; f < DEATH_FRAMES; f++) {
      const float u = f / (float)(DEATH_FRAMES - 1);
      Img im; im.w = CW; im.h = CH; im.px = cx; im.py = cy;
      im.a.assign(CW * CH, { 0, 0, 0, 0 }); im.n.assign(CW * CH, { 128, 128, 0, 0 }); im.g.assign(CW * CH, { 0, 0, 0, 0 });
      for (int y = 0; y < CH; y++)
        for (int x = 0; x < CW; x++) {
          const Vector2 q = { x + 0.5f - cx, y + 0.5f - cy };
          int i = -1; float th = 0; bool seam = false;
          if (style == DS_FALL) {
            const float b = std::min(1.0f, u / 0.3f), kx = 1 + 0.08f * b, ky = (1 - 0.14f * b) * (f == DEATH_FRAMES - 1 ? 0.92f : 1.0f);
            const float ft = std::clamp((u - 0.15f) / 0.85f, 0.0f, 1.0f);
            th = sig * 1.5f * ft * ft;   // the topple speeds up as it goes
            const Vector2 e = { sig * halfW * 0.7f, 0 };   // it tips over the edge of its foot
            const Vector2 r = rot({ q.x - e.x, q.y - e.y }, -th);
            if (!at0({ (r.x + e.x) / kx, (r.y + e.y) / ky }, i)) continue;
          } else {
            // the top first (it is in front): slides down the cut, then turns over and drops
            const float s = std::min(1.0f, u / 0.3f), dq = std::clamp((u - 0.2f) / 0.8f, 0.0f, 1.0f), dropK = dq * dq;
            const float ph = sig * 1.75f * dropK;
            const Vector2 C = { 0, -hc }, off = { dv.x * halfW * 0.5f * s, dv.y * halfW * 0.5f * s + hc * 0.9f * dropK };
            const Vector2 r = rot({ q.x - C.x - off.x, q.y - C.y - off.y }, -ph), rel = { r.x + C.x, r.y + C.y };
            if (rel.y < lineY(rel.x) && at0(rel, i)) { th = ph; seam = lineY(rel.x) - rel.y < 1.2f; }
            else {   // the stump, slumping late
              const float k = std::clamp((u - 0.45f) / 0.55f, 0.0f, 1.0f), kx = 1 + 0.06f * k, ky = 1 - 0.18f * k;
              const Vector2 rb = { q.x / kx, q.y / ky };
              if (rb.y < lineY(rb.x) || !at0(rb, i)) continue;
              seam = rb.y - lineY(rb.x) < 1.2f;
            }
          }
          Color c = A[i];
          if (seam) c = { (unsigned char)(c.r * 0.45f), (unsigned char)(c.g * 0.4f), (unsigned char)(c.b * 0.4f), c.a };   // the cut face, in shadow
          const int o = y * CW + x;
          im.a[o] = c; im.n[o] = turn(N[i], th); im.g[o] = G[i];
          if (G[i].a) im.glow = true;
        }
      out.push_back(std::move(im));
    }
  }
  // trimmed and packed like a sheet: every lit frame first (so facing d, frame f is first + d*F + f), then the glows
  std::vector<int> ids; std::vector<Rectangle> box;
  for (const Img& im : out) {
    int x0 = im.w, y0 = im.h, x1 = -1, y1 = -1;
    for (int y = 0; y < im.h; y++) for (int x = 0; x < im.w; x++) if (im.a[y * im.w + x].a) { x0 = std::min(x0, x); y0 = std::min(y0, y); x1 = std::max(x1, x); y1 = std::max(y1, y); }
    if (x1 < 0) { x0 = y0 = 0; x1 = y1 = 0; }
    const int bw = x1 - x0 + 1, bh = y1 - y0 + 1;
    Image a = GenImageColor(bw, bh, { 0, 0, 0, 0 }), n = GenImageColor(bw, bh, { 128, 128, 0, 0 });
    for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) { ((Color*)a.data)[y * bw + x] = im.a[(y0 + y) * im.w + x0 + x]; ((Color*)n.data)[y * bw + x] = im.n[(y0 + y) * im.w + x0 + x]; }
    ids.push_back(at.addImages(a, &n, { im.px - x0, im.py - y0 }, SPR_LIT, texel));
    box.push_back({ (float)x0, (float)y0, (float)bw, (float)bh });
    UnloadImage(a); UnloadImage(n);
  }
  for (size_t k = 0; k < out.size(); k++) {
    const Img& im = out[k];
    if (!im.glow) continue;
    const int x0 = (int)box[k].x, y0 = (int)box[k].y, bw = (int)box[k].width, bh = (int)box[k].height;
    Image g = GenImageColor(bw, bh, { 0, 0, 0, 0 });
    for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) ((Color*)g.data)[y * bw + x] = im.g[(y0 + y) * im.w + x0 + x];
    at.linkGlow(ids[k], at.addImages(g, nullptr, { im.px - x0, im.py - y0 }, SPR_EMISSIVE, texel));
    UnloadImage(g);
  }
  return ids.empty() ? 0 : ids[0];
}

} // namespace ew
