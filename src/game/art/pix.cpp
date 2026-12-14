#include "game/art/pix.h"
#include "game/art/pix3d.h"
#include <algorithm>
#include <cmath>

namespace ew::pix {

static const Vector3 LIGHT = Vector3Normalize({ -0.6f, 0.62f, 0.5f });   // upper left, normal space (y up)
static const Vector3 FLAT = Vector3Normalize({ 0.0f, 0.35f, 0.94f });

Color rgba(Col c, float a) {   // Col is linear; textures are sRGB
  return { toSrgb8(std::max(0.0f, c.r)), toSrgb8(std::max(0.0f, c.g)), toSrgb8(std::max(0.0f, c.b)), (unsigned char)std::lround(clamp01(a * c.a) * 255) };
}
Color mulC(Color c, float k) {
  auto B = [&](unsigned char v) { return (unsigned char)std::clamp((int)std::lround(v * k), 0, 255); };
  return { B(c.r), B(c.g), B(c.b), c.a };
}
Color mixC(Color a, Color b, float t) {
  auto L = [&](unsigned char x, unsigned char y) { return (unsigned char)std::clamp((int)std::lround(x + (y - x) * t), 0, 255); };
  return { L(a.r, b.r), L(a.g, b.g), L(a.b, b.b), L(a.a, b.a) };
}

Ramp ramp(Col b, float k) {
  const Col cool = { 0.22f, 0.16f, 0.42f, 1 }, warm = { 1.0f, 0.93f, 0.72f, 1 };
  auto mul = [](Col c, float f) { return Col{ c.r * f, c.g * f, c.b * f, 1 }; };
  Ramp r;
  // (linear light: multipliers are strong so the sRGB steps read clearly)
  // Gentle, even steps (serene look): shadows stay coloured, highlights stay soft. High detail is
  // gentler still (bigger surfaces show their bands).
  if (pix3::detail > 1) k *= 0.8f;
  r.c[0] = rgba(mix(mul(b, 1 - 0.5f * k), cool, 0.14f * k));
  r.c[1] = rgba(mix(mul(b, 1 - 0.32f * k), cool, 0.08f * k));
  r.c[2] = rgba(mul(b, 1 - 0.14f * k));
  r.c[3] = rgba(mix(mul(b, 1 + 0.06f * k), warm, 0.06f * k));
  r.c[4] = rgba(mix(mul(b, 1 + 0.22f * k), warm, 0.16f * k));
  return r;
}

float bayer(int x, int y) {
  static const int m[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
  return m[(y & 3) * 4 + (x & 3)] / 16.0f - 0.47f;
}

float hashf(int x, int y, uint32_t salt) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + salt * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return ((h ^ (h >> 16)) & 0xffff) / 65535.0f;
}

Frame::Frame(int w_, int h_) : w(w_), h(h_), col(w_ * h_, BLANK), glow(w_ * h_, BLANK), nrm(w_ * h_, FLAT), bump(w_ * h_, 0) {}

void Frame::put(int x, int y, Color c, Vector3 n, float b) {
  if (!in(x, y)) return;
  int i = idx(x, y);
  col[i] = c; nrm[i] = n; bump[i] = b;
}

void Frame::glowPx(int x, int y, Color c) {
  if (!in(x, y)) return;
  glow[idx(x, y)] = c;
}

int Frame::shadeAt(Vector3 n, int x, int y, float bias) {
  float l = Vector3DotProduct(n, LIGHT) * 0.5f + 0.5f;     // 0..1
  int i = (int)std::floor(l * 4.6f - 0.35f + bayer(x, y) * 0.28f + bias);
  return std::clamp(i, 0, 4);
}

void Frame::fillEllipse(float cx, float cy, float rx, float ry, const std::function<void(int, int, float, float)>& f) {
  int x0 = (int)std::floor(cx - rx - 1), x1 = (int)std::ceil(cx + rx + 1);
  int y0 = (int)std::floor(cy - ry - 1), y1 = (int)std::ceil(cy + ry + 1);
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      float u = (x + 0.5f - cx) / rx, v = (y + 0.5f - cy) / ry;
      if (u * u + v * v <= 1.0f) f(x, y, u, v);
    }
}

