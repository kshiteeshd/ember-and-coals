#include "game/world/map.h"
#include "engine/core/mathx.h"
#include "engine/core/noise.h"
#include "engine/core/rng.h"
#include "raylib.h"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace ew {

float Prop::radius() const {
  static const float R[ELEMENTS] = { 20, 16, 12, 16, 30, 0, 0, 0, 34, 30, 10, 0, 0, 18, 40, 30, 16, 10 };
  return R[(int)el] * scale;
}

// ---------------------------------------------------------------- geometry
static Vector2 catmull(Vector2 p0, Vector2 p1, Vector2 p2, Vector2 p3, float t) {
  float t2 = t * t, t3 = t2 * t;
  return { 0.5f * (2 * p1.x + (-p0.x + p2.x) * t + (2 * p0.x - 5 * p1.x + 4 * p2.x - p3.x) * t2 + (-p0.x + 3 * p1.x - 3 * p2.x + p3.x) * t3),
           0.5f * (2 * p1.y + (-p0.y + p2.y) * t + (2 * p0.y - 5 * p1.y + 4 * p2.y - p3.y) * t2 + (-p0.y + 3 * p1.y - 3 * p2.y + p3.y) * t3) };
}

std::vector<Vector2> smoothLine(const std::vector<Vector2>& ctrl) {
  std::vector<Vector2> line;
  if (ctrl.size() < 2) return line;
  std::vector<Vector2> c = ctrl;
  c.insert(c.begin(), Vector2Subtract(Vector2Scale(c[0], 2), c[1]));
  c.push_back(Vector2Subtract(Vector2Scale(c[c.size() - 1], 2), c[c.size() - 2]));
  for (size_t i = 1; i + 2 < c.size(); i++) {
    float len = groundDist(c[i], c[i + 1]);
    int steps = std::max(4, (int)(len / 6));
    for (int s = 0; s < steps; s++) line.push_back(catmull(c[i - 1], c[i], c[i + 1], c[i + 2], s / (float)steps));
  }
  line.push_back(ctrl.back());
  return line;
}

// The road doesn't begin at the spawn or end at the Heartflame: it runs on past both, bending a
// little, until well beyond the edge of the map.
static std::vector<Vector2> runOn(const std::vector<Vector2>& L, bool fromStart, float W, float H) {
  std::vector<Vector2> out;
  const int n = (int)L.size();
  if (n < 3) return out;
  const int back = std::min(8, n - 1);
  Vector2 p = fromStart ? L[0] : L[n - 1], q = fromStart ? L[back] : L[n - 1 - back];
  Vector2 d = Vector2Normalize(Vector2Subtract(p, q));
  out.push_back(p);
  float turn = 0;
  for (int i = 0; i < 200; i++) {
    turn = turn * 0.9f + std::sin(i * 0.31f + p.x * 0.013f + p.y * 0.007f) * 0.018f;   // a slow, gentle wander
    const float c = std::cos(turn), s = std::sin(turn);
    d = { d.x * c - d.y * s, d.x * s + d.y * c };
    p = Vector2Add(p, Vector2Scale(d, 10));
    out.push_back(p);
    if (p.x < -420 || p.x > W + 420 || p.y < -320 || p.y > H + 320) break;
  }
  return out;
}

// How far a point is from the nearest edge of the map.
static float edgeGap(Vector2 p, float W, float H) { return std::min(std::min(p.x, W - p.x), std::min(p.y, H - p.y)); }

// A side road joins the trunk the way roads do: it swings round and merges at a shallow angle
// (a Y), instead of meeting it square. The editor's control points stay as placed: this bends only
// the derived line, adding one control point just before the junction when the approach is steep.
static std::vector<Vector2> mergeInto(std::vector<Vector2> c, const std::vector<Vector2>& trunk, bool entry, float half) {
  if (c.size() < 2 || trunk.size() < 4) return c;
  const Vector2 J = entry ? c.back() : c.front();
  size_t bi = 0; float bd = 1e9f;
  for (size_t i = 0; i < trunk.size(); i++) { float d = groundDist(trunk[i], J); if (d < bd) { bd = d; bi = i; } }
  if (bd > half * 1.5f) return c;   // it doesn't end on the trunk
  const size_t a = bi > 6 ? bi - 6 : 0, b = std::min(trunk.size() - 1, bi + 6);
  Vector2 t = Vector2Normalize(Vector2Subtract(trunk[b], trunk[a]));   // the trunk's way at the junction (toward the Heartflame)
  if (!entry) t = Vector2Negate(t);                                    // an exit leaves downstream: measure from its side
  const Vector2 prev = entry ? c[c.size() - 2] : c[1];
  const Vector2 in = Vector2Subtract(J, prev);                         // the side road's way into the junction
  const float L = Vector2Length(in);
  if (L < 60) return c;
  const float cosA = Vector2DotProduct(Vector2Scale(in, 1 / L), t);
  if (cosA > 0.8f) return c;                                           // already shallow
  const float cr = t.x * (prev.y - J.y) - t.y * (prev.x - J.x);
  const Vector2 n = cr > 0 ? Vector2{ -t.y, t.x } : Vector2{ t.y, -t.x };   // toward the side road's side
  const float k = std::min(L * 0.55f, half * 4.2f);
  const Vector2 m = Vector2Add(Vector2Subtract(J, Vector2Scale(t, k)), Vector2Scale(n, k * 0.42f));
  if (entry) c.insert(c.end() - 1, m); else c.insert(c.begin() + 1, Vector2Add(Vector2Add(J, Vector2Scale(t, -k)), Vector2Scale(n, k * 0.42f)));
  return c;
}

void Map::smoothRoad() {
  roadLine = smoothLine(roadCtrl);
  for (auto& b : branches) b.line = smoothLine(mergeInto(b.ctrl, roadLine, b.entry, roadHalf));
  // the road runs on off the map behind the spawn and past the Heartflame, when they stand near an
  // edge; a Heartflame in the middle of the land is where the road ends
  // (a designed level's ends sit on its play frame, well inside the world: they run on too, to the world's edge)
  const float fx = (W - DESIGN_W) * 0.5f, fy = (H - DESIGN_H) * 0.5f;
  auto nearEdge = [&](Vector2 p) {
    return edgeGap(p, W, H) < 420 || (designed && edgeGap({ p.x - fx, p.y - fy }, DESIGN_W, DESIGN_H) < 160);
  };
  roadLead = nearEdge(rift) ? runOn(roadLine, true, W, H) : std::vector<Vector2>{};
  roadTail = nearEdge(heart) ? runOn(roadLine, false, W, H) : std::vector<Vector2>{};
  roadRuns.clear(); roadRunU.clear();
  for (auto& b : branches) {
    if (b.line.size() < 3) continue;
    Vector2 end = b.entry ? b.line.front() : b.line.back();
    if (nearEdge(end)) { roadRuns.push_back(runOn(b.line, b.entry, W, H)); roadRunU.push_back(b.entry ? 0.0f : 1.0f); }
  }
}

Vector2 Map::nearestRoad(Vector2 p, Vector2* dir) const {
  float best = 1e9f; Vector2 bp = p;
  const float k = TW / TH;
  Vector2 g = { p.x, p.y * k };
  auto scan = [&](const std::vector<Vector2>& L) {
    for (size_t i = 0; i + 1 < L.size(); i++) {
      Vector2 a = { L[i].x, L[i].y * k }, b = { L[i + 1].x, L[i + 1].y * k };
      Vector2 ab = Vector2Subtract(b, a);
      float t = clamp01(Vector2DotProduct(Vector2Subtract(g, a), ab) / std::max(1e-5f, Vector2DotProduct(ab, ab)));
      float d = Vector2Distance(g, Vector2Add(a, Vector2Scale(ab, t)));
      if (d < best) { best = d; bp = Vector2Lerp(L[i], L[i + 1], t); if (dir) *dir = Vector2Subtract(L[i + 1], L[i]); }
    }
  };
  scan(roadLine);
  for (auto& b : branches) scan(b.line);
  if (!dir) { scan(roadLead); scan(roadTail); for (auto& r : roadRuns) scan(r); }   // keep things off the road's run-on too (not for facing: that is the playable road's)
  return bp;
}

float Map::roadDist(Vector2 p) const {
  Vector2 q = nearestRoad(p);
  return groundDist(p, q) - widenAt(widen, q);   // from the centreline, less any widening: wide stretches keep things further off
}

void Map::addPortal(Vector2 p, bool entry) {
  if (roadLine.size() < 4) return;
  // join / fork at the trunk point nearest the new portal, staying clear of the trunk's own ends
  size_t bi = roadLine.size() / 2; float bd = 1e9f;
  for (size_t i = roadLine.size() / 6; i < roadLine.size() * 5 / 6; i++) { float d = groundDist(roadLine[i], p); if (d < bd) { bd = d; bi = i; } }
  Vector2 J = roadLine[bi], mid = Vector2Lerp(J, p, 0.5f);
  // the portal's road leaves it straight into the land, from whichever edge it stands on
  const float dl = p.x, dr = W - p.x, dt = p.y, db = H - p.y, m = std::min(std::min(dl, dr), std::min(dt, db));
  const Vector2 in = m == dl ? Vector2{ 1, 0 } : m == dr ? Vector2{ -1, 0 } : m == dt ? Vector2{ 0, 1 } : Vector2{ 0, -1 };
  const Vector2 off = Vector2Add(p, Vector2Scale(in, 60));
  mid = Vector2Add(mid, Vector2Scale(in, 30));
  Branch b; b.entry = entry;
  if (entry) {
    extraRifts.push_back(p); b.portal = (int)extraRifts.size() - 1;
    b.ctrl = { p, off, mid, J };
  } else {
    extraHearts.push_back(p); b.portal = (int)extraHearts.size() - 1;
    b.ctrl = { J, mid, off, p };
  }
  branches.push_back(b);
  smoothRoad();
}

void Map::removePortal(int bi) {
  if (bi < 0 || bi >= (int)branches.size()) return;
  Branch b = branches[bi];
  branches.erase(branches.begin() + bi);
  auto& list = b.entry ? extraRifts : extraHearts;
  if (b.portal < (int)list.size()) list.erase(list.begin() + b.portal);
  for (auto& o : branches) if (o.entry == b.entry && o.portal > b.portal) o.portal--;
}

float Map::pondDist(Vector2 p) const {
  float best = 1e9f;
  for (auto& pd : ponds) { float qx = (p.x - pd.c.x) / pd.rx, qy = (p.y - pd.c.y) / pd.ry; best = std::min(best, std::sqrt(qx * qx + qy * qy)); }
  return best;
}

