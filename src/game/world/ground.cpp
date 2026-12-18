#include "game/world/ground.h"
#include "game/world/grass_styles.h"
#include "engine/core/noise.h"
#include "engine/core/rng.h"
#include "engine/core/jobs.h"
#include "game/art/paint.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <atomic>
#include <thread>
#include <vector>

namespace ew {
void stamp(const char* what);
static std::atomic<float> gProgress{ 0 };
float paintProgress() { return gProgress.load(); }
static void step(const char* what, float p) { stamp(what); gProgress = p; }
static thread_local bool gWantBare = false;   // paintGround keeps the bare land (set by the caller on its thread)
using namespace paint;
namespace {

constexpr int GS = 2;                       // canvas px per world px
constexpr float ART_PX = 2;                 // world px per art pixel (the meadow field)
constexpr float GROUND_Y = TW / TH;         // screen-y distances -> ground distances

float band(float x, float edge) { return smooth(edge - 0.012f, edge + 0.012f, x); }

std::vector<Vector2> chaikin(std::vector<Vector2> p, int iters) {
  for (int k = 0; k < iters; k++) {
    std::vector<Vector2> q = { p.front() };
    for (size_t i = 0; i + 1 < p.size(); i++) { q.push_back(Vector2Lerp(p[i], p[i + 1], 0.25f)); q.push_back(Vector2Lerp(p[i], p[i + 1], 0.75f)); }
    q.push_back(p.back());
    p = q;
  }
  return p;
}

/** Worley cell noise: distance to nearest and second-nearest feature point (cells of `size`). */
Vector2 worley(float x, float y, float size, uint64_t salt) {
  float gx = std::floor(x / size), gy = std::floor(y / size), d1 = 1e9f, d2 = 1e9f;
  for (int j = -1; j <= 1; j++)
    for (int i = -1; i <= 1; i++) {
      uint64_t h = hash64((uint64_t)(int64_t)(gx + i) * 73856093ULL ^ (uint64_t)(int64_t)(gy + j) * 19349663ULL ^ salt);
      float fx = (gx + i + (h & 0xffff) / 65535.f) * size, fy = (gy + j + ((h >> 16) & 0xffff) / 65535.f) * size;
      float d = std::hypot(x - fx, y - fy);
      if (d < d1) { d2 = d1; d1 = d; } else if (d < d2) d2 = d;
    }
  return { d1, d2 };
}
float cellHash(float x, float y, float size, uint64_t salt) {
  return (hash64((uint64_t)(int64_t)std::floor(x / size) * 92821ULL ^ (uint64_t)(int64_t)std::floor(y / size) * 68917ULL ^ salt) & 1023) / 1023.f;
}


// Shared state for painting one ground canvas.
struct Painter {
  const Palette& p;
  World world;
  Canvas c;
  int CW, CH;
  std::vector<float> mask;   // 1 = grass may grow
  Rng r;
  Noise patch, fine, wob, meadow, zone;
  float gs;                  // canvas px per world px
  Vector2 org;               // world position of canvas pixel (0, 0)
  Painter(const Palette& p, World w, int cw, int ch, uint64_t seed, float gs_ = GS, Vector2 org_ = { 0, 0 })
    : p(p), world(w), c(cw, ch), CW(cw), CH(ch), mask(cw * ch, 1.0f), r(seed), patch(subSeed(seed, 21)), fine(subSeed(seed, 22)), wob(subSeed(seed, 23)), meadow(subSeed(seed, 24)), zone(subSeed(seed, 25)), gs(gs_), org(org_) {}
  int idx(int x, int y) const { return y * CW + x; }
  Vector2 at(int x, int y) const { return { org.x + (x + 0.5f) / gs, org.y + (y + 0.5f) / gs }; }
  Vector2 px(Vector2 w) const { return { (w.x - org.x) * gs, (w.y - org.y) * gs }; }
  int cxOf(float wx) const { return std::clamp((int)((wx - org.x) * gs), 0, CW - 1); }
  int cyOf(float wy) const { return std::clamp((int)((wy - org.y) * gs), 0, CH - 1); }
  template <class F> void region(Rectangle w, F f) {
    int x0 = std::max(0, (int)((w.x - org.x) * gs)), x1 = std::min(CW - 1, (int)((w.x + w.width - org.x) * gs));
    int y0 = std::max(0, (int)((w.y - org.y) * gs)), y1 = std::min(CH - 1, (int)((w.y + w.height - org.y) * gs));
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) f(x, y, idx(x, y), at(x, y));
  }
  // The same, rows spread over every core: only for passes where each texel depends on nothing
  // but itself (no shared writes, no random draws).
  template <class F> void regionPar(Rectangle w, F f) {
    int x0 = std::max(0, (int)((w.x - org.x) * gs)), x1 = std::min(CW - 1, (int)((w.x + w.width - org.x) * gs));
    int y0 = std::max(0, (int)((w.y - org.y) * gs)), y1 = std::min(CH - 1, (int)((w.y + w.height - org.y) * gs));
    if (y1 < y0) return;
    jobs::parallelRows(y0, y1, [&](int y) { for (int x = x0; x <= x1; x++) f(x, y, idx(x, y), at(x, y)); });
  }

  // ---- Grass base: three flat tones in organic patches; colour follows the local grass style.
  void grassBase(Rectangle w, const std::function<int(float, float)>& styleAt) {
    regionPar(w, [&](int, int, int i, Vector2 wp) {
      GrassStyle gs = grassStyle(world, styleAt(wp.x, wp.y));
      Col dark = mix(p.grass[0], p.grass[2], 0.65f), mid = p.grass[0], light = mix(p.grass[0], p.grass[1], 0.65f);
      if (gs.tintAmt > 0) { dark = mix(dark, scale(gs.tint, 0.8f), gs.tintAmt * 0.6f); mid = mix(mid, gs.tint, gs.tintAmt * 0.6f); light = mix(light, lighten(gs.tint, 0.2f), gs.tintAmt * 0.6f); }
      if (gs.custom) { dark = mix(dark, scale(gs.base, 1.1f), 0.5f); mid = mix(mid, mix(gs.base, gs.tip, 0.25f), 0.5f); light = mix(light, mix(gs.base, gs.tip, 0.4f), 0.5f); }
      float n = patch.warped(wp.x * 0.0065f, wp.y * 0.0065f * GROUND_Y, 1.0f, 3) * 0.5f + 0.5f;
      Col col = mix(mix(dark, mid, band(n, 0.38f)), light, band(n, 0.62f));
      float f = fine.fbm(wp.x * 0.08f, wp.y * 0.08f * GROUND_Y, 2) * 0.035f;
      c.col[i] = { col.r * (1 + f), col.g * (1 + f), col.b * (1 + f), 1 };
      c.hgt[i] = 2; c.nrm[i] = N::top();
      if (gs.bare > 0) {   // bare soil patches (patchy / muddy grass): no tufts grow there
        float b = meadow.fbm(wp.x * 0.03f, wp.y * 0.03f * GROUND_Y, 3) * 0.5f + 0.5f;
        float k = smooth(1 - gs.bare - 0.04f, 1 - gs.bare + 0.04f, b);
        Col soil = world == World::Light ? mix(p.earth[0], p.dirt[1], 0.5f) : mix(p.earth[1], p.rock[1], 0.4f);
        if (gs.mud > 0) soil = mix(soil, world == World::Light ? rgb(0x4a3a28) : rgb(0x1a1620), gs.mud * 0.8f);
        soil = scale(soil, 1 + fine.fbm(wp.x * 0.12f, wp.y * 0.12f, 2) * 0.12f);
        if (gs.mud > 0 && b > 1 - gs.bare * 0.5f && cellHash(wp.x, wp.y, 3, 5) > 0.7f) soil = mix(soil, p.waterShallow, 0.35f);   // wet sheen
        c.col[i] = mix(c.col[i], soil, k);
        mask[i] = std::min(mask[i], 1 - k * 0.92f);
      }
    });
  }

  // ---- Gentle relief: low hills in the ground's height (the deferred lighting shades their slopes)
  // with a soft tonal echo; `amp` grows away from the play area.
  void relief(Rectangle w, const std::function<float(Vector2)>& amp) {
    regionPar(w, [&](int, int, int i, Vector2 wp) {
      float a = amp(wp);
      if (a <= 0) return;
      float h = zone.fbm(wp.x * 0.0042f, wp.y * 0.0042f * GROUND_Y, 3) * 0.5f + 0.5f;
      c.hgt[i] += h * a;
      float k = 1 + (h - 0.5f) * 0.16f * std::min(1.0f, a / 6);
      c.col[i] = { c.col[i].r * k, c.col[i].g * k, c.col[i].b * k, c.col[i].a };
    });
  }

  // ---- Road along a polyline (world). `styles` change along its length (organic boundaries).
  void road(const std::vector<Vector2>& line, const std::vector<int>& styles, float HW) {
    std::vector<float> dist(CW * CH, 1e9f), along(CW * CH, 0), across(CW * CH, 0);
    float s0 = 0;
    for (size_t k = 0; k + 1 < line.size(); k++) {
      Vector2 a = line[k], b = line[k + 1];
      Vector2 ga = { a.x, a.y * GROUND_Y }, gb = { b.x, b.y * GROUND_Y }, ab = Vector2Subtract(gb, ga);
      float len = Vector2Length(ab), pad = HW + 8;
      Vector2 dir = Vector2Scale(ab, 1 / std::max(len, 1e-4f));
      region({ std::min(a.x, b.x) - pad, std::min(a.y, b.y) - pad, std::abs(b.x - a.x) + pad * 2, std::abs(b.y - a.y) + pad * 2 }, [&](int, int, int i, Vector2 wp) {
        Vector2 g = { wp.x, wp.y * GROUND_Y }, ap = Vector2Subtract(g, ga);
        float t = std::clamp(Vector2DotProduct(ap, dir), 0.0f, len);
        Vector2 q = Vector2Add(ga, Vector2Scale(dir, t));
        float d = Vector2Distance(g, q);
        if (d < dist[i]) { dist[i] = d; along[i] = s0 + t; across[i] = dir.x * ap.y - dir.y * ap.x; }
      });
      s0 += len;
    }
    const float total = std::max(1.0f, s0);
    const int n = (int)styles.size();
    for (int y = 0; y < CH; y++)
      for (int x = 0; x < CW; x++) {
        int i = idx(x, y);
        if (dist[i] > HW + 6) continue;
        Vector2 wp = at(x, y);
        float u = along[i] / total + wob.fbm(wp.x * 0.02f, wp.y * 0.02f) * 0.06f;   // organic material borders
        int style = styles[std::clamp((int)(u * n), 0, n - 1)];
        float d = dist[i] + wob.fbm(wp.x * 0.05f, wp.y * 0.05f) * 3.5f;              // worn, ragged edge
        mask[i] = std::min(mask[i], smooth(HW + 1, HW + 5, d));
        if (d > HW) {
          c.col[i] = mix(c.col[i], scale(c.col[i], 0.72f), 1 - smooth(HW, HW + 4, d));
          float hv = cellHash(wp.x, wp.y, 1.6f, 71);                                   // the verge: fallen leaves and pebbles
          if (d < HW + 7 && hv > 0.985f) c.col[i] = mix(c.col[i], hv > 0.993f ? p.pebble[0] : (world == World::Light ? p.foliage[(int)(hv * 100) % 3] : p.foliage[1]), 0.5f);   // a few soft leaves by the road
          continue;
        }
        float hh = 1;
        Col col = world == World::Light ? lightRoad(style, wp, along[i], across[i], HW, hh, i) : darkRoad(style, wp, along[i], across[i], HW, hh);
        bool rim = !(world == World::Light && style == 9);
        if (rim) col = mix(scale(world == World::Light ? p.dirt[1] : p.rock[1], 0.6f), col, smooth(1.4f, 2.4f, HW - d));
        {   // wheel ruts: two worn tracks following the curve
          float a = std::abs(std::abs(across[i]) - HW * 0.42f) + wob.fbm(wp.x * 0.08f, wp.y * 0.08f) * 0.8f;
          if (a < 2.2f) { col = scale(col, 0.84f + a * 0.05f); hh *= 0.6f; }
        }
        c.col[i] = col; c.hgt[i] = hh; c.nrm[i] = N::top();
      }
  }

  // ---- Road surface network ---------------------------------------------------------------
  // Edges (paths, each with a material range u0..u1 so the paving is continuous through junctions)
  // and nodes (junctions, portal plazas) combine into ONE smooth-union distance field: the network
  // is a single surface with flared junctions, one shared verge, and plazas the roads pour into.
  // Materials never switch on a hard line: neighbouring materials interleave stone by stone across
  // a transition band, and the plaza flagstones fade in the same way.
  struct NetEdge { const std::vector<Vector2>* line; float u0, u1; };
  struct NetNode { Vector2 p; float r; bool plaza; };
  static float smin(float a, float b, float k) { float h = std::clamp(0.5f + 0.5f * (b - a) / k, 0.0f, 1.0f); return b + (a - b) * h - k * h * (1 - h); }

  Col plazaStone(Vector2 c, float R, Vector2 w, float& hh) {
    float dx = w.x - c.x, dy = (w.y - c.y) * GROUND_Y, d = std::sqrt(dx * dx + dy * dy) / R;
    float ang = std::atan2(dy, dx) / TAU + 0.5f, ring = d < 0.45f ? 0 : 1;
    float cells = ring == 0 ? 5 : 11, u = ang * cells + ring * 0.37f, fu = u - std::floor(u);
    float grout = std::min(std::min(fu, 1 - fu) * (ring == 0 ? 2.2f : 4.5f), std::abs(d - 0.45f) * 18);
    Col stone = mix(mix(p.pebble[1], p.rock[0], 0.5f), p.rock[2], (hash64((uint64_t)(std::floor(u) + ring * 31)) % 3) * 0.25f);
    hh = grout < 0.18f ? 1.5f : 3.5f;
    return grout < 0.18f ? scale(p.rock[1], 0.7f) : stone;
  }