void Frame::fillPoly(const std::vector<Vector2>& p, const std::function<void(int, int)>& f) {
  if (p.size() < 3) return;
  float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
  for (auto& q : p) { minX = std::min(minX, q.x); maxX = std::max(maxX, q.x); minY = std::min(minY, q.y); maxY = std::max(maxY, q.y); }
  for (int y = (int)std::floor(minY); y <= (int)std::ceil(maxY); y++)
    for (int x = (int)std::floor(minX); x <= (int)std::ceil(maxX); x++) {
      float px = x + 0.5f, py = y + 0.5f;
      bool inside = false;
      for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++)
        if ((p[i].y > py) != (p[j].y > py) && px < (p[j].x - p[i].x) * (py - p[i].y) / (p[j].y - p[i].y) + p[i].x) inside = !inside;
      if (inside) f(x, y);
    }
}

void Frame::ball(float cx, float cy, float rx, float ry, const Ramp& r, float bias, float speck, uint32_t seed) {
  const int ox = (int)std::floor(cx), oy = (int)std::floor(cy);
  fillEllipse(cx, cy, rx, ry, [&](int x, int y, float u, float v) {
    float z = std::sqrt(std::max(0.0f, 1 - u * u - v * v));
    Vector3 n = Vector3Normalize({ u, -v, z + 0.15f });
    int s = shadeAt(n, x, y, bias);
    // Rim on the shadow side: a darker band that separates overlapping clusters.
    if (u * u + v * v > 0.72f && (u + v) > 0.3f) s = std::max(0, s - 1);
    if (speck > 0) {
      float hv = hashf(x - ox, y - oy, seed);
      if (hv < speck) s = std::clamp(s + (hv < speck * 0.5f ? 1 : -1), 0, 4);
    }
    put(x, y, r.c[s], n, z);
  });
}

void Frame::cyl(float x0, float y0, float x1, float y1, float w0, float w1, const Ramp& r, float bias) {
  float len = std::hypot(x1 - x0, y1 - y0);
  int steps = std::max(1, (int)std::ceil(len * 2));
  float dx = (x1 - x0) / len, dy = (y1 - y0) / len;
  float nx = -dy, ny = dx;   // across
  if (nx > 0) { nx = -nx; ny = -ny; }   // across always points left
  for (int i = 0; i <= steps; i++) {
    float t = (float)i / steps;
    float cx = x0 + (x1 - x0) * t, cy = y0 + (y1 - y0) * t, hw = (w0 + (w1 - w0) * t) * 0.5f;
    for (float a = -hw; a <= hw + 0.01f; a += 0.5f) {
      int x = (int)std::floor(cx + nx * a), y = (int)std::floor(cy + ny * a);
      float u = hw > 0.01f ? a / hw : 0;                     // +1 = left (lit) side
      Vector3 n = Vector3Normalize({ -u, 0.15f, std::sqrt(std::max(0.05f, 1 - u * u)) });
      put(x, y, r.c[shadeAt(n, x, y, bias)], n, 0.5f);
    }
  }
}

void Frame::rock(float cx, float cy, float rx, float ry, const Ramp& r, Rng& rng, int facets, float jag, float bias) {
  // Irregular outline: radius varies around the ellipse.
  float k[16];
  for (float& v : k) v = 1 - rng.range(0, jag);
  struct F { Vector2 c; Vector3 n; };
  std::vector<F> fs;
  for (int i = 0; i < facets; i++) {
    float a = rng.range(0, TAU), d = std::sqrt(rng.f()) * 0.85f;
    float u = std::cos(a) * d, v = std::sin(a) * d;
    Vector3 n = Vector3Normalize({ u * 1.2f + rng.range(-0.3f, 0.3f), -v * 1.1f + 0.35f + rng.range(-0.2f, 0.2f), 0.8f });
    fs.push_back({ { cx + u * rx, cy + v * ry }, n });
  }
  fs.push_back({ { cx - rx * 0.15f, cy - ry * 0.62f }, Vector3Normalize({ -0.2f, 0.95f, 0.3f }) });   // flat top plane (seen from above)
  fs.push_back({ { cx - rx * 0.55f, cy - ry * 0.3f }, Vector3Normalize({ -0.5f, 0.7f, 0.5f }) });
  fillEllipse(cx, cy, rx, ry, [&](int x, int y, float u, float v) {
    float a = std::atan2(v, u); if (a < 0) a += TAU;
    float fi = a / TAU * 16; int i0 = (int)fi % 16, i1 = (i0 + 1) % 16; float t = fi - std::floor(fi);
    float lim = k[i0] + (k[i1] - k[i0]) * t;
    if (u * u + v * v > lim * lim) return;
    float best = 1e9f, second = 1e9f; int bi = 0;
    for (int i = 0; i < (int)fs.size(); i++) {
      float d = std::hypot((x + 0.5f - fs[i].c.x) / rx, (y + 0.5f - fs[i].c.y) / ry);
      if (d < best) { second = best; best = d; bi = i; } else if (d < second) second = d;
    }
    int s = shadeAt(fs[bi].n, x, y, bias);
    if (second - best < 0.035f) s = std::max(0, s - 1);     // facet seams
    put(x, y, r.c[s], fs[bi].n, 0.6f);
  });
}