bool Map::buildable(Vector2 p, float r) const {
  if (p.x < r + 6 || p.x > W - r - 6 || p.y < r * 0.7f + 6 || p.y > H - r * 0.7f - 4) return false;
  if (roadDist(p) < roadHalf + r + 4) return false;
  if (pondDist(p) < 1.25f) return false;
  if (wetDist(p) < r * 0.8f + 8 || cliffAt(p, r * 0.6f + 6) || cliffAt({ p.x, p.y + r * 0.5f }, 4)) return false;
  if (heartDist(p) < 60 + r || riftDist(p) < 70 + r) return false;
  for (auto& pr : props) if (pr.radius() > 0 && groundDist(p, pr.pos) < pr.radius() + r) return false;
  return true;
}

// ---------------------------------------------------------------- grass zones
uint8_t Map::zoneAt(float x, float y) const {
  if (zones.empty()) return 0;
  int cx = std::clamp((int)(x / ZONE), 0, zw - 1), cy = std::clamp((int)(y / ZONE), 0, zh - 1);
  return zones[cy * zw + cx];
}

void Map::paintZone(Vector2 c, float radius, uint8_t style) {
  for (int y = 0; y < zh; y++)
    for (int x = 0; x < zw; x++) {
      Vector2 p = { (x + 0.5f) * ZONE, (y + 0.5f) * ZONE };
      if (groundDist(p, c) <= radius) zones[y * zw + x] = style;
    }
}

void Map::autoZones(const Selection& sel) {
  zw = (int)std::ceil(W / ZONE); zh = (int)std::ceil(H / ZONE);
  zones.assign(zw * zh, 0);
  Noise zn(subSeed(seed, 25)), zn2(subSeed(seed, 26));
  const auto& G = sel.list(Element::Grass);
  int lawn = -1, dry = -1;
  if (sel.world == World::Light) { for (int s : G) { if (s == 0) lawn = 0; if (s == 4) dry = 4; } }
  else { for (int s : G) { if (s == 0) dry = 0; if (s == 5) lawn = 5; } }
  std::vector<int> others;
  for (int s : G) if (s != lawn && s != dry) others.push_back(s);
  if (others.empty()) others = G;
  const BiomeProfile& B = ew::biome(biome);
  float mixSum = 0; for (float m : B.mix) mixSum += m;
  if (mixSum <= 0) mixSum = 1;
  const float longT = 0.55f - B.longGrass * 1.0f;   // 0.15 -> 0.4 (rare) .. 0.7 -> -0.15 (most open country)
  // Plains read as one even meadow: the biome's main grass everywhere ordinary (no pockets of other
  // kinds); only the grassland and the forest keep their mix of long and patchy grass.
   const bool uniform = biome == Biome::Meadow || biome == Biome::Downs || biome == Biome::Grassland;
   const int prairie = biome == Biome::Grassland ? G_PRAIRIE : biome == Biome::Heights ? G_TUSSOCK : G_GRASSLAND;
   const int MIXT[6] = { biome == Biome::Forest ? (int)G_MOSS : -1, G_SHORT, biome == Biome::Heights ? (int)G_TUSSOCK : (int)G_MEDIUM, G_PATCHY,
                         biome == Biome::Grassland ? G_GRASSLAND : biome == Biome::Heights ? G_TUSSOCK : G_LONG, prairie };   // the forest's moss floor; the heights' tussock
   int mainGrass = G_MEDIUM;
   {
     int best = 2; for (int i = 1; i < 6; i++) if (i != 3 && B.mix[i] > B.mix[best]) best = i;   // never patchy
     mainGrass = biome == Biome::Grassland ? G_PRAIRIE : MIXT[best];
  }
  for (int y = 0; y < zh; y++)
    for (int x = 0; x < zw; x++) {
      Vector2 p = { (x + 0.5f) * ZONE, (y + 0.5f) * ZONE };
      float n = zn.fbm(p.x * 0.006f, p.y * 0.006f * (TW / TH), 3);
      float dh = heartDist(p) / TW, dr = riftDist(p) / TW;
      int st;
      float rd = roadDist(p), wob = zn2.fbm(p.x * 0.03f, p.y * 0.03f, 2);
       if (lawn >= 0 && dh + n * 1.5f < 3.4f) st = biome == Biome::Grassland ? G_PRAIRIE_CUT : lawn;
      else if (dh + n * 1.5f < 2.6f) st = G_CUT;                                      // tended ground round the Heartflame
       else if (pondDist(p) < 1.45f + wob * 0.2f) st = biome == Biome::Grassland ? G_PRAIRIE_CUT : G_MUDDY;
       else if (std::min(riverDist(p), lakeDist(p)) < 18 + wob * 10) st = biome == Biome::Grassland ? G_PRAIRIE_CUT : G_MUDDY;   // river and lake banks
       else if (rd < roadHalf + 22 + wob * 10) st = biome == Biome::Grassland ? G_PRAIRIE_CUT : G_CUT;
      else if (dry >= 0 && dr + n * 2.0f + wob * 1.2f < 2.4f) st = dry;   // a small dry patch by the spawn
      else if (uniform) st = mainGrass;                                                // plains: one even meadow
       else if (rd > 150 + wob * 40 && n > longT) st = n > longT + 0.2f ? prairie : MIXT[4];  // open country away from the road
       else if (rd < roadHalf + 60 + wob * 20 && n < -0.2f) st = biome == Biome::Grassland ? G_GRASSLAND : G_MEDIUM;
      else {
        float u = clamp01(n * 0.95f + 0.5f + zn2.fbm(p.x * 0.021f, p.y * 0.021f, 2) * 0.25f);
        // the biome's grass mix: walk the weights to u
        float acc = 0, want = u * mixSum; int pick = 0;
        for (int i = 0; i < 6; i++) { acc += B.mix[i]; if (want <= acc) { pick = i; break; } pick = i; }
         if (MIXT[pick] >= 0) st = MIXT[pick];
        else { float v = clamp01(zn2.fbm(p.x * 0.011f + 7, p.y * 0.011f, 2) * 0.5f + 0.5f); st = others[std::clamp((int)(v * others.size()), 0, (int)others.size() - 1)]; }
      }
      zones[y * zw + x] = (uint8_t)st;
    }
  // Farms: one to three tilled fields (rectangles, rows running across the screen) in open country,
  // the crops by biome: the meadow grows wheat and maize (rice in a paddy by the water), the
  // grassland wheat, maize and sugarcane, the downs wheat. Anything standing in a field is cleared.
  if (sel.world == World::Light && (biome == Biome::Meadow || biome == Biome::Grassland || biome == Biome::Downs)) {
    Rng fr(subSeed(seed, 29));
    std::vector<int> crops = biome == Biome::Grassland ? std::vector<int>{ G_WHEAT, G_MAIZE, G_SUGARCANE }
                           : biome == Biome::Downs ? std::vector<int>{ G_WHEAT } : std::vector<int>{ G_WHEAT, G_MAIZE };
    const int want = fr.rangei(1, 3);
    std::vector<Rectangle> fields;
    for (int f = 0, tries = 0; f < want && tries < 260; tries++) {
      const float w = fr.range(110, 230) * (tries > 80 ? 0.75f : 1.0f), h = fr.range(70, 140) * (tries > 80 ? 0.75f : 1.0f);
      const float ox = (W - DESIGN_W) * 0.5f, oy = (H - DESIGN_H) * 0.5f;   // inside the view (the land beyond is rarely seen)
      const Rectangle rc = { fr.range(ox + 30, ox + DESIGN_W - 30 - w), fr.range(oy + 50, oy + DESIGN_H - 40 - h), w, h };
      const Vector2 c = { rc.x + w / 2, rc.y + h / 2 };
      bool ok = heartDist(c) > TW * 4 && riftDist(c) > TW * 3.5f;
      for (float yy = rc.y - 12; ok && yy <= rc.y + h + 12; yy += 12)
        for (float xx = rc.x - 12; ok && xx <= rc.x + w + 12; xx += 12)
          if (roadDist({ xx, yy }) < roadHalf + 22 || pondDist({ xx, yy }) < 1.2f || wetDist({ xx, yy }) < 14) ok = false;
      for (auto& s : sites) if (ok && s.x > rc.x - 60 && s.x < rc.x + w + 60 && s.y > rc.y - 50 && s.y < rc.y + h + 50) ok = false;
      for (auto& o : fields) if (ok && CheckCollisionRecs({ rc.x - 30, rc.y - 30, w + 60, h + 60 }, o)) ok = false;
      for (auto& pr : props) if (ok && pr.el == Element::Structure && CheckCollisionPointRec(pr.pos, { rc.x - 10, rc.y - 10, w + 20, h + 20 })) ok = false;
            if (!ok) continue;
      int crop = crops[(f + (int)(seed % 7)) % crops.size()];
      if (biome == Biome::Meadow && wetDist(c) < 260) crop = G_RICE;   // by the water: a paddy
      for (int y = 0; y < zh; y++)
        for (int x = 0; x < zw; x++) {
          Vector2 p = { (x + 0.5f) * ZONE, (y + 0.5f) * ZONE };
          if (CheckCollisionPointRec(p, rc)) zones[y * zw + x] = (uint8_t)crop;
        }
      std::erase_if(props, [&](const Prop& pr) { return pr.el != Element::Structure && CheckCollisionPointRec(pr.pos, { rc.x - 6, rc.y - 6, w + 12, h + 16 }); });
      fields.push_back(rc);
      f++;
    }
  }
  // Flower fields: one to three organic patches in open country (light world), the kind by biome.
  if (sel.world == World::Light && biome != Biome::Grassland) {
    Rng fr(subSeed(seed, 27));
    int kinds[2] = { G_TULIPS, G_POPPIES };
    if (biome == Biome::Grassland) { kinds[0] = G_SUNFLOWERS; kinds[1] = G_POPPIES; }
    else if (biome == Biome::Downs) { kinds[0] = G_HEATHER; kinds[1] = G_LAVENDER; }
    else if (biome == Biome::Forest) { kinds[0] = G_BLUEBELLS; kinds[1] = G_POPPIES; }   // bluebell carpets; poppies in the clearings
    else if (biome == Biome::Heights) { kinds[0] = G_ALPINE; kinds[1] = G_ALPINE; }
    const int want = fr.rangei(1, 3);
    for (int f = 0, tries = 0; f < want && tries < 80; tries++) {
      Vector2 c = { fr.range(W * 0.08f, W * 0.92f), fr.range(H * 0.1f, H * 0.9f) };
      const float R = fr.range(75, 140);
      if (roadDist(c) < R * 0.7f + roadHalf + 30 || heartDist(c) < TW * 3.5f || riftDist(c) < TW * 3 || pondDist(c) < 2.2f || wetDist(c) < R * 0.8f) continue;
      const int kind = kinds[f % 2 == 0 ? 0 : 1];
      for (int y = 0; y < zh; y++)
        for (int x = 0; x < zw; x++) {
          Vector2 p = { (x + 0.5f) * ZONE, (y + 0.5f) * ZONE };
          const float d = groundDist(p, c) / R + zn2.fbm(p.x * 0.02f + f * 7, p.y * 0.02f, 2) * 0.35f;
          if (d < 1 && roadDist(p) > roadHalf + 26) zones[y * zw + x] = (uint8_t)kind;
        }
      f++;
    }
  }
}