  void network(const std::vector<NetEdge>& edges, const std::vector<NetNode>& nodes, const std::vector<int>& styles, float HW, float totalLen, const std::vector<Vector3>& widen = {}) {
    const int N = CW * CH;
    const float K = 14;                                     // plaza flare; junctions get a wider fillet
    const float EDGE = 16;                                  // how far the road's edge dissolves into the land
    float maxWide = 0; for (auto& w : widen) maxWide = std::max(maxWide, w.z);   // the field must reach the widest stretch's edge
    std::vector<float> comb(N, 1e9f), near_(N, 1e9f), tmp(N), u(N, 0), across(N, 0), tu(N, 0), ta(N, 0), kf(N, K);
    for (auto& nd : nodes) {   // where roads meet, the inner corners round off generously (a worn fork, not a T)
      if (nd.plaza) continue;
      const float reach = HW * 5;
      region({ nd.p.x - reach, nd.p.y - reach / GROUND_Y, reach * 2, reach * 2 / GROUND_Y }, [&](int, int, int i, Vector2 w) {
        kf[i] = std::max(kf[i], K + HW * 1.3f * smooth(reach, HW * 1.2f, groundDist(w, nd.p)));
      });
    }
    for (auto& e : edges) {
      const auto& line = *e.line;
      float len = 0; for (size_t k = 0; k + 1 < line.size(); k++) len += groundDist(line[k], line[k + 1]);
      std::fill(tmp.begin(), tmp.end(), 1e9f);
      float s0 = 0;
      for (size_t k = 0; k + 1 < line.size(); k++) {
        Vector2 a = line[k], b = line[k + 1];
        Vector2 ga = { a.x, a.y * GROUND_Y }, gb = { b.x, b.y * GROUND_Y }, ab = Vector2Subtract(gb, ga);
        float sl = Vector2Length(ab), pad = HW + K + EDGE + 12 + maxWide;
        Vector2 dir = Vector2Scale(ab, 1 / std::max(sl, 1e-4f));
        region({ std::min(a.x, b.x) - pad, std::min(a.y, b.y) - pad, std::abs(b.x - a.x) + pad * 2, std::abs(b.y - a.y) + pad * 2 }, [&](int, int, int i, Vector2 wp) {
          Vector2 g = { wp.x, wp.y * GROUND_Y }, ap = Vector2Subtract(g, ga);
          float t = std::clamp(Vector2DotProduct(ap, dir), 0.0f, sl);
          float d = Vector2Distance(g, Vector2Add(ga, Vector2Scale(dir, t)));
          if (d < tmp[i]) { tmp[i] = d; tu[i] = e.u0 + (e.u1 - e.u0) * (s0 + t) / std::max(1.0f, len); ta[i] = dir.x * ap.y - dir.y * ap.x; }
        });
        s0 += sl;
      }
      for (int i = 0; i < N; i++) {
        if (tmp[i] > 1e8f) continue;
        comb[i] = comb[i] > 1e8f ? tmp[i] : smin(comb[i], tmp[i], kf[i]);
        if (tmp[i] < near_[i]) {
          // where two edges overlap (a junction) blend their material parameter instead of switching
          float w2 = near_[i] < 1e8f ? smooth(-K, K, near_[i] - tmp[i]) : 1.0f;
          u[i] = lerpf(u[i], tu[i], w2); near_[i] = tmp[i]; across[i] = ta[i];
        } else if (tmp[i] < near_[i] + K) u[i] = lerpf(u[i], tu[i], 0.5f * (1 - smooth(0, K, tmp[i] - near_[i])));
      }
    }
    // wide stretches: the field pulls in by the extra half-width there, so the road (and its verge) swells smoothly
    if (!widen.empty())
      for (int y = 0; y < CH; y++) for (int x = 0; x < CW; x++) { int i = idx(x, y); if (comb[i] < 1e8f) comb[i] -= widenAt(widen, at(x, y)); }
    // plazas join the same field (a disc whose rim sits where a road's edge would)
    std::vector<float> plazaW(N, 0), nodeW(N, 0); std::vector<int> plazaId(N, -1);
    for (int ni = 0; ni < (int)nodes.size(); ni++) {
      const NetNode& nd = nodes[ni];
      float reach = nd.r + HW + K + 50;
      region({ nd.p.x - reach, nd.p.y - reach / GROUND_Y, reach * 2, reach * 2 / GROUND_Y }, [&](int, int, int i, Vector2 w) {
        float gd = groundDist(w, nd.p);
        if (nd.plaza) {
          float dp = gd - (nd.r - HW);
          comb[i] = comb[i] > 1e8f ? dp : smin(comb[i], dp, K);
          float pw = smooth(nd.r * 1.15f, nd.r * 0.7f, gd + wob.fbm(w.x * 0.06f, w.y * 0.06f) * 5);
          if (pw > plazaW[i]) { plazaW[i] = pw; plazaId[i] = ni; }
        }
        nodeW[i] = std::max(nodeW[i], smooth(nd.r + 46, nd.r + 8, gd));   // ruts fade near junctions and plazas
      });
    }
    const int ns = (int)styles.size();
    for (int y = 0; y < CH; y++)
      for (int x = 0; x < CW; x++) {
        int i = idx(x, y);
        if (comb[i] > HW + EDGE + 8) continue;
        Vector2 wp = at(x, y);
        // the edge wanders on two scales (a long sway and a ragged fringe), never a ruled line
        const float wander = wob.fbm(wp.x * 0.022f, wp.y * 0.022f) * 6.0f + wob.fbm(wp.x * 0.11f, wp.y * 0.11f) * 2.5f;
        float d = comb[i] + wander * (1 - plazaW[i]);
        const Col land = c.col[i];
        // clumps a few texels across decide, stone by stone and tuft by tuft, which side wins near the edge
        const float edgeClump = cellHash(wp.x, wp.y * GROUND_Y, 3.0f, 517);
        const Col worn = world == World::Light ? mix(p.dirt[0], land, 0.45f) : mix(p.dirt[0], land, 0.5f);
        if (d > HW) {   // the verge: trodden ground thinning out into the land, patch by patch
          const float k = 1 - smooth(HW, HW + EDGE, d);
          const float patch = k * k;
          Col g = mix(land, scale(land, 0.9f), k * 0.6f);                      // a gentle shade, no outline
          if (edgeClump < patch * 0.85f) g = mix(g, worn, 0.55f + 0.35f * k);      // bare patches near the road
          c.col[i] = g;
          mask[i] = std::min(mask[i], 1 - patch * 0.75f);                       // grass blades thin toward the road
          float hv = cellHash(wp.x, wp.y, 1.6f, 71);
          if (d < HW + 9 && hv > 0.988f) c.col[i] = mix(c.col[i], hv > 0.995f ? p.pebble[0] : (world == World::Light ? p.foliage[(int)(hv * 100) % 3] : p.foliage[1]), 0.45f);   // a few stones and leaves by the road
          continue;
        }
        // inside the edge: tufts of the land creep onto the road, thinning toward its middle
        const float creep = smooth(HW - 9, HW, d) * (1 - plazaW[i]);
        if (edgeClump < creep * 0.7f) { c.col[i] = mix(land, worn, 0.3f); mask[i] = std::min(mask[i], 0.35f + 0.4f * creep); continue; }
        mask[i] = 0;
        // material: neighbouring styles interleave in clumps across a band (no hard seam)
        float f = (u[i] + wob.fbm(wp.x * 0.02f, wp.y * 0.02f) * 0.04f) * ns;
        int a = std::clamp((int)std::floor(f), 0, ns - 1);
        float fr = f - std::floor(f);
        float clump = cellHash(wp.x, wp.y * GROUND_Y, 4.0f, 913);           // stone-sized cells
        int si = a;
        if (fr > 0.7f && a + 1 < ns && clump < smooth(0.7f, 1.0f, fr) * 0.5f + (fr - 0.85f > 0 ? (fr - 0.85f) * 3.3f : 0)) si = a + 1;
        if (fr < 0.3f && a > 0 && clump < smooth(0.3f, 0.0f, fr) * 0.5f + (0.15f - fr > 0 ? (0.15f - fr) * 3.3f : 0)) si = a - 1;
        int style = styles[si];
        float along = u[i] * totalLen, hh = 1, acr = near_[i] < 1e8f ? across[i] : 0;
        Col col = world == World::Light ? lightRoad(style, wp, along, acr, HW, hh, i) : darkRoad(style, wp, along, acr, HW, hh);
        {   // wheel ruts, fading out through junctions and into plazas
          float ra = std::abs(std::abs(acr) - HW * 0.42f) + wob.fbm(wp.x * 0.08f, wp.y * 0.08f) * 0.8f;
          float k = 1 - nodeW[i];
          if (ra < 2.2f && k > 0) { col = mix(col, scale(col, 0.84f + ra * 0.05f), k); hh *= 1 - 0.4f * k; }
        }
        if (plazaId[i] >= 0) {   // flagstones: solid on the plaza, taking over stone by stone where a road enters
          const NetNode& nd = nodes[plazaId[i]];
          float onRoad = 1 - smooth(HW - 2, HW + 6, near_[i] > 1e8f ? 1e9f : near_[i]);   // 1 on a road, 0 off it
          float w = onRoad > 0 ? plazaW[i] : (groundDist(wp, nd.p) < nd.r ? 1.0f : plazaW[i]);
          w = std::max(w, (1 - onRoad) * (groundDist(wp, nd.p) < nd.r * 1.02f ? 1.0f : 0.0f));
          float ph = 1; Col pc = plazaStone(nd.p, nd.r, wp, ph);
          if (clump < w * 1.15f) { col = pc; hh = ph; }
        }
        // the outer hand-width of paving is loose: stones give way to packed earth before the grass
        const float loose = smooth(HW - 7, HW, d) * (1 - plazaW[i]);
        if (loose > 0 && edgeClump > 1 - loose) { col = mix(worn, col, 0.25f); hh = std::min(hh, 1.5f); }
        c.col[i] = col; c.hgt[i] = hh; c.nrm[i] = N::top();
      }
  }

  Col stones(Vector2 wp, float size, Col a, Col b, Col grout, float groutW, float& hh, uint64_t salt = 99) {
    Vector2 w = worley(wp.x, wp.y * GROUND_Y, size, salt);
    float edge = w.y - w.x, id = cellHash(wp.x + w.x, wp.y * GROUND_Y, size, salt + 7);
    Col sc = mix(a, b, id * 0.6f);
    if (edge > groutW) { hh = 3.5f; return mix(sc, lighten(sc, 0.25f), band(1 - w.x / size, 0.7f)); }
    hh = 1; return grout;
  }