void Frame::prism(float cx, float footY, float wx, float wy, float h, const Ramp& r, float taper, float tip) {
  const Vector3 NL = { -0.62f, 0.12f, 0.78f }, NR = { 0.66f, -0.02f, 0.75f }, NT = { -0.15f, 0.92f, 0.38f };
  float tx = wx * taper, ty = wy * taper, top = footY - h;
  Vector2 bl = { cx - wx, footY - wy }, bf = { cx, footY }, br = { cx + wx, footY - wy };
  Vector2 tl = { cx - tx, top - ty }, tf = { cx, top }, tr = { cx + tx, top - ty }, tb = { cx, top - 2 * ty };
  flat({ bl, bf, tf, tl }, r, NL);
  flat({ bf, br, tr, tf }, r, NR);
  if (tip > 0) {
    Vector2 apex = { cx, top - ty - tip };
    flat({ tl, tf, apex }, r, { -0.55f, 0.55f, 0.62f });
    flat({ tf, tr, apex }, r, { 0.6f, 0.4f, 0.7f });
  } else if (tx > 0.5f) {
    flat({ tl, tf, tr, tb }, r, NT);
  }
  // crisp edge highlight on the front corner, shadow seam under the top
  line(tf.x, tf.y + 1, bf.x, bf.y - 1, r.c[std::min(4, 2 + 1)]);
}

void Frame::column(float cx, float footY, float rx, float h, const Ramp& r, float capK, bool cap) {
  float ry = rx * capK, top = footY - h;
  for (int x = (int)std::floor(cx - rx); x <= (int)std::ceil(cx + rx); x++) {
    float u = (x + 0.5f - cx) / rx;
    if (std::abs(u) > 1) continue;
    float e = ry * std::sqrt(1 - u * u);
    Vector3 n = Vector3Normalize({ u, 0.05f, std::sqrt(std::max(0.05f, 1 - u * u)) });
    for (int y = (int)std::floor(top); y <= (int)std::floor(footY + e - ry); y++) put(x, y, r.c[shadeAt(n, x, y)], n, 0.5f);
  }
  if (!cap) return;
  fillEllipse(cx, top, rx, ry, [&](int x, int y, float u, float v) {
    Vector3 n = Vector3Normalize({ u * 0.3f, 0.9f, 0.4f });
    int s = std::clamp(shadeAt(n, x, y) + (u * u + v * v > 0.7f ? -1 : 0), 0, 4);   // rim
    put(x, y, r.c[s], n, 0.4f);
  });
}

void Frame::cap(float cx, float rimY, float rx, float domeH, const Ramp& r, float lipK, Color lipGlow) {
  const float ry = rx * lipK;
  for (int x = (int)std::floor(cx - rx); x <= (int)std::ceil(cx + rx); x++) {
    float u = (x + 0.5f - cx) / rx;
    if (std::abs(u) > 1) continue;
    float s1 = std::sqrt(1 - u * u);
    int yTop = (int)std::floor(rimY - domeH * s1 - ry * 0.35f * s1);      // dome crown (back rim hidden under it)
    int yLip = (int)std::floor(rimY + ry * s1 * 0.45f);                   // where the dome meets the front lip
    int yBot = (int)std::floor(rimY + ry * s1);                           // front rim edge (curves toward the viewer)
    for (int y = yTop; y <= yBot; y++) {
      if (y > yLip) {   // the lip: cap thickness seen from the front, dark, lighter on the sunlit left
        int s = (y == yBot) ? 0 : (u < -0.3f ? 2 : 1);
        put(x, y, r.c[s], { u, -0.4f, 0.8f }, 0.4f);
        if (lipGlow.a) glowPx(x, y, lipGlow);
        continue;
      }
      float v = (rimY - y) / std::max(1.0f, domeH + ry * 0.35f);          // 0 at the rim .. 1 at the crown
      Vector3 n = Vector3Normalize({ u * 0.9f, 0.25f + v * 0.9f, std::sqrt(std::max(0.05f, 1 - u * u)) * (1 - v * 0.5f) + 0.2f });
      put(x, y, r.c[shadeAt(n, x, y, 0.3f)], n, 0.8f);
    }
  }
}

