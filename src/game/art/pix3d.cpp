#include "game/art/pix3d.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <thread>

namespace ew::pix3 {

int detail = 2;
int snow = 0;
bool snowDark = false;
namespace {

inline Vector3 rotZ(Vector3 v, float c, float s) { return { v.x * c - v.y * s, v.x * s + v.y * c, v.z }; }
inline float dot3(Vector3 a, Vector3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vector3 sub3(Vector3 a, Vector3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline Vector3 add3(Vector3 a, Vector3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline Vector3 mul3(Vector3 a, float k) { return { a.x * k, a.y * k, a.z * k }; }
inline float dot2v(Vector3 a) { return dot3(a, a); }

// ---- ray / primitive intersections (rd normalised). Return t (< 0 = miss) and the normal.
float hitEllipsoid(Vector3 ro, Vector3 rd, const Prim& p, Vector3& n) {
  Vector3 r = p.r;
  Vector3 oc = { (ro.x - p.a.x) / r.x, (ro.y - p.a.y) / r.y, (ro.z - p.a.z) / r.z };
  Vector3 dd = { rd.x / r.x, rd.y / r.y, rd.z / r.z };
  float a = dot3(dd, dd), b = dot3(oc, dd), c = dot3(oc, oc) - 1;
  float h = b * b - a * c;
  if (h < 0) return -1;
  float t = (-b - std::sqrt(h)) / a;
  if (t < 0) return -1;
  Vector3 q = sub3(add3(ro, mul3(rd, t)), p.a);
  n = Vector3Normalize({ q.x / (r.x * r.x), q.y / (r.y * r.y), q.z / (r.z * r.z) });
  return t;
}

// Capped cone between pa (radius ra) and pb (radius rb) (Inigo Quilez).
float hitCone(Vector3 ro, Vector3 rd, const Prim& p, Vector3& n) {
  Vector3 pa = p.a, pb = p.b; float ra = p.r.x, rb = p.r.y;
  Vector3 ba = sub3(pb, pa), oa = sub3(ro, pa), ob = sub3(ro, pb);
  float m0 = dot3(ba, ba), m1 = dot3(oa, ba), m2 = dot3(ob, ba), m3 = dot3(rd, ba);
  if (m0 < 1e-6f) return -1;
  if (m1 < 0) {
    if (dot2v(sub3(mul3(oa, m3), mul3(rd, m1))) < ra * ra * m3 * m3) { n = mul3(ba, -1 / std::sqrt(m0)); float t = -m1 / m3; return t > 0 ? t : -1; }
  } else if (m2 > 0) {
    if (dot2v(sub3(mul3(ob, m3), mul3(rd, m2))) < rb * rb * m3 * m3) { n = mul3(ba, 1 / std::sqrt(m0)); float t = -m2 / m3; return t > 0 ? t : -1; }
  }
  float m4 = dot3(rd, oa), m5 = dot3(oa, oa);
  float rr = ra - rb, hy = m0 + rr * rr;
  float k2 = m0 * m0 - m3 * m3 * hy;
  float k1 = m0 * m0 * m4 - m1 * m3 * hy + m0 * ra * (rr * m3);
  float k0 = m0 * m0 * m5 - m1 * m1 * hy + m0 * ra * (rr * m1 * 2 - m0 * ra);
  float h = k1 * k1 - k2 * k0;
  if (h < 0 || std::abs(k2) < 1e-9f) return -1;
  float t = (-k1 - std::sqrt(h)) / k2;
  float y = m1 + t * m3;
  if (y > 0 && y < m0 && t > 0) {
    n = Vector3Normalize(sub3(mul3(add3(mul3(add3(oa, mul3(rd, t)), m0), mul3(ba, rr * ra)), m0), mul3(ba, hy * y)));
    return t;
  }
  return -1;
}

float hitBox(Vector3 ro, Vector3 rd, const Prim& p, Vector3& n) {
  float c = std::cos(-p.yaw), s = std::sin(-p.yaw);
  Vector3 o = rotZ(sub3(ro, p.a), c, s), d = rotZ(rd, c, s);
  float tN = -1e9f, tF = 1e9f; int axis = 0; float sign = 1;
  const float O[3] = { o.x, o.y, o.z }, D[3] = { d.x, d.y, d.z }, H[3] = { p.r.x, p.r.y, p.r.z };
  for (int i = 0; i < 3; i++) {
    if (std::abs(D[i]) < 1e-8f) { if (std::abs(O[i]) > H[i]) return -1; continue; }
    float t1 = (-H[i] - O[i]) / D[i], t2 = (H[i] - O[i]) / D[i];
    float sg = -1;
    if (t1 > t2) { std::swap(t1, t2); sg = 1; }
    if (t1 > tN) { tN = t1; axis = i; sign = sg; }
    tF = std::min(tF, t2);
    if (tN > tF) return -1;
  }
  if (tN < 0) return -1;
  Vector3 ln = { 0, 0, 0 };
  (axis == 0 ? ln.x : axis == 1 ? ln.y : ln.z) = sign;
  n = rotZ(ln, std::cos(p.yaw), std::sin(p.yaw));
  return tN;
}

float hit(Vector3 ro, Vector3 rd, const Prim& p, Vector3& n) {
  switch (p.kind) {
    case Kind::Ellipsoid: return hitEllipsoid(ro, rd, p, n);
    case Kind::Cone: return hitCone(ro, rd, p, n);
    default: return hitBox(ro, rd, p, n);
  }
}

// Model-space AABB of a primitive.
void bounds(const Prim& p, Vector3& lo, Vector3& hi) {
  if (p.kind == Kind::Ellipsoid) { lo = sub3(p.a, p.r); hi = add3(p.a, p.r); return; }
  if (p.kind == Kind::Cone) {
    float r = std::max(p.r.x, p.r.y);
    lo = { std::min(p.a.x, p.b.x) - r, std::min(p.a.y, p.b.y) - r, std::min(p.a.z, p.b.z) - r };
    hi = { std::max(p.a.x, p.b.x) + r, std::max(p.a.y, p.b.y) + r, std::max(p.a.z, p.b.z) + r };
    return;
  }
  float e = std::sqrt(p.r.x * p.r.x + p.r.y * p.r.y);
  lo = { p.a.x - e, p.a.y - e, p.a.z - p.r.z }; hi = { p.a.x + e, p.a.y + e, p.a.z + p.r.z };
}

// ---- signed distances (the drawn, blended look: creatures)
inline float len3(Vector3 v) { return std::sqrt(dot3(v, v)); }
float sdPrim(const Prim& p, Vector3 q) {
  if (p.kind == Kind::Ellipsoid) {
    Vector3 d = sub3(q, p.a);
    Vector3 a = { d.x / p.r.x, d.y / p.r.y, d.z / p.r.z }, b = { a.x / p.r.x, a.y / p.r.y, a.z / p.r.z };
    float k0 = len3(a), k1 = len3(b);
    return k1 > 1e-6f ? k0 * (k0 - 1) / k1 : -std::min(p.r.x, std::min(p.r.y, p.r.z));
  }
  if (p.kind == Kind::Cone) {
    const Vector3 ba = sub3(p.b, p.a); const float l2 = dot3(ba, ba), ra = p.r.x, rb = p.r.y;
    if (l2 > 1e-6f && std::sqrt(l2) > 0.8f * std::max(ra, rb)) {   // a limb: a cone with round ends (iq's round cone)
      const float rr = ra - rb, a2 = l2 - rr * rr, il2 = 1.0f / l2;
      const Vector3 pa = sub3(q, p.a);
      const float y = dot3(pa, ba), z = y - l2;
      const Vector3 xv = sub3(mul3(pa, l2), mul3(ba, y));
      const float x2 = dot3(xv, xv), y2 = y * y * l2, z2 = z * z * l2, k = (rr > 0 ? 1.0f : rr < 0 ? -1.0f : 0.0f) * rr * rr * x2;
      if ((z > 0 ? 1.0f : -1.0f) * a2 * z2 > k) return std::sqrt(x2 + z2) * il2 - rb;
      if ((y > 0 ? 1.0f : -1.0f) * a2 * y2 < k) return std::sqrt(x2 + y2) * il2 - ra;
      return (std::sqrt(std::max(0.0f, x2 * a2 * il2)) + y * rr) * il2 - ra;
    }
    // a disc or short drum: a capped cone (iq)
    const float baba = std::max(1e-6f, l2), papa = dot3(sub3(q, p.a), sub3(q, p.a)), paba = dot3(sub3(q, p.a), ba) / baba;
    const float x = std::sqrt(std::max(0.0f, papa - paba * paba * baba)), rba = rb - ra;
    const float cax = std::max(0.0f, x - (paba < 0.5f ? ra : rb)), cay = std::abs(paba - 0.5f) - 0.5f;
    const float kk = rba * rba + baba, f = std::clamp((rba * (x - ra) + paba * baba) / kk, 0.0f, 1.0f);
    const float cbx = x - ra - f * rba, cby = paba - f;
    const float sg = (cbx < 0 && cay < 0) ? -1.0f : 1.0f;
    return sg * std::sqrt(std::min(cax * cax + cay * cay * baba, cbx * cbx + cby * cby * baba));
  }
  const float c = std::cos(-p.yaw), sn = std::sin(-p.yaw);
  const Vector3 o = rotZ(sub3(q, p.a), c, sn);
  const float rnd = std::min(p.r.x, std::min(p.r.y, p.r.z)) * 0.35f;
  const Vector3 d = { std::abs(o.x) - p.r.x + rnd, std::abs(o.y) - p.r.y + rnd, std::abs(o.z) - p.r.z + rnd };
  const Vector3 dm = { std::max(d.x, 0.0f), std::max(d.y, 0.0f), std::max(d.z, 0.0f) };
  return len3(dm) + std::min(std::max(d.x, std::max(d.y, d.z)), 0.0f) - rnd;
}
inline float smin(float a, float b, float k) { if (k <= 0) return std::min(a, b); const float h = std::max(k - std::abs(a - b), 0.0f) / k; return std::min(a, b) - h * h * k * 0.25f; }
/** The model as one body: the smooth union, each part blending by at most its own size (eyes and
 *  thin spines stay crisp; glowing parts never melt). Also returns the nearest part. */
struct Field {
  const std::vector<Prim>& P; const Model& m; std::vector<float> k; std::vector<Vector3> lo, hi;
  Field(const std::vector<Prim>& P_, const Model& m_) : P(P_), m(m_) {
    k.resize(P.size()); lo.resize(P.size()); hi.resize(P.size());
    for (size_t i = 0; i < P.size(); i++) {
      const Prim& p = P[i];
      const float sz = p.kind == Kind::Ellipsoid ? std::min(p.r.x, std::min(p.r.y, p.r.z)) : p.kind == Kind::Cone ? std::max(p.r.x, p.r.y) : std::min(p.r.x, std::min(p.r.y, p.r.z));
      k[i] = m.mats[p.mat].emissive ? 0.0f : std::min(m.blend, sz * 0.6f);
      bounds(p, lo[i], hi[i]);
    }
  }
  float operator()(Vector3 q, int* nearest = nullptr) const {
    float d = 1e9f, best = 1e9f;
    for (size_t i = 0; i < P.size(); i++) {
      // far from this part's box: its distance is at least the box distance (cheap skip)
      const float bx = std::max(std::max(lo[i].x - q.x, q.x - hi[i].x), std::max(std::max(lo[i].y - q.y, q.y - hi[i].y), std::max(lo[i].z - q.z, q.z - hi[i].z)));
      if (bx > d + m.blend && bx > best) continue;
      const float di = sdPrim(P[i], q);
      if (di < best) { best = di; if (nearest) *nearest = (int)i; }
      d = smin(d, di, k[i]);
    }
    return d;
  }
};

// Local coordinates for patterns.
Vector3 localOf(const Prim& p, Vector3 q) {
  if (p.kind == Kind::Ellipsoid) return { (q.x - p.a.x) / p.r.x, (q.y - p.a.y) / p.r.y, (q.z - p.a.z) / p.r.z };
  if (p.kind == Kind::Cone) {
    Vector3 ba = sub3(p.b, p.a), qa = sub3(q, p.a);
    float L2 = std::max(1e-6f, dot3(ba, ba)), t = dot3(qa, ba) / L2;
    Vector3 radial = sub3(qa, mul3(ba, t));
    return { t, std::atan2(radial.y, radial.x), std::sqrt(dot3(radial, radial)) };
  }
  float c = std::cos(-p.yaw), s = std::sin(-p.yaw);
  Vector3 o = rotZ(sub3(q, p.a), c, s);
  return { o.x / p.r.x, o.y / p.r.y, o.z / p.r.z };
}

// Facets: snap the normal to one of the primitive's facet directions (seeded, so the facets
// belong to the object and turn with it).
Vector3 facetNormal(const Prim& p, Vector3 n, int facets) {
  if (p.kind == Kind::Cone) {                       // prism-like: quantise the azimuth around the axis
    Vector3 ax = Vector3Normalize(sub3(p.b, p.a));
    float along = dot3(n, ax);
    Vector3 rad = sub3(n, mul3(ax, along));
    float a = std::atan2(rad.y, rad.x), step = TAU / facets;
    a = (std::floor(a / step) + 0.5f) * step + (p.seed % 97) * 0.01f;
    float rl = std::sqrt(std::max(0.0f, 1 - along * along));
    return Vector3Normalize(add3(mul3(ax, along), { std::cos(a) * rl, std::sin(a) * rl, 0 }));
  }
  float best = -2; Vector3 bn = n;
  uint32_t h = p.seed * 2654435761u + 17;
  for (int i = 0; i < facets + 2; i++) {
    h ^= h << 13; h ^= h >> 17; h ^= h << 5;
    float u = (h & 0xffff) / 65535.0f * 2 - 1; h ^= h << 13; h ^= h >> 17; h ^= h << 5;
    float v = (h & 0xffff) / 65535.0f * TAU;
    float z = i == 0 ? 0.95f : u * 0.8f + 0.2f, rl = std::sqrt(std::max(0.0f, 1 - z * z));
    Vector3 f = { std::cos(v) * rl, std::sin(v) * rl, z };
    float d = dot3(f, n);
    if (d > best) { best = d; bn = f; }
  }
  return Vector3Normalize(add3(mul3(bn, 0.8f), mul3(n, 0.2f)));
}

const Vector3 VIEW_D = Vector3Normalize({ 0, 1, -K });            // camera looks north and down
const Vector3 VIEW_U = Vector3Normalize({ 0, K, 1 });             // screen up

struct Buf {
  std::vector<float> t;
  std::vector<int> prim;
  std::vector<Vector3> n, p;
};

void renderFrame(const Model& m, float yaw, float lean, Vector3 sun, Frame& f, Frame& shadow, Vector2 pv, Vector2 spv) {
  const float PIVOT_X = pv.x, PIVOT_Y = pv.y, SHADOW_PX = spv.x, SHADOW_PY = spv.y;
  const float c = std::cos(yaw), s = std::sin(yaw), ci = std::cos(-yaw), si = std::sin(-yaw);
  // Wind: a world-east lean that grows with height, applied in model space.
  std::vector<Prim> P = m.prims;
  if (m.swayAmp > 0 && lean != 0) {
    Vector3 w = rotZ({ 1, 0, 0 }, ci, si);
    auto sway = [&](Vector3 q, float k) { float hf = std::clamp(q.z / m.height, 0.0f, 1.0f); float d = std::round(lean * m.swayAmp * std::pow(hf, 1.4f) * k * 2) * 0.5f; return add3(q, mul3(w, d)); };
    for (auto& p : P) { if (p.wind <= 0) continue; p.a = sway(p.a, p.wind); if (p.kind == Kind::Cone) p.b = sway(p.b, p.wind); }
  }
  const Vector3 rd = rotZ(VIEW_D, ci, si);
  const int W = f.w, H = f.h, N = W * H;
  Buf b; b.t.assign(N, 1e9f); b.prim.assign(N, -1); b.n.resize(N); b.p.resize(N);
  // Screen projection of a model-space point (frame texel coordinates).
  auto proj = [&](Vector3 q) { Vector3 v = rotZ(q, c, s); return Vector2{ PIVOT_X + v.x, PIVOT_Y - v.z - K * v.y }; };
  for (int i = 0; i < (int)P.size(); i++) {
    Vector3 lo, hi; bounds(P[i], lo, hi);
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    for (int k = 0; k < 8; k++) {
      Vector2 q = proj({ (k & 1) ? hi.x : lo.x, (k & 2) ? hi.y : lo.y, (k & 4) ? hi.z : lo.z });
      x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); y0 = std::min(y0, q.y); y1 = std::max(y1, q.y);
    }
    int ix0 = std::max(0, (int)std::floor(x0) - 1), ix1 = std::min(W - 1, (int)std::ceil(x1) + 1);
    int iy0 = std::max(0, (int)std::floor(y0) - 1), iy1 = std::min(H - 1, (int)std::ceil(y1) + 1);
    for (int y = iy0; y <= iy1; y++)
      for (int x = ix0; x <= ix1; x++) {
        float sx = x + 0.5f - PIVOT_X, sy = y + 0.5f - PIVOT_Y;
        Vector3 rov = { sx, -300, -sy + K * 300 };          // view space, far toward the viewer
        Vector3 ro = rotZ(rov, ci, si);
        Vector3 nn;
        float t = hit(ro, rd, P[i], nn);
        int k = y * W + x;
        if (t > 0 && t < b.t[k]) {
          const Vector3 hp = add3(ro, mul3(rd, t));
          if (m.ground && hp.z < 0) continue;   // under the earth: the ray meets the ground first
          b.t[k] = t; b.prim[k] = i; b.n[k] = nn; b.p[k] = hp;
        }
      }
  }
  std::vector<float> aoOf(m.blend > 0 ? N : 0, 1.0f);
  if (m.blend > 0) {   // the drawn look: march the smooth union near what the parts cover
    Field F(P, m);
    const int R = (int)std::ceil(m.blend * 0.6f) + 1;
    std::vector<float> t0(N, 1e9f);
    for (int y = 0; y < H; y++)
      for (int x = 0; x < W; x++) {
        float best = 1e9f;
        for (int dy = -R; dy <= R; dy++) for (int dx = -R; dx <= R; dx++) {
          const int xx = x + dx, yy = y + dy;
          if (xx >= 0 && yy >= 0 && xx < W && yy < H) best = std::min(best, b.t[yy * W + xx]);
        }
        t0[y * W + x] = best;
      }
    for (int k = 0; k < N; k++) {
      if (t0[k] > 1e8f) continue;
      const int x = k % W, y = k / W;
      const float sx = x + 0.5f - PIVOT_X, sy = y + 0.5f - PIVOT_Y;
      const Vector3 ro = rotZ({ sx, -300, -sy + K * 300 }, ci, si);
      const float tEnd = b.prim[k] >= 0 ? b.t[k] + 0.5f : t0[k] + m.blend * 4 + 30;
      float t = t0[k] - m.blend * 2 - 2;
      int nearest = -1; bool got = false;
      for (int it = 0; it < 64 && t < tEnd; it++) {
        const Vector3 q = add3(ro, mul3(rd, t));
        if (m.ground && q.z < 0) break;
        const float d = F(q, &nearest);
        if (d < 0.05f) { got = true; break; }
        t += std::max(d * 0.9f, 0.05f);
      }
      if (!got) { if (b.prim[k] >= 0 && !(m.ground && b.p[k].z < 0)) continue; b.prim[k] = -1; b.t[k] = 1e9f; continue; }
      const Vector3 q = add3(ro, mul3(rd, t));
      const float e = 0.12f;   // the normal: the field's gradient (tetrahedron)
      const float a1 = F({ q.x + e, q.y - e, q.z - e }), a2 = F({ q.x - e, q.y - e, q.z + e }), a3 = F({ q.x - e, q.y + e, q.z - e }), a4 = F({ q.x + e, q.y + e, q.z + e });
      b.n[k] = Vector3Normalize({ a1 - a2 - a3 + a4, -a1 - a2 + a3 + a4, -a1 + a2 - a3 + a4 });
      b.t[k] = t; b.p[k] = q; b.prim[k] = nearest;
      const float hh = m.blend * 0.9f;   // crevices: how open the space is just off the surface
      aoOf[k] = std::clamp(F(add3(q, mul3(b.n[k], hh))) / hh, 0.0f, 1.0f);
    }
  }
  std::vector<int8_t> shadeOf(m.blend > 0 ? N : 0, -1);
  // Shade
  for (int k = 0; k < N; k++) {
    if (b.prim[k] < 0) continue;
    const Prim& pr = P[b.prim[k]];
    const Mat& mt = m.mats[pr.mat];
    Vector3 nm = b.n[k];
    if (mt.facets > 0) nm = facetNormal(pr, nm, mt.facets);
    Vector3 nw = rotZ(nm, c, s);
    int x = k % W, y = k / W;
    float l = dot3(nw, sun) * 0.5f + 0.5f;
    int sh = std::clamp((int)std::floor(l * 4.6f - 0.35f + (m.smooth ? 0.14f : pix::bayer(x, y) * 0.28f) + mt.bias), 0, 4);
    if (m.blend > 0) {   // drawn: three clean tones and a small highlight, darker in the creases
      const float l2 = dot3(nw, sun) + mt.bias * 0.25f;
      sh = l2 < -0.2f ? 1 : l2 < 0.3f ? 2 : l2 < 0.82f ? 3 : 4;
      const float ao = aoOf[k];
      if (ao < 0.55f) sh--;
      if (ao < 0.25f) sh--;
      sh = std::clamp(sh, 0, 4);
    }
    if (mt.speck > 0 && !m.smooth) {
      Vector3 q = b.p[k];
      float hv = pix::hashf((int)std::floor(q.x * 0.9f), (int)std::floor(q.y * 0.9f) * 131 + (int)std::floor(q.z * 0.9f), pr.seed);
      if (hv < mt.speck) sh = std::clamp(sh + (hv < mt.speck * 0.5f ? 1 : -1), 0, 4);
    }
    Color col = mt.ramp.c[sh], glow = mt.glow;
    if (mt.emissive) { col = mt.ramp.c[std::max(3, sh)]; if (!glow.a) glow = mt.ramp.c[4]; }
    if (mt.paint) { Hit h{ b.p[k], nm, localOf(pr, b.p[k]), b.prim[k] }; mt.paint(h, sh, col, glow); }
    if (m.ground && !mt.emissive && b.p[k].z < 1.6f && nm.z < 0.7f) {   // contact: the foot darkens where it meets the earth
      const int d = b.p[k].z < 0.7f ? 2 : 1;
      Color c0 = col; const float kk = d == 2 ? 0.7f : 0.84f;
      col = { (unsigned char)(c0.r * kk), (unsigned char)(c0.g * kk), (unsigned char)(c0.b * kk * 1.04f > 255 ? 255 : c0.b * kk * 1.04f), c0.a };
    }
    if (snow > 0 && !mt.emissive) {   // snow settles where the surface faces up; deeper snow climbs steeper faces
      static const float THR[4] = { 2, 0.8f, 0.55f, 0.3f };
      const float up = nm.z + (pix::hashf((int)std::floor(b.p[k].x * 0.7f), (int)std::floor(b.p[k].y * 0.7f) * 37 + (int)std::floor(b.p[k].z * 0.7f), 91) - 0.5f) * 0.18f;
      if (up > THR[std::clamp(snow, 0, 3)]) {
        static const Ramp WHITE_ = { { { 178, 190, 210, 255 }, { 200, 210, 226, 255 }, { 222, 230, 240, 255 }, { 238, 243, 248, 255 }, { 252, 253, 255, 255 } } };
        static const Ramp BLUE_ = { { { 40, 52, 96, 255 }, { 52, 68, 120, 255 }, { 66, 86, 148, 255 }, { 86, 110, 178, 255 }, { 120, 146, 212, 255 } } };
        col = (snowDark ? BLUE_ : WHITE_).c[sh];
        glow = BLANK;
      }
    }
    Vector3 ns = { nw.x, dot3(nw, VIEW_U), -dot3(nw, VIEW_D) };
    f.put(x, y, col, Vector3Normalize(ns), 0.5f);
    if (glow.a) f.glowPx(x, y, glow);
    if (!shadeOf.empty()) shadeOf[k] = (int8_t)(mt.emissive ? -2 : std::clamp(sh, 0, 4));
  }
  if (m.blend > 0) {   // the drawing pass
    std::vector<Color> col0 = f.col;
    auto solidAt = [&](int x, int y) { return x >= 0 && y >= 0 && x < W && y < H && b.prim[y * W + x] >= 0; };
    const float thr = m.blend * 0.7f + 1;   // a depth step this big is an edge in front of another part
    for (int y = 0; y < H; y++)
      for (int x = 0; x < W; x++) {
        const int k = y * W + x;
        if (b.prim[k] < 0 || shadeOf[k] == -2) continue;
        // contour: a nearer part right beside this texel -> a line drawn along its edge
        bool behind = false;
        const int DX[4] = { 1, -1, 0, 0 }, DY[4] = { 0, 0, 1, -1 };
        int empty = 0;
        for (int q = 0; q < 4; q++) {
          const int xx = x + DX[q], yy = y + DY[q];
          if (!solidAt(xx, yy)) { empty++; continue; }
          if (b.t[yy * W + xx] < b.t[k] - thr) behind = true;
        }
        Color c0 = col0[k];
        if (behind) { f.col[k] = { (unsigned char)(c0.r * 0.55f), (unsigned char)(c0.g * 0.5f), (unsigned char)std::min(255.0f, c0.b * 0.62f + 6), 255 }; continue; }
        // rim: the lit silhouette edge catches the light
        if (empty > 0 && shadeOf[k] >= 3) {
          const Color hi = m.mats[P[b.prim[k]].mat].ramp.c[4];
          f.col[k] = pix::mixC(c0, hi, 0.55f);
        }
      }
    // clean tones: a lone texel among one colour takes that colour (no stray pixels)
    col0 = f.col;
    for (int y = 1; y < H - 1; y++)
      for (int x = 1; x < W - 1; x++) {
        const int k = y * W + x;
        if (!col0[k].a || f.glow[k].a) continue;
        const Color a = col0[k - 1], bb = col0[k + 1], cc = col0[k - W], dd = col0[k + W];
        auto same = [](Color u, Color v) { return u.r == v.r && u.g == v.g && u.b == v.b && u.a == v.a; };
        if (a.a && same(a, bb) && same(a, cc) && same(a, dd) && !same(a, col0[k])) f.col[k] = a;
      }
  }
  for (auto& o : m.overlays) { Vector2 q = proj(o.at); o.draw(f, q.x, q.y); }
  if (m.outline || m.blend > 0) f.outline(m.blend > 0 ? 0.42f : 0.42f);
  bool anyGlow = false;
  for (auto& g : f.glow) if (g.a) { anyGlow = true; break; }
  if (anyGlow) f.halo(2, 0.4f);

  // Shadow: ground texels whose ray toward the sun hits the model (rasterised per primitive over
  // the region its shadow can reach).
  const Vector3 ls = rotZ(sun, ci, si);
  const int SW = shadow.w, SH = shadow.h;
  std::vector<uint8_t> mask(SW * SH, 0);
  for (int i = 0; i < (int)P.size(); i++) {
    if (!P[i].shadow) continue;
    Vector3 lo, hi; bounds(P[i], lo, hi);
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    for (int k = 0; k < 8; k++) {
      Vector3 q = rotZ({ (k & 1) ? hi.x : lo.x, (k & 2) ? hi.y : lo.y, (k & 4) ? hi.z : lo.z }, c, s);   // view space
      float tt = q.z / std::max(0.05f, sun.z);
      Vector3 g = sub3(q, mul3(sun, tt));                                                                  // onto the ground
      float sx = SHADOW_PX + g.x, sy = SHADOW_PY - K * g.y;
      x0 = std::min(x0, sx); x1 = std::max(x1, sx); y0 = std::min(y0, sy); y1 = std::max(y1, sy);
    }
    int ix0 = std::max(0, (int)std::floor(x0) - 1), ix1 = std::min(SW - 1, (int)std::ceil(x1) + 1);
    int iy0 = std::max(0, (int)std::floor(y0) - 1), iy1 = std::min(SH - 1, (int)std::ceil(y1) + 1);
    for (int y = iy0; y <= iy1; y++)
      for (int x = ix0; x <= ix1; x++) {
        int k = y * SW + x;
        if (mask[k]) continue;
        float gx = x + 0.5f - SHADOW_PX, gy = -(y + 0.5f - SHADOW_PY) / K;
        Vector3 g = rotZ({ gx, gy, 0.0f }, ci, si);
        Vector3 nn;
        Vector3 ro = add3(g, mul3(ls, 0.6f));
        if (hit(ro, ls, P[i], nn) > 0) mask[k] = 1;
      }
  }
  for (int k = 0; k < SW * SH; k++) if (mask[k]) shadow.col[k] = { 0, 0, 0, 255 };
}

} // namespace

Vector3 sunFromShadow(Vector2 ss) {
  // A point at height h casts its shadow at screen offset ss * h, i.e. ground offset
  // (ss.x, -ss.y / K) * h; the sun lies the other way, up.
  return Vector3Normalize({ -ss.x, ss.y / K, 1.0f });
}

Sheet make(uint64_t seed, int frames, const Build& build, Vector3 sun, int dirs, int size) {
  // Frame of `size` texels (48 small, 64 medium, 128 large); the foot sits near the bottom.
  // At art detail D the frame is D times larger and the model D times bigger: the same thing in
  // the world, drawn with D x D texels where it had one.
  // TILED (size 0): a world asset on the tile grid. It keeps the standard pixel size, and its frame
  // is the smallest block of whole 128-world-px tiles (TILE texels) its model fits in, measured
  // over every direction: 1x1 for a bush, 1x2 a tree, 1x4 a tall pillar, 2x2 a temple...
  const bool tiled = size == TILED;
  const int D = tiled ? 1 : std::max(1, detail);
  int FW, FH;
  Vector2 pv;
  if (tiled) {
    Model m0; Rng r0(seed); build(m0, r0, 0, frames);
    // the model's screen outline over all directions: each primitive as round blobs (centre,
    // horizontal radius, vertical radius), projected; a blob's screen half-height is
    // sqrt(rz^2 + (K rxy)^2), its half-width rxy
    struct Blob { Vector3 c; float rh, rv; };
    std::vector<Blob> blobs;
    for (auto& pr : m0.prims) {
      if (pr.kind == Kind::Ellipsoid) blobs.push_back({ pr.a, std::max(pr.r.x, pr.r.y), pr.r.z });
      else if (pr.kind == Kind::Cone) { blobs.push_back({ pr.a, pr.r.x, pr.r.x }); blobs.push_back({ pr.b, pr.r.y, pr.r.y }); }
      else blobs.push_back({ pr.a, std::sqrt(pr.r.x * pr.r.x + pr.r.y * pr.r.y), pr.r.z });
    }
    float maxX = 0, top = 0, bot = 0;
    for (int d = 0; d < dirs; d++) {
      float yw = d * TAU / dirs, c = std::cos(yw), s2 = std::sin(yw);
      for (auto& bl : blobs) {
        Vector3 v = rotZ(bl.c, c, s2);
        float sy = -v.z - K * v.y, hh = std::sqrt(bl.rv * bl.rv + K * K * bl.rh * bl.rh);
        maxX = std::max(maxX, std::abs(v.x) + bl.rh); top = std::min(top, sy - hh); bot = std::max(bot, sy + hh);
      }
    }
    maxX += m0.swayAmp; top -= 1; bot += 1;
    FW = std::max(1, (int)std::ceil(2 * maxX / TILE)) * TILE;
    FH = std::max(1, (int)std::ceil((bot - top) / TILE)) * TILE;
    pv = { FW / 2.0f, FH - bot };
  } else {
    size *= D; FW = FH = size;
    pv = { size / 2.0f, size - size * 6.0f / 64 };
  }
  const int SS = std::max(FW, FH);   // shadow masks: square, twice as wide
  const Vector2 spv = { (float)SS, SS * 24.0f / 64 };
  Sheet sh;
  sh.frames = frames;
  sh.texel = pix::TEXEL / D;
  sh.dirs.resize(dirs);
  sh.shadows.resize(dirs);
  std::atomic<int> next{ 0 };
  auto work = [&]() {
  for (int d; (d = next++) < dirs;) {
    float yaw = d * TAU / dirs;
    Strip& st = sh.dirs[d];
    Strip& ss = sh.shadows[d];
    st.pivot = pv;
    ss.pivot = spv;
    for (int fi = 0; fi < frames; fi++) {
      Model m;
      Rng r(seed);
      build(m, r, fi, frames);
      if (D > 1) {
        const float k = (float)D;
        for (auto& pr : m.prims) { pr.a = mul3(pr.a, k); pr.b = mul3(pr.b, k); pr.r = mul3(pr.r, k); }
        for (auto& o : m.overlays) o.at = mul3(o.at, k);
        m.height *= k; m.light = mul3(m.light, k); m.swayAmp *= k; m.blend *= k;
        m.smooth = true;                       // high detail: clean shading, no dither or speckle
      }
      float lean = m.swayAmp > 0 ? pix::leanOf(fi, frames) : 0;
      Frame f(FW, FH), shd(SS * 2, SS);
      renderFrame(m, yaw, lean, sun, f, shd, pv, spv);
      for (auto& g : f.glow) if (g.a) { st.hasGlow = true; break; }
      st.frames.push_back(std::move(f));
      ss.frames.push_back(std::move(shd));
      if (fi == 0) { Vector3 v = rotZ(m.light, std::cos(yaw), std::sin(yaw)); sh.light[d] = { v.x / D, (-v.z - K * v.y) / D }; }   // in standard texels
      if (fi == 0) sh.size = std::max(FW, FH);
    }
  }
  };
  int nt = std::clamp((int)std::thread::hardware_concurrency(), 1, 16);
  std::vector<std::thread> pool;
  for (int i = 1; i < nt; i++) pool.emplace_back(work);
  work();
  for (auto& t : pool) t.join();
  return sh;
}

// ---- atlas: trimmed frames
namespace {
struct Rect { int x0, y0, x1, y1; bool empty() const { return x1 < x0; } };
Rect trim(const Frame& f, bool withGlow) {
  Rect r{ f.w, f.h, -1, -1 };
  for (int y = 0; y < f.h; y++)
    for (int x = 0; x < f.w; x++) {
      int i = y * f.w + x;
      if (f.col[i].a || (withGlow && f.glow[i].a)) { r.x0 = std::min(r.x0, x); r.y0 = std::min(r.y0, y); r.x1 = std::max(r.x1, x); r.y1 = std::max(r.y1, y); }
    }
  if (r.empty()) r = { 0, 0, 0, 0 };
  return r;
}
Image crop(const std::vector<Color>& px, int w, Rect r) {
  int cw = r.x1 - r.x0 + 1, ch = r.y1 - r.y0 + 1;
  Image img = GenImageColor(cw, ch, BLANK);
  for (int y = 0; y < ch; y++) for (int x = 0; x < cw; x++) ((Color*)img.data)[y * cw + x] = px[(r.y0 + y) * w + r.x0 + x];
  return img;
}
Image cropNormal(const Frame& f, Rect r) {
  int cw = r.x1 - r.x0 + 1, ch = r.y1 - r.y0 + 1;
  Image img = GenImageColor(cw, ch, { 128, 128, 0, 0 });
  const Vector3 FLAT = Vector3Normalize({ 0.0f, 0.35f, 0.94f });
  for (int y = 0; y < ch; y++)
    for (int x = 0; x < cw; x++) {
      int i = (r.y0 + y) * f.w + r.x0 + x;
      if (!f.col[i].a) continue;
      Vector3 n = Vector3Normalize(Vector3Lerp(f.nrm[i], FLAT, 0.6f));
      ((Color*)img.data)[y * cw + x] = { (uint8_t)std::lround((n.x * 0.5f + 0.5f) * 255), (uint8_t)std::lround((n.y * 0.5f + 0.5f) * 255), (uint8_t)std::lround(14 + f.bump[i] * 16), 255 };
    }
  return img;
}
} // namespace

int addSheet(Atlas& at, const Sheet& s) {
  int first = -1;
  std::vector<int> ids;
  std::vector<Rect> rects;
  for (auto& st : s.dirs)
    for (auto& f : st.frames) {
      Rect r = trim(f, true);
      Image a = crop(f.col, f.w, r), n = cropNormal(f, r);
      int id = at.addImages(a, &n, { st.pivot.x - r.x0, st.pivot.y - r.y0 }, SPR_LIT, s.texel);
      UnloadImage(a); UnloadImage(n);
      if (first < 0) first = id;
      ids.push_back(id); rects.push_back(r);
    }
  size_t k = 0;
  for (auto& st : s.dirs)
    for (auto& f : st.frames) {
      Rect r = rects[k];
      bool any = false;
      for (int y = r.y0; y <= r.y1 && !any; y++) for (int x = r.x0; x <= r.x1; x++) if (f.glow[y * f.w + x].a) { any = true; break; }
      if (any) {
        Image g = crop(f.glow, f.w, r);
        at.linkGlow(ids[k], at.addImages(g, nullptr, { st.pivot.x - r.x0, st.pivot.y - r.y0 }, SPR_EMISSIVE, s.texel));
        UnloadImage(g);
      }
      k++;
    }
  k = 0;
  for (auto& ss : s.shadows)
    for (auto& f : ss.frames) {
      Rect r = trim(f, false);
      Image m = crop(f.col, f.w, r);
      at.linkShadow(ids[k], at.addImages(m, nullptr, { ss.pivot.x - r.x0, ss.pivot.y - r.y0 }, SPR_SHADOW, s.texel));
      UnloadImage(m);
      k++;
    }
  return first;
}

} // namespace ew::pix3