// ---------------------------------------------------------------- generation
bool Map::attempt(uint64_t sd, const Selection& sel) {
  Rng r(sd);
  roadCtrl.clear(); ponds.clear(); props.clear(); sites.clear(); branches.clear(); extraRifts.clear(); extraHearts.clear();
  const float M = 46;   // margin from the play area's edge
  // Any direction to any direction: the spawn on one edge (never the sea's), the Heartflame on the
  // far edge, a side edge (the road turns a corner), or in the middle of the land (the road winds in).
  std::vector<int> edges;   // 0 west, 1 north, 2 east, 3 south
  for (int e = 0; e < 4; e++) if (!((e == 1 && coast.side == 1) || (e == 3 && coast.side == 2))) edges.push_back(e);
  const float yTop = coast.side == 1 ? mTop : 0, yBot = coast.side == 2 ? H - mBot : H;
  auto onEdge = [&](int e, float lo, float hi) {
    const float t = r.range(lo, hi);
    switch (e) {
      case 0: return Vector2{ 70, lerpf(yTop + 160, yBot - 160, t) };
      case 1: return Vector2{ lerpf(260, W - 260, t), yTop + 80 };
      case 2: return Vector2{ W - 110, lerpf(yTop + 160, yBot - 160, t) };
      default: return Vector2{ lerpf(260, W - 260, t), yBot - 90 };
    }
  };
  const int ein = edges[(size_t)r.rangei(0, (int)edges.size() - 1)];
  rift = onEdge(ein, 0.2f, 0.8f);
  const float pick = r.range(0, 1);
  int eout = (ein + 2) % 4;                                  // across the land
  if (pick > 0.55f && pick < 0.8f) eout = (ein + (r.chance(0.5f) ? 1 : 3)) % 4;   // round a corner
  if (std::find(edges.begin(), edges.end(), eout) == edges.end()) eout = (ein + 2) % 4;
  if (std::find(edges.begin(), edges.end(), eout) == edges.end()) eout = edges[(size_t)r.rangei(0, (int)edges.size() - 1)];
  if (pick >= 0.8f) heart = { r.range(W * 0.38f, W * 0.62f), r.range(lerpf(yTop, yBot, 0.38f), lerpf(yTop, yBot, 0.62f)) };   // the heart of the land
  else heart = onEdge(eout, eout == (ein + 2) % 4 ? 0.15f : 0.25f, eout == (ein + 2) % 4 ? 0.85f : 0.75f);
  if (eout == ein && pick < 0.8f) return false;
  if (!meander(r, M)) return false;
  return finishAttempt(r, sel);
}

bool Map::meander(Rng& r, float M) {
  // Road: a meander from inside the rift to inside the Heartflame through 4-6 swinging control points.
  // The road leaves the spawn straight inland, then swings from side to side of the line from the
  // spawn to the Heartflame (wide bends: room for the wide road), and arrives heading for its edge.
  const float yLo = coast.side == 1 ? mTop - 40 : M * 0.6f, yHi = coast.side == 2 ? H - mBot + 40 : H - M * 0.6f;
  auto inward = [&](Vector2 p) {   // the way into the land from the nearest edge
    const float dl = p.x, dr = W - p.x, dt = p.y - (coast.side == 1 ? mTop : 0), db = (coast.side == 2 ? H - mBot : H) - p.y;
    const float m = std::min(std::min(dl, dr), std::min(dt, db));
    return m == dl ? Vector2{ 1, 0 } : m == dr ? Vector2{ -1, 0 } : m == dt ? Vector2{ 0, 1 } : Vector2{ 0, -1 };
  };
  const bool heartInland = edgeGap(heart, W, H) > 300;
  const Vector2 din = inward(rift), dout = heartInland ? Vector2Normalize(Vector2Subtract(heart, rift)) : Vector2Negate(inward(heart));
  const Vector2 A = Vector2Add(rift, Vector2Scale(din, 60)), B = Vector2Subtract(heart, Vector2Scale(dout, 70));
  roadCtrl.push_back(rift);
  roadCtrl.push_back(A);
  const Vector2 ax = Vector2Subtract(B, A);
  const float span = Vector2Length(ax);
  const Vector2 u = Vector2Scale(ax, 1 / std::max(1.0f, span)), v = { -u.y, u.x };
  const int n = heartInland ? r.rangei(3, 4) : r.rangei(3, 5);
  bool side = r.chance(0.5f);
  for (int i = 0; i < n; i++) {
    float t = (i + 1) / (float)(n + 1);
    Vector2 c = Vector2Add(A, Vector2Scale(u, span * t + r.range(-30, 30)));
    const float amp = r.range(0.22f, 0.36f) * std::max(span, W * 0.7f) * (heartInland ? 0.9f : 1.0f);
    c = Vector2Add(c, Vector2Scale(v, side ? amp : -amp));
    c.x = std::clamp(c.x, 150.0f, W - 200); c.y = std::clamp(c.y, yLo + 120, yHi - 110);
    side = !side;
    roadCtrl.push_back(c);
  }
  roadCtrl.push_back(B);
  roadCtrl.push_back(heart);
  smoothRoad();
  // Validate: long enough, stays on the island, never runs alongside itself.
  float len = 0;
  for (size_t i = 1; i < roadLine.size(); i++) len += groundDist(roadLine[i - 1], roadLine[i]);
  stats.roadLen = len;
  if (len < std::max(W * 1.2f, groundDist(rift, heart) * 1.45f)) { stats.failLen++; return false; }
  for (auto& p : roadLine) if (p.y < yLo || p.y > yHi || p.x < M * 0.6f || p.x > W - M * 0.6f) { stats.failEdge++; return false; }
  for (size_t i = 0; i < roadLine.size(); i += 3)
    for (size_t j = i + 24; j < roadLine.size(); j += 3)
      if (groundDist(roadLine[i], roadLine[j]) < roadHalf * 2 + 14) { stats.failSelf++; return false; }   // legs keep a verge between them

  // Extra entries merging into the trunk / exits forking from it (kept only if they stay clear of it).
  auto clearOfTrunk = [&](const Branch& b, bool skipStart) {
    size_t n = b.line.size();
    for (size_t i = skipStart ? n / 3 : 0; i < (skipStart ? n : n * 2 / 3); i++)
      for (size_t j = 0; j < roadLine.size(); j += 2)
        if (groundDist(b.line[i], roadLine[j]) < roadHalf * 2 + 30) return false;
    return true;
  };
  // a second entrance on another edge, far from the first; sometimes a second Heartflame
  auto edgeSpot = [&](Vector2 farFrom, float minD) {
    for (int k = 0; k < 40; k++) {
      const int e = r.rangei(0, 3);
      if ((e == 1 && coast.side == 1) || (e == 3 && coast.side == 2)) continue;
      const float t = r.range(0.15f, 0.85f);
      const float yt = coast.side == 1 ? mTop : 0, yb = coast.side == 2 ? H - mBot : H;
      Vector2 p = e == 0 ? Vector2{ 70, lerpf(yt + 160, yb - 160, t) } : e == 1 ? Vector2{ lerpf(260, W - 260, t), yt + 80 }
                : e == 2 ? Vector2{ W - 110, lerpf(yt + 160, yb - 160, t) } : Vector2{ lerpf(260, W - 260, t), yb - 90 };
      if (groundDist(p, farFrom) > minD && roadDist(p) > roadHalf * 2 + 160) return p;
    }
    return Vector2{ -1, -1 };
  };
  if (r.chance(0.55f)) {
    const Vector2 p = edgeSpot(rift, W * 0.45f);
    if (p.x > 0) { addPortal(p, true); if (!clearOfTrunk(branches.back(), false)) removePortal((int)branches.size() - 1); }
  }
  if (r.chance(0.3f) && !heartInland) {
    const Vector2 p = edgeSpot(heart, W * 0.45f);
    if (p.x > 0 && groundDist(p, rift) > W * 0.4f) { addPortal(p, false); if (!clearOfTrunk(branches.back(), true)) removePortal((int)branches.size() - 1); }
  }
  return true;
}

bool Map::finishAttempt(Rng& r, const Selection& sel) {
  const float M = 46;
  // Ponds: organic ellipses away from the road, the Heartflame and the rift.
  const auto& PL = sel.list(Element::Pond);
  const BiomeProfile& B = ew::biome(biome);
  int wantPonds = (int)std::lround(r.rangei(B.pondsMin, std::max(B.pondsMin, B.pondsMax)) * std::sqrt(W * H / (1280.0f * 528.0f)));
  // Sample spots, measure the free ground around each (road, Heartflame, rift, other ponds), and
  // fit each pond to the room it has: the meander leaves pockets between its bends.
  for (int k = 0; k < wantPonds; k++) {
    float bestR = 0; Vector2 bestC{};
    for (int tries = 0; tries < 240; tries++) {
      Vector2 c = { r.range(M + 40, W - M - 40), r.range(M + 24, H - M - 24) };
      float room = (roadDist(c) - roadHalf - 14) / 1.05f;
      room = std::min(room, heartDist(c) - 150);
      room = std::min(room, riftDist(c) - 130);
      room = std::min(room, std::min(c.x - M, W - M - c.x));
      room = std::min(room, std::min(c.y - M, H - M - c.y) * (TW / TH) / 0.62f);
      for (auto& o : ponds) room = std::min(room, groundDist(o.c, c) - o.rx - 40);
      room = std::min(room, seaDist(c) - 150);
      if (room > bestR) { bestR = room; bestC = c; }
    }
    if (bestR < 34) break;
    PondShape pd;
    pd.rx = std::min(bestR, r.range(48, 88)); pd.ry = groundRY(pd.rx) * r.range(OVAL_MIN, OVAL_MAX);   // the ellipse rule
    pd.c = bestC;
    pd.style = (uint8_t)PL[r.rangei(0, (int)PL.size() - 1)];
    ponds.push_back(pd);
  }
  return true;
}