void Frame::flat(const std::vector<Vector2>& pts, const Ramp& r, Vector3 n, float bias) {
  // A flat face is one solid tone (no dither: a face sitting on a band edge would checkerboard).
  n = Vector3Normalize(n);
  float l = Vector3DotProduct(n, LIGHT) * 0.5f + 0.5f;
  int s = std::clamp((int)std::floor(l * 4.6f - 0.35f + bias + 0.5f), 0, 4);
  fillPoly(pts, [&](int x, int y) { put(x, y, r.c[s], n, 0.4f); });
}

void Frame::line(float x0, float y0, float x1, float y1, Color c, int thick, bool glowing) {
  int steps = std::max(1, (int)std::ceil(std::max(std::abs(x1 - x0), std::abs(y1 - y0))));
  for (int i = 0; i <= steps; i++) {
    float t = (float)i / steps;
    int x = (int)std::floor(x0 + (x1 - x0) * t), y = (int)std::floor(y0 + (y1 - y0) * t);
    for (int a = 0; a < thick; a++)
      for (int b = 0; b < thick; b++) {
        if (glowing) glowPx(x + a, y + b, c);
        else put(x + a, y + b, c);
      }
  }
}

void Frame::outline(float k) {
  std::vector<Color> out = col;
  const Color ink = { 30, 18, 44, 255 };
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      if (col[idx(x, y)].a) continue;
      // Neighbours: prefer the one below / right (the outline belongs to the shape's shadow side).
      const int nb[4][2] = { { 0, 1 }, { 1, 0 }, { -1, 0 }, { 0, -1 } };
      for (int k2 = 0; k2 < 4; k2++) {
        int nx = x + nb[k2][0], ny = y + nb[k2][1];
        if (!solid(nx, ny)) continue;
        Color c = col[idx(nx, ny)];
        float kk = k2 >= 2 ? k * 0.75f : k;            // upper-left edges a touch lighter
        if (k2 == 3) kk = k * 1.15f;                   // under-side (texel below the shape)... darker
        Color o = mixC(mulC(c, kk), ink, 0.35f);
        o.a = 255;
        out[idx(x, y)] = o;
        nrm[idx(x, y)] = nrm[idx(nx, ny)];
        bump[idx(x, y)] = 0.1f;
        break;
      }
    }
  col.swap(out);
}

void Frame::halo(int radius, float strength) {
  std::vector<Color> src = glow;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      if (src[idx(x, y)].a) continue;
      float best = 1e9f; Color bc{};
      for (int dy = -radius; dy <= radius; dy++)
        for (int dx = -radius; dx <= radius; dx++) {
          if (!in(x + dx, y + dy)) continue;
          Color c = src[idx(x + dx, y + dy)];
          if (!c.a) continue;
          float d = std::hypot((float)dx, (float)dy);
          if (d < best) { best = d; bc = c; }
        }
      if (best > radius) continue;
      float a = (1 - best / (radius + 1)) * strength;
      a = std::floor(a * 3 + 0.5f + bayer(x, y) * 0.8f) / 3;        // 3 dithered levels
      if (a <= 0) continue;
      bc.a = (unsigned char)std::clamp((int)(a * 255), 0, 255);
      glow[idx(x, y)] = bc;
    }
}

Strip make(uint64_t seed, int frames, const Gen& g, Vector2 pivot, int w, int h) {
  Strip s;
  s.pivot = pivot;
  for (int f = 0; f < frames; f++) {
    Frame fr(w, h);
    Rng r(seed);
    g(fr, r, f, frames);
    for (auto& c : fr.glow) if (c.a) { s.hasGlow = true; break; }
    s.frames.push_back(std::move(fr));
  }
  return s;
}