  Col lightRoad(int style, Vector2 wp, float s, float t, float HW, float& hh, int i) {
    const Col dirt = p.dirt[0], dirtL = p.dirt[2], dirtD = p.dirt[1], stone = p.pebble[0], stoneD = p.pebble[1];
    float inner = fine.fbm(wp.x * 0.03f, wp.y * 0.03f) * 0.5f + 0.5f;
    Col col = mix(dirt, dirtL, band(inner, 0.55f));
    switch (style) {
      default: case 0: break;
      case 1: col = stones(wp, 7, stone, stoneD, scale(dirtD, 0.7f), 1.2f, hh); break;
      case 2: col = stones(wp, 15, mix(stone, p.rock[2], 0.5f), stoneD, scale(dirtD, 0.7f), 1.4f, hh); break;
      case 3: col = mix(p.sand, lighten(p.sand, 0.3f), band(std::sin(s * 0.35f + t * 0.2f) * 0.5f + 0.5f, 0.7f)); break;
      case 4: col = stones(wp, 9, mix(stone, p.rock[0], 0.4f), stoneD, scale(dirtD, 0.7f), 1.2f, hh); if (fine.fbm(wp.x * 0.04f, wp.y * 0.04f) > 0.12f && hh > 2) col = mix(col, p.moss, 0.75f); break;
      case 5: { float plank = std::fmod(s, 9.0f), id = (hash64((uint64_t)(s / 9.0f) * 31ULL) & 255) / 255.f; Col wood = mix(rgb(0xa87a4e), rgb(0xc89a62), id);
                col = plank < 1.1f ? scale(wood, 0.45f) : mix(wood, lighten(wood, 0.25f), band(1 - plank / 9, 0.75f)); if (std::abs(std::abs(t) - HW * 0.75f) < 1.2f) col = scale(wood, 0.5f); hh = plank < 1.1f ? 1 : 3; break; }
      case 6: { col = stones(wp, 13, mix(stone, p.rock[1], 0.5f), p.rock[1], scale(dirtD, 0.7f), 1.3f, hh); float g = std::fmod(s, 26.0f);
                if (std::abs(t) < 4 && g > 8 && g < 18) { float u = (g - 8) / 10, v = t / 4; float glyph = std::min(std::abs(v - (u * 2 - 1) * 0.8f), std::min(std::abs(u - 0.5f) * 2, std::abs(v + 0.6f))); if (glyph < 0.18f) col = rgb(0x7fe6ff); } break; }
      case 7: col = mix(mix(stone, stoneD, cellHash(wp.x, wp.y, 1.6f, 5)), dirtD, cellHash(wp.x + 0.7f, wp.y, 2.3f, 9) * 0.4f); hh = 1.5f; break;
      case 8: { float row = std::floor(t / 5.0f), off = std::fmod(row, 2.0f) * 5.5f, u = std::fmod(s + off + 100, 11.0f), v = std::fmod(t + 100, 5.0f);
                float id = (hash64((uint64_t)(int64_t)(row * 97 + std::floor((s + off) / 11))) & 255) / 255.f; Col br = mix(rgb(0xb05a3c), rgb(0xc87a52), id);
                col = (u < 1.0f || v < 0.9f) ? rgb(0xd8c8a8) : br; hh = (u < 1.0f || v < 0.9f) ? 1 : 3; break; }
      case 9: { float rut = std::min(std::abs(t - HW * 0.45f), std::abs(t + HW * 0.45f)); if (rut > HW * 0.22f) { col = c.col[i]; mask[i] = std::max(mask[i], 0.6f); hh = 2; } break; }
      // ---- natural paths (the biomes' own: earth, mud, leaves, chalk; no masonry)
      case 10: {   // mud track: dark wet earth, two deep ruts, standing puddles, hoof dents
        const Col mud = mix(scale(dirtD, 0.62f), scale(dirt, 0.78f), inner);
        col = mud; hh = 1.2f;
        const float rut = std::min(std::abs(t - HW * 0.42f), std::abs(t + HW * 0.42f)) + fine.fbm(wp.x * 0.07f, wp.y * 0.07f) * 1.5f;
        if (rut < HW * 0.13f) { col = scale(mud, 0.8f); hh = 0.6f; }
        const float pud = fine.fbm(wp.x * 0.018f + 3, wp.y * 0.018f);
        if (pud > 0.3f && rut < HW * 0.2f) { col = mix(mix(p.waterShallow, mud, 0.55f), lighten(p.waterShallow, 0.2f), smooth(0.3f, 0.5f, pud) * 0.4f); hh = 0.3f; }
        else if (cellHash(wp.x, wp.y * GROUND_Y, 2.6f, 41) > 0.93f) col = scale(mud, 0.85f);
        break; }
      case 11: {   // trodden earth: a worn line through the grass, grass still holding the middle and the sides
        col = mix(dirt, dirtD, inner * 0.5f);
        const float wear = 1 - std::abs(std::abs(t) - HW * 0.42f) / (HW * 0.42f);   // two foot-worn lanes
        const float g = fine.fbm(wp.x * 0.05f, wp.y * 0.05f) * 0.5f + 0.5f;
        if (g > 0.35f + wear * 0.5f) { col = mix(c.col[i], dirt, 0.25f); mask[i] = std::max(mask[i], 0.45f); hh = 1.6f; }
        break; }
      case 12: {   // leaf litter: dark forest earth under fallen leaves
        col = mix(scale(dirtD, 0.7f), dirtD, inner);
        const float lf = cellHash(wp.x, wp.y * GROUND_Y, 2.2f, 77);
        static const Col LEAF[4] = { rgb(0xc8783a), rgb(0xa85a2e), rgb(0xd8b048), rgb(0x8a6a34) };
        if (lf > 0.45f + 0.35f * smooth(0, HW * 0.8f, HW - std::abs(t))) { col = LEAF[(int)(lf * 1000) % 4]; hh = 2; }
        break; }
      case 13: {   // root path: packed earth crossed by old roots
        col = mix(dirtD, dirt, inner);
        const float root = std::abs(std::sin(s * 0.11f + t * 0.35f + fine.fbm(wp.x * 0.03f, wp.y * 0.03f) * 5));
        if (root < 0.07f) { col = mix(rgb(0x6a4a30), rgb(0x8a6440), root / 0.07f); hh = 3.5f; }
        else if (cellHash(wp.x, wp.y, 1.8f, 23) > 0.975f) col = p.pebble[1];
        break; }
      case 14: {   // chalk path: pale downland chalk with flints, a grass crown down the middle
        col = mix(rgb(0xd2c6aa), rgb(0xe8dfc8), inner); hh = 1.4f;
        if (cellHash(wp.x, wp.y * GROUND_Y, 1.8f, 61) > 0.965f) { col = rgb(0x8a8680); hh = 2.5f; }
        if (std::abs(t) < HW * 0.14f + fine.fbm(wp.x * 0.06f, wp.y * 0.06f) * 3) { col = mix(c.col[i], col, 0.2f); mask[i] = std::max(mask[i], 0.5f); }
        break; }
      case 15: {   // cracked earth: sun-baked clay in plates
        const Vector2 w = worley(wp.x, wp.y * GROUND_Y, 9, 33);
        const Col clay = mix(rgb(0xc89a66), rgb(0xdcb680), cellHash(wp.x + w.x, wp.y, 9, 34) * 0.7f);
        col = (w.y - w.x) < 0.7f ? scale(clay, 0.66f) : mix(clay, lighten(clay, 0.12f), band(1 - w.x / 9, 0.7f));
        hh = (w.y - w.x) < 0.7f ? 0.8f : 2;
        break; }
      case 16: {   // scree: loose broken stone of every size on grit
        col = mix(mix(p.rock[1], dirtD, 0.4f), p.rock[0], inner);
        const float big = cellHash(wp.x, wp.y, 5.0f, 91);
        Col st = stones(wp, big > 0.5f ? 6.0f : 3.5f, p.rock[2], p.rock[1], col, big > 0.5f ? 1.3f : 0.9f, hh, 95);
        if (cellHash(wp.x, wp.y * GROUND_Y, 4.0f, 96) > 0.35f) col = st; else hh = 1;
        break; }
    }
    return col;
  }

  Col darkRoad(int style, Vector2 wp, float s, float t, float HW, float& hh) {
    const Col slate = p.dirt[0], slateD = p.dirt[1], bone = rgb(0xd8ceb8), ink = { 0.05f, 0.03f, 0.09f, 1 };
    if (style >= 10) { static const int TO_DARK[7] = { 2, 3, 6, 6, 1, 7, 8 }; style = TO_DARK[std::min(style - 10, 6)]; }   // a natural path in the dark world
    Col col = slate;
    switch (style) {
      default:
      case 0: { Vector2 w = worley(wp.x, wp.y * GROUND_Y, 11, 3); col = (w.y - w.x) < 0.9f ? rgb(0xb06aff) : mix(rgb(0x14121c), rgb(0x2a2638), band(1 - w.x / 11, 0.6f)); hh = 3; break; }
      case 1: col = stones(wp, 6, bone, scale(bone, 0.8f), scale(slateD, 0.6f), 1.1f, hh); break;
      case 2: col = stones(wp, 14, mix(slate, p.rock[0], 0.4f), slateD, ink, 1.4f, hh); if (fine.fbm(wp.x * 0.03f, wp.y * 0.03f) > 0.18f) { col = mix(col, ink, 0.8f); hh = 1; } break;
      case 3: col = mix(rgb(0x5c5a60), rgb(0x8a8790), band(std::sin(s * 0.3f + t * 0.25f) * 0.5f + 0.5f, 0.65f)); break;
      case 4: { col = mix(rgb(0x1c1a26), rgb(0x2a2636), fine.fbm(wp.x * 0.05f, wp.y * 0.05f) * 0.5f + 0.5f); float v = std::abs(fine.fbm(wp.x * 0.06f, wp.y * 0.06f)); if (v < 0.035f) col = rgb(0x6ff0ff); break; }
      case 5: { float plank = std::fmod(s, 12.0f), id = (hash64((uint64_t)(s / 12.0f) * 31ULL) & 255) / 255.f; Col rust = mix(rgb(0x6a3a24), rgb(0x8a4e2e), id);
                col = plank < 1.2f ? scale(rust, 0.4f) : rust; if (std::abs(std::abs(t) - HW * 0.7f) < 1.3f && std::fmod(s, 4.0f) < 1.4f) col = rgb(0xb0a090); hh = plank < 1.2f ? 1 : 3; break; }
      case 6: { col = mix(slate, slateD, fine.fbm(wp.x * 0.05f, wp.y * 0.05f) * 0.5f + 0.5f); float root = std::abs(std::sin(s * 0.18f + t * 0.4f + std::sin(s * 0.05f) * 3)); if (root < 0.12f) { col = rgb(0x2a1c18); hh = 4; } break; }
      case 7: col = mix(rgb(0x18161c), rgb(0x2c2a32), cellHash(wp.x, wp.y, 1.4f, 11)); hh = 1.2f; break;
      case 8: col = stones(wp, 10, p.rock[0], p.rock[1], ink, 3.0f, hh); break;
      case 9: { col = mix(rgb(0x14101c), rgb(0x221a30), fine.fbm(wp.x * 0.04f, wp.y * 0.04f) * 0.5f + 0.5f); float g = std::fmod(s, 22.0f);
                if (std::abs(t) < 5 && g > 6 && g < 16) { float u = (g - 6) / 10, v = t / 5; float glyph = std::min(std::abs(v - std::sin(u * 6.28f) * 0.6f), std::abs(u - 0.5f) * 3); if (glyph < 0.16f) col = rgb(0xc070ff); } break; }
    }
    return col;
  }

  // ---- Pond (organic ellipse) by style.
  void pond(Vector2 cc, float rx, float ry, int style) {
    Col deep = mix(p.waterDeep, p.waterShallow, 0.15f), shallow = p.waterShallow, edge = mix(p.waterShallow, p.foam, 0.45f), bank = p.sand;
    bool crackIce = false, stars = false, bubbles = false, motes = false, geode = false;
    if (world == World::Light) switch (style) {
      case 2: deep = rgb(0x173b55); shallow = rgb(0x2a5c78); edge = rgb(0x4f86a0); bank = shade(p.earth[1], 0.9f); break;
      case 3: deep = rgb(0x3f6a4a); shallow = rgb(0x5d8a5a); edge = rgb(0x86aa70); bank = p.dirt[1]; break;
      case 4: deep = rgb(0x1c7d8c); shallow = rgb(0x3fd0c8); edge = rgb(0xaaf6ee); bank = mix(p.pebble[0], rgb(0x9fe6ff), 0.3f); break;
      case 5: bank = p.rock[0]; break;
      case 6: deep = rgb(0x6a5032); shallow = rgb(0x8a6a44); edge = rgb(0xa88a5e); bank = rgb(0x5a4430); break;
      case 7: deep = rgb(0x9cc8de); shallow = rgb(0xc4e2ee); edge = rgb(0xeef8fc); bank = rgb(0xdde8ee); crackIce = true; break;
      case 9: deep = rgb(0x22a6b8); shallow = rgb(0x6fe0e0); edge = rgb(0xffffff); bubbles = true; break;
      default: break;
    }
    else switch (style) {
      default:
      case 0: deep = rgb(0x07040c); shallow = rgb(0x1a1028); edge = rgb(0x3a2458); bank = rgb(0x2a2632); break;
      case 1: deep = rgb(0x0c0e1c); shallow = rgb(0x1c2238); edge = rgb(0x8a94c0); bank = rgb(0x3a3c48); stars = true; break;
      case 2: deep = rgb(0x1c4a1a); shallow = rgb(0x4aa83a); edge = rgb(0xb8ff7a); bank = rgb(0x2c2a24); motes = true; break;
      case 3: deep = rgb(0x8a1c08); shallow = rgb(0xe0541a); edge = rgb(0xffc04a); bank = rgb(0x1c1414); bubbles = true; break;
      case 4: deep = rgb(0x0e1420); shallow = rgb(0x26324a); edge = rgb(0xb8c8e8); bank = rgb(0x30343c); crackIce = true; break;
      case 5: deep = rgb(0x050506); shallow = rgb(0x121214); edge = rgb(0x3a3a40); bank = rgb(0x24201c); bubbles = true; break;
      case 6: deep = rgb(0x0a1420); shallow = rgb(0x18283a); edge = rgb(0x5a7aa0); bank = rgb(0x2a2c34); motes = true; break;
      case 7: deep = rgb(0x24103a); shallow = rgb(0x5a2a8a); edge = rgb(0xd0a0ff); bank = rgb(0x8a6ac0); geode = true; break;
      case 8: deep = rgb(0x120a1c); shallow = rgb(0x2a1840); edge = rgb(0x6a4a90); bank = rgb(0x2a2632); bubbles = true; break;
      case 9: deep = rgb(0x060a24); shallow = rgb(0x101a44); edge = rgb(0x4a5aa8); bank = rgb(0x2c2e3a); stars = true; break;
    }
    region({ cc.x - rx * 1.3f, cc.y - ry * 1.4f, rx * 2.6f, ry * 2.8f }, [&](int, int, int i, Vector2 wp) {
      float qx = (wp.x - cc.x) / rx, qy = (wp.y - cc.y) / ry;
      float d = std::sqrt(qx * qx + qy * qy) + wob.fbm(wp.x * 0.03f, wp.y * 0.03f) * 0.16f;
      if (d > 1.14f) return;
      mask[i] = std::min(mask[i], smooth(1.08f, 1.14f, d));
      Col col;
      if (d > 1.06f) col = scale(c.col[i], 0.7f);
      else if (d > 0.97f) col = bank;
      else if (d > 0.9f) col = edge;
      else if (d > 0.62f) col = shallow;
      else col = deep;
      if (d <= 0.97f && qy < 0) col = mix(col, scale(col, 0.72f), band(-qy * (1.0f - d) * 3, 0.25f));
      if (crackIce && d < 0.95f) { Vector2 w = worley(wp.x, wp.y, 14, 3); if (w.y - w.x < 0.6f) col = lighten(edge, 0.5f); }
      if (stars && d < 0.85f && cellHash(wp.x * 3.1f, wp.y * 3.1f, 1.0f, 17) > 0.985f) col = rgb(0xffffff);
      if (geode && d > 0.86f && d < 1.0f) { float a = std::atan2(qy, qx); if (std::fmod(a * 9 + 20, 1.0f) < 0.5f) col = lighten(bank, 0.35f); }
      c.col[i] = col; c.hgt[i] = d > 0.97f ? (geode ? 5.0f : (style == 5 && world == World::Light) ? 4.0f : 1.5f) : 0;
    });
    auto atAngle = [&](float a, float rr) { return px({ cc.x + std::cos(a) * rx * rr, cc.y + std::sin(a) * ry * rr }); };
    if (world == World::Light && style == 5)
      for (int k = 0; k < 22; k++) { Vector2 q = atAngle(k / 22.f * TAU, 1.0f); celBlob(c, q.x, q.y, r.range(6, 9), r.range(4, 6), jit(r, p.rock[0], 0.06f), 6, 2, 0.3f); }
    int pads = world == World::Light ? (style == 1 ? 9 : style == 8 ? 6 : (style == 0 || style == 3) ? 2 : 0) : 0;
    for (int k = 0; k < pads; k++) {
      Vector2 q = atAngle(r.range(0, TAU), r.range(0.2f, 0.7f));
      float rad = r.range(11, 17);
      c.dab(q.x, q.y, rad, rad * 0.62f, B(scale(p.grass[0], 0.85f)));
      c.dab(q.x - rad * 0.2f, q.y - rad * 0.2f, rad * 0.55f, rad * 0.32f, B(p.grass[1]));
      if (style == 8 || r.chance(0.4f)) { c.dab(q.x + 2, q.y - 5, 6.5f, 4.5f, B(rgb(0xf4a6c0))); c.dab(q.x + 1, q.y - 7, 3.5f, 2.6f, B(rgb(0xfbd2e0))); c.dab(q.x + 2, q.y - 6, 1.6f, B(rgb(0xfff0c0))); }
    }
    if (world == World::Light && style == 4) for (int k = 0; k < 120; k++) { Vector2 q = atAngle(k / 120.f * TAU, 0.55f); c.dab(q.x, q.y, 1.4f, B(rgb(0xbff8ff))); }
    if (bubbles) for (int k = 0; k < 16; k++) { Vector2 q = atAngle(r.range(0, TAU), r.range(0, 0.6f)); float rr = r.range(1.5f, 4); c.dab(q.x, q.y, rr, B(lighten(edge, 0.4f))); c.dab(q.x - rr * 0.3f, q.y - rr * 0.3f, rr * 0.4f, B({ 1, 1, 1, 1 })); }
    if (motes) for (int k = 0; k < 18; k++) { Vector2 q = atAngle(r.range(0, TAU), r.range(0, 0.8f)); c.dab(q.x, q.y, r.range(1.2f, 2.4f), B(lighten(edge, 0.6f))); }
    if (!crackIce && !stars && !(world == World::Light && style == 6) && !(world == World::Dark && style == 5))
      for (int k = 0; k < 5; k++) {
        Vector2 q = px({ cc.x + r.range(-rx * 0.5f, rx * 0.5f), cc.y + r.range(-ry * 0.4f, ry * 0.4f) }); float len = r.range(8, 18);
        c.stroke({ { q.x, q.y }, { q.x + len, q.y } }, 1.1f, 0.8f, B(mix(edge, { 1, 1, 1, 1 }, 0.5f)));
      }
  }