void Map::biomeTidy() {
  if (world != World::Light) return;
  static const std::vector<int> LUSH_BUSH = { 0, 6 };   // the green grassland: round shrubs and grass clumps among the stone
  auto styles = [&](Element e) -> const std::vector<int>* { return lush && biome == Biome::Grassland && e == Element::Bush ? &LUSH_BUSH : biomeStyles(biome, e); };
  std::erase_if(props, [&](const Prop& p) { const auto* L = styles(p.el); return L && L->empty(); });
  for (auto& p : props) {
    const auto* L = styles(p.el);
    if (!L || std::find(L->begin(), L->end(), (int)p.style) != L->end()) continue;
    p.style = (uint8_t)(*L)[p.variant % L->size()];   // the biome's own kind of thing, in the same spot
  }
  if (leadEl >= 0) {   // one tree leads the level; the others grow in their own small groves (patches of
                       // ~220 px, warped so they are not squares), and a few lone strays of any kind
    const Element LE = leadEl ? Element::Conifer : Element::Tree;
    std::vector<std::pair<Element, int>> others;
    for (Element e : { Element::Tree, Element::Conifer })
      if (const auto* L = biomeStyles(biome, e)) for (int st : *L) if (!(e == LE && st == leadStyle)) others.push_back({ e, st });
    const Noise wn(subSeed(seed, 0x7ee));
    for (auto& p : props) {
      if ((p.el != Element::Tree && p.el != Element::Conifer) || others.empty()) continue;
      const float wx = p.pos.x + 90 * wn.fbm(p.pos.x * 0.004f, p.pos.y * 0.004f, 2), wy = p.pos.y + 90 * wn.fbm(p.pos.x * 0.004f + 17, p.pos.y * 0.004f, 2);
      const uint64_t cell = hash64(seed ^ ((uint64_t)(int64_t)std::floor(wx / 220) << 32) ^ (uint64_t)(uint32_t)(int32_t)std::floor(wy / 220));
      const uint64_t own = hash64(seed ^ ((uint64_t)(p.pos.x * 13) << 20) ^ (uint64_t)(p.pos.y * 7));
      if (own % 100 < 6) { auto [e, st] = others[(own >> 8) % others.size()]; p.el = e; p.style = (uint8_t)st; }   // a stray
      else if ((cell % 1000) < leadShare * 1000) { p.el = LE; p.style = (uint8_t)leadStyle; }
      else { auto [e, st] = others[(cell >> 16) % others.size()]; p.el = e; p.style = (uint8_t)st; }   // this patch's grove
    }
  }
  // the realm's great plants (11-25 and the beaches): a few landmark giants out in the open; palms along a beach
  if (designed && (biome == Biome::Forest || biome == Biome::Downs || biome == Biome::Heights) && !std::any_of(props.begin(), props.end(), [](const Prop& p) { return p.el == Element::Plant; })) {
    const auto* PL = biomeStyles(biome, Element::Plant);
    Rng r(subSeed(seed, 0x91a));
    auto clearAt = [&](Vector2 p, float room) {
      if (roadDist(p) < roadHalf + 80 || pondDist(p) < 1.25f || riverDist(p) < 40 || seaDist(p) < 30 || lakeDist(p) < 30) return false;
      for (auto& s : sites) if (groundDist(p, s) < 130) return false;
      for (auto& q : props) if (groundDist(p, q.pos) < room) return false;
      return true;
    };
    const Vector2 lo = { (W - DESIGN_W) * 0.5f + 40, (H - DESIGN_H) * 0.5f + 40 }, hi = { (W + DESIGN_W) * 0.5f - 40, (H + DESIGN_H) * 0.5f - 40 };
    for (int k = 0, n = 0, want = 4 + r.rangei(0, 2); k < 900 && n < want && PL && !PL->empty(); k++) {
      Vector2 p = { r.range(lo.x, hi.x), r.range(lo.y, hi.y) };
      const uint8_t st = (uint8_t)(*PL)[hash64(seed) % PL->size()];   // one kind of giant a level
      if (st == 9 && (ponds.empty() || pondDist(p) > 2.4f)) continue;   // the willow leans over the water
      if (!clearAt(p, 46)) continue;
      std::erase_if(props, [&](const Prop& q) { return (q.el == Element::Tree || q.el == Element::Conifer || q.el == Element::Bush) && groundDist(p, q.pos) < 46; });
      props.push_back({ Element::Plant, st, (uint8_t)r.rangei(0, 255), p, r.range(0.9f, 1.1f), r.chance(0.5f), r.range(0, TAU) }); n++;
    }
    if (coast.side)   // the beach: palms along the shore
      for (int k = 0, n = 0; k < 900 && n < 7; k++) {
        const float x = r.range(lo.x - 200, hi.x + 200);
        const float y = shoreY(x) + (coast.side == 1 ? 1 : -1) * r.range(40, 110) / (TW / TH);
        const Vector2 p = { x, y };
        if (!clearAt(p, 40)) continue;
        props.push_back({ Element::Plant, (uint8_t)(n % 3), (uint8_t)r.rangei(0, 255), p, r.range(0.85f, 1.1f), r.chance(0.5f), r.range(0, TAU) }); n++;
      }
  }
  // Wild plants (2026-12-13): small stands of the realm's own undergrowth (one kind leads, a few
  // others), and bulrushes along any water. Placed once; a saved layout keeps its own.
  if (!std::any_of(props.begin(), props.end(), [](const Prop& p) { return p.el == Element::Wild; })) {
    static const std::vector<int> W_MEADOW = { 5, 1, 9, 7 }, W_GRASS = { 7, 8, 2 }, W_FOREST = { 4, 0, 5, 9 }, W_DOWNS = { 7, 8, 1, 9 }, W_HEIGHTS = { 2, 3, 8, 7 };
    const auto& WL = biome == Biome::Forest ? W_FOREST : biome == Biome::Downs ? W_DOWNS : biome == Biome::Heights ? W_HEIGHTS : biome == Biome::Grassland ? W_GRASS : W_MEADOW;
    Rng r(subSeed(seed, 0x3d1));
    const Vector2 lo = { (W - DESIGN_W) * 0.5f - 60, (H - DESIGN_H) * 0.5f - 40 }, hi = { (W + DESIGN_W) * 0.5f + 60, (H + DESIGN_H) * 0.5f + 40 };
    auto clear = [&](Vector2 p, bool wet) {
      if (p.x < 30 || p.y < 30 || p.x > W - 30 || p.y > H - 30 || roadDist(p) < roadHalf + 34 || seaDist(p) < 24) return false;
      if (!wet && (pondDist(p) < 1.15f || riverDist(p) < 16 || lakeDist(p) < 16)) return false;
      if (heartDist(p) < TW * 2.5f || riftDist(p) < TW * 2) return false;
      for (auto& s : sites) if (groundDist(p, s) < 80) return false;
      for (auto& q : props) if (groundDist(p, q.pos) < (q.el == Element::Wild ? 15 : 24)) return false;
      return true;
    };
    auto stand = [&](Vector2 c, int st, int n, float spread, bool wet) {
      for (int k = 0, got = 0; k < n * 6 && got < n; k++) {
        const float a = r.range(0, TAU), d = r.range(0, spread);
        const Vector2 p = { c.x + std::cos(a) * d, c.y + std::sin(a) * d / (TW / TH) };
        if (wet && !(pondDist(p) < 1.3f || riverDist(p) < 22 || lakeDist(p) < 22)) continue;   // the rushes keep to the bank
        if (!clear(p, wet)) continue;
        props.push_back({ Element::Wild, (uint8_t)st, (uint8_t)r.rangei(0, 255), p, r.range(0.85f, 1.15f), r.chance(0.5f), r.range(0, TAU) }); got++;
      }
    };
    const int lead = WL[hash64(seed ^ 0x3d1) % WL.size()];
    for (int k = 0, n = 0, want = 6 + r.rangei(0, 3); k < 600 && n < want; k++) {
      const Vector2 c = { r.range(lo.x, hi.x), r.range(lo.y, hi.y) };
      if (!clear(c, false)) continue;
      const int st = r.chance(0.55f) ? lead : WL[r.rangei(0, (int)WL.size() - 1)];
      stand(c, st, st == 0 || st == 1 || st == 4 ? r.rangei(1, 2) : r.rangei(2, 4), 34, false); n++;   // snags, boulders, tree ferns stand alone or in pairs
    }
    for (int k = 0, n = 0; k < 900 && n < 5 && biome != Biome::Grassland; k++) {   // bulrushes along the water's edge
      const Vector2 c = { r.range(lo.x, hi.x), r.range(lo.y, hi.y) };
      const float pd = pondDist(c), rd = std::min(riverDist(c), lakeDist(c));
      if (!((pd > 0.95f && pd < 1.25f) || (rd > 2 && rd < 18))) continue;
      stand(c, 6, r.rangei(2, 4), 26, true); n++;
    }
  }
  if (biome == Biome::Grassland && !std::any_of(props.begin(), props.end(), [](const Prop& p) { return p.el == Element::Structure && p.style == 3 && p.variant == 77; })) {
    Rng r(subSeed(seed, 0x4a7));   // haystacks out in the open, well off the road and the plots
    for (int k = 0, n = 0; k < 400 && n < 3; k++) {
      Vector2 p = { r.range(80, W - 80), r.range(90, H - 40) };
      if (roadDist(p) < roadHalf + 70 || pondDist(p) < 1.3f) continue;
      bool clear = true;
      for (auto& s : sites) if (groundDist(p, s) < 110) clear = false;
      for (auto& q : props) if (groundDist(p, q.pos) < 70) clear = false;
      if (!clear) continue;
      props.push_back({ Element::Structure, 3, 77, p, r.range(0.85f, 1.0f), r.chance(0.5f), 0 }); n++;
    }
  }
}