static Image albedoOf(const Frame& f) {
  Image img = GenImageColor(f.w, f.h, BLANK);
  std::copy(f.col.begin(), f.col.end(), (Color*)img.data);
  return img;
}
static Image glowOf(const Frame& f) {
  Image img = GenImageColor(f.w, f.h, BLANK);
  std::copy(f.glow.begin(), f.glow.end(), (Color*)img.data);
  return img;
}
static Image normalOf(const Frame& f) {
  Image img = GenImageColor(f.w, f.h, { 128, 128, 0, 0 });
  Color* px = (Color*)img.data;
  for (int i = 0; i < f.w * f.h; i++) {
    if (!f.col[i].a) continue;
    // Baked shading carries the form; the stored normal is mostly "facing the camera/sky" with
    // a little of the shape, so the sun doesn't shade the sprite twice but lanterns still model it.
    Vector3 n = Vector3Normalize(Vector3Lerp(f.nrm[i], FLAT, 0.65f));
    px[i] = { (uint8_t)std::lround((n.x * 0.5f + 0.5f) * 255), (uint8_t)std::lround((n.y * 0.5f + 0.5f) * 255),
              (uint8_t)std::lround(14 + f.bump[i] * 16), 255 };
  }
  return img;
}

int addStrip(Atlas& at, const Strip& s, uint8_t flags) {
  int first = -1;
  std::vector<int> ids;
  for (auto& f : s.frames) {
    Image a = albedoOf(f), n = normalOf(f);
    int id = at.addImages(a, flags == SPR_LIT ? &n : nullptr, s.pivot, flags, TEXEL);
    UnloadImage(a); UnloadImage(n);
    if (first < 0) first = id;
    ids.push_back(id);
  }
  if (s.hasGlow)
    for (size_t i = 0; i < s.frames.size(); i++) {
      Image g = glowOf(s.frames[i]);
      int gid = at.addImages(g, nullptr, s.pivot, SPR_EMISSIVE, TEXEL);
      UnloadImage(g);
      at.linkGlow(ids[i], gid);
    }
  return first;
}

int addSheet(Atlas& at, const Strip& s, float texel) {
  int n = (int)s.frames.size(), fw = s.frames[0].w, fh = s.frames[0].h;
  Image a = GenImageColor(fw * n, fh, BLANK), nm = GenImageColor(fw * n, fh, { 128, 128, 0, 0 });
  for (int i = 0; i < n; i++) {
    Image fa = albedoOf(s.frames[i]), fn = normalOf(s.frames[i]);
    for (int y = 0; y < fh; y++)
      for (int x = 0; x < fw; x++) {
        ((Color*)a.data)[y * fw * n + i * fw + x] = ((Color*)fa.data)[y * fw + x];
        ((Color*)nm.data)[y * fw * n + i * fw + x] = ((Color*)fn.data)[y * fw + x];
      }
    UnloadImage(fa); UnloadImage(fn);
  }
  int id = at.addImages(a, &nm, s.pivot, SPR_LIT, texel);
  UnloadImage(a); UnloadImage(nm);
  return id;
}

bool writeSheet(const std::vector<Strip>& rows, const std::string& path, int zoom, Color bg) {
  int cols = 0, fw = 1, fh = 1;
  for (auto& r : rows) { cols = std::max(cols, (int)r.frames.size()); for (auto& f : r.frames) { fw = std::max(fw, f.w); fh = std::max(fh, f.h); } }
  if (!cols || rows.empty()) return false;
  const int cw = fw * zoom, chh = fh * zoom, gap = zoom * 2;
  Image img = GenImageColor(cols * (cw + gap) + gap, (int)rows.size() * (chh + gap) + gap, bg);
  Color* px = (Color*)img.data;
  for (size_t ry = 0; ry < rows.size(); ry++)
    for (size_t fx = 0; fx < rows[ry].frames.size(); fx++) {
      const Frame& f = rows[ry].frames[fx];
      int ox = gap + (int)fx * (cw + gap), oy = gap + (int)ry * (chh + gap);
      for (int y = 0; y < f.h * zoom; y++)
        for (int x = 0; x < f.w * zoom; x++) {
          int i = f.idx(x / zoom, y / zoom);
          Color c = f.col[i], g = f.glow[i];
          Color o = px[(oy + y) * img.width + ox + x];
          if (c.a) o = mixC(o, c, c.a / 255.0f);
          if (g.a) { float a = g.a / 255.0f; o = { (unsigned char)std::min(255, o.r + (int)(g.r * a)), (unsigned char)std::min(255, o.g + (int)(g.g * a)), (unsigned char)std::min(255, o.b + (int)(g.b * a)), 255 }; }
          // faint checker inside each cell shows the 64x64 frame
          if (!c.a && !g.a && ((x / zoom / 8 + y / zoom / 8) & 1)) o = mulC(o, 1.06f);
          px[(oy + y) * img.width + ox + x] = o;
        }
    }
  bool ok = ExportImage(img, path.c_str());
  UnloadImage(img);
  return ok;
}

} // namespace ew::pix