  // ---- Terrain (docs/TERRAIN.md) -----------------------------------------------------------
  std::vector<uint8_t> tier;   // per texel: 0 low ground, 1 / 2 raised
  std::vector<float> face;     // per texel: 0 none, else 1 + how far down a cliff face (0 lip .. 1 foot)
  std::vector<uint8_t> faceN;  // tiers that face drops
  std::vector<float> foot;     // per texel: 1 right at the foot of a face, fading out below it
  std::vector<float> rdist, ru;   // rivers: ground px from the centreline, and along it
  std::vector<float> rhalf, rside, rcurv;   // rivers: local half-width, which side of the centreline, how the bend turns there
  std::vector<float> wd;                    // all open water: signed ground px from its edge (< 0 in it)

  // Which tier each texel is on, then (column by column, top to bottom) the cliff faces: a band
  // below every edge where the ground drops toward the camera, CLIFF world px per tier dropped.
  void tiers(const Map& m) {
    const int N = CW * CH;
    tier.assign(N, 0); face.assign(N, 0); faceN.assign(N, 0); foot.assign(N, 0);
    if (m.tierT[0] > 8) return;
    regionPar({ org.x, org.y, CW / gs, CH / gs }, [&](int, int, int i, Vector2 wp) { tier[i] = (uint8_t)m.tierAt(wp); });
    const float cl = Map::CLIFF * gs, fl = 16 * gs;
    jobs::parallelRows(0, CW - 1, [&](int x) {
      int last[3] = { -100000, -100000, -100000 }, faceEnd = -100000;
      for (int y = 0; y < CH; y++) {
        const int i = idx(x, y), b = tier[i];
        for (int a = 1; a <= b; a++) last[a] = y;
        bool on = false;
        for (int a = 2; a > b; a--) {
          const float t = (float)(y - last[a]);
          if (t <= cl * (a - b)) { face[i] = 1 + t / (cl * (a - b)); faceN[i] = (uint8_t)(a - b); on = true; break; }
        }
        if (on) faceEnd = y;
        else if (y - faceEnd < fl) foot[i] = 1 - (y - faceEnd) / fl;
      }
    });
  }

  // Raised ground: a lighter, drier top on every tier, and the land's slopes in the normals (the
  // valleys the roads and rivers run in, the rise toward the hills).
  void terrainTone(const Map& m, Rectangle w) {
    if (m.tierT[0] > 8 || tier.empty()) return;
    const bool light = world == World::Light;
    const Noise hn(subSeed(m.seed, 92));   // the same hills the field is made of, without the flattening (no creases)
    const float K = TW / TH, amp = 0.4f + 0.6f * m.hills;
    // the hills on a coarse grid (they are broad), their slope read back smoothly per texel
    const float G = 6;
    const int gw = (int)(w.width / G) + 3, gh = (int)(w.height / G) + 3;
    std::vector<float> hg((size_t)gw * gh);
    jobs::parallelRows(0, gh - 1, [&](int y) { for (int x = 0; x < gw; x++) hg[(size_t)y * gw + x] = hn.warped((w.x + (x - 1) * G) * 0.0024f, (w.y + (y - 1) * G) * 0.0024f * K, 1.1f, 3); });
    auto H = [&](float x, float y) {
      const float fx = (x - w.x) / G + 1, fy = (y - w.y) / G + 1;
      const int x0 = std::clamp((int)fx, 0, gw - 2), y0 = std::clamp((int)fy, 0, gh - 2);
      const float tx = clamp01(fx - x0), ty = clamp01(fy - y0);
      const float* f = &hg[(size_t)y0 * gw + x0];
      return lerpf(lerpf(f[0], f[1], tx), lerpf(f[gw], f[gw + 1], tx), ty);
    };
    regionPar(w, [&](int, int, int i, Vector2 wp) {
      const float e = 6;
      const float fx = H(wp.x + e, wp.y) - H(wp.x - e, wp.y);
      const float fy = H(wp.x, wp.y + e) - H(wp.x, wp.y - e);
      const float s = 55.0f * amp / (2 * e);
      c.nrm[i] = Vector3Normalize(Vector3Add(c.nrm[i], { -fx * s, fy * s * 0.7f, 0 }));
      const int t = tier[i];
      if (t == 0) return;
      Col col = c.col[i];
      col = light ? Col{ col.r * (1 + 0.22f * t), col.g * (1 + 0.14f * t), col.b * (1 + 0.02f * t), col.a }
                  : Col{ col.r * (1 + 0.16f * t), col.g * (1 + 0.12f * t), col.b * (1 + 0.22f * t), col.a };
      c.col[i] = col;
    });
  }

  // The faces themselves: layered rock (chalk on the downs, grey stone in the heights, earth in the
  // woods, ash-stone in the dark), cracked, darker toward the foot, a lip of grass hanging over the
  // top; scree and shade at the foot; a light crest along the back edge of each top.
  void cliffs(const Map& m, Rectangle w) {
    if (m.tierT[0] > 8 || face.empty()) return;
    const bool light = world == World::Light;
    Col hi, mid, lo;
    if (!light) { hi = rgb(0x6a6080); mid = rgb(0x4c4460); lo = rgb(0x2a2436); }
    else if (m.biome == Biome::Downs) { hi = rgb(0xeee8d8); mid = rgb(0xd2cab4); lo = rgb(0x9c9480); }
    else if (m.biome == Biome::Heights) { hi = lighten(p.rock[0], 0.15f); mid = mix(p.rock[0], p.rock[1], 0.5f); lo = scale(p.rock[1], 0.7f); }
    else if (m.biome == Biome::Grassland) { hi = lighten(p.dirt[2], 0.2f); mid = p.dirt[2]; lo = scale(p.dirt[1], 0.8f); }
    else { hi = lighten(mix(p.rock[0], p.dirt[2], 0.35f), 0.12f); mid = mix(p.rock[0], p.dirt[1], 0.45f); lo = scale(mix(p.rock[1], p.earth[1], 0.5f), 0.8f); }
    const Col lip = light ? scale(mix(p.grass[0], p.grass[2], 0.5f), 0.92f) : scale(p.grass[0], 0.9f);
    const float cl = Map::CLIFF;
    regionPar(w, [&](int x, int y, int i, Vector2 wp) {
      if (face[i] > 0) {
        const float f = face[i] - 1, n = (float)faceN[i];
        const float depth = f * cl * n;   // world px down from the lip
        // outward facing (from the field's slope): mostly toward the camera, some east or west
        const float gx = m.fieldRaw({ wp.x + 4, wp.y - depth }) - m.fieldRaw({ wp.x - 4, wp.y - depth });
        const float gy = (m.fieldRaw({ wp.x, wp.y - depth + 4 }) - m.fieldRaw({ wp.x, wp.y - depth - 4 })) / (TW / TH);
        Vector2 o = Vector2Normalize({ -gx, -gy });
        const float os = std::max(0.3f, o.y);
        // strata: wavy layers, alternating, with cracks running down
        const float wv = wob.fbm(wp.x * 0.02f, depth * 0.05f, 2);
        // rock in rounded chunks (each its own tone, lit along its upper left, dark in the fissures
        // between), taller than wide, under a band of soil
        const float qx = (wp.x + wv * 6) * 1.5f, qy = depth * 0.9f;   // chunks taller than wide: weathered columns, not paving
        const Vector2 wl = worley(qx, qy, 15, 45);
        const Vector2 wl2 = worley(qx - 2.2f, qy - 1.4f, 15, 45);   // the same cells, nudged toward the light
        const float chunk = clamp01(fine.fbm(qx * 0.05f, qy * 0.05f, 2) * 0.7f + 0.5f);
        Col col = mix(mid, hi, 0.15f + 0.5f * chunk);
        const float fis = wl.y - wl.x, fis2 = wl2.y - wl2.x;
        if (fis2 > fis + 1.0f && fis < 5) col = mix(col, hi, 0.55f);                     // lit rims (upper left of each chunk)
        if (fis < 1.3f) col = mix(col, lo, 0.85f);                                       // fissures
        else if (fis < 2.6f) col = mix(col, lo, 0.35f);
        col = mix(col, lo, std::pow(f, 1.4f) * 0.55f);                                  // darker toward the foot
        if (depth < 7 + wv * 3 && light) col = mix(col, mix(p.earth[1], p.dirt[1], 0.3f), 0.75f);   // soil under the turf
        col = scale(col, 1 + (o.x * 0.12f));                                            // east faces catch more light
        const float lipD = 2.2f + 2.0f * (fine.fbm(wp.x * 0.35f, 3.3f, 2) * 0.5f + 0.5f); // grass hanging over the lip
        if (depth < lipD) col = mix(lip, scale(lip, 0.75f), depth / lipD);
        else if (depth < lipD + 1.2f) col = scale(col, 0.7f);                           // its shadow on the rock
        c.col[i] = { col.r, col.g, col.b, c.col[i].a };
        const float bump = fine.fbm(wp.x * 0.15f, depth * 0.3f, 2) * 0.25f;
        c.nrm[i] = Vector3Normalize({ o.x * 0.6f + bump, -0.42f * os, 0.88f });
        c.hgt[i] = 2 + (1 - f) * cl * n * 0.8f;
        mask[i] = 0;
        return;
      }
      if (foot[i] > 0) {   // shade and scree at the foot
        const float k = foot[i];
        c.col[i] = scale(c.col[i], 1 - 0.38f * k * k);
        mask[i] = std::min(mask[i], 1 - k * k * 0.9f);
        if (k > 0.55f && cellHash(wp.x * 1.4f, wp.y * 1.9f, 2.6f, 43) > 1 - 0.5f * (k - 0.55f)) c.col[i] = mix(hi, lo, 0.3f + 0.5f * cellHash(wp.x, wp.y, 2.6f, 44));   // scree
        return;
      }
      const int t = tier[i];
      if (t == 0) return;
      // the grass lip catching the light along the front edge
      const int yf = std::min(CH - 1, y + (int)(1.5f * gs));
      if (face[idx(x, yf)] > 0) c.col[i] = lighten(c.col[i], 0.1f);
    });
    // the lower ground just behind a back edge lies in the rise's shade (soft, a few px deep)
    regionPar(w, [&](int x, int y, int i, Vector2) {
      if (face[i] > 0) return;
      for (int k = 1; k <= 5; k++) {
        const int yf = std::min(CH - 1, y + (int)(k * 1.2f * gs));
        if (tier[idx(x, yf)] > tier[i] && face[idx(x, yf)] == 0) { c.col[i] = scale(c.col[i], 0.8f + 0.035f * k); break; }
      }
    });
  }

