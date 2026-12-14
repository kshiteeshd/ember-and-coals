// The near side of a bridge as a standing sprite: the railing (wood) or parapet (stone) along the
// deck's camera-side edge, and the deck's side hanging over the water below it (beam and pilings,
// or a stone face with arches). Drawn in the sprite pass at the edge's depth, so anything walking
// the deck passes behind its railing. The far railing and the deck itself are painted on the ground.
#include "game/world/bridge_art.h"
#include "game/art/paint.h"
#include "game/world/world_view.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>

namespace ew {
using namespace paint;

bool bridgeNearEdge(const Bridge& br, Vector2& a, Vector2& b) {
  const float K = TW / TH;
  const Vector2 dg = Vector2Normalize({ br.dir.x, br.dir.y * K }), vg = { -dg.y, dg.x };
  const float s = vg.y >= 0 ? 1.0f : -1.0f;
  if (std::fabs(vg.y) < 0.35f) return false;   // a bridge running toward the camera: no near railing to speak of
  const float L = br.len * 0.5f - 4, hw = br.half;
  auto W = [&](float u, float v) { const Vector2 g = { br.pos.x * 1 + dg.x * u + vg.x * v, 0 }; return Vector2{ g.x, br.pos.y + (dg.y * u + vg.y * v) / K }; };
  a = W(-L, s * hw); b = W(L, s * hw);
  return true;
}

BridgeSprite paintBridgeSide(Atlas& atlas, int slot, const Bridge& br, World world, const Palette& p) {
  BridgeSprite out;
  Vector2 A, Bv;
  if (!bridgeNearEdge(br, A, Bv)) return out;
  if (A.x > Bv.x) std::swap(A, Bv);
  const bool light = world == World::Light;
  const float railH = br.stone ? 9 : 12, faceH = br.stone ? 17 : 13, pad = 4;
  const float x0 = std::min(A.x, Bv.x) - pad, x1 = std::max(A.x, Bv.x) + pad;
  const float y0 = std::min(A.y, Bv.y) - railH - pad, y1 = std::max(A.y, Bv.y) + faceH + pad;
  const float S = (float)PAINT_SCALE;
  Canvas c((int)std::ceil((x1 - x0) * S), (int)std::ceil((y1 - y0) * S));
  auto P = [&](Vector2 w) { return Vector2{ (w.x - x0) * S, (w.y - y0) * S }; };
  auto along = [&](float t) { return Vector2Lerp(A, Bv, t); };
  const float len = Vector2Distance(A, Bv);
  const Vector3 face = Vector3Normalize({ 0, -0.6f, 0.8f }), up = N::up();
  Rng r((uint64_t)(br.pos.x * 131 + br.pos.y * 17) + 5);

  if (!br.stone) {
    const Col wood = light ? mix(p.trunk, p.dirt[1], 0.35f) : rgb(0x3a3044), woodD = scale(wood, 0.6f), woodL = lighten(wood, 0.2f);
    // the side beam the planks rest on, and the pilings down into the water
    for (float t = 0; t <= 1.001f; t += 1.0f / std::max(8.0f, len / 2)) {
      const Vector2 e = P(along(t));
      c.rect(e.x - 1.4f * S, e.y, 2.8f * S, 4.5f * S, BN(t < 0.02f || t > 0.98f ? woodD : wood, face, 0.95f, HeightMode::Flat, 4));
      c.rect(e.x - 1.4f * S, e.y, 2.8f * S, 1.0f * S, BN(woodL, face, 0.95f, HeightMode::Flat, 5));
    }
    const int piles = std::max(2, (int)(len / 26));
    for (int k = 0; k <= piles; k++) {
      const float t = 0.08f + 0.84f * k / piles;
      const Vector2 e = P(along(t));
      c.rect(e.x - 1.6f * S, e.y + 4 * S, 3.2f * S, (faceH - 6) * S, BN(woodD, face, 0.95f, HeightMode::Flat, 3));
      c.rect(e.x - 1.6f * S, e.y + 4 * S, 1.0f * S, (faceH - 6) * S, BN(wood, face, 0.95f, HeightMode::Flat, 3));
      c.dab(e.x, e.y + (faceH - 2) * S, 3.4f * S, 1.2f * S, B(light ? withA(p.foam, 0.85f) : rgb(0x6a5498, 0.8f), 0.7f));   // where it meets the water
    }
    // the railing: posts, a handrail and a lower rail
    const int posts = std::max(2, (int)(len / 20));
    for (int k = 0; k <= posts; k++) {
      const Vector2 e = P(along((float)k / posts));
      c.rect(e.x - 1.5f * S, e.y - railH * S, 3.0f * S, railH * S, BN(wood, face, 0.95f, HeightMode::Flat, 10));
      c.rect(e.x - 1.5f * S, e.y - railH * S, 1.0f * S, railH * S, BN(woodL, face, 0.95f, HeightMode::Flat, 10));
      c.rect(e.x - 1.8f * S, e.y - (railH + 1.2f) * S, 3.6f * S, 1.6f * S, BN(woodL, up, 0.95f, HeightMode::Flat, 12));   // post cap
    }
    for (int rail = 0; rail < 2; rail++) {
      const float hgt = rail == 0 ? railH - 1.5f : railH * 0.45f, th = rail == 0 ? 1.4f : 1.0f;
      std::vector<Vector2> line;
      for (int k = 0; k <= 16; k++) { Vector2 e = P(along(k / 16.0f)); e.y -= hgt * S; line.push_back(e); }
      c.stroke(line, th * S, th * S, BN(rail == 0 ? woodL : wood, face, 0.95f, HeightMode::Flat, 11));
    }
  } else {
    const Col stone = light ? mix(p.rock[0], p.pebble[0], 0.4f) : rgb(0x4a4458), stoneD = scale(stone, 0.62f), stoneL = lighten(stone, 0.18f);
    const Col inside = light ? scale(p.waterDeep, 0.55f) : rgb(0x050309);
    // the face below the deck, then its arches
    for (float t = 0; t <= 1.001f; t += 1.0f / std::max(8.0f, len / 2)) {
      const Vector2 e = P(along(t));
      c.rect(e.x - 1.4f * S, e.y, 2.8f * S, faceH * S, BN(stone, face, 0.97f, HeightMode::Flat, 6));
    }
    const float slope = std::fabs(Bv.y - A.y) / std::max(1.0f, std::fabs(Bv.x - A.x));
    const int arches = slope > 0.3f ? 0 : len > 90 ? 2 : 1;   // a slanted face shows no arches (they would hang off it)
    for (int k = 0; k < arches; k++) {
      const float t = (k + 0.5f) / arches;
      const Vector2 e = P(along(t));
      const float rw = len / arches * 0.36f * S, rh = (faceH - 3) * S;
      auto halfArch = [&](float ax, float ay) {   // the upper half of an ellipse: arches stand on the water line
        std::vector<Vector2> pts;
        for (int k = 0; k <= 16; k++) { const float an = PIF + k / 16.0f * PIF; pts.push_back({ e.x + std::cos(an) * ax, e.y + faceH * S + std::sin(an) * ay }); }
        return pts;
      };
      c.poly(halfArch(rw + 2.6f * S, rh + 2.6f * S), BN(stoneL, face, 0.97f, HeightMode::Flat, 6));   // the ring of arch stones
      c.poly(halfArch(rw, rh), BN(mix(inside, light ? p.waterDeep : rgb(0x1e1430), 0.35f), face, 0.98f, HeightMode::Flat, 1));   // the shade under the arch
      c.rect(e.x - rw * 0.7f, e.y + faceH * S - 2.0f * S, rw * 1.4f, 1.6f * S, B(withA(light ? p.foam : rgb(0x6a5498), 0.45f), 0.6f));   // the water's light under it
      for (int v = 0; v < 9; v++) {   // joints between the voussoirs
        const float a = PIF + v / 8.0f * PIF;
        c.stroke({ { e.x + std::cos(a) * rw, e.y + faceH * S + std::sin(a) * rh }, { e.x + std::cos(a) * (rw + 2.6f * S), e.y + faceH * S + std::sin(a) * (rh + 2.6f * S) } }, 0.5f * S, 0.5f * S, B(stoneD, 0.9f));
      }
    }
    // coursed blocks on the face, the waterline darker
    for (int row = 0; row < 3; row++)
      for (float t = 0; t < 1; t += 9 / std::max(9.0f, len)) {
        const Vector2 e = P(along(t + (row % 2) * 4.5f / std::max(9.0f, len)));
        c.rect(e.x, e.y + (row * 5 + 1) * S, 0.5f * S, 4 * S, B(withA(stoneD, 0.7f), 0.9f));
      }
    // the parapet: a low wall with a capping course
    for (float t = 0; t <= 1.001f; t += 1.0f / std::max(8.0f, len / 2)) {
      const Vector2 e = P(along(t));
      c.rect(e.x - 1.4f * S, e.y - railH * S, 2.8f * S, railH * S, BN(stone, face, 0.97f, HeightMode::Flat, 9));
      c.rect(e.x - 1.4f * S, e.y - (railH + 1.5f) * S, 2.8f * S, 2.2f * S, BN(stoneL, up, 0.97f, HeightMode::Flat, 11));
    }
    for (float t = 0; t < 1; t += 11 / std::max(11.0f, len)) {
      const Vector2 e = P(along(t));
      c.rect(e.x, e.y - railH * S, 0.5f * S, railH * S, B(withA(stoneD, 0.8f), 0.9f));
    }
    std::vector<Vector2> line;
    for (int k = 0; k <= 16; k++) { Vector2 e = P(along(k / 16.0f)); e.y -= railH * 0.5f * S; line.push_back(e); }
    c.stroke(line, 0.4f * S, 0.4f * S, B(withA(stoneD, 0.6f), 0.9f));
    for (Vector2 end : { A, Bv }) {   // a squat pier at each end
      const Vector2 e = P(end);
      c.rect(e.x - 3.5f * S, e.y - (railH + 3) * S, 7 * S, (railH + 3) * S, BN(stone, face, 0.97f, HeightMode::Flat, 13));
      c.rect(e.x - 4 * S, e.y - (railH + 4.5f) * S, 8 * S, 2 * S, BN(stoneL, up, 0.97f, HeightMode::Flat, 14));
    }
  }
  // pivot at the canvas's foot (the shadow falls from there); depth: in front of the whole deck
  const float footY = std::max(A.y, Bv.y);
  atlas.replace(slot, c, { (A.x + Bv.x) * 0.5f * S - x0 * S, (footY - y0) * S });
  out.sprite = slot;
  out.pos = { (A.x + Bv.x) * 0.5f, footY };
  out.depth = depthAt(footY) - 0.2f;
  return out;
}

} // namespace ew