void Map::scatter(uint64_t sd, const Selection& sel) {
  Rng r(subSeed(sd, 3));
  Noise wood(subSeed(sd, 13)), groves(subSeed(sd, 14));
  const BiomeProfile& B = ew::biome(biome);
  auto woodAt = [&](Vector2 p) { return wood.fbm(p.x * 0.0045f, p.y * 0.0045f * (TW / TH)); };
  // The grove threshold that puts B.wood of the play area under trees (a quantile of the field).
  float woodT;
  {
    std::vector<float> f;
    for (float y = 20; y < H; y += 24) for (float x = 10; x < W; x += 24) f.push_back(woodAt({ x, y }));
    std::sort(f.begin(), f.end());
    const float wood = biome == Biome::Grassland ? 0.0f : design && design->wood >= 0 ? design->wood : B.wood;
    float q = std::clamp(1 - wood, 0.0f, 1.0f);
    woodT = wood <= 0.001f ? 9.0f : f[std::min(f.size() - 1, (size_t)(q * f.size()))];
  }
  auto pickStyle = [&](Element e) { const auto& L = sel.list(e); return (uint8_t)L[r.rangei(0, (int)L.size() - 1)]; };
  auto free = [&](Vector2 p, float clearance) {
    if (p.x < 18 || p.x > W - 18 || p.y < 22 || p.y > H - 6) return false;
    if (roadDist(p) < roadHalf + clearance) return false;
    if (pondDist(p) < 1.15f) return false;
    if (wetDist(p) < clearance * 0.5f + 6 || cliffAt(p, 6)) return false;   // rivers, the sea, cliff faces
    if (heartDist(p) < 125 || riftDist(p) < 150) return false;   // open ground round the spawn    // keep the Heartflame clearing open
    for (auto& b : branches) if (!b.line.empty() && groundDist(p, b.entry ? b.line.back() : b.line.front()) < 70) return false;   // junctions stay open
    return true;
  };
  auto spaced = [&](Vector2 p, float minD) { for (auto& pr : props) if (groundDist(p, pr.pos) < minD) return false; return true; };
  // Open clearings (readable ground for towers) and one landmark site per level.
  std::vector<std::pair<Vector2, float>> clear;
  for (int k = 0, n = r.rangei(2, 3); k < 200 && (int)clear.size() < n; k++) {
    Vector2 c = { r.range(140, W - 220), r.range(70, H - 50) };
    if (roadDist(c) < roadHalf + 30 || roadDist(c) > roadHalf + 120 || pondDist(c) < 1.6f || heartDist(c) < 160 || wetDist(c) < 60) continue;
    bool ok = true; for (auto& o : clear) if (groundDist(o.first, c) < 260) ok = false;
    if (ok) clear.push_back({ c, r.range(55, 80) });
  }
  if (design) for (auto& pr : design->props) clear.push_back({ pr.pos, pr.radius() + 26 });   // landmarks keep their ground
  // Build sites: plots beside the road, alternating sides, evenly along it, kept clear of water, the
  // Heartflame, the spawn and junctions, never closer than a tower's width to each other. Trees and
  // rocks keep off them (they join the clearings list). Designed levels place their own.
  if (design) {}   // a designed level's plots: set by buildDesigned (and stepped back off the road)
  else {
    sites.clear();
    const float off = roadHalf + 56, gap = 150;
    std::vector<Vector2> line = roadLine;
    for (auto& b : branches) line.insert(line.end(), b.line.begin(), b.line.end());
    float acc = 60; int side = 1;
    for (size_t i = 1; i < roadLine.size(); i++) {
      Vector2 a = roadLine[i - 1], b = roadLine[i];
      acc += groundDist(a, b);
      if (acc < gap) continue;
      Vector2 t = Vector2Normalize(Vector2Subtract(b, a));
      for (int tries = 0; tries < 2; tries++, side = -side) {
        Vector2 n = { -t.y * side, t.x * side };
        Vector2 c = { b.x + n.x * off, b.y + n.y * off * (TH / TW) };
        if (c.x < 50 || c.x > W - 50 || c.y < 50 || c.y > H - 30) continue;
        if (roadDist(c) < roadHalf + 30 || pondDist(c) < 1.5f || heartDist(c) < 120 || riftDist(c) < 150) continue;
        if (wetDist(c) < 50 || cliffAt(c, 30) || cliffAt({ c.x, c.y + 24 }, 0)) continue;
        bool ok = true; for (auto& s : sites) if (groundDist(s, c) < 120) ok = false;
        for (auto& br : branches) if (!br.line.empty() && groundDist(c, br.entry ? br.line.back() : br.line.front()) < 80) ok = false;
        if (!ok) continue;
        sites.push_back(c); acc = 0; side = -side; break;
      }
    }
  }
  const size_t plotFrom = clear.size();
  for (auto& s : sites) clear.push_back({ s, 70 });   // a plot keeps room for its tower and the tower's yard
  Vector2 site{ -1, -1 };
  for (int k = 0; k < (design ? 0 : 300); k++) {   // designed levels bring their own landmarks
    Vector2 c = { r.range(160, W - 240), r.range(80, H - 60) };
    if (roadDist(c) < roadHalf + 60 || pondDist(c) < 1.8f || heartDist(c) < 220 || riftDist(c) < 200 || wetDist(c) < 80 || cliffAt(c, 50)) continue;
    bool ok = true; for (auto& o : clear) if (groundDist(o.first, c) < o.second + 70) ok = false;
    if (ok) { site = c; break; }
  }
  auto open = [&](Vector2 p, float pad) {
    for (auto& o : clear) if (groundDist(o.first, p) < o.second + pad) return false;
    return !(site.x > 0 && groundDist(site, p) < 70 + pad);
  };
  // Each grove region (low-frequency cells) has a dominant tree and conifer style.
  auto groveStyle = [&](Vector2 p, Element e) {
    int cell = (int)std::floor(p.x / 220) * 31 + (int)std::floor(p.y / 180) * 7 + (e == Element::Conifer ? 13 : 0);
    const auto& L = sel.list(e);
    return (uint8_t)L[(hash64((uint64_t)cell ^ sd) % L.size())];
  };
  // Trees: Poisson-style dart throwing inside the forest density field.
  for (int k = 0; k < 1700 * W * H / (1280.0f * 528.0f); k++) {
    Vector2 p = { r.range(10, W - 10), r.range(20, H - 6) };
    float f = woodAt(p);
    if (f < woodT || !free(p, 34) || !open(p, 0) || !spaced(p, B.treeGap + std::max(0.0f, 0.15f - (f - woodT)) * 40)) continue;   // denser toward the heart of a wood
    Prop pr;
    pr.el = r.chance(B.conifer) ? Element::Conifer : Element::Tree;
    pr.style = r.chance(0.78f) ? groveStyle(p, pr.el) : pickStyle(pr.el);
    pr.variant = (uint8_t)r.rangei(0, 255); pr.pos = p; pr.scale = r.range(0.85f, 1.15f); pr.flip = r.chance(0.5f); pr.phase = r.range(0, TAU);
    props.push_back(pr);
  }
  // Lone trees out in the open: shade trees in a meadow, wind-bent pines on the downs.
  const float areaK = W * H / (1280.0f * 528.0f) * (design ? design->clutter : 1.0f);   // biome counts are tuned per 1280x528 of land
  for (int k = 0, n = 0; biome != Biome::Grassland && k < 400 * areaK && n < B.loneTrees * areaK; k++) {
    Vector2 p = { r.range(60, W - 60), r.range(50, H - 20) };
    if (woodAt(p) > woodT - 0.08f || !free(p, 46) || !open(p, 20) || !spaced(p, 90)) continue;
    Prop pr;
    pr.el = r.chance(B.conifer) ? Element::Conifer : Element::Tree;
    pr.style = pickStyle(pr.el); pr.variant = (uint8_t)r.rangei(0, 255); pr.pos = p; pr.scale = r.range(1.0f, 1.2f); pr.flip = r.chance(0.5f); pr.phase = r.range(0, TAU);
    props.push_back(pr); n++;
  }
  // Bushes along grove edges and pond banks; rocks and features scattered in the open.
  const auto& BL = sel.list(Element::Bush);
  std::vector<uint8_t> wet, dry;
  for (int s : BL) {
    bool w = sel.world == World::Light ? (s == 3 || s == 6 || s == 7) : (s == 1 || s == 3 || s == 6);
    (w ? wet : dry).push_back((uint8_t)s);
  }
  if (wet.empty()) wet = dry;
  if (dry.empty()) dry = wet;
  for (auto& pd : ponds)
    for (int k = 0; k < B.bankBushes; k++) {
      float a = r.range(0.1f, PIF - 0.1f);   // front (southern) bank reads best
      Vector2 p = { pd.c.x + std::cos(a) * pd.rx * 1.12f, pd.c.y + std::sin(a) * pd.ry * 1.18f };
      if (!spaced(p, 22) || roadDist(p) < roadHalf + 14) continue;
      props.push_back({ Element::Bush, wet[r.rangei(0, (int)wet.size() - 1)], (uint8_t)r.rangei(0, 255), p, r.range(0.75f, 0.95f), r.chance(0.5f), r.range(0, TAU) });
    }
  for (size_t ci = 0; ci < clear.size(); ci++) {   // clearing rims: a ring of bushes stepping down from the trees (only where there are woods)
    const auto& o = clear[ci];
    if (ci >= plotFrom) {   // a build plot: a few bushes behind it, away from the road, well apart
      if (B.wood <= 0.1f) continue;
      const Vector2 q = nearestRoad(o.first);
      const float away = std::atan2((o.first.y - q.y) * (TW / TH), o.first.x - q.x);
      for (int k = 0; k < 3; k++) {
        const float a = away + (k - 1) * 0.9f + r.range(-0.15f, 0.15f);
        Vector2 p = { o.first.x + std::cos(a) * o.second * 1.1f, o.first.y + std::sin(a) * o.second * 1.1f * (TH / TW) };
        if (!free(p, 34) || !spaced(p, 40)) continue;
        props.push_back({ Element::Bush, dry[r.rangei(0, (int)dry.size() - 1)], (uint8_t)r.rangei(0, 255), p, r.range(0.75f, 0.95f), r.chance(0.5f), r.range(0, TAU) });
      }
      continue;
    }
    for (int k = 0; k < (B.wood > 0.25f ? 10 : 0); k++) {
      float a = k / 10.0f * TAU + r.range(-0.2f, 0.2f);
      Vector2 p = { o.first.x + std::cos(a) * o.second * 1.05f, o.first.y + std::sin(a) * o.second * 0.72f };
      if (!free(p, 20) || !spaced(p, 22)) continue;
      props.push_back({ Element::Bush, dry[r.rangei(0, (int)dry.size() - 1)], (uint8_t)r.rangei(0, 255), p, r.range(0.8f, 1.0f), r.chance(0.5f), r.range(0, TAU) });
    }
  }
  for (int k = 0, n = 0; biome != Biome::Grassland && k < 1400 * areaK && n < B.fringe * areaK; k++) {
    Vector2 p = { r.range(10, W - 10), r.range(20, H - 6) };
    float f = woodAt(p);
    if (f < woodT - 0.1f || f > woodT + 0.02f || !free(p, 22) || !open(p, -20) || !spaced(p, 24)) continue;   // the grove fringe
    props.push_back({ Element::Bush, dry[r.rangei(0, (int)dry.size() - 1)], (uint8_t)r.rangei(0, 255), p, r.range(0.8f, 1.0f), r.chance(0.5f), r.range(0, TAU) });
    n++;
  }
  // Undergrowth: ferns, grass clumps, flowers and mushrooms at the feet of the trees, so a wood
  // feels full (not trunks standing on lawn). Kept off the road, the build plots and each other.
  {
    std::vector<uint8_t> under;
    for (int s : BL) {
      bool low = sel.world == World::Light ? (s == 1 || s == 3 || s == 6 || s == 7 || s == 8) : (s == 1 || s == 3 || s == 5 || s == 6 || s == 7);
      if (low) under.push_back((uint8_t)s);
    }
    if (under.empty()) under = wet;
    const auto& plotList = sites;
    const size_t nBefore = props.size();
    for (size_t i = 0; i < nBefore; i++) {
      const Prop t = props[i];
      if (t.el != Element::Tree && t.el != Element::Conifer) continue;
      const int n = r.chance(0.55f) ? r.rangei(1, 2) : 0;
      for (int k = 0; k < n; k++) {
        const float a = r.range(0, TAU), d = r.range(14, 30);
        const Vector2 p = { t.pos.x + std::cos(a) * d, t.pos.y + std::sin(a) * d * 0.69f };
        if (!free(p, 10)) continue;
        bool blocked = false;
        for (auto& pl : plotList) if (groundDist(p, pl) < 76) blocked = true;
        for (size_t j = nBefore; j < props.size() && !blocked; j++) if (groundDist(p, props[j].pos) < 16) blocked = true;
        if (blocked) continue;
        props.push_back({ Element::Bush, under[r.rangei(0, (int)under.size() - 1)], (uint8_t)r.rangei(0, 255), p, r.range(0.5f, 0.72f), r.chance(0.5f), r.range(0, TAU) });
      }
    }
  }
  // Landmark: one composed place per level (a ring of standing stones round a rune stone, or a ruin
  // of pillars and an arch, or a great split boulder in a moss ring), chosen by the seed.
  if (site.x > 0 && hash64(sd ^ 0x7e11c) % 2 == 0) {   // a relic of an older age as this level's landmark
    props.push_back({ Element::Relic, (uint8_t)(hash64(sd ^ 0x7e11d) % VARIANTS), (uint8_t)r.rangei(0, 255), site, 1, false, 0 });
    site = { -1, -1 };
  }
  if (site.x > 0) {
    int kind = (int)(hash64(sd ^ 0x1a5d) % 3);
    auto put = [&](Element e, int style, Vector2 p) { props.push_back({ e, (uint8_t)style, (uint8_t)r.rangei(0, 255), p, 1, false, 0 }); };
    bool dark = sel.world == World::Dark;
    if (kind == 0) { put(Element::Rock, dark ? 9 : 6, site); for (int i = 0; i < 7; i++) { float a = i / 7.0f * TAU; put(Element::Rock, dark ? 6 : 6, { site.x + std::cos(a) * 46, site.y + std::sin(a) * 30 }); } }
    else if (kind == 1) { put(Element::Rock, 9, site); for (int i = 0; i < 4; i++) put(Element::Feature, dark ? 8 : 7, { site.x - 50 + i * 33.0f, site.y + (i % 2 ? 22.0f : -18.0f) }); }
    else { put(Element::Rock, dark ? 3 : 8, site); for (int i = 0; i < 9; i++) { float a = i / 9.0f * TAU; put(Element::Rock, dark ? 7 : 4, { site.x + std::cos(a) * 40, site.y + std::sin(a) * 26 }); } }
  }
  {   // decor: a few small, lived-in touches per level (light world: more; dark: a couple left behind)
    const int want = (int)std::round((sel.world == World::Light ? 5 : 2) * std::min(1.5f, areaK));
    const auto& plotList = sites;
    for (int k = 0, n = 0; k < 600 && n < want; k++) {
      Vector2 p = { r.range(60, W - 60), r.range(60, H - 30) };
      const float rd = roadDist(p);
      if (!free(p, 24) || rd > roadHalf + 160 || !spaced(p, 44)) continue;
      bool nearPlot = false; for (auto& pl : plotList) if (groundDist(p, pl) < 90) nearPlot = true;
      if (nearPlot) continue;
      Prop pr; pr.el = Element::Decor; pr.style = pickStyle(Element::Decor); pr.variant = (uint8_t)r.rangei(0, 255); pr.pos = p; pr.scale = 1; pr.flip = r.chance(0.5f);
      props.push_back(pr); n++;
    }
  }
  int rocks = 0, feats = 0;
  for (int k = 0; k < 900 * areaK && (rocks < B.rocks * areaK || feats < B.features * areaK); k++) {
    Vector2 p = { r.range(20, W - 20), r.range(30, H - 10) };
    if (!free(p, 30) || !open(p, 10) || !spaced(p, 50)) continue;
    bool feat = feats < B.features * areaK && (rocks >= B.rocks * areaK || r.chance(0.4f));
    if (!feat && rocks >= B.rocks * areaK) continue;
    Prop pr;
    pr.el = feat ? Element::Feature : Element::Rock;
    pr.style = pickStyle(pr.el); pr.variant = (uint8_t)r.rangei(0, 255); pr.pos = p;
    pr.scale = feat ? r.range(0.9f, 1.1f) : r.range(0.95f, 1.25f); pr.flip = r.chance(0.5f);
    props.push_back(pr);
    (feat ? feats : rocks)++;
  }
  faceFronted(sel.world);
  heartStyle = pickStyle(Element::Heart); riftStyle = pickStyle(Element::Rift); lanternStyle = pickStyle(Element::Lantern);
  edgeStyle = pickStyle(Element::Edge);
  // Road materials rift -> heart: rough, wild surfaces first, paved / warded ones near the flame.
  roadStyles = biomeRoad(biome, sel.world, sd);
  cloudStyles.clear();
  for (int s : sel.list(Element::Cloud)) cloudStyles.push_back((uint8_t)s);
  {   // weather from the seed: the light world is mostly fair (some rain, some wind); the dark world
      // rains ash or ink-rain as often as it is still.
    uint64_t h = hash64(seed ^ 0x77ea7e3ULL) % 100;
    weather = sel.world == World::Dark ? (h < 35 ? Weather::Ash : h < 60 ? Weather::Rain : h < 75 ? Weather::Windy : Weather::Clear)
                                       : (h < 50 ? Weather::Clear : h < 72 ? Weather::Rain : Weather::Windy);
  }
}