  // Rivers: the distance to each centreline, rasterised segment by segment (only near it).
  void riverField(const Map& m) {
    const int N = CW * CH;
    rdist.assign(N, 1e9f); ru.assign(N, 0); rhalf.assign(N, 24); rside.assign(N, 0); rcurv.assign(N, 0);
    const float K = TW / TH;
    for (auto& rv : m.rivers) {
      const float reach = rv.half * 1.2f + 30;
      float acc = 0, total = 0;
      for (size_t s = 0; s + 1 < rv.line.size(); s++) total += groundDist(rv.line[s], rv.line[s + 1]);
      auto dirAt = [&](size_t s) { s = std::min(s, rv.line.size() - 2); return Vector2Normalize({ rv.line[s + 1].x - rv.line[s].x, (rv.line[s + 1].y - rv.line[s].y) * K }); };
      for (size_t s = 0; s + 1 < rv.line.size(); s++) {
        const Vector2 a = rv.line[s], b = rv.line[s + 1];
        const Vector2 d0 = dirAt(s >= 4 ? s - 4 : 0), d1 = dirAt(s + 4);
        const float curv = d0.x * d1.y - d0.y * d1.x;   // + turning one way, - the other
        const float segLen = groundDist(a, b);
        Rectangle bb = { std::min(a.x, b.x) - reach, std::min(a.y, b.y) - reach / K, std::fabs(a.x - b.x) + reach * 2, std::fabs(a.y - b.y) + reach * 2 / K };
        const Vector2 ga = { a.x, a.y * K }, ab = { b.x - a.x, (b.y - a.y) * K };
        const float ab2 = std::max(1e-5f, ab.x * ab.x + ab.y * ab.y);
        region(bb, [&](int, int, int i, Vector2 wp) {
          const Vector2 g = { wp.x - ga.x, wp.y * K - ga.y };
          const float t = clamp01((g.x * ab.x + g.y * ab.y) / ab2);
          const float dx = g.x - ab.x * t, dy = g.y - ab.y * t, d = std::sqrt(dx * dx + dy * dy);
          if (d < rdist[i]) {
            rdist[i] = d; ru[i] = acc + t * segLen;
            rhalf[i] = rv.half * (0.82f + 0.36f * clamp01((acc + t * segLen) / std::max(1.0f, total)));   // wider downstream
            rside[i] = (ab.x * g.y - ab.y * g.x) > 0 ? 1.0f : -1.0f; rcurv[i] = curv;
          }
        });
        acc += segLen;
      }
    }
  }

  // Open water: rivers and lakes as one surface (a river runs into a lake without a seam). Shallow
  // at the edges, deep in the middle; the current in short streaks; gravel bars on the inside of
  // a river's bends; the far (north) bank's drop shows; wet mud thinning into the grass.
  void water(const Map& m, Rectangle w) {
    if (m.rivers.empty() && m.lakes.empty()) return;
    riverField(m);
    const int N = CW * CH;
    wd.assign(N, 1e9f);
    std::vector<float> depthK(N, 0);
    regionPar(w, [&](int, int, int i, Vector2 wp) {
      float d = 1e9f, k = 0;
      if (rdist[i] < 1e8f && !m.lakes.empty() && m.lakeDist(wp) < -6) rdist[i] = 1e9f;   // in a lake the river is the lake
      if (rdist[i] < 1e8f) {
        const float h = rhalf[i] * (1 + 0.1f * wob.fbm(ru[i] * 0.012f, 1.7f, 2));
        d = rdist[i] - h;
        k = clamp01(-d / (h * 0.7f));
      }
      if (!m.lakes.empty()) {
        const float dl = m.lakeDist(wp) + wob.fbm(wp.x * 0.05f, wp.y * 0.05f, 2) * 3;
        if (dl < d) d = dl;
        k = std::max(k, clamp01(-dl / 90));
      }
      if (m.coast.side && m.seaDist(wp) < 0) d = 1e9f;   // the sea takes over at a river's mouth
      wd[i] = d; depthK[i] = k;
    });
    const bool light = world == World::Light;
    const Col deep = light ? mix(p.waterDeep, p.waterShallow, 0.05f) : rgb(0x0a0612);
    const Col shallow = light ? p.waterShallow : rgb(0x1e1430);
    const Col edge = light ? mix(p.waterShallow, p.foam, 0.45f) : rgb(0x46306a);
    const Col mud = light ? mix(p.earth[1], p.dirt[0], 0.3f) : rgb(0x2a2632);
    const Col gravel = light ? mix(p.pebble[0], p.sand, 0.4f) : rgb(0x4a4456);
    const Col bankFace = light ? scale(p.earth[1], 0.72f) : rgb(0x1c1824);
    regionPar(w, [&](int x, int y, int i, Vector2 wp) {
      const float d = wd[i];
      if (d > 18) return;
      const bool inner = rdist[i] < 1e8f && rside[i] * rcurv[i] > 0.05f && rdist[i] - rhalf[i] > -rhalf[i];
      if (d >= 0) {   // the bank: wet mud at the edge (gravel on an inside bend), thinning into the grass, never over a road
        const float k = (1 - smooth(1, 11, d + wob.fbm(wp.x * 0.06f, wp.y * 0.06f) * 4)) * mask[i];
        Col b = d < 4 ? scale(mud, 0.82f) : mud;
        if (inner) b = mix(b, gravel, clamp01(std::fabs(rcurv[i]) * 4));
        c.col[i] = mix(c.col[i], b, k * 0.8f);
        mask[i] = std::min(mask[i], smooth(2, 9, d));
        c.hgt[i] = std::min(c.hgt[i], 2.0f);
        return;
      }
      const float k = depthK[i];
      Col col = mix(mix(edge, shallow, smooth(0, 0.22f, k)), deep, smooth(0.32f, 1, k));
      if (inner && k < 0.45f && std::fabs(rcurv[i]) > 0.12f) {   // a gravel bar just under the surface on the inside of a bend
        const float g = (0.45f - k) / 0.45f * clamp01((std::fabs(rcurv[i]) - 0.12f) * 5);
        col = mix(col, mix(gravel, shallow, 0.35f), g * 0.8f);
      }
      if (rdist[i] < 1e8f && rdist[i] - rhalf[i] < 0) {   // the current, in short scattered streaks
        const float lane = rdist[i] / 6.0f, cu = ru[i] / (26 + 30 * cellHash(std::floor(lane), 0, 1, 52)) + cellHash(std::floor(lane), 1, 1, 53) * 7;
        const float fu = cu - std::floor(cu), fl = lane - std::floor(lane);
        if (fu < 0.5f && cellHash(std::floor(cu), std::floor(lane), 1, 51) > 0.93f) {   // a soft glint drifting with the current, brightest mid-length
          const float a = std::sin(fu / 0.5f * PIF) * (1 - std::fabs(fl - 0.5f) * 2.4f);
          if (a > 0) col = mix(col, light ? mix(p.foam, p.waterShallow, 0.3f) : edge, 0.2f * a);
        }
      } else if (cellHash(wp.x * 0.7f, wp.y * 2.1f, 1.4f, 63) > 0.997f) col = mix(col, light ? p.foam : edge, 0.4f);   // lake glints
      // the far bank's drop to the water (it faces the camera)
      const int yn = std::max(0, y - (int)(6 * gs));
      const float dn = wd[idx(x, yn)];
      if (dn > 0) {
        const float f = clamp01(1 - (float)(y - yn) / (6 * gs) + dn / 6);
        col = mix(scale(bankFace, 0.8f), bankFace, f);
        c.hgt[i] = 1 + 4 * f;
        c.nrm[i] = Vector3Normalize({ 0, -0.7f, 0.7f });
      } else { c.hgt[i] = 0; c.nrm[i] = N::top(); }
      c.col[i] = { col.r, col.g, col.b, c.col[i].a };
      mask[i] = 0;
    });
  }

  // Stones in the current (foam curling round them) and lily pads on still lake water.
  void waterDetails(const Map& m) {
    const bool light = world == World::Light;
    const float K = TW / TH;
    for (auto& rv : m.rivers)
      for (size_t s = 6; s + 6 < rv.line.size(); s += 6) {
        if (!r.chance(0.16f)) continue;
        const Vector2 a = rv.line[s], b = rv.line[s + 1];
        if (a.x < 10 || a.x > m.W - 10 || a.y < 10 || a.y > m.H - 10 || m.lakeDist(a) < 20 || m.seaDist(a) < 40) continue;
        bool nearBridge = false; for (auto& br : m.bridges) if (groundDist(a, br.pos) < br.len * 0.5f + 40) nearBridge = true;
        if (nearBridge) continue;
        const Vector2 t = Vector2Normalize({ b.x - a.x, (b.y - a.y) * K });
        const float off = r.range(-0.45f, 0.45f) * rv.half;
        const Vector2 at = { a.x - t.y * off, a.y + t.x * off / K };
        const Vector2 q = px(at);
        const float rad = r.range(5.0f, 9.0f) * gs;
        const Col foamC = light ? mix(p.foam, p.waterShallow, 0.4f) : rgb(0x5a4888);
        c.dab(q.x + t.x * rad * 1.3f, q.y + t.y / K * rad * 1.3f, rad * 1.6f, rad * 0.6f, B(withA(foamC, 0.35f), 0.4f));   // the wake, downstream
        c.dab(q.x, q.y + rad * 0.25f, rad * 1.15f, rad * 0.6f, B(withA(scale(p.waterDeep, 0.8f), 0.5f), 0.5f));          // its shadow in the water
        celBlob(c, q.x, q.y, rad, rad * 0.62f, light ? mix(p.rock[0], p.rock[1], 0.5f) : rgb(0x3a3448), 5, 0, 0.35f);
        c.dab(q.x - t.x * rad * 0.9f, q.y - t.y / K * rad * 0.9f, rad * 0.7f, rad * 0.25f, B(withA(foamC, 0.6f), 0.6f));   // the curl upstream
      }
    if (!light) return;
    for (auto& l : m.lakes) {
      const int pads = (int)(l.r / 12);
      for (int k = 0; k < pads; k++) {
        const float a = r.range(0, TAU), rr = m.lakeRadius(l, a) * r.range(0.62f, 0.9f);
        const Vector2 at = { l.c.x + std::cos(a) * rr, l.c.y + std::sin(a) * rr / K };
        if (at.x < 6 || at.x > m.W - 6 || at.y < 6 || at.y > m.H - 6) continue;
        const Vector2 q = px(at);
        const float rad = r.range(5, 8) * gs;
        c.dab(q.x, q.y, rad, rad * 0.62f, B(scale(p.grass[0], 0.85f)));
        c.dab(q.x - rad * 0.2f, q.y - rad * 0.2f, rad * 0.55f, rad * 0.32f, B(p.grass[1]));
        if (r.chance(0.3f)) { c.dab(q.x + 2, q.y - 5, 6.5f, 4.5f, B(rgb(0xf4a6c0))); c.dab(q.x + 1, q.y - 7, 3.5f, 2.6f, B(rgb(0xfbd2e0))); }
      }
    }
  }

  // Reeds in clumps along the river banks (not at the bridges or the roads).
  void riverReeds(const Map& m, std::vector<Blade>& out) {
    const bool light = world == World::Light;
    const Col rb = light ? scale(p.grass[2], 0.6f) : rgb(0x101828), rt = light ? p.grass[0] : rgb(0x3a5478);
    const float K = TW / TH;
    for (auto& l : m.lakes)   // reed beds in a few stretches of the shore
      for (int k = 0; k < (int)(l.r / 5); k++) {
        const float a = r.range(0, TAU);
        if (std::sin(a * 2 + l.shape) < 0.2f) continue;
        const float rr = m.lakeRadius(l, a) + r.range(-3, 3);
        Blade bl;
        bl.root = { l.c.x + std::cos(a) * rr, l.c.y + std::sin(a) * rr / K };
        if (bl.root.x < 4 || bl.root.x > m.W - 4 || bl.root.y < 4 || bl.root.y > m.H - 4 || m.roadDist(bl.root) < m.roadHalf + 10) continue;
        bl.height = r.range(18, 32); bl.width = r.range(2.6f, 3.6f); bl.lean = r.range(-4, 4);
        bl.base = toColor(rb); bl.tip = toColor(r.chance(0.3f) ? mix(p.dirt[1], p.foliage[0], 0.3f) : rt);
        out.push_back(bl);
      }
    for (auto& rv : m.rivers)
      for (size_t s = 2; s + 2 < rv.line.size(); s += 2) {
        const Vector2 a = rv.line[s], b = rv.line[s + 2];
        if (a.x < 4 || a.x > m.W - 4 || a.y < 4 || a.y > m.H - 4 || m.seaDist(a) < 60 || m.lakeDist(a) < rv.half + 10) continue;
        Vector2 t = Vector2Normalize({ b.x - a.x, (b.y - a.y) * K });
        bool skip = m.roadDist(a) < m.roadHalf + rv.half + 20;
        for (auto& br : m.bridges) if (groundDist(a, br.pos) < br.len * 0.5f + 30) skip = true;
        if (skip) continue;
        for (int side = -1; side <= 1; side += 2) {
          if (!r.chance(0.3f)) continue;
          const float off = rv.half + r.range(0, 4);
          const Vector2 c0 = { a.x - t.y * side * off, a.y + t.x * side * off / K };
          const int n = r.rangei(3, 6);
          for (int k = 0; k < n; k++) {
            Blade bl;
            bl.root = { c0.x + r.range(-5, 5), c0.y + r.range(-2, 2) };
            bl.height = r.range(16, 30); bl.width = r.range(2.6f, 3.6f); bl.lean = r.range(-4, 4);
            bl.base = toColor(rb); bl.tip = toColor(r.chance(0.3f) ? mix(p.dirt[1], p.foliage[0], 0.3f) : rt);
            out.push_back(bl);
          }
        }
      }
  }

