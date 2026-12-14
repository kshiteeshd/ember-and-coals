#include "engine/render/canvas.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace ew {

Canvas::Canvas(int w, int h) : w(w), h(h), col(w * h, Col{ 0, 0, 0, 0 }), hgt(w * h, 0.0f), nrm(w * h, Vector3{ 0, 0, 1 }) {}

// One pixel of paint with coverage `a`. domeT (0..1) = how close to the dab centre (for domes).
void Canvas::plot(int x, int y, float a, const Brush& b, float domeT) {
  if (a <= 0.0005f) return;
  int i = y * w + x;
  Col& d = col[i];
  float sa = a * b.color.a;
  // "over" compositing, straight alpha
  float oa = sa + d.a * (1 - sa);
  if (oa > 1e-5f) {
    d.r = (b.color.r * sa + d.r * d.a * (1 - sa)) / oa;
    d.g = (b.color.g * sa + d.g * d.a * (1 - sa)) / oa;
    d.b = (b.color.b * sa + d.b * d.a * (1 - sa)) / oa;
  }
  d.a = oa;
  switch (b.hmode) {
    case HeightMode::Keep: break;
    case HeightMode::Flat: hgt[i] = lerpf(hgt[i], b.height, a); break;
    case HeightMode::Dome: {
      float target = b.heightBase + b.height * std::sqrt(std::max(0.0f, 1 - (1 - domeT) * (1 - domeT)));
      hgt[i] = lerpf(hgt[i], std::max(hgt[i] * 0.3f + target * 0.7f, target), a);
      break;
    }
    case HeightMode::Add: hgt[i] += b.height * a * domeT; break;
  }
  if (b.setNormal) {
    Vector3& n = nrm[i];
    n = Vector3Normalize(Vector3Lerp(n, b.normal, a));
  }
}

void Canvas::dab(float cx, float cy, float rx, float ry, const Brush& b, float angle) {
  float rmax = std::max(rx, ry) + 1;
  int x0 = std::max(0, (int)(cx - rmax)), x1 = std::min(w - 1, (int)(cx + rmax + 1));
  int y0 = std::max(0, (int)(cy - rmax)), y1 = std::min(h - 1, (int)(cy + rmax + 1));
  float ca = std::cos(angle), sa = std::sin(angle);
  float edge0 = b.hardness * 0.98f;
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
      float u = (dx * ca + dy * sa) / rx, v = (-dx * sa + dy * ca) / ry;
      float d = std::sqrt(u * u + v * v);
      if (d >= 1) continue;
      float a = 1 - smooth(edge0, 1, d);
      plot(x, y, a, b, 1 - d);
    }
}

static float distToSeg(Vector2 p, Vector2 a, Vector2 b) {
  Vector2 ab = Vector2Subtract(b, a), ap = Vector2Subtract(p, a);
  float t = clamp01(Vector2DotProduct(ap, ab) / std::max(1e-6f, Vector2DotProduct(ab, ab)));
  return Vector2Distance(p, Vector2Add(a, Vector2Scale(ab, t)));
}

void Canvas::poly(const std::vector<Vector2>& pts, const Brush& b, float feather) {
  if (pts.size() < 3) return;
  float minx = 1e9, miny = 1e9, maxx = -1e9, maxy = -1e9;
  for (auto& p : pts) { minx = std::min(minx, p.x); maxx = std::max(maxx, p.x); miny = std::min(miny, p.y); maxy = std::max(maxy, p.y); }
  // Interior depth used for Dome ridges: distance to the edge normalised by the polygon's half-width.
  float halfSpan = std::max(1.0f, std::min(maxx - minx, maxy - miny) * 0.5f);
  int x0 = std::max(0, (int)(minx - feather)), x1 = std::min(w - 1, (int)(maxx + feather + 1));
  int y0 = std::max(0, (int)(miny - feather)), y1 = std::min(h - 1, (int)(maxy + feather + 1));
  size_t n = pts.size();
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      Vector2 p = { x + 0.5f, y + 0.5f };
      bool inside = false;
      for (size_t i = 0, j = n - 1; i < n; j = i++) {
        if (((pts[i].y > p.y) != (pts[j].y > p.y)) && (p.x < (pts[j].x - pts[i].x) * (p.y - pts[i].y) / (pts[j].y - pts[i].y) + pts[i].x)) inside = !inside;
      }
      float d = 1e9f;
      for (size_t i = 0, j = n - 1; i < n; j = i++) d = std::min(d, distToSeg(p, pts[j], pts[i]));
      float sd = inside ? -d : d;                // signed distance, negative inside
      float a = 1 - smooth(-feather * 0.5f, feather * 0.5f, sd);
      if (a <= 0) continue;
      plot(x, y, a, b, clamp01(-sd / halfSpan));
    }
}