void Map::buildDesigned(uint64_t sd, const Layout& L, const Selection& sel) {
  double t0 = GetTime();
  seed = sd; world = sel.world; stats = {}; spawnKind = L.spawn == 2 ? 3 : L.spawn; lush = L.lush; designed = true;
  W = H = WORLD_SIZE;
  Layout layout = L;
  const Vector2 offset = { (WORLD_SIZE - DESIGN_W) * 0.5f, (WORLD_SIZE - DESIGN_H) * 0.5f };
  auto shift = [&](Vector2& p) { p = Vector2Add(p, offset); };
  for (auto& p : layout.road) shift(p);
  for (auto& line : layout.entries) for (auto& p : line) shift(p);
  for (auto& line : layout.exits) for (auto& p : line) shift(p);
  for (auto& p : layout.plots) shift(p);
  for (auto& pond : layout.ponds) shift(pond.c);
  for (auto& w : layout.widen) { Vector2 c = { w.x, w.y }; shift(c); w.x = c.x; w.y = c.y; }
  widen = layout.widen;
  roadHalf = layout.roadHalf;
  for (auto& prop : layout.props) shift(prop.pos);
  roadCtrl = layout.road; rift = layout.road.front(); heart = layout.road.back();
  branches.clear(); extraRifts.clear(); extraHearts.clear(); ponds.clear(); props.clear(); emitters.clear();
  for (auto& e : layout.entries) {
    if (e.size() < 2) continue;
    extraRifts.push_back(e.front());
    Branch b; b.entry = true; b.portal = (int)extraRifts.size() - 1; b.ctrl = e;
    branches.push_back(b);
  }
  for (auto& e : layout.exits) {
    if (e.size() < 2) continue;
    extraHearts.push_back(e.back());
    Branch b; b.entry = false; b.portal = (int)extraHearts.size() - 1; b.ctrl = e;
    branches.push_back(b);
  }
  smoothRoad();
  for (size_t i = 1; i < roadLine.size(); i++) stats.roadLen += groundDist(roadLine[i - 1], roadLine[i]);
  Rng r(subSeed(sd, 5));
  const auto& PL = sel.list(Element::Pond);
  for (PondShape pd : layout.ponds) { if (pd.style == 255) pd.style = (uint8_t)PL[r.rangei(0, (int)PL.size() - 1)]; ponds.push_back(pd); }
  props = layout.props;
  sites = layout.plots;
  keepSitesOffRoad();
  leadEl = (int)layout.lead.x; leadStyle = (int)layout.lead.y; leadShare = layout.lead.z;
  riverMode = layout.riverLine.size() >= 2 ? 1 : layout.river == 0 ? 0 : -1;
  riverCtrl = layout.riverLine; for (auto& p : riverCtrl) shift(p);
  rim = layout.rim; if (rim.z > 0) { Vector2 c = { rim.x, rim.y }; shift(c); rim.x = c.x; rim.y = c.y; }
  if (!layout.bare) {   // terrain round the design: the sea beyond it, a river crossing it, hills beside it
    Rng tr(subSeed(sd, 61));
    pickCoast(tr, true);
    if (layout.coast.x > 0) { coast.side = (int)layout.coast.x; coast.shore = layout.coast.y + offset.y; }   // the designed sea
    growTerrain(tr);
  }
  design = &layout;
  if (!layout.bare) scatter(sd, sel);
  design = nullptr;
  biomeTidy();
  for (auto& pr : props) for (auto& lp : layout.props) if (lp.el == pr.el && lp.pos.x == pr.pos.x && lp.pos.y == pr.pos.y && lp.dir >= 0) pr.dir = lp.dir;   // landmarks keep a set facing
  autoZones(sel);
  stats.ms = (GetTime() - t0) * 1000;
}

void Map::generate(uint64_t sd, const Selection& sel) {
  double t0 = GetTime();
  seed = sd; world = sel.world; stats = {}; spawnKind = 0; lush = false; designed = false; widen.clear(); riverMode = -1; riverCtrl.clear(); rim = {}; leadEl = -1;
  Rng tr(subSeed(sd, 61));
  pickCoast(tr, false);   // the sea first: the roads keep their distance from it
  for (int i = 0; i < 400; i++) {
    stats.attempts = i + 1;
    if (attempt(subSeed(sd, 1000 + i), sel)) break;
  }
  growTerrain(tr);
  scatter(sd, sel);
  biomeTidy();
  autoZones(sel);
  stats.ms = (GetTime() - t0) * 1000;
}

void Map::blank(World w, const Selection& sel) {
  W = H = WORLD_SIZE; world = w; seed = 1; designed = false; widen.clear();
  rift = { 70, H * 0.5f }; heart = { W - 110, H * 0.5f };
  branches.clear(); extraRifts.clear(); extraHearts.clear();
  roadCtrl = { rift, { rift.x + 60, rift.y }, { W * 0.5f, H * 0.5f }, { heart.x - 70, heart.y }, heart };
  smoothRoad();
  ponds.clear(); props.clear();
  rivers.clear(); lakes.clear(); sculpt.clear(); coast = {}; hills = 0; mTop = mBot = 46; deriveTerrain();
  heartStyle = (uint8_t)sel.main(Element::Heart);
  (void)0; riftStyle = (uint8_t)sel.main(Element::Rift);
  lanternStyle = (uint8_t)sel.main(Element::Lantern); edgeStyle = (uint8_t)sel.main(Element::Edge);
  cloudStyles.assign(1, (uint8_t)sel.main(Element::Cloud));
  roadStyles = biomeRoad(biome, w, 1);
  autoZones(sel);
}

// ---------------------------------------------------------------- save / load
bool fronted(Element e, int style, World w) {
  if (e == Element::Relic || e == Element::Structure || e == Element::Decor) return true;   // relics show their face to the road
  if (w == World::Light) return (e == Element::Rock && (style == 6 || style == 9)) || (e == Element::Feature && style == 7);
  return (e == Element::Rock && (style == 6 || style == 9)) || (e == Element::Feature && (style == 1 || style == 2 || style == 8));
}

void Map::faceFronted(World w) {
  for (auto& p : props) {
    if (!fronted(p.el, p.style, w) || roadDist(p.pos) > 240) continue;
    p.dir = (int8_t)dirToward(Vector2Subtract(nearestRoad(p.pos), p.pos));   // its face (arch opening, runes) looks at the road
  }
}