  // The sea: beach, wet sand, the surf line, lines of breakers, shallows over deep water.
  void sea(const Map& m, Rectangle w) {
    if (!m.coast.side) return;
    const bool light = world == World::Light;
    const Col deep = light ? rgb(0x1d5a80) : rgb(0x05030a), shallow = light ? rgb(0x3d9cb6) : rgb(0x171030);
    const Col surf = light ? rgb(0x8ad6d6) : rgb(0x4a3a78), foam = light ? p.foam : rgb(0xa898d8);
    const Col sand = light ? (m.biome == Biome::Grassland ? lighten(p.dirt[2], 0.15f) : p.sand) : rgb(0x3a3640);
    const Col wet = light ? scale(mix(sand, p.dirt[1], 0.3f), 0.8f) : rgb(0x262230);
    std::vector<float> shore(CW);   // the shore line depends on x alone: once per column
    for (int x = 0; x < CW; x++) shore[x] = m.shoreY(org.x + (x + 0.5f) / gs);
    const float K = TW / TH;
    regionPar(w, [&](int x, int, int i, Vector2 wp) {
      const float s = (m.coast.side == 1 ? wp.y - shore[x] : shore[x] - wp.y) * K;
      if (s > 60) return;
      const float jag = wob.fbm(wp.x * 0.03f, wp.y * 0.05f, 2) * 6;
      if (s > 10) {   // the beach, its grass thinning into the sand
        const float k = 1 - smooth(30, 56, s + jag);
        c.col[i] = mix(c.col[i], s + jag < 22 ? scale(sand, 1 + fine.fbm(wp.x * 0.1f, wp.y * 0.1f, 2) * 0.05f) : mix(sand, c.col[i], 0.35f), k);
        mask[i] = std::min(mask[i], smooth(34, 58, s + jag));
        return;
      }
      Col col;
      const float swash = wob.fbm(wp.x * 0.012f, 5.1f, 2) * 4;
      if (s > 3 + swash) col = wet;
      else if (s > -2 + swash) col = foam;                                 // the surf line
      else {
        const float dd = -s;
        col = mix(mix(surf, shallow, smooth(2, 24, dd)), deep, smooth(30, 150, dd));
        for (int k = 0; k < 3; k++) {   // breakers: broken lines of foam lying along the shore
          const float at = 16 + k * 26 + wob.fbm(wp.x * 0.008f + k * 3, 1.3f, 2) * 6;
          if (std::fabs(dd - at) < 1.6f - k * 0.3f && wob.fbm(wp.x * 0.02f + k * 7, 2.7f, 2) > -0.05f + k * 0.12f) col = mix(col, foam, 0.75f - k * 0.18f);
        }
        if (cellHash(wp.x * 0.5f, wp.y * 1.6f, 1.2f, 61) > 0.996f) col = mix(col, foam, 0.6f);   // glints
        c.hgt[i] = 0;
      }
      c.col[i] = { col.r, col.g, col.b, c.col[i].a };
      mask[i] = 0;
    });
  }

  // Bridges: a wooden deck of planks on beams and posts, or a stone one with parapets, abutments at
  // both ends; the deck's side and its shadow show on the water below it.
  void bridges(const Map& m) {
    const bool light = world == World::Light;
    const float K = TW / TH;
    for (auto& br : m.bridges) {
      const Vector2 dg = Vector2Normalize({ br.dir.x, br.dir.y * K }), vg = { -dg.y, dg.x };
      const float L = br.len * 0.5f, hw = br.half, side = 7;
      auto local = [&](Vector2 wp) { const Vector2 g = { wp.x - br.pos.x, (wp.y - br.pos.y) * K }; return Vector2{ g.x * dg.x + g.y * dg.y, g.x * vg.x + g.y * vg.y }; };
      auto onDeck = [&](Vector2 wp) { const Vector2 q = local(wp); return std::fabs(q.x) < L && std::fabs(q.y) < hw; };
      const float R = L + hw + 20;
      const Col wood = light ? mix(p.trunk, p.dirt[1], 0.35f) : rgb(0x3a3044), woodD = scale(wood, 0.62f), woodL = lighten(wood, 0.18f);
      const Col stone = light ? mix(p.rock[0], p.pebble[0], 0.4f) : rgb(0x4a4458), stoneD = scale(stone, 0.68f), stoneL = lighten(stone, 0.15f);
      region({ br.pos.x - R, br.pos.y - R / K, R * 2, R * 2 / K + side }, [&](int, int, int i, Vector2 wp) {
        const Vector2 q = local(wp);
        const float au = std::fabs(q.x), av = std::fabs(q.y);
        if (au < L && av < hw) {
          Col col; float hh = 4;
          const float uu = q.x + L;
          if (au > L - 11) {   // abutments: cut stone blocks
            const float bx = std::floor(uu / 9), by = std::floor((q.y + hw) / 7);
            col = jitC(stone, cellHash(bx, by, 1, 71));
            if (std::fmod(uu, 9.0f) < 1 || std::fmod(q.y + hw + 100, 7.0f) < 1) col = stoneD;
            hh = 5;
          } else if (br.stone) {
            const Vector2 wl = worley(q.x, q.y, 9, 72);
            col = wl.y - wl.x < 1.0f ? stoneD : jitC(stone, cellHash(q.x, q.y, 9, 73));
            if (av > hw - 5) { col = (av > hw - 1.2f) ? stoneD : stoneL; hh = 9; }   // parapets
          } else {
            const float pl = uu / 6.5f, f = pl - std::floor(pl);
            col = jitC(wood, cellHash(std::floor(pl), 0, 1, 74));
            if (f < 0.13f) col = woodD;                                               // gaps between planks
            if ((av > hw - 9 && av < hw - 8) && f > 0.4f && f < 0.6f) col = scale(wood, 0.5f);   // nails
            if (av > hw - 4.5f) {                                                      // the side beams
              col = av > hw - 1.2f ? woodD : woodL; hh = 7;
              const float pp = uu / 24; if (pp - std::floor(pp) < 0.16f) { col = woodL; hh = 11; }   // posts
            }
          }
          c.col[i] = { col.r, col.g, col.b, c.col[i].a };
          c.hgt[i] = hh; c.nrm[i] = N::top(); mask[i] = 0;
          return;
        }
        // below the deck (toward the camera): its side, then its shadow on the water
        if (wd.empty() || wd[i] > 2) return;
        for (float t = 1; t <= side + 9; t += 1) {
          if (!onDeck({ wp.x, wp.y - t })) continue;
          if (t <= side) { const Col sc = br.stone ? (t < 2 ? stoneL : stoneD) : (t < 2 ? woodL : woodD); c.col[i] = { sc.r, sc.g, sc.b, c.col[i].a }; c.hgt[i] = 3 + (side - t); c.nrm[i] = Vector3Normalize({ 0, -0.78f, 0.62f }); }
          else c.col[i] = scale(c.col[i], 0.55f + 0.04f * (t - side));
          mask[i] = 0;
          break;
        }
      });
    }
  }
  static Col jitC(Col c, float h) { return scale(c, 0.9f + h * 0.2f); }

  // ---- Grass clumps over `area`, styled per position.
  void blades(std::vector<Blade>& out, Rectangle area, const std::function<int(float, float)>& styleAt, const std::function<float(float, float)>& density) {
    for (float wy = area.y + 2; wy < area.y + area.height - 1; wy += 4.6f)
      for (float wx = area.x + 2; wx < area.x + area.width - 2; wx += 6.4f) {
        float x = wx + r.range(-3.0f, 3.0f), y = wy + r.range(-2.2f, 2.2f);
        GrassStyle gs = grassStyle(world, styleAt(x, y));
        if (gs.spacing > 1 && r.f() > 1 / gs.spacing) continue;      // sparser styles
        int cx = cxOf(x), cy = cyOf(y);
        float m = mask[idx(cx, cy)] * density(x, y);
        if (m < 0.5f || r.f() > m) continue;
        float md = meadow.fbm(x * 0.012f, y * 0.012f * GROUND_Y) * 0.5f + 0.5f;
        if (md < 0.3f && r.chance(gs.clearings * 0.25f)) continue;   // rare clearings: the grass reads even
        Col g = c.col[idx(cx, cy)];
        Col baseC = gs.custom ? gs.base : scale(g, 0.72f);                                        // blades rise gently from the ground tone
        Col tipC = gs.custom ? gs.tip : mix(lighten(g, 0.08f), p.grassHi, gs.tipLight * 0.55f);
        int nb = r.rangei(gs.perClump[0], gs.perClump[1]);
        float hScale = (0.8f + md * 0.4f) * (m < 0.95f ? 0.6f : 1.0f);
        const float clumpHue = r.range(-0.035f, 0.035f);   // one tone per tuft, close to its neighbours: gradual, calm
        for (int k = 0; k < nb; k++) {
          float a = r.range(0, TAU), rr = r.range(0, gs.spread);
          Blade b;
          b.root = { x + std::cos(a) * rr, y + std::sin(a) * rr * 0.5f };
          b.height = r.range(gs.hMin, gs.hMax) * hScale * r.range(0.8f, 1.0f);
          // Scale: a figure is ~32 world px tall; grass stays below knee-to-hip height (soft cap
          // above 10 px) so it never swallows bushes, paths or the things walking on them.
          if (b.height > 10) b.height = 10 + (b.height - 10) * 0.45f;
          b.width = r.range(gs.wMin, gs.wMax) * 1.2f;
          b.lean = std::cos(a) * gs.lean * r.range(0.4f, 1.2f) + gs.bias * r.range(0.7f, 1.1f);   // clumps fan outward
          float hue = clumpHue + r.range(-0.01f, 0.01f);
          b.base = toColor(scale(baseC, 1 + hue));
          b.tip = toColor(scale(tipC, 1 + hue * 1.5f));
          if (r.chance(gs.flower * 0.4f)) { b.tip = toColor(mix(p.flowers[r.rangei(0, 3)], tipC, 0.3f)); b.height *= 1.1f; b.width *= 0.8f; }
          out.push_back(b);
        }
      }
  }

  // ---- Pixel tufts over `area`: one per jittered cell, styled per position, thinned by the grass
  // mask (road, flagstones, under objects) and by each style's sparseness / clearings.
  void tufts(std::vector<GroundData::TuftSeed>& out, Rectangle area, const std::function<int(float, float)>& styleAt, const std::function<float(float, float)>& density, float spacing = 1) {
    for (float wy = area.y; wy < area.y + area.height; wy += 6.0f * spacing)
      for (float wx = area.x + ((int)(wy / 6) % 2) * 5.0f * spacing; wx < area.x + area.width; wx += 10.0f * spacing) {
        float x = wx + r.range(-4.0f, 4.0f), y = wy + r.range(-2.5f, 2.5f);
        int st = styleAt(x, y);
        GrassStyle gs = grassStyle(world, st);
        if (gs.spacing > 1 && r.f() > 1 / gs.spacing) continue;
        int cx = cxOf(x), cy = cyOf(y);
        float dn = density(x, y), m = mask[idx(cx, cy)];
        if (m < 0.55f || r.f() > m || r.f() > dn) continue;   // density thins (graphics setting) without a hard cut-off
        float md = meadow.fbm(x * 0.012f, y * 0.012f * GROUND_Y) * 0.5f + 0.5f;
        if (md < 0.3f && r.chance(gs.clearings * 0.25f)) continue;
        if (r.chance(0.18f)) continue;                                 // let the painted ground breathe
        Col g = c.col[idx(cx, cy)];
        float lum = (g.r + g.g + g.b) / 3;                             // follow the zone's light/dark patches
        out.push_back({ { x, y }, (uint8_t)st, (uint8_t)r.rangei(0, 3), r.chance(0.5f), (uint8_t)std::clamp(200 + (int)((lum - 0.2f) * 160) + r.rangei(-10, 10), 170, 255) });
      }
  }

  void reeds(std::vector<Blade>& out, Vector2 cc, float rx, float ry, int n, Col base, Col tip, float hMin, float hMax) {
    for (int k = 0; k < n; k++) {
      float a = r.range(0, TAU);
      if (r.chance(0.4f) && std::sin(a) < 0) continue;
      float rr = r.range(0.92f, 1.04f);
      Blade b;
      b.root = { cc.x + std::cos(a) * rx * rr, cc.y + std::sin(a) * ry * rr };
      b.height = r.range(hMin, hMax); b.width = r.range(2.6f, 3.6f); b.lean = r.range(-4, 4);
      b.base = toColor(base); b.tip = toColor(r.chance(0.3f) ? mix(p.dirt[1], p.foliage[0], 0.3f) : tip);
      out.push_back(b);
    }
  }

  void upload(GroundLayer& layer, float ww, float wh) {
    Image a = c.albedoImage(), n = c.normalImage(0.6f);
    layer.albedo = LoadTextureFromImage(a); layer.normal = LoadTextureFromImage(n);
    UnloadImage(a); UnloadImage(n);
    // Mipmapped: the art-pixel buffer samples the painted ground averaged down to its pixel size
  // (no sparkling static from detail finer than one art pixel).
  for (Texture2D* t : { &layer.albedo, &layer.normal }) { GenTextureMipmaps(t); SetTextureFilter(*t, TEXTURE_FILTER_TRILINEAR); SetTextureWrap(*t, TEXTURE_WRAP_CLAMP); }
    layer.world = { 0, 0, ww, wh };
  }
};


} // namespace

void Ground::unload() {
  if (layer.albedo.id) UnloadTexture(layer.albedo);
  if (layer.normal.id) UnloadTexture(layer.normal);
  if (layer.outerAlbedo.id) UnloadTexture(layer.outerAlbedo);
  if (layer.outerNormal.id) UnloadTexture(layer.outerNormal);
  if (layer.bare.id) UnloadTexture(layer.bare);
  if (layer.bareN.id) UnloadTexture(layer.bareN);
  layer = {};
  grass.unload();
  tufts.unload();
  meadow.unload();
}