void Canvas::stroke(const std::vector<Vector2>& pts, float r0, float r1, const Brush& b, float spacing) {
  if (pts.size() < 2) return;
  float total = 0;
  for (size_t i = 1; i < pts.size(); i++) total += Vector2Distance(pts[i - 1], pts[i]);
  float s = 0;
  for (size_t i = 1; i < pts.size(); i++) {
    Vector2 a = pts[i - 1], c = pts[i];
    float len = Vector2Distance(a, c);
    for (float t = 0; t < len; ) {
      float u = total > 0 ? (s + t) / total : 0, r = lerpf(r0, r1, u);
      Vector2 p = Vector2Lerp(a, c, len > 0 ? t / len : 0);
      dab(p.x, p.y, r, b);
      t += std::max(0.5f, r * spacing);
    }
    s += len;
  }
}

void Canvas::rect(float x, float y, float rw, float rh, const Brush& b, float feather) {
  poly({ { x, y }, { x + rw, y }, { x + rw, y + rh }, { x, y + rh } }, b, feather);
}

void Canvas::tint(float cx, float cy, float rx, float ry, Col mul, float strength, float hardness) {
  int x0 = std::max(0, (int)(cx - rx)), x1 = std::min(w - 1, (int)(cx + rx + 1));
  int y0 = std::max(0, (int)(cy - ry)), y1 = std::min(h - 1, (int)(cy + ry + 1));
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      float u = (x + 0.5f - cx) / rx, v = (y + 0.5f - cy) / ry, d = std::sqrt(u * u + v * v);
      if (d >= 1) continue;
      float k = strength * (1 - smooth(hardness, 1, d));
      Col& c = col[y * w + x];
      c.r *= lerpf(1, mul.r, k); c.g *= lerpf(1, mul.g, k); c.b *= lerpf(1, mul.b, k);
    }
}

void Canvas::erase(float cx, float cy, float r, float strength, float hardness) {
  int x0 = std::max(0, (int)(cx - r)), x1 = std::min(w - 1, (int)(cx + r + 1));
  int y0 = std::max(0, (int)(cy - r)), y1 = std::min(h - 1, (int)(cy + r + 1));
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      float d = std::hypot(x + 0.5f - cx, y + 0.5f - cy) / r;
      if (d >= 1) continue;
      col[y * w + x].a *= 1 - strength * (1 - smooth(hardness, 1, d));
    }
}

Image Canvas::albedoImage() const {
  Image img = GenImageColor(w, h, BLANK);
  Color* px = (Color*)img.data;
  for (int i = 0; i < w * h; i++) px[i] = toColor(col[i]);
  return img;
}

Image Canvas::normalImage(float bump) const {
  Image img = GenImageColor(w, h, BLANK);
  Color* px = (Color*)img.data;
  auto H = [&](int x, int y) { x = std::clamp(x, 0, w - 1); y = std::clamp(y, 0, h - 1); return hgt[y * w + x]; };
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      int i = y * w + x;
      float hx = (H(x + 1, y) - H(x - 1, y)) * 0.5f, hy = (H(x, y + 1) - H(x, y - 1)) * 0.5f;
      // Image rows grow downward; normal y is up, so a height increase downward tilts the normal up.
      Vector3 n = Vector3Normalize(Vector3Add(nrm[i], { -hx * bump * 0.5f, hy * bump * 0.5f, 0 }));
      if (n.z < 0.05f) { n.z = 0.05f; n = Vector3Normalize(n); }
      px[i] = { (uint8_t)std::lround((n.x * 0.5f + 0.5f) * 255), (uint8_t)std::lround((n.y * 0.5f + 0.5f) * 255),
                (uint8_t)std::clamp((int)std::lround(hgt[i]), 0, 255), (uint8_t)std::lround(clamp01(col[i].a) * 255) };
    }
  return img;
}

} // namespace ew