void Map::fillZone(Vector2 p, uint8_t style) {
  int sx = std::clamp((int)(p.x / ZONE), 0, zw - 1), sy = std::clamp((int)(p.y / ZONE), 0, zh - 1);
  uint8_t from = zones[sy * zw + sx];
  if (from == style) return;
  std::vector<int> stack = { sy * zw + sx };
  while (!stack.empty()) {
    int i = stack.back(); stack.pop_back();
    if (zones[i] != from) continue;
    zones[i] = style;
    int x = i % zw, y = i / zw;
    if (x > 0) stack.push_back(i - 1);
    if (x < zw - 1) stack.push_back(i + 1);
    if (y > 0) stack.push_back(i - zw);
    if (y < zh - 1) stack.push_back(i + zw);
  }
}

std::vector<Prop> Map::surroundings(const Selection& sel, int detail, float OX, float OY) const {
  std::vector<Prop> out;
  if (detail <= 0 || biome == Biome::Grassland || ew::biome(biome).outer <= 0) return out;
  Rng r(subSeed(seed, 909));
  Noise forest(subSeed(seed, 910));
  const float outerK = std::clamp(ew::biome(biome).outer, 0.0f, 1.0f);
  const int want = (int)((detail == 1 ? 520 : 1150) * outerK);   // as wooded as the biome: a forest sits in a forest, a meadow in open land
  auto pickStyle = [&](Element e) { const auto& l = sel.list(e); return (uint8_t)l[r.rangei(0, (int)l.size() - 1)]; };
  for (int tries = 0; tries < want * 6 && (int)out.size() < want; tries++) {
    Vector2 p = { r.range(-OX + 20, W + OX - 20), r.range(-OY + 30, H + OY - 10) };
    float dx = std::max({ -p.x, p.x - W, 0.0f }), dy = std::max({ -p.y, p.y - H, 0.0f });
    float out_ = std::sqrt(dx * dx + dy * dy * 2.1f);
    if (out_ < 26) continue;                                                      // the play area itself
    if (wetDist(p) < 12 || cliffAt(p, 4) || roadDist(p) < roadHalf + 10) continue;   // water, cliff faces, the road running on
    float dens = forest.fbm(p.x * 0.0045f, p.y * 0.0065f, 3) * 0.5f + 0.5f + smooth(60, 700, out_) * 0.35f;
    if (r.f() > dens * dens * (0.5f + 0.5f * outerK)) continue;   // the biome's land beyond
    float sp = dens > 0.7f ? 15.0f : 22.0f;
    bool ok = true;
    for (size_t i = out.size() > 160 ? out.size() - 160 : 0; i < out.size() && ok; i++) if (groundDist(out[i].pos, p) < sp) ok = false;
    if (!ok) continue;
    Prop q;
    float roll = r.f();
    const float cf = ew::biome(biome).conifer;
    q.el = roll < 0.82f * (1 - cf) ? Element::Tree : roll < 0.82f ? Element::Conifer : roll < 0.95f ? Element::Bush : Element::Rock;
    q.style = pickStyle(q.el); q.variant = (uint8_t)r.rangei(0, 7); q.pos = p; q.scale = 1; q.flip = false; q.phase = r.range(0, 6.28f);
    out.push_back(q);
  }
  std::sort(out.begin(), out.end(), [](const Prop& a, const Prop& b) { return a.pos.y < b.pos.y; });
  return out;
}

float Map::grassShare() const {
  const float C = 8;
  int gw = (int)(W / C), gh = (int)(H / C), open = 0;
  std::vector<uint8_t> cov((size_t)gw * gh, 0);
  for (auto& p : props) {
    float rv = p.radius() * (p.el == Element::Tree || p.el == Element::Conifer ? 2.2f : p.el == Element::Bush ? 1.4f : 1.2f);   // what you see, not what blocks
    for (int y = std::max(0, (int)((p.pos.y - rv * 1.6f) / C)); y <= std::min(gh - 1, (int)((p.pos.y + rv * 0.5f) / C)); y++)
      for (int x = std::max(0, (int)((p.pos.x - rv) / C)); x <= std::min(gw - 1, (int)((p.pos.x + rv) / C)); x++) {
        float dx = (x + 0.5f) * C - p.pos.x, dy = ((y + 0.5f) * C - (p.pos.y - rv * 0.6f)) / 1.1f;
        if (dx * dx + dy * dy < rv * rv) cov[(size_t)y * gw + x] = 1;
      }
  }
  for (int y = 0; y < gh; y++)
    for (int x = 0; x < gw; x++) {
      Vector2 c = { (x + 0.5f) * C, (y + 0.5f) * C };
      if (!cov[(size_t)y * gw + x] && roadDist(c) > roadHalf && pondDist(c) > 1.0f && wetDist(c) > 0) open++;
    }
  return open / (float)std::max(1, gw * gh);
}

bool Map::save(const std::string& path) const {
  std::ofstream f(path);
  if (!f) return false;
  f << "EWLEVEL 1\n";
  f << "world " << (world == World::Dark ? "dark" : "light") << "\n";
  f << "biome " << ew::biome(biome).key << "\n";
  f << "seed " << seed << "\nsize " << W << " " << H << "\nroadhalf " << roadHalf << "\n";
  f << "heart " << heart.x << " " << heart.y << "\nrift " << rift.x << " " << rift.y << "\n";
  f << "styles " << (int)heartStyle << " " << (int)riftStyle << " " << (int)lanternStyle << " " << (int)edgeStyle << "\n";
  f << "clouds"; for (auto c : cloudStyles) f << " " << (int)c; f << "\n";
  f << "weather " << (int)weather << "\n";
  f << "spawn " << spawnKind << "\n";
  if (lush) f << "lush 1\n";
  f << "roadstyles"; for (auto c : roadStyles) f << " " << (int)c; f << "\n";
  f << "road " << roadCtrl.size(); for (auto& p : roadCtrl) f << " " << p.x << " " << p.y; f << "\n";
  for (auto& p : extraRifts) f << "xrift " << p.x << " " << p.y << "\n";
  for (auto& p : extraHearts) f << "xheart " << p.x << " " << p.y << "\n";
  for (auto& b : branches) { f << "branch " << (b.entry ? 1 : 0) << " " << b.portal << " " << b.ctrl.size(); for (auto& p : b.ctrl) f << " " << p.x << " " << p.y; f << "\n"; }
  for (auto& pd : ponds) f << "pond " << pd.c.x << " " << pd.c.y << " " << pd.rx << " " << pd.ry << " " << (int)pd.style << "\n";
  for (auto& st : sites) f << "site " << st.x << " " << st.y << "\n";
  f << "terrain " << hills << "\n";
  if (coast.side) f << "coast " << coast.side << " " << coast.shore << "\n";
  for (auto& rv : rivers) { f << "river " << rv.half << " " << rv.ctrl.size(); for (auto& p : rv.ctrl) f << " " << p.x << " " << p.y; f << "\n"; }
  for (auto& l : lakes) f << "lake " << l.c.x << " " << l.c.y << " " << l.r << " " << l.shape << " " << (int)l.style << "\n";
  if (std::any_of(sculpt.begin(), sculpt.end(), [](int8_t v) { return v != 0; })) {   // run-length: value+count pairs
    f << "sculpt " << fgw << " " << fgh;
    for (size_t i = 0; i < sculpt.size();) { size_t j = i; while (j < sculpt.size() && sculpt[j] == sculpt[i] && j - i < 60000) j++; f << " " << (int)sculpt[i] << ":" << (j - i); i = j; }
    f << "\n";
  }
  for (auto& pr : props) f << "prop " << (int)pr.el << " " << (int)pr.style << " " << (int)pr.variant << " " << pr.pos.x << " " << pr.pos.y << " " << pr.scale << " " << (pr.flip ? 1 : 0) << " " << (int)pr.dir << "\n";
  for (auto& e : emitters) f << "emitter " << e.pos.x << " " << e.pos.y << " " << (int)e.kind << "\n";
  f << "zones " << zw << " " << zh << " ";
  for (uint8_t z : zones) f << (char)('a' + z);
  f << "\n";
  return true;
}

bool Map::load(const std::string& path) {
  std::ifstream f(path);
  if (!f) return false;
  std::string line, key;
  std::getline(f, line);
  if (line.rfind("EWLEVEL", 0) != 0) return false;
  spawnKind = 0; lush = false; designed = false; widen.clear(); rivers.clear(); lakes.clear(); sculpt.clear(); coast = {}; hills = 0; ponds.clear(); props.clear(); sites.clear(); emitters.clear(); roadCtrl.clear(); branches.clear(); extraRifts.clear(); extraHearts.clear(); cloudStyles.clear(); roadStyles.assign(1, 0); weather = Weather::Clear; zones.clear(); zw = zh = 0;
  while (std::getline(f, line)) {
    std::istringstream s(line);
    s >> key;
    if (key == "world") { std::string w; s >> w; world = w == "dark" ? World::Dark : World::Light; }
    else if (key == "seed") s >> seed;
    else if (key == "biome") { std::string b; s >> b; biome = biomeFromKey(b); }
    else if (key == "size") s >> W >> H;
    else if (key == "roadhalf") s >> roadHalf;
    else if (key == "heart") s >> heart.x >> heart.y;
    else if (key == "rift") s >> rift.x >> rift.y;
    else if (key == "styles") { int a, b, c, d; s >> a >> b >> c >> d; heartStyle = (uint8_t)a; riftStyle = (uint8_t)b; lanternStyle = (uint8_t)c; edgeStyle = (uint8_t)d; }
    else if (key == "clouds") { int c; while (s >> c) cloudStyles.push_back((uint8_t)c); }
    else if (key == "weather") { int wv; s >> wv; weather = (Weather)(wv % (int)Weather::COUNT); }
    else if (key == "spawn") { s >> spawnKind; if (spawnKind == 2) spawnKind = 3; }   // caves are gone: they walk in
    else if (key == "lush") { int v = 0; s >> v; lush = v; }
    else if (key == "roadstyles") { int c; roadStyles.clear(); while (s >> c) roadStyles.push_back((uint8_t)c); }
    else if (key == "xrift") { Vector2 p; s >> p.x >> p.y; extraRifts.push_back(p); }
    else if (key == "xheart") { Vector2 p; s >> p.x >> p.y; extraHearts.push_back(p); }
    else if (key == "branch") { Branch b; int e; size_t n; s >> e >> b.portal >> n; b.entry = e; for (size_t i = 0; i < n; i++) { Vector2 p; s >> p.x >> p.y; b.ctrl.push_back(p); } branches.push_back(b); }
    else if (key == "road") { size_t n; s >> n; for (size_t i = 0; i < n; i++) { Vector2 p; s >> p.x >> p.y; roadCtrl.push_back(p); } }
    else if (key == "pond") { PondShape p; int st; s >> p.c.x >> p.c.y >> p.rx >> p.ry >> st; p.style = (uint8_t)st; p.ry = ovalRY(p.rx, p.ry); ponds.push_back(p); }
    else if (key == "site") { Vector2 v; s >> v.x >> v.y; sites.push_back(v); }
    else if (key == "terrain") s >> hills;
    else if (key == "lake") { Lake l; int st; s >> l.c.x >> l.c.y >> l.r >> l.shape >> st; l.style = (uint8_t)st; lakes.push_back(l); }
    else if (key == "sculpt") {
      int w, h; s >> w >> h; sculpt.assign((size_t)w * h, 0);
      std::string tok; size_t at = 0;
      while (s >> tok) { const size_t c = tok.find(':'); if (c == std::string::npos) continue; const int v = std::stoi(tok.substr(0, c)); const size_t n = std::stoul(tok.substr(c + 1)); for (size_t k = 0; k < n && at < sculpt.size(); k++) sculpt[at++] = (int8_t)v; }
    }
    else if (key == "coast") s >> coast.side >> coast.shore;
    else if (key == "river") { River rv; size_t n; s >> rv.half >> n; for (size_t i = 0; i < n; i++) { Vector2 p; s >> p.x >> p.y; rv.ctrl.push_back(p); } rivers.push_back(rv); }
    else if (key == "prop") { Prop p; int el, st, va, fl; s >> el >> st >> va >> p.pos.x >> p.pos.y >> p.scale >> fl; p.el = (Element)el; p.style = (uint8_t)st; p.variant = (uint8_t)va; p.flip = fl; p.phase = (float)(va % 64) * 0.1f; int dv; if (s >> dv) p.dir = (int8_t)dv; props.push_back(p); }
    else if (key == "emitter") { Emitter e; int k; s >> e.pos.x >> e.pos.y >> k; e.kind = (uint8_t)k; emitters.push_back(e); }
    else if (key == "zones") { std::string data; s >> zw >> zh >> data; zones.resize(zw * zh); for (size_t i = 0; i < zones.size() && i < data.size(); i++) zones[i] = (uint8_t)(data[i] - 'a'); }
  }
  if (cloudStyles.empty()) cloudStyles.push_back(0);
  fitToWorld();
  biomeTidy();
  if (biome == Biome::Grassland) {
    smoothRoad();   // the road's line first: the zones (fields, verges) keep clear of it
    autoZones(lightPicks());
    if (std::any_of(roadStyles.begin(), roadStyles.end(), [](uint8_t r) { return r == 1 || r == 2 || r == 4 || r == 8; }))
      roadStyles = biomeRoad(biome, world, seed);   // no masonry in the open grassland
  }
  smoothRoad();
  keepSitesOffRoad();
  deriveTerrain();
  return true;
}