// The land around the play area: painted at the same resolution, with the same zones, grass and
// tufts as inside, so nothing changes at the play area's edge, the road running on west to where enemies come from,
// hills growing with distance.
static void paintOuter(GroundData& out, const Map& m, const Palette& p, const std::function<int(float, float)>& styleAt, float density) {
  const float OGS = 1.0f;   // the same texel size as the play area
  Rectangle R = { -OUTER_X, -OUTER_Y, m.W + OUTER_X * 2, m.H + OUTER_Y * 2 };
  Painter Q(p, m.world, (int)(R.width * OGS), (int)(R.height * OGS), subSeed(m.seed, 78), OGS, { R.x, R.y });
  auto clampStyle = [&](float x, float y) {
    float dx = std::max({ -x, x - m.W, 0.0f }), dy = std::max({ -y, y - m.H, 0.0f }) * (TW / TH);
    float d = std::sqrt(dx * dx + dy * dy) + Q.wob.fbm(x * 0.008f, y * 0.012f, 3) * 110;   // irregular, wide hand-over
    // carry the edge zones outward along wavy (noise-displaced) lines, never straight extrusions
    float jx = Q.wob.fbm(x * 0.009f, y * 0.013f, 3) * 140 * std::min(1.0f, d / 40), jy = Q.wob.fbm(x * 0.013f + 7, y * 0.009f, 3) * 90 * std::min(1.0f, d / 40);
    return styleAt(std::clamp(x + jx, 4.0f, m.W - 4), std::clamp(y + jy, 4.0f, m.H - 4));
  };
  Q.grassBase(R, clampStyle);
  Q.tiers(m);
  Q.terrainTone(m, R);
  Q.sea(m, R);
  Q.water(m, R);
  auto outside = [&](Vector2 w) { float dx = std::max({ -w.x, w.x - m.W, 0.0f }), dy = std::max({ -w.y, w.y - m.H, 0.0f }) * (TW / TH); return std::sqrt(dx * dx + dy * dy); };
  Q.relief(R, [&](Vector2 w) { return 3 + std::max(0.0f, outside(w) - 500) * 0.02f; });   // flat like the play area near it; gentle hills only far out
  Q.cliffs(m, R);
  out.outerAlbedo = Q.c.albedoImage(); out.outerNormal = Q.c.normalImage(0.6f);
  out.outer = R;
  // sparser tufts out there (inside the play area they come from the fine canvas)
  if (std::getenv("EW_TUFTS")) Q.tufts(out.tufts, R, clampStyle, [&](float x, float y) {
    if (x > -6 && x < m.W + 6 && y > -6 && y < m.H + 6) return 0.0f;
    float dx = std::max({ -x, x - m.W, 0.0f }), dy = std::max({ -y, y - m.H, 0.0f }) * (TW / TH);
    return density * (1 - smooth(800, 1100, std::sqrt(dx * dx + dy * dy)));   // as dense as inside, out to the far edge
  }, 1.0f);
}

GroundData paintGround(const Map& m, const Palette& p) { return paintGround(m, p, 1.0f); }

GroundData paintGround(const Map& m, const Palette& p, float density) {
  double t0 = GetTime();
  gProgress = 0;
  GroundData out;
  const float WW = m.W, WH = m.H;
  out.W = WW; out.H = WH;
  Painter P(p, m.world, (int)WW * GS, (int)WH * GS, subSeed(m.seed, 77));

  // Grass zones come from the level (painted in the editor or generated); the lookup is jittered
  // by noise so zone borders are organic, never cell-shaped.
  auto styleAt = [&](float x, float y) {
    float jx = P.wob.fbm(x * 0.012f, y * 0.012f) * 38, jy = P.wob.fbm(x * 0.012f + 9, y * 0.012f) * 26;
    return (int)m.zoneAt(x + jx, y + jy);
  };
  step(" g: painter alloc", 0.03f);
  P.grassBase({ 0, 0, WW, WH }, styleAt);
  step(" g: grassBase", 0.35f);
  P.tiers(m);
  step(" g: tiers", 0.38f);
  P.terrainTone(m, { 0, 0, WW, WH });
  step(" g: terrain tone", 0.4f);

  for (auto& pd : m.ponds) P.pond(pd.c, pd.rx, pd.ry, pd.style);
  // The load reveal's bare land (the ground without its roads, half size): what the roads changed is
  // taken back out of the finished ground, so every later step (shade, water, scorch) stays in it.
  const int bw = P.c.w / 2, bh = P.c.h / 2;
  auto half = [&](std::vector<Vector3>& o) {
    o.resize((size_t)bw * bh);
    for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) {
      const Col& a = P.c.col[(2 * y) * P.c.w + 2 * x]; const Col& b = P.c.col[(2 * y + 1) * P.c.w + 2 * x + 1];
      o[(size_t)y * bw + x] = { (a.r + b.r) * 0.5f, (a.g + b.g) * 0.5f, (a.b + b.b) * 0.5f };
    }
  };
  std::vector<Vector3> bareBefore, bareAfter;
  if (gWantBare) {
    half(bareBefore);
    out.bareN = GenImageColor(bw, bh, BLANK);   // its normals and heights, before the road's stones
    Color* px = (Color*)out.bareN.data;
    for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) {
      const int i = (2 * y) * P.c.w + 2 * x, X = 2 * x, Y = 2 * y;   // as Canvas::normalImage (bump 0.6), at half size
      auto H = [&](int hx, int hy) { hx = std::clamp(hx, 0, P.c.w - 1); hy = std::clamp(hy, 0, P.c.h - 1); return P.c.hgt[(size_t)hy * P.c.w + hx]; };
      const float gx = (H(X + 1, Y) - H(X - 1, Y)) * 0.5f, gy = (H(X, Y + 1) - H(X, Y - 1)) * 0.5f;
      Vector3 n = Vector3Normalize(Vector3Add(P.c.nrm[i], { -gx * 0.3f, gy * 0.3f, 0 }));
      if (n.z < 0.05f) { n.z = 0.05f; n = Vector3Normalize(n); }
      px[y * bw + x] = { (uint8_t)std::lround((n.x * 0.5f + 0.5f) * 255), (uint8_t)std::lround((n.y * 0.5f + 0.5f) * 255), (uint8_t)std::clamp((int)std::lround(P.c.hgt[i]), 0, 255), 255 };
    }
  }

  // Heartflame flagstones and the rifts' scorch (every entry and exit), then the roads over them so
  // each path runs right into its portal.
  {   // the road network: trunk + branches + junctions + Heartflame plazas as one surface
    std::vector<int> roadStyles(m.roadStyles.begin(), m.roadStyles.end());
    if (roadStyles.empty()) roadStyles.push_back(0);
    float T = 0; std::vector<float> acc = { 0 };
    for (size_t k = 0; k + 1 < m.roadLine.size(); k++) { T += groundDist(m.roadLine[k], m.roadLine[k + 1]); acc.push_back(T); }
    auto uAt = [&](Vector2 q) { size_t bi = 0; float bd = 1e9f; for (size_t k = 0; k < m.roadLine.size(); k++) { float d = groundDist(m.roadLine[k], q); if (d < bd) { bd = d; bi = k; } } return T > 0 ? acc[bi] / T : 0.5f; };
    std::vector<Painter::NetEdge> edges = { { &m.roadLine, 0, 1 } };
    if (m.roadLead.size() > 1) edges.push_back({ &m.roadLead, 0, 0 });   // the road runs on behind the spawn
    if (m.roadTail.size() > 1) edges.push_back({ &m.roadTail, 1, 1 });   // and on past the Heartflame
    for (size_t k = 0; k < m.roadRuns.size(); k++) if (m.roadRuns[k].size() > 1) edges.push_back({ &m.roadRuns[k], m.roadRunU[k], m.roadRunU[k] });   // the side entries' and exits' run-on
    std::vector<Painter::NetNode> nodes;
    for (auto& b : m.branches) {
      if (b.line.size() < 2) continue;
      Vector2 J = b.entry ? b.line.back() : b.line.front();
      float uj = uAt(J);
      edges.push_back({ &b.line, b.entry ? 0.0f : uj, b.entry ? uj : 1.0f });   // material continues through the junction
      nodes.push_back({ J, 6, false });
    }
    for (const Vector2 hc : m.hearts()) nodes.push_back({ hc, TW * 0.78f, true });
    P.network(edges, nodes, roadStyles, m.roadHalf, std::max(1.0f, T), m.widen);
    for (const Vector2 hc : m.hearts())   // no grass on the plaza itself
      P.region({ hc.x - TW, hc.y - TW / GROUND_Y, TW * 2, TW * 2 / GROUND_Y }, [&](int, int, int i, Vector2 w) { if (groundDist(w, hc) < TW * 0.74f) P.mask[i] = 0; });
  }
  if (gWantBare) half(bareAfter);
  step(" g: roads", 0.5f);
  P.sea(m, { 0, 0, WW, WH });
  P.water(m, { 0, 0, WW, WH });    // over the roads: where a road meets a river, a bridge carries it
  P.waterDetails(m);
  P.bridges(m);
  step(" g: water", 0.52f);
  for (const Vector2 rc : m.rifts()) {   // the scorch of each rift spreads over the start of its road
    if (m.spawnIsEdge()) break;            // they walk in from off screen: nothing stood there
    const bool light = m.world == World::Light;
    const float RX = light ? TW * 0.9f : TW * 1.3f;   // a ground circle (the ellipse rule)
    P.region({ rc.x - RX * 1.2f, rc.y - groundRY(RX) * 1.2f, RX * 2.4f, groundRY(RX) * 2.4f }, [&](int, int, int i, Vector2 w) {
      float d = groundDist(w, rc) / RX + P.wob.fbm(w.x * 0.04f, w.y * 0.04f) * 0.08f;
      if (d > 1) return;
      P.mask[i] = std::min(P.mask[i], smooth(0.7f, 1.0f, d));
      Col tint = light ? scale(mix(p.earth[1], p.dirt[1], 0.4f), 0.85f) : Col{ 0.16f, 0.1f, 0.22f, 1 };   // trodden earth / Gloam stain
      P.c.col[i] = mix(P.c.col[i], tint, smooth(1.0f, 0.55f, d) * (light ? 0.6f : 0.85f));
    });
  }
  step(" g: roads+rifts", 0.55f);
  // Trees and rocks: the grass is thin and trampled under them, darker in their shade.
  for (auto& pr : m.props) {
    float rad = pr.radius();
    if (rad <= 0) continue;
    // Things built or set on the ground (buildings, stones, relics, features) stand on bare earth:
    // no grass over their foot, a short fade just outside it, and the earth darker where it meets
    // them. Trees and bushes keep grass round them, thinning toward the trunk.
    const bool solid = pr.el == Element::Structure || pr.el == Element::Rock || pr.el == Element::Relic || pr.el == Element::Feature || pr.el == Element::Decor;
    P.region({ pr.pos.x - rad * 1.6f, pr.pos.y - rad, rad * 3.2f, rad * 2 }, [&](int, int, int i, Vector2 w) {
      float d = groundDist(w, pr.pos) / rad;
      if (d > 1.5f) return;
      if (solid) {
        P.mask[i] = std::min(P.mask[i], smooth(1.0f, 1.3f, d));
        P.c.col[i] = mix(scale(mix(P.c.col[i], p.earth[1], 0.22f), 0.9f), P.c.col[i], smooth(0.55f, 1.25f, d + P.wob.fbm(w.x * 0.08f, w.y * 0.08f) * 0.25f));   // faintly trodden earth at its foot, ragged-edged
      } else {
        P.mask[i] = std::min(P.mask[i], smooth(0.5f, 1.3f, d));
        P.c.col[i] = mix(scale(P.c.col[i], 0.8f), P.c.col[i], smooth(0.4f, 1.5f, d));
      }
    });
  }
  // Groves: where canopies crowd together the floor lies in deep shade. Each tree adds a soft disc
  // of shade; only overlap counts, so a lone tree changes nothing and a thicket darkens a lot.
  std::vector<float> grove(P.mask.size(), 0.0f);   // 0 open .. 0.55 deep shade (the grass darkens with it too)
  {
    std::vector<float>& acc = grove;
    for (auto& pr : m.props) {
      if (pr.el != Element::Tree && pr.el != Element::Conifer && pr.el != Element::Bush && pr.el != Element::Plant) continue;
      const float reach = std::max(pr.el == Element::Bush ? 34.0f : 60.0f, pr.radius() * 3.5f), wgt = pr.el == Element::Bush ? 0.5f : 1.0f;   // the canopy's spread, not the trunk's
      P.region({ pr.pos.x - reach, pr.pos.y - groundRY(reach), reach * 2, groundRY(reach) * 2 }, [&](int, int, int i, Vector2 w) {
        float d = groundDist(w, pr.pos) / reach;
        if (d < 1) acc[i] += wgt * (1 - d) * (1 - d) * (1 + 0.25f * P.wob.fbm(w.x * 0.03f, w.y * 0.03f));
      });
    }
    if (std::getenv("EW_TIME")) { float mx = 0; for (float v : acc) mx = std::max(mx, v); std::printf("grove shade: max overlap %.2f\n", mx); }
    const Col cool = m.world == World::Light ? Col{ 0.55f, 0.62f, 0.7f, 1 } : Col{ 0.5f, 0.45f, 0.65f, 1 };
    for (size_t i = 0; i < acc.size(); i++) {
      const float k = std::clamp((acc[i] - 1.15f) * 1.1f, 0.0f, 0.5f);   // overlap only: one tree alone peaks near 1.0-1.25
      if (k <= 0) continue;
      P.c.col[i] = mix(P.c.col[i], Col{ P.c.col[i].r * cool.r, P.c.col[i].g * cool.g, P.c.col[i].b * cool.b, 1 }, std::min(1.0f, k * 1.6f));
      P.c.col[i] = scale(P.c.col[i], 1 - k);
    }
    for (float& v : acc) v = std::clamp((v - 1.15f) * 1.1f, 0.0f, 0.5f);   // keep the shade itself for the grass
  }
  // Build plots: bare, trodden earth. No grass on them (a tower and its yard stand there), and it
  // thins back in over a soft edge.
  std::vector<std::pair<Vector2, float>> bare;   // plots, and the tent spots beside them (Map::clearPlots)
  for (const Vector2 sc : m.sites) bare.push_back({ sc, 44 });
  for (const Vector2 tc : m.tents) if (tc.x > 0) bare.push_back({ tc, 30 });
  for (const auto& [sc, R0] : bare) {
    const float R1 = R0 + 16;
    P.region({ sc.x - R1, sc.y - groundRY(R1), R1 * 2, groundRY(R1) * 2 }, [&](int, int, int i, Vector2 w) {
      float d = groundDist(w, sc) + P.wob.fbm(w.x * 0.05f, w.y * 0.05f) * 5;
      if (d > R1) return;
      P.mask[i] = std::min(P.mask[i], smooth(R0, R1, d));
    });
  }
  step(" g: prop shade", 0.6f);
  // No island rim: the play area's edge feathers into the land around it (painted coarser).
  P.relief({ 0, 0, WW, WH }, [](Vector2) { return 3.0f; });
  step(" g: relief", 0.68f);
  P.cliffs(m, { 0, 0, WW, WH });
  const float FEATHER = 24;
  P.regionPar({ 0, 0, WW, WH }, [&](int, int, int i, Vector2 w) {
    float e = std::min({ w.x, WW - w.x, w.y, WH - w.y });
    if (e < FEATHER) P.c.col[i].a = smooth(0, FEATHER, e + (P.wob.fbm(w.x * 0.05f, w.y * 0.05f) * 6));
  });
  step(" g: relief+feather", 0.7f);
  out.albedo = P.c.albedoImage(); out.normal = P.c.normalImage(0.6f);
  if (gWantBare) {
    std::vector<Vector3> fin; half(fin);
    out.bare = GenImageColor(bw, bh, BLANK);
    Color* px = (Color*)out.bare.data;
    for (size_t i = 0; i < fin.size(); i++) {
      // later steps either shade the road (the same hue, darker or lighter: carried onto the bare land)
      // or paint over it (water, a bridge: kept as painted)
      const Vector3 f = fin[i], af = bareAfter[i], bf = bareBefore[i];
      const float rx = f.x / std::max(af.x, 0.01f), ry = f.y / std::max(af.y, 0.01f), rz = f.z / std::max(af.z, 0.01f);
      const float hi = std::max({ rx, ry, rz }), lo = std::min({ rx, ry, rz });
      const bool same = std::fabs(f.x - af.x) + std::fabs(f.y - af.y) + std::fabs(f.z - af.z) < 0.004f;
      Vector3 o = same ? bf : (hi < lo * 1.35f + 0.02f ? Vector3Scale(bf, std::clamp((rx + ry + rz) / 3, 0.0f, 1.6f)) : f);
      px[i] = toColor({ o.x, o.y, o.z, 1 });
    }
  }
  step(" g: images", 0.8f);

  static const bool oldTufts = std::getenv("EW_TUFTS") != nullptr;   // the old sprite grass, to compare
  if (oldTufts) P.tufts(out.tufts, { 2, 2, WW - 4, WH - 4 }, styleAt, [&](float x, float y) {
    if (m.pondDist({ x, y }) < 1.08f) return 0.0f;
    return density;
  });
  else {
    // The meadow's field: per art pixel, how much grass grows (the painter's mask: none on roads,
    // plots, ponds, under props; thinner in bare patches and clearings), which style, the swell.
    const int FW = (int)(WW / ART_PX), FH = (int)(WH / ART_PX);
    out.field = GenImageColor(FW, FH, BLANK);
    auto* px = (unsigned char*)out.field.data;
    jobs::parallelRows(0, FH - 1, [&](int fy) {
      for (int fx = 0; fx < FW; fx++) {
        const float x = (fx + 0.5f) * ART_PX, y = (fy + 0.5f) * ART_PX;
        const int st = std::clamp(styleAt(x, y), 0, GRASS_STYLES - 1);
        const GrassStyle gs = grassStyle(m.world, st);
        float a = P.mask[P.idx(P.cxOf(x), P.cyOf(y))];
        if (m.pondDist({ x, y }) < 1.08f) a = 0;
        const float md = P.meadow.fbm(x * 0.012f, y * 0.012f * GROUND_Y) * 0.5f + 0.5f;
        if (md < 0.3f) a *= 1 - gs.clearings * 0.4f;
        unsigned char* q = px + (fy * FW + fx) * 4;
        const int tr = P.tier.empty() ? 0 : P.tier[P.idx(P.cxOf(x), P.cyOf(y))];
        q[0] = (unsigned char)std::clamp(a * 255.0f, 0.0f, 255.0f); q[1] = (unsigned char)(st + 32 * tr); q[2] = (unsigned char)(md * 255);
        q[3] = (unsigned char)(255 * (1 - grove[P.idx(P.cxOf(x), P.cyOf(y))]));   // grove shade: the grass darkens under crowded canopies
      }
    });
    for (int s = 0; s < GRASS_STYLES; s++) {
      const GrassStyle g = grassStyle(m.world, s);
      MeadowStyle ms;
      ms.hMin = g.hMin; ms.hMax = g.hMax; ms.spread = g.spread; ms.lean = g.lean; ms.bias = g.bias; ms.spacing = g.spacing;
      ms.flower = g.flower; ms.tipLight = g.tipLight; ms.width = (g.wMin + g.wMax) * 0.5f;
      ms.perClump[0] = g.perClump[0]; ms.perClump[1] = g.perClump[1];
      ms.custom = g.custom; ms.base = toColor(g.base); ms.tip = toColor(g.tip); ms.species = g.species;
      out.styles.push_back(ms);
    }
    out.grassHi = toColor(p.grassHi);
    out.tierLift = m.world == World::Light ? Vector3{ 0.16f, 0.11f, 0.02f } : Vector3{ 0.3f, 0.26f, 0.4f };
    for (int k = 0; k < 4; k++) out.flowers[k] = toColor(p.flowers[k]);
  }
  step(" g: tufts", 0.84f);
  paintOuter(out, m, p, styleAt, density);
  step(" g: outer", 0.92f);
  for (auto& pd : m.ponds) {
    int ps = pd.style;
    bool frozenOrHot = (m.world == World::Light && ps == 7) || (m.world == World::Dark && (ps == 3 || ps == 4 || ps == 5));
    if (frozenOrHot) continue;
    bool marsh = m.world == World::Light && ps == 3;
    Col rb = m.world == World::Light ? scale(p.grass[2], 0.6f) : rgb(0x101828), rt = m.world == World::Light ? p.grass[0] : rgb(0x3a5478);
    P.reeds(out.blades, pd.c, pd.rx * 0.98f, pd.ry * 0.98f, marsh ? 170 : (int)(pd.rx * 1.2f), rb, rt, 18, marsh ? 34 : 28);
  }
  P.riverReeds(m, out.blades);
  if (std::getenv("EW_NOGRASS")) out.blades.clear();   // profiling switch
  out.ms = (GetTime() - t0) * 1000;
  return out;
}

