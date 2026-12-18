#include "game/world/world_view.h"
#include "engine/render/renderer.h"
#include "engine/core/rng.h"
#include "game/art/pix3d_fx.h"
#include <algorithm>
#include <cmath>

namespace ew {

// The wind, the same shape as the grass shader's (game-side: trees, flames, particles): calm and
// windy stretches drift across the land, gust fronts arrive irregularly (each its own strength),
// and small eddies flick things the other way now and then.
float windAt(float x, float t, float phase) {
  auto sn = [](float v) { return std::sin(v); };
  const float calm = 0.55f + 0.45f * sn(x * 0.0031f + t * 0.09f) * sn(x * 0.0017f - t * 0.051f + 1.3f);
  const float ph = x * 0.0095f - t * 1.5f + 1.2f * sn(x * 0.0041f + t * 0.07f);
  const float gustId = std::floor(ph / 6.2832f);
  const float strength = 0.45f + 0.9f * (0.5f + 0.5f * sn(gustId * 12.9898f));
  const float f = 0.5f + 0.5f * sn(ph);
  const float front = f * f * f * f * strength;
  const float sway = sn(t * 1.35f + x * 0.011f + phase) * 0.55f + sn(t * 2.7f + x * 0.023f + phase * 1.7f) * 0.25f;
  const float eddy = sn(t * 3.9f + x * 0.041f + phase * 2.3f) * sn(t * 0.73f + x * 0.007f) * 0.35f;
  return std::clamp((sway * (0.35f + 0.65f * calm) + front * 1.1f * (0.4f + 0.6f * calm) + eddy * (0.4f + 0.6f * calm)) * 0.75f, -1.0f, 1.3f);   // ~ -1..1, gusts a little past
}

bool isLit(const std::vector<LightSource>& src, Vector2 p) {
  for (auto& s : src) if (groundDist(p, s.pos) <= s.radius) return true;
  return false;
}


/** Stable facing (0..15) for an object at a world position: varied, but fixed per object. */
static int dirOf(Vector2 p) { return (int)(hash64((uint64_t)(int64_t)std::lround(p.x * 3) * 73856093ULL ^ (uint64_t)(int64_t)std::lround(p.y * 3) * 19349663ULL) % 16); }

void submitHeart(Renderer& R, const HeartArt& h, Vector2 base, float depth, float t, float flick, float lightK, int face, float hp, float flash, float out) {
  // Health colour: gold (healthy) -> ember orange (below half) -> guttering crimson (below a quarter).
  hp = std::clamp(hp, 0.0f, 1.0f);
  const float hurt = 1 - std::clamp((hp - 0.25f) / 0.5f, 0.0f, 1.0f);           // 0 above 75%, 1 at 25%
  const float dying = 1 - std::clamp(hp / 0.25f, 0.0f, 1.0f);                     // 0 above 25%, 1 at 0
  const float gutter = dying > 0 ? 0.75f + 0.25f * std::sin(t * 9.0f) * std::sin(t * 3.7f) : 1;
  Col lightC = mix(mix(Col{ 1.0f, 0.64f, 0.32f, 1 }, Col{ 1.0f, 0.42f, 0.18f, 1 }, hurt), Col{ 0.9f, 0.16f, 0.1f, 1 }, dying);
  Color flameTint = { 255, (unsigned char)(255 - 120 * hurt - 110 * dying), (unsigned char)(255 - 190 * hurt - 60 * dying), 255 };   // gold -> ember -> crimson
  if (flash > 0) flameTint = { 255, (unsigned char)std::min(255.0f, flameTint.g + 120 * flash), (unsigned char)std::min(255.0f, flameTint.b + 140 * flash), 255 };   // struck: a white flare
  if (out > 0) { float k = 1 - out; flameTint = { (unsigned char)(flameTint.r * k), (unsigned char)(flameTint.g * k), (unsigned char)(flameTint.b * k), 255 }; }   // going out
  // the surface takes most of it: the pale flame shows the colour, the dark stone barely changes
  Color tint = { 255, (unsigned char)(255 - (255 - flameTint.g) * 0.4f), (unsigned char)(255 - (255 - flameTint.b) * 0.4f), 255 };
  if (out > 0) { float k = 1 - 0.55f * out; tint = { (unsigned char)(150 + 105 * (1 - out)), (unsigned char)(140 + 115 * (1 - out)), (unsigned char)(135 + 120 * (1 - out)), 255 }; (void)k; }   // cold, ashen
  const float strength = (1 - 0.35f * dying) * gutter * (1 + 0.8f * flash) * (1 - out);
  const float reach = 330 * (1 - 0.3f * dying);
  if (h.dirs > 0) {   // 3D pixel sheet: facing (its road, or from the position), animation by time
    int d = (face >= 0 ? face : dirOf(base)) % h.dirs;
    DrawItem ring; ring.sprite = h.ring; ring.pos = { base.x, base.y - 4 }; ring.depth = depth - 4.9f; ring.scale = 2.1f;
    ring.tint = { tint.r, tint.g, tint.b, (unsigned char)((150 + 60 * std::sin(t * 1.4f)) * (1 - 0.4f * dying)) }; ring.layer = LAYER_DECAL; R.draw(ring);
    DrawItem b; b.sprite = h.base + d * h.frames + (int)(t * 9) % h.frames; b.pos = base; b.depth = depth; b.shadow = 1; b.contact = 26; b.tint = tint; b.glowTint = flameTint; R.draw(b);
    R.light({ { base.x + h.light[d].x, base.y }, h.light[d].y + 6, reach, lightC, 1.0f * flick * lightK * strength, false });
    return;
  }
  if (h.frames > 0) {   // pixel art: the whole Heartflame is one animated strip
    DrawItem ring; ring.sprite = h.ring; ring.pos = { base.x, base.y - 4 }; ring.depth = depth - 4.9f; ring.scale = 2.1f;
    ring.tint = { 255, 255, 255, (unsigned char)(150 + 60 * std::sin(t * 1.4f)) }; ring.layer = LAYER_DECAL; R.draw(ring);
    DrawItem b; b.sprite = h.base + (int)(t * 9) % h.frames; b.pos = base; b.depth = depth; b.shadow = 1; b.contact = 30; R.draw(b);
    R.light({ base, h.flameY + 6, 330 * lightK, { 1.0f, 0.64f, 0.32f, 1 }, 1.0f * flick * lightK, true });
    return;
  }
  const float S = 1.35f;   // the Heartflame is the hero object: drawn larger than props
  DrawItem ring; ring.sprite = h.ring; ring.pos = { base.x, base.y - 4 }; ring.depth = depth - 4.9f; ring.scale = S;
  ring.tint = { 255, 255, 255, (unsigned char)(170 + 60 * std::sin(t * 1.4f)) }; ring.layer = LAYER_DECAL; R.draw(ring);
  DrawItem b; b.sprite = h.base; b.pos = base; b.depth = depth; b.scale = S; b.shadow = 1; R.draw(b);
  DrawItem f; f.sprite = h.flame; f.pos = { base.x, base.y - h.flameY * S - 2 * std::sin(t * 1.3f) }; f.depth = depth + 0.01f; f.scale = S;
  f.stretchY = flick * (1 + 0.06f * std::sin(t * 5.3f)); f.sway = windAt(base.x, t) * 2.0f + std::sin(t * 7.1f) * 1.2f;
  R.draw(f);
  R.light({ base, h.flameY * S + 20, 330 * lightK, { 1.0f, 0.64f, 0.32f, 1 }, 1.0f * flick * lightK, true });
}

void submitRift(Renderer& R, const RiftArt& ra, Vector2 c, float depth, float t, float lightK, int face, Vector2 ahead, float open) {
  if (ra.mandala >= 0 && ahead.x > -1e8f) {   // mandala spawn: a rune circle that draws itself on the road when a wave comes
    if (open <= 0.01f) return;                // nothing there between waves
    const int loop = std::max(1, ra.mandalaFrames);
    DrawItem md; md.pos = c; md.depth = depthAt(c.y) - 0.5f; md.layer = LAYER_DECAL;
    md.sprite = open < 1 ? ra.mandala + loop + std::min(pix3::MANDALA_FORM - 1, (int)(open * pix3::MANDALA_FORM)) : ra.mandala + (int)(t * 6) % loop;
    md.tint = { 255, 255, 255, (unsigned char)((215 + 40 * std::sin(t * 2.0f)) * std::min(1.0f, open * 3)) };
    R.draw(md);
    bool lightW = ra.warm;
    R.light({ c, 10, 110 * lightK, lightW ? Col{ 1.0f, 0.8f, 0.48f, 1 } : Col{ 0.62f, 0.4f, 1.0f, 1 }, (0.45f + 0.12f * std::sin(t * 2.0f)) * lightK * open, false });   // a low, soft glow on the ground
    return;
  }
  if (ra.dirs > 0) {
    int d = (face >= 0 ? face : dirOf(c)) % ra.dirs;
    DrawItem s; s.sprite = ra.stain + d * ra.frames + (int)(t * 8) % ra.frames; s.pos = c; s.depth = depth;
    if (ra.flat) s.layer = LAYER_DECAL; else { s.shadow = 0.8f; s.contact = 20; }
    R.draw(s);
    R.light({ { c.x + ra.light[d].x, c.y }, std::max(24.0f, ra.light[d].y), 170 * lightK, { 0.55f, 0.3f, 1.0f, 1 }, (1.3f + 0.3f * std::sin(t * 3.1f)) * lightK, false });
    return;
  }
  if (ra.frames > 0) {
    DrawItem s; s.sprite = ra.stain + (int)(t * 8) % ra.frames; s.pos = c; s.depth = depth;
    if (ra.flat) s.layer = LAYER_DECAL; else s.shadow = 0.5f;
    R.draw(s);
    R.light({ c, std::max(30.0f, ra.glowY), 170 * lightK, { 0.55f, 0.3f, 1.0f, 1 }, (1.3f + 0.3f * std::sin(t * 3.1f)) * lightK, false });
    return;
  }
  DrawItem s; s.sprite = ra.stain; s.pos = c; s.depth = depth; s.layer = LAYER_DECAL; R.draw(s);
  DrawItem g; g.sprite = ra.glow; g.pos = { c.x, c.y - ra.glowY }; g.depth = depth + 0.02f;
  g.scale = 1.0f + 0.04f * std::sin(t * 2.3f); g.stretchY = 1.0f + 0.05f * std::sin(t * 1.7f);
  R.draw(g);
  R.light({ c, 30, 170 * lightK, { 0.55f, 0.3f, 1.0f, 1 }, (1.3f + 0.3f * std::sin(t * 3.1f)) * lightK, false });
}

void submitLantern(Renderer& R, const LanternArt& la, Vector2 base, float depth, float t, float flick, float phase, float lightK) {
  if (la.dirs > 0) {   // lamps are decoration: they glow and light, but cast no shadows
    int d = dirOf(base) % la.dirs;
    DrawItem p; p.sprite = la.post + d * la.frames + (int)(t * 9 + phase * 7) % la.frames; p.pos = base; p.depth = depth; p.shadow = 0.9f; p.contact = 6; R.draw(p);
    R.light({ { base.x + la.light[d].x, base.y }, la.light[d].y, 220, { 1.0f, 0.72f, 0.4f, 1 }, 1.15f * flick * lightK, false });
    return;
  }
  if (la.frames > 0) {
    DrawItem p; p.sprite = la.post + (int)(t * 9 + phase * 7) % la.frames; p.pos = base; p.depth = depth; p.shadow = 0.9f; p.contact = 8; R.draw(p);
    R.light({ { base.x + la.glowAt.x, base.y }, la.lightZ, 220 * lightK, { 1.0f, 0.72f, 0.4f, 1 }, 1.15f * flick * lightK, true });
    return;
  }
  const float S = 1.25f;
  DrawItem p; p.sprite = la.post; p.pos = base; p.depth = depth; p.scale = S; p.shadow = 0.9f; R.draw(p);
  float swing = std::sin(t * 1.9f + phase) * 1.0f;
  DrawItem g; g.sprite = la.glow; g.pos = { base.x + la.glowAt.x * S + swing, base.y + la.glowAt.y * S }; g.depth = depth + 0.01f;
  g.scale = flick * S; R.draw(g);
  R.light({ { base.x + la.glowAt.x * S, base.y }, la.lightZ * S, 220 * lightK, { 1.0f, 0.72f, 0.4f, 1 }, 1.15f * flick * lightK, true });
}

void submitProp(Renderer& R, const ArtSet& a, const Prop& p, float t, unsigned char alpha, float grow, float drop) {
  if (!a.has(p.el, p.style)) return;   // its art is generated on first use (WorldScene::ensureArt)
  DrawItem d;
  float wv = windAt(p.pos.x, t, p.phase);
  int nf = a.frames[(int)p.el][p.style % VARIANTS];
  int dir = p.dir >= 0 ? p.dir : dirOf(p.pos);
  if (nf > 1 && (p.el == Element::Relic || p.el == Element::Structure || p.el == Element::Decor)) d.sprite = a.sprite(p.el, p.style, p.variant, (int)(t * 6 + p.phase * 3) % nf, dir);   // fire / glyphs loop by time
  else if (nf > 1) {   // pixel art: the wind picks the lean frame (the whole grove sways with the gusts)
    int f = (int)std::lround((std::clamp(wv * 0.75f, -1.0f, 1.0f) * 0.5f + 0.5f) * (nf - 1));
    d.sprite = a.sprite(p.el, p.style, p.variant, f, dir);
  } else d.sprite = a.sprite(p.el, p.style, p.variant, 0, dir);
  d.flip = a.dirs[(int)p.el][p.style % VARIANTS] > 0 ? false : p.flip;   // 3D sheets: facing comes from the direction
  const bool pixel = R.atlas[d.sprite].pixel;
  d.pos = p.pos;
  d.depth = depthAt(p.pos.y);
  d.scale = p.scale * grow;
  if (drop > 0) { d.pos.y -= drop; d.lift = drop; }   // falling in: its shadow waits on the ground
  d.tint = { 255, 255, 255, alpha };
  float w = pixel ? 0.0f : wv;
  switch (p.el) {
    case Element::Tree: d.sway = w * 4.0f; d.shadow = 1; d.contact = 11; break;
    case Element::Conifer: d.sway = w * 3.0f; d.shadow = 1; d.contact = 16; break;
    case Element::Bush: d.sway = w * 1.5f; d.shadow = 0.7f; d.contact = 18; break;
    case Element::Rock: case Element::Feature: case Element::Relic: case Element::Structure: case Element::Decor: d.shadow = 0.9f; d.contact = p.radius() * 0.9f; break;
    case Element::Plant: d.shadow = 1; d.contact = 12; break;
    case Element::Wild: d.shadow = 0.7f; d.contact = 10; break;
    default: break;
  }
  R.draw(d);
}

void submitWorld(Renderer& R, const Map& m, const ArtSet& a, const ViewState& v) {
  const float t = v.time;
  const bool building = v.reveal < 1e8f;   // the live build
  if (!building || v.reveal >= 0) {
  // When each thing arrives in the live build: trees spring up in a wave out from the Heartflame,
  // then stones, buildings and relics drop in. Done: everything, as it is.
  auto arrive = [&](const Prop& p, float& grow, float& drop, unsigned char& al) {
    grow = 1; drop = 0; al = 255;
    if (!building) return true;
    const bool green = p.el == Element::Tree || p.el == Element::Conifer || p.el == Element::Bush || p.el == Element::Plant || p.el == Element::Wild;
    const float d = std::clamp(Vector2Distance(p.pos, m.heart) / 1500.0f, 0.0f, 1.0f);
    const float h = std::fmod(std::fabs(std::sin(p.pos.x * 12.9898f + p.pos.y * 78.233f) * 43758.55f), 1.0f);
    const float t0 = green ? RV_TREES + d * 1.1f + h * 0.25f : RV_THINGS + d * 0.8f + h * 0.2f;
    const float k = (v.reveal - t0) / (green ? 0.42f : 0.5f);
    if (k <= 0) return false;
    const float q = std::min(k, 1.0f);
    if (green) { const float c1 = 1.9f, c3 = c1 + 1; grow = 1 + c3 * (q - 1) * (q - 1) * (q - 1) + c1 * (q - 1) * (q - 1); grow = std::max(0.02f, grow); }   // up, a little past, and settle
    else {   // a bounce as it lands
      float b; const float x = q;
      if (x < 1 / 2.75f) b = 7.5625f * x * x; else if (x < 2 / 2.75f) { const float y = x - 1.5f / 2.75f; b = 7.5625f * y * y + 0.75f; }
      else if (x < 2.5f / 2.75f) { const float y = x - 2.25f / 2.75f; b = 7.5625f * y * y + 0.9375f; } else { const float y = x - 2.625f / 2.75f; b = 7.5625f * y * y + 0.984375f; }
      drop = (1 - b) * 110; al = (unsigned char)(255 * std::min(1.0f, k * 4));
    }
    return true;
  };
  // The world goes on past the play area: the surrounding land's trees and rocks, culled to view.
  const Rectangle vr = { v.visible.x - 90, v.visible.y - 40, v.visible.width + 180, v.visible.height + 160 };
  float gw, dr; unsigned char al;
  for (auto& p : v.outer)
    if (p.pos.x > vr.x && p.pos.x < vr.x + vr.width && p.pos.y > vr.y && p.pos.y < vr.y + vr.height && arrive(p, gw, dr, al)) submitProp(R, a, p, t, al, gw, dr);
  for (auto& p : m.props) if (arrive(p, gw, dr, al)) submitProp(R, a, p, t, al, gw, dr);
  const float thingsK = building ? std::clamp((v.reveal - RV_THINGS) / 0.5f, 0.0f, 1.0f) : 1.0f;
  for (auto& b : v.bridges) {
    if (b.sprite <= 0 || thingsK <= 0) continue;
    DrawItem d; d.sprite = b.sprite; d.pos = b.pos; d.depth = b.depth; d.shadow = 0.6f; R.draw(d);
  }

  const auto rcs = m.rifts();
  for (size_t ri = 0; ri < rcs.size() && !m.spawnIsEdge(); ri++) {   // off-screen spawns: nothing stands there
    Vector2 rc = rcs[ri];
    Vector2 rd{ 1, 0 }; m.nearestRoad(rc, &rd);
    Vector2 g = Vector2Normalize({ rd.x, rd.y * (TW / TH) });                 // along the road, ground space
    Vector2 ahead = { rc.x + g.x * 46, rc.y + g.y * 46 * (TH / TW) };
    if (!m.spawnIsMandala()) ahead = { -1e9f, -1e9f };   // structure spawn: the dark world's rift
    float open = ri < v.riftOpen.size() ? v.riftOpen[ri] : 0;
    if (thingsK <= 0) continue;
    submitRift(R, a.rifts[m.riftStyle % VARIANTS], rc, depthAt(rc.y), t, 1, m.portalDir(rc), ahead, open);
  }

  const float lightK = building ? std::clamp((v.reveal - RV_LIGHT) / 0.45f, 0.0f, 1.0f) : 1.0f;
  for (auto& s : v.sources) {
    if (lightK <= 0) break;   // the lights kindle last
    float flick = (1.0f + 0.05f * std::sin(t * 9.0f + s.pos.x) + 0.03f * std::sin(t * 23.0f + s.pos.y)) * (lightK < 1 ? 0.2f + 0.8f * lightK + 0.6f * std::sin(lightK * 3.14159f) : 1.0f);   // kindling: a swell, then steady
    if (s.heart) submitHeart(R, a.hearts[m.heartStyle % VARIANTS], s.pos, depthAt(s.pos.y), t, flick, v.lightK, m.portalDir(s.pos), v.heartHp, v.heartFlash, v.heartOut);
    else submitLantern(R, a.lanterns[m.lanternStyle % VARIANTS], s.pos, depthAt(s.pos.y), t, flick, s.pos.x * 0.01f, v.lightK);
    R.territory(s.pos, s.radius + TW * 0.5f, (s.radius + TW * 0.5f) * (TH / TW));
  }
  }

  if (v.hoverOn) {
    DrawItem h; h.sprite = v.hoverValid ? a.hover : a.hoverBad; h.pos = v.hover;
    h.depth = 0.5f; h.scale = 0.7f; h.layer = LAYER_OVERLAY;
    h.tint = { 255, 255, 255, (unsigned char)(200 + 55 * std::sin(t * 4)) };
    R.draw(h);
  }
}

} // namespace ew