// Each biome wears its own paths, several of them (one picked per level by its seed) for variety.
// Materials run entrance -> Heartflame. The open country has no masonry at all: earth, mud, grass;
// stone appears only where people would have laid it (near the flame, in the high, rocky places).
std::vector<uint8_t> biomeRoad(Biome b, World w, uint64_t seed) {
  enum { DIRT, COBBLE, FLAGS, SAND, MOSSY, PLANKS, RUNES, GRAVEL, BRICK, GRASSTRACK, MUD, TRODDEN, LEAVES, ROOTS, CHALK, CRACKED, SCREE };
  using V = std::vector<std::vector<uint8_t>>;
  static const V LIGHT[BIOMES] = {
    /* meadow    */ { { TRODDEN, DIRT, COBBLE }, { GRASSTRACK, DIRT }, { DIRT, GRAVEL, FLAGS }, { MUD, TRODDEN, DIRT }, { GRASSTRACK, TRODDEN, COBBLE } },
    /* grassland */ { { MUD, DIRT }, { GRASSTRACK, TRODDEN }, { SAND, DIRT, MUD }, { CRACKED, DIRT }, { TRODDEN, MUD, GRASSTRACK } },
    /* forest    */ { { LEAVES, ROOTS, MOSSY }, { ROOTS, LEAVES }, { MUD, PLANKS, LEAVES }, { LEAVES, DIRT, MOSSY }, { ROOTS, MUD, PLANKS } },
    /* downs     */ { { CHALK, GRAVEL }, { TRODDEN, CHALK }, { MUD, PLANKS, CHALK }, { GRASSTRACK, CHALK, GRAVEL }, { CHALK, TRODDEN, FLAGS } },
    /* heights   */ { { SCREE, GRAVEL, FLAGS }, { GRAVEL, SCREE, RUNES }, { CHALK, SCREE }, { SCREE, FLAGS, BRICK }, { CRACKED, SCREE, GRAVEL } },
  };
  // the dark mirrors: ash, bone, ink and root, by realm
  static const V DARK[BIOMES] = {
    /* ashen meadow  */ { { 3, 7, 1 }, { 7, 1 }, { 3, 6, 1 } },
    /* hollow sweep  */ { { 3, 7 }, { 7, 3, 6 }, { 3 } },
    /* inkhollow     */ { { 6, 2 }, { 6, 5, 2 }, { 2, 6, 4 } },
    /* drowned downs */ { { 2, 4 }, { 5, 2 }, { 7, 2, 4 } },
    /* unlit throne  */ { { 8, 9 }, { 7, 8, 0 }, { 1, 8, 9 } },
  };
  const V& set = (w == World::Light ? LIGHT : DARK)[(int)b % BIOMES];
  return set[hash64(seed ^ 0x9a7f5) % set.size()];
}

int Map::clearPlots() {
  tents.assign(sites.size(), { -1, -1 });
  for (size_t i = 0; i < sites.size(); i++) {
    const Vector2 s = sites[i];
    const Vector2 q = nearestRoad(s);
    const float away = std::atan2((s.y - q.y) * (TW / TH), s.x - q.x);   // the side away from the road first
    float best = -1;
    for (int k = 0; k < 24; k++) {
      const float a = away + (k % 2 ? 1 : -1) * ((k + 1) / 2) * (TAU / 24);
      const Vector2 c = { s.x + std::cos(a) * TENT_OFF, s.y + std::sin(a) * TENT_OFF * (TH / TW) };
      if (c.x < 40 || c.x > W - 40 || c.y < 40 || c.y > H - 20) continue;
      const float rd = roadDist(c) - roadHalf;
      if (rd < TENT_CLEAR + 4 || wetDist(c) < TENT_CLEAR || pondDist(c) < 1.3f || cliffAt(c, 10)) continue;
      bool ok = true;
      for (auto& h : hearts()) if (groundDist(c, h) < 90) ok = false;
      for (auto& h : rifts()) if (groundDist(c, h) < 90) ok = false;
      for (size_t j = 0; j < sites.size() && ok; j++) if (j != i && (groundDist(c, sites[j]) < PLOT_CLEAR + TENT_CLEAR || (tents[j].x > 0 && groundDist(c, tents[j]) < TENT_CLEAR * 2.2f))) ok = false;
      if (!ok) continue;
      const float front = std::max(0.0f, std::sin(a)), back = std::max(0.0f, -std::sin(a));   // in front it hides the perch's legs; behind, the legs cut its door
      const float score = std::min(rd, 80.0f) - (k / 2) * 2.0f - 70 * front * front - 40 * back * back;   // roomy, beside the perch, near the far side
      if (score > best) { best = score; tents[i] = c; }
    }
  }
  const size_t before = props.size();
  props.erase(std::remove_if(props.begin(), props.end(), [&](const Prop& p) {
    const float r = p.radius() * 0.6f;
    for (auto& s : sites) if (groundDist(p.pos, s) < PLOT_CLEAR + r) return true;
    for (auto& t : tents) if (t.x > 0 && groundDist(p.pos, t) < TENT_CLEAR + r) return true;
    return false;
  }), props.end());
  return (int)(before - props.size());
}

void Map::keepSitesOffRoad() {
  // a plot stands beside the road, never on its verge: when the road is widened (or a plot was
  // placed for a narrower road) it steps back from the nearest road edge
  for (auto& s : sites)
    for (int k = 0; k < 6; k++) {
      const Vector2 q = nearestRoad(s);
      const float d = groundDist(s, q);
      float need = roadHalf + 26;
      for (auto& b : branches) if (!b.line.empty()) {   // junctions flare wider (their rounded corners)
        const float dj = groundDist(s, b.entry ? b.line.back() : b.line.front());
        need += roadHalf * 1.1f * (1 - std::clamp((dj - roadHalf * 2) / (roadHalf * 3), 0.0f, 1.0f));
      }
      if (d >= need) break;
      Vector2 g = { s.x - q.x, (s.y - q.y) * (TW / TH) };
      const float gl = Vector2Length(g);
      if (gl < 1e-3f) g = { 0, 1 }; else g = Vector2Scale(g, 1 / gl);
      s = Vector2Add(s, { g.x * (need - d + 2), g.y * (need - d + 2) * (TH / TW) });
    }
}

void Map::fitToWorld() {
  if (W == WORLD_SIZE && H == WORLD_SIZE) return;
  const float oldW = std::max(1.0f, W), oldH = std::max(1.0f, H);
  const float scale = std::min({ 1.0f, WORLD_SIZE / oldW, WORLD_SIZE / oldH });
  const Vector2 offset = { (WORLD_SIZE - oldW * scale) * 0.5f, (WORLD_SIZE - oldH * scale) * 0.5f };
  auto move = [&](Vector2& p) { p = Vector2Add(Vector2Scale(p, scale), offset); };
  move(rift); move(heart);
  for (auto& p : roadCtrl) move(p);
  for (auto& p : extraRifts) move(p);
  for (auto& p : extraHearts) move(p);
  for (auto& b : branches) for (auto& p : b.ctrl) move(p);
  for (auto& pond : ponds) { move(pond.c); pond.rx *= scale; pond.ry *= scale; }
  for (auto& prop : props) { move(prop.pos); prop.scale *= scale; }
  for (auto& p : sites) move(p);
  for (auto& e : emitters) move(e.pos);
  for (auto& rv : rivers) { for (auto& p : rv.ctrl) move(p); rv.half *= scale; }
  for (auto& l : lakes) { move(l.c); l.r *= scale; }
  if (coast.side) coast.shore = coast.shore * scale + offset.y;
  roadHalf *= scale;
  if (!zones.empty() && zw > 0 && zh > 0) {
    std::vector<uint8_t> old = std::move(zones);
    const int oldZw = zw, oldZh = zh;
    zw = zh = (int)(WORLD_SIZE / ZONE);
    zones.resize((size_t)zw * zh);
    for (int y = 0; y < zh; y++) for (int x = 0; x < zw; x++) {
      int ox = (int)(((x + 0.5f) * ZONE - offset.x) / scale / ZONE);
      int oy = (int)(((y + 0.5f) * ZONE - offset.y) / scale / ZONE);
      ox = std::clamp(ox, 0, oldZw - 1); oy = std::clamp(oy, 0, oldZh - 1);
      zones[(size_t)y * zw + x] = old[(size_t)oy * oldZw + ox];
    }
  }
  W = H = WORLD_SIZE;
}

} // namespace ew