void Ground::upload(GroundData& d) {
  unload();
  layer.albedo = LoadTextureFromImage(d.albedo); layer.normal = LoadTextureFromImage(d.normal);
  UnloadImage(d.albedo); UnloadImage(d.normal);
  d.albedo = {}; d.normal = {};
  // Mipmapped: the art-pixel buffer samples the painted ground averaged down to its pixel size
  // (no sparkling static from detail finer than one art pixel).
  for (Texture2D* t : { &layer.albedo, &layer.normal }) { GenTextureMipmaps(t); SetTextureFilter(*t, TEXTURE_FILTER_TRILINEAR); SetTextureWrap(*t, TEXTURE_WRAP_CLAMP); }
  layer.world = { 0, 0, d.W, d.H };
  for (auto [img, tex] : { std::pair{ &d.bare, &layer.bare }, std::pair{ &d.bareN, &layer.bareN } })
    if (img->data) { *tex = LoadTextureFromImage(*img); UnloadImage(*img); *img = {}; SetTextureFilter(*tex, TEXTURE_FILTER_BILINEAR); SetTextureWrap(*tex, TEXTURE_WRAP_CLAMP); }
  if (d.outerAlbedo.data) {
    layer.outerAlbedo = LoadTextureFromImage(d.outerAlbedo); layer.outerNormal = LoadTextureFromImage(d.outerNormal);
    UnloadImage(d.outerAlbedo); UnloadImage(d.outerNormal); d.outerAlbedo = {}; d.outerNormal = {};
    for (Texture2D* t : { &layer.outerAlbedo, &layer.outerNormal }) { GenTextureMipmaps(t); SetTextureFilter(*t, TEXTURE_FILTER_TRILINEAR); SetTextureWrap(*t, TEXTURE_WRAP_CLAMP); }   // the same sampling as the play area: no seam
    layer.outer = d.outer;
  }
  stamp(" g: upload textures");
  grass.build(d.blades);
  layer.grass = &grass;
  if (d.field.data) {
    meadow.tierLift = d.tierLift;
    meadow.build(d.field, ART_PX, d.styles, d.grassHi, d.flowers);
    UnloadImage(d.field); d.field = {};
    meadow.density = density;
    layer.meadow = &meadow;
  }
  if (tuftAtlas && tuftIds && !d.tufts.empty()) {
    std::vector<TuftInst> ti;
    ti.reserve(d.tufts.size());
    for (auto& t : d.tufts) ti.push_back({ t.pos, tuftIds[t.style % GRASS_STYLES][t.variant % 4], t.flip, { t.shade, t.shade, t.shade, 255 } });
    tufts.build(ti, *tuftAtlas, tuftFrames);
    layer.tufts = &tufts;
  }
  stamp(" g: tuft meshes");
  paintMs = d.ms;
}

void Ground::build(const Map& m, const Palette& p) {
  if (worker.joinable()) worker.join();
  gWantBare = wantBare;
  GroundData d = paintGround(m, p, density);
  gWantBare = false;
  upload(d);
}

void Ground::buildAsync(const Map& m, const Palette& p) {
  if (running.load()) { pending = true; pendingMap = m; pendingPal = p; return; }   // coalesce
  if (worker.joinable()) worker.join();
  running = true; ready = false;
  auto mp = std::make_shared<Map>(m);
  float density = this->density;
  const bool bare = wantBare;
  worker = std::thread([this, mp, p, density, bare]() {
    gWantBare = bare;
    auto d = std::make_unique<GroundData>(paintGround(*mp, p, density));
    result = std::move(d);
    ready = true;
    running = false;
  });
}

bool Ground::poll() {
  bool uploaded = false;
  if (ready.load()) {
    if (worker.joinable()) worker.join();
    ready = false;
    if (result) { upload(*result); result.reset(); uploaded = true; }
  }
  if (pending && !running.load()) { pending = false; buildAsync(pendingMap, pendingPal); }
  return uploaded;
}

void Ground::buildSwatches(Element e, World w, const Palette& p, float cw, float ch) {
  unload();
  const float WW = cw * 5, WH = ch * 2;
  Painter P(p, w, (int)WW * GS, (int)WH * GS, 4242);
  auto cellStyle = [&](float x, float y) { int col = std::clamp((int)(x / cw), 0, 4), row = std::clamp((int)(y / ch), 0, 1); return row * 5 + col; };
  auto grassAt = [&](float x, float y) { return e == Element::Grass ? cellStyle(x, y) : (w == World::Dark ? 4 : 0); };   // quiet lawn under sprite sheets
  for (int i = 0; i < VARIANTS; i++) {
    Rectangle cell = { (i % 5) * cw, (i / 5) * ch, cw, ch };
    P.grassBase(cell, grassAt);
    if (e == Element::Road) {
      std::vector<Vector2> line;
      for (int k = 0; k <= 4; k++) { float t = k / 4.f; line.push_back({ cell.x + 10 + t * (cw - 20), cell.y + ch * 0.5f + std::sin(t * 3.0f) * ch * 0.22f }); }
      P.road(chaikin(line, 3), { i }, 15.0f);   // (the swatch sheet holds the first ten styles; the natural paths show in the level)
    }
    if (e == Element::Pond) P.pond({ cell.x + cw * 0.5f, cell.y + ch * 0.52f }, cw * 0.32f, ch * 0.3f, i);
    P.region({ cell.x, cell.y, cw, 1.2f }, [&](int, int, int k, Vector2) { P.c.col[k] = scale(P.c.col[k], 0.35f); P.mask[k] = 0; });
    P.region({ cell.x, cell.y, 1.2f, ch }, [&](int, int, int k, Vector2) { P.c.col[k] = scale(P.c.col[k], 0.35f); P.mask[k] = 0; });
  }
  P.upload(layer, WW, WH);
  std::vector<Blade> bl;
  for (int i = 0; i < VARIANTS; i++) {
    Rectangle cell = { (i % 5) * cw + 2, (i / 5) * ch + 2, cw - 4, ch - 4 };
    P.blades(bl, cell, grassAt, [](float, float) { return 1.0f; });
  }
  grass.build(bl);
  layer.grass = &grass;
}

} // namespace ew
