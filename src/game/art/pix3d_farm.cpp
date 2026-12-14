// 3D pixel-art buildings of the countryside (Element::Structure): the farms, mills and wayside
// things of Hearthmeadow, the landmarks that make each designed level a place. Light world: lived-in
// and warm; dark world: the same buildings burnt and abandoned, with violet light where the hearth
// was. The windmill's sails turn (4 frames, a quarter turn: four sails make it a seamless loop); the
// rest are still. Model space as everywhere: x east, y north (front faces -y), z up, texels
// (a figure is about 16 texels tall).
#include "game/art/pix3d_art.h"
#include <algorithm>
#include <cmath>

namespace ew::pix3 {
namespace {

using pix::ramp;
using pix::rgba;
Vector3 V(float x, float y, float z) { return { x, y, z }; }
int glowMat(Model& m, Col c) { Mat g; g.ramp = ramp(c); g.emissive = true; g.glow = rgba(c); return m.mat(g); }

struct Kit {
  int plaster, timber, roof, stone, thatch, wood, glass, dark, straw, cloth, iron, tuft, pebble, field;
  bool burnt;
};
Kit kit(Model& m, bool dark) {
  Kit k;
  k.burnt = dark;
  Mat pl; pl.ramp = ramp(dark ? rgb(0x6a6270) : rgb(0xe8dcc0)); pl.speck = 0.04f; k.plaster = m.mat(pl);
  k.timber = m.mat(ramp(dark ? rgb(0x2a2228) : rgb(0x5a3a26)));
  Mat rf; rf.ramp = ramp(dark ? rgb(0x3a3440) : rgb(0xa8503a)); rf.speck = 0.05f;
  rf.paint = [](const Hit& h, int& sh, Color&, Color&) { if (std::fmod(h.p.z + 40, 1.6f) < 0.35f) sh = std::max(0, sh - 1); };   // courses of tiles
  k.roof = m.mat(rf);
  Mat st; st.ramp = ramp(dark ? rgb(0x5a5660) : rgb(0xb0a690)); st.speck = 0.1f;
  st.paint = [](const Hit& h, int& sh, Color&, Color&) { float row = std::floor(h.p.z / 2.2f); if (std::fmod(h.p.z + 40, 2.2f) < 0.3f || std::fmod(h.local.x + h.local.y + row * 1.7f + 40, 3.4f) < 0.25f) sh = std::max(0, sh - 1); };   // coursed stone
  k.stone = m.mat(st);
  Mat th; th.ramp = ramp(dark ? rgb(0x4a4238) : rgb(0xd0a858)); th.speck = 0.12f; k.thatch = m.mat(th);
  k.wood = m.mat(ramp(dark ? rgb(0x3a3036) : rgb(0x8a6040)), 0.06f);
  k.glass = dark ? glowMat(m, rgb(0x9a6aff)) : glowMat(m, rgb(0xffc870));   // lit windows
  k.dark = m.mat(ramp(rgb(0x241a1c)));
  k.straw = m.mat(ramp(dark ? rgb(0x5a5040) : rgb(0xe8c068)), 0.15f);
  k.cloth = m.mat(ramp(dark ? rgb(0x4a3a5a) : rgb(0xc8b090)), 0.05f);
  k.iron = m.mat(ramp(rgb(0x4a4448)));
  k.tuft = m.mat(ramp(dark ? rgb(0x38304a) : rgb(0x5e9440)));
  k.pebble = m.mat(ramp(dark ? rgb(0x4a4652) : rgb(0xa49c8a)), 0, 4);
  Mat fs; fs.ramp = ramp(dark ? rgb(0x524e5a) : rgb(0x9c9480)); fs.facets = 5; fs.speck = 0.05f; k.field = m.mat(fs);   // fieldstone
  return k;
}
/** Grass tufts at (x, y): three blades fanning out. */
void tuftAt(Model& m, const Kit& k, float x, float y, float h, float a) {
  for (int b = -1; b <= 1; b++) { const float ba = a + b * 0.75f; m.cone(V(x, y, 0), V(x + std::cos(ba) * 1.1f, y + std::sin(ba) * 0.8f, h * (b ? 0.72f : 1.0f)), 0.6f, 0.05f, k.tuft, 1); }
}
/** The foot of a building on a rectangle (half extents hx, hy): fieldstones bedded along the walls,
 *  half in the earth, and weeds where the wall meets the ground. */
void footing(Model& m, Rng& r, const Kit& k, float hx, float hy, int stones, int tufts) {
  auto edge = [&](float& x, float& y, float out) {
    const float t = r.range(0, 2 * (hx + hy)); const int side = t < hx ? 0 : t < 2 * hx ? 1 : t < 2 * hx + hy ? 2 : 3;
    const float u = r.range(-1, 1);
    if (side == 0) { x = u * hx; y = -hy - out; } else if (side == 1) { x = u * hx; y = hy + out; } else if (side == 2) { x = -hx - out; y = u * hy; } else { x = hx + out; y = u * hy; }
  };
  for (int i = 0; i < stones; i++) { float x, y; edge(x, y, r.range(0.0f, 0.8f)); const float sz = r.range(1.4f, 2.4f); m.ball(V(x, y, 0.2f), V(sz, sz * 0.85f, sz * 0.7f), k.field, 0); }
  for (int i = 0; i < tufts; i++) { float x, y; edge(x, y, r.range(0.3f, 1.4f)); tuftAt(m, k, x, y, r.range(2.0f, 3.6f), r.range(0, TAU)); }
}
/** The same round a circle of radius rad. */
void footRing(Model& m, Rng& r, const Kit& k, float rad, int stones, int tufts) {
  for (int i = 0; i < stones; i++) { const float a = (i + r.range(-0.3f, 0.3f)) / stones * TAU, sz = r.range(1.5f, 2.5f); m.ball(V(std::cos(a) * (rad + 0.4f), std::sin(a) * (rad + 0.4f), 0.2f), V(sz, sz * 0.85f, sz * 0.7f), k.field, 0); }
  for (int i = 0; i < tufts; i++) { const float a = r.range(0, TAU), d = rad + r.range(0.6f, 2.0f); tuftAt(m, k, std::cos(a) * d, std::sin(a) * d, r.range(2.0f, 3.6f), a); }
}

/** A gable roof as stepped courses (ridge along x), eaves overhanging the walls. */
void gable(Model& m, Vector3 c, float hx, float hy, float rise, int mat, int layers = 9, int keep = 99) {
  for (int i = 0; i < layers && i < keep; i++) {
    float t = (float)i / layers;
    m.box(V(c.x, c.y, c.z + rise * t + rise / layers * 0.5f), V(hx, std::max(0.6f, hy * (1 - t)), rise / layers * 0.5f), 0, mat);
  }
}
/** A window: a lit pane in a dark frame, set into the wall's front (-y) face. */
void window(Model& m, const Kit& k, float x, float y, float z, float w = 1.6f, float h = 2.0f) {
  m.box(V(x, y - 0.15f, z), V(w + 0.4f, 0.3f, h + 0.4f), 0, k.timber);
  m.box(V(x, y - 0.35f, z), V(w, 0.2f, h), 0, k.glass);
}

void farmhouse(Model& m, const Kit& k, Rng& r) {
  m.box(V(0, 0, 0.8f), V(16.8f, 10.8f, 1.6f), 0, k.field);                        // a fieldstone footing, bedded in
  footing(m, r, k, 16.8f, 10.8f, 14, 12);
  m.box(V(0, -12.4f, 0.3f), V(3.2f, 1.6f, 0.6f), 0.04f, k.field);                // the door step
  m.box(V(0, 0, 8), V(16, 10, 6), 0, k.plaster);                                  // walls
  for (int s = -1; s <= 1; s += 2) { m.box(V(s * 15.6f, -9.8f, 8), V(0.7f, 0.6f, 6), 0, k.timber); m.box(V(s * 15.6f, 9.8f, 8), V(0.7f, 0.6f, 6), 0, k.timber); }
  m.box(V(0, -10.2f, 9.8f), V(16, 0.4f, 0.6f), 0, k.timber);                      // the beam across the front
  m.box(V(0, -10.3f, 4.6f), V(2.4f, 0.4f, 3.6f), 0, k.dark);                      // door
  m.box(V(0, -10.6f, 4.6f), V(2.0f, 0.2f, 3.2f), 0, k.wood);
  window(m, k, -9, -10, 6); window(m, k, 9, -10, 6);
  window(m, k, -9, -10, 12, 1.4f, 1.4f); window(m, k, 9, -10, 12, 1.4f, 1.4f);
  gable(m, V(0, 0, 14), 17.5f, 12, 13, k.roof, 9, k.burnt ? 6 : 99);
  m.box(V(10, 3, 22), V(1.8f, 1.8f, 6), 0, k.stone);                              // chimney
  if (k.burnt) for (int i = 0; i < 3; i++) m.cone(V(-6 + i * 6.0f, 0, 22), V(-7 + i * 6.0f, 0.5f, 25 + i), 0.5f, 0.3f, k.timber, 0);   // charred rafters
  m.height = 30;
}

void barn(Model& m, const Kit& k, Rng& r) {
  Mat red; red.ramp = ramp(k.burnt ? rgb(0x3a2a30) : rgb(0x9a3a2a)); red.speck = 0.05f;
  red.paint = [](const Hit& h, int& sh, Color&, Color&) { if (std::abs(h.n.z) < 0.6f && std::fmod(h.local.x + h.local.y + 40, 1.8f) < 0.25f) sh = std::max(0, sh - 1); };   // boards
  int boards = m.mat(red);
  m.box(V(0, 0, 0.9f), V(20.6f, 13.6f, 1.8f), 0, k.field);                       // stone footing
  footing(m, r, k, 20.6f, 13.6f, 16, 14);
  m.box(V(0, 0, 9.5f), V(20, 13, 7.5f), 0, boards);
  m.box(V(0, -13.3f, 7), V(6, 0.4f, 6.5f), 0, k.dark);                            // the big doors, open
  for (int s = -1; s <= 1; s += 2) { m.box(V(s * 3, -13.5f, 7), V(2.8f, 0.3f, 6.3f), 0, k.wood); m.cone(V(s * 5.6f, -13.8f, 1), V(-s * 0.4f, -13.8f, 13), 0.4f, 0.4f, k.plaster, 0); }   // door cross-braces
  m.box(V(0, -13.4f, 15.8f), V(3, 0.4f, 1.6f), 0, k.dark);                        // hayloft door
  m.ball(V(0, -13.2f, 14.6f), V(2.6f, 0.8f, 0.8f), k.straw, 0);                   // hay spilling out
  gable(m, V(0, 0, 17), 21, 14.5f, 16, k.roof, 10, k.burnt ? 5 : 99);
  m.height = 34;
}

void windmill(Model& m, const Kit& k, float ph, Rng& r) {
  m.cone(V(0, 0, -1), V(0, 0, 2.2f), 11.2f, 10.8f, k.field, 0);                  // a plinth of fieldstone
  footRing(m, r, k, 11.2f, 12, 10);
  m.box(V(0, -11.8f, 0.3f), V(2.6f, 1.4f, 0.6f), 0, k.field);                    // the door step
  m.cone(V(0, 0, 0), V(0, 0, 34), 10, 6.5f, k.stone, 0);                          // the tower
  m.box(V(0, -8.9f, 4.4f), V(2, 0.5f, 3.8f), 0, k.dark);                          // door
  window(m, k, 0, -7.8f, 16, 1.2f, 1.6f); window(m, k, 0, -7.0f, 26, 1.0f, 1.4f);
  m.ball(V(0, 0, 36), V(7.6f, 8.4f, 5.4f), k.burnt ? k.timber : k.thatch, 0);     // the cap
  m.cone(V(0, -6, 37), V(0, -9.6f, 37), 1.6f, 1.2f, k.wood, 0);                    // the axle
  const Vector3 hub = V(0, -10, 37);
  m.ball(hub, V(1.6f, 1.2f, 1.6f), k.wood, 0);
  const int sails = k.burnt ? 3 : 4;   // a sail torn off in the dark world
  for (int i = 0; i < sails; i++) {
    float a = (k.burnt ? 0.2f : ph * TAU * 0.25f) + i * TAU / 4;   // a quarter turn over the loop
    float ca = std::cos(a), sa = std::sin(a);
    Vector3 tip = V(hub.x + ca * 27, hub.y, hub.z + sa * 27);
    m.cone(hub, tip, 0.7f, 0.5f, k.wood, 0);                                       // the spar
    Vector3 side = V(-sa * 2.6f, 0, ca * 2.6f);                                    // the cloth beside it
    m.cone(V(hub.x + ca * 8 + side.x, hub.y + 0.3f, hub.z + sa * 8 + side.z), V(tip.x + side.x * 0.9f, tip.y + 0.3f, tip.z + side.z * 0.9f), 2.3f, 2.0f, k.cloth, 0);
  }
  m.height = 64;
}

void haystack(Model& m, const Kit& k, Rng& r) {
  for (int i = 0; i < 9; i++) { const float a = r.range(0, TAU), d = r.range(7, 11); m.ball(V(std::cos(a) * d, std::sin(a) * d * 0.85f, 0), V(r.range(1.2f, 2.2f), r.range(0.8f, 1.4f), 0.5f), k.straw, 0); }   // loose straw round it
  m.ball(V(0, 0, 0.8f), V(8.6f, 7.6f, 1.6f), k.straw, 0);                          // the skirt where it settles
  m.ball(V(0, 0, 5), V(8, 7, 6.5f), k.straw, 0);
  m.cone(V(0, 0, 9), V(0, 0, 15), 5.5f, 0.6f, k.straw, 0);
  m.cone(V(0, 0, 14), V(0.6f, 0, 17), 0.4f, 0.2f, k.wood, 0);                      // the stake through the top
  m.ball(V(9, -3, 2.4f), V(3.2f, 2.6f, 2.4f), k.straw, 0);                        // a small heap beside
  m.height = 17;
}

void well(Model& m, const Kit& k, Rng& r) {
  for (int i = 0; i < 10; i++) { const float a = (i + r.range(-0.2f, 0.2f)) * TAU / 10; m.ball(V(std::cos(a) * 7.6f, std::sin(a) * 7.6f, -0.2f), V(2.4f, 2.0f, 0.8f), k.field, 0); }   // flagstones round it
  footRing(m, r, k, 9.6f, 0, 6);
  m.cone(V(0, 0, 0), V(0, 0, 5), 5.6f, 5.6f, k.stone, 0);
  m.ball(V(0, 0, 5), V(4.4f, 4.4f, 0.4f), k.dark, 0);                             // the dark water
  for (int s = -1; s <= 1; s += 2) m.box(V(s * 4.6f, 0, 9), V(0.6f, 0.6f, 5), 0, k.timber);   // posts
  m.cone(V(-4.6f, 0, 11), V(4.6f, 0, 11), 0.6f, 0.6f, k.wood, 0);                 // the winch
  m.cone(V(1, 0, 11), V(1, 0, 7.5f), 0.15f, 0.15f, k.iron, 0);                     // rope
  m.cone(V(1, 0, 7.5f), V(1, 0, 5.8f), 1.0f, 0.8f, k.wood, 0);                     // bucket
  gable(m, V(0, 0, 14), 6.4f, 5, 4.5f, k.roof, 5);
  m.height = 19;
}

void scarecrow(Model& m, const Kit& k, Rng& r) {
  m.ball(V(0, 0, 0), V(2.4f, 2.2f, 1.0f), k.pebble, 0);                           // earth packed round the post
  footRing(m, r, k, 2.4f, 4, 4);
  m.cone(V(0, 0, 0), V(0, 0, 20), 0.6f, 0.5f, k.wood, 0);                         // post
  m.cone(V(-7, 0, 15), V(7, 0, 15), 0.5f, 0.5f, k.wood, 0);                       // crossbar
  m.box(V(0, 0, 13), V(3.6f, 1.6f, 3.6f), 0, k.cloth);                            // shirt
  for (int s = -1; s <= 1; s += 2) { m.cone(V(s * 3.4f, 0, 15), V(s * 6.6f, 0, 14.4f), 1.2f, 0.9f, k.cloth, 0); m.ball(V(s * 7.2f, 0, 14.2f), V(0.9f, 0.6f, 1.4f), k.straw, 0); }   // sleeves and straw hands
  m.ball(V(0, 0, 19.4f), V(2.4f, 2.2f, 2.6f), k.straw, 0);                        // sack head
  m.cone(V(0, 0, 21), V(0, 0, 24.5f), 4, 1.2f, k.burnt ? k.timber : k.thatch, 0);   // hat
  m.ball(V(0, 0, 9), V(2.2f, 1.2f, 1.2f), k.straw, 0);                            // straw at the hem
  m.height = 25;
}

void shrine(Model& m, const Kit& k, Rng& r) {
  m.box(V(0, 0, 0.5f), V(5, 5, 1.5f), 0, k.field);
  footing(m, r, k, 5, 5, 6, 6);
  m.box(V(0, 0, 9), V(3.2f, 3.2f, 7), 0, k.stone);                                // pillar
  m.box(V(0, -3.0f, 11), V(2.0f, 0.4f, 2.6f), 0, k.dark);                         // the niche
  m.ball(V(0, -3.2f, 10.4f), V(0.9f, 0.6f, 1.3f), k.glass, 0);                    // its little flame
  gable(m, V(0, 0, 16), 4.4f, 4.4f, 5, k.roof, 5);
  m.cone(V(0, 0, 21), V(0, 0, 23.5f), 0.5f, 0.3f, k.iron, 0);                      // finial
  for (int s = -1; s <= 1; s += 2) m.ball(V(s * 4, -5, 1.6f), V(1.4f, 1.2f, 1.2f), k.straw, 0);   // offerings
  m.height = 24;
  m.light = V(0, -3.2f, 10.4f);
}

void fence(Model& m, const Kit& k, Rng& r) {
  for (int i = 0; i < 7; i++) {
    float x = -18 + i * 6.0f, lean = (i % 3 == 1 ? 0.4f : 0);
    m.ball(V(x, 0, 0), V(1.4f, 1.2f, 0.6f), k.pebble, 0);                           // the earth heaved round each post
    if (i % 2 == 0) tuftAt(m, k, x + r.range(-1.2f, 1.2f), r.range(-1.5f, 1.5f), r.range(2.2f, 3.4f), r.range(0, TAU));
    m.cone(V(x, 0, 0), V(x + lean, 0, 7), 0.6f, 0.5f, k.wood, 0);
  }
  if (!k.burnt) { m.cone(V(-18, 0, 5.4f), V(18, 0, 5.4f), 0.4f, 0.4f, k.wood, 0); m.cone(V(-18, 0, 2.8f), V(18, 0, 2.8f), 0.4f, 0.4f, k.wood, 0); }
  else m.cone(V(-18, 0, 5.4f), V(4, 0, 4.2f), 0.4f, 0.4f, k.wood, 0);             // a rail fallen
  m.height = 8;
}

void haycart(Model& m, const Kit& k, Rng& r) {
  for (int i = 0; i < 5; i++) tuftAt(m, k, r.range(-8, 8), r.range(-5, 5), r.range(2.2f, 3.6f), r.range(0, TAU));
  for (int i = 0; i < 4; i++) m.ball(V(r.range(-7, 7), r.range(-4, 4), 0), V(1.6f, 1.0f, 0.4f), k.straw, 0);   // hay fallen from the load
  m.box(V(0, 0, 5), V(9, 5, 1), 0, k.wood);                                       // bed
  for (int s = -1; s <= 1; s += 2) m.box(V(0, s * 4.6f, 7.2f), V(9, 0.4f, 1.4f), 0, k.wood);   // sides
  m.ball(V(0, 0, 9), V(8, 4.4f, 4), k.straw, 0);                                  // the load
  for (int s = -1; s <= 1; s += 2) { m.cone(V(-2, s * 5.4f, 4), V(-2, s * 6.4f, 4), 4, 4, k.wood, 0); m.cone(V(-2, s * 6.5f, 4), V(-2, s * 6.8f, 4), 1, 1, k.iron, 0); }   // wheels
  for (int s = -1; s <= 1; s += 2) m.cone(V(9, s * 3, 4.6f), V(19, s * 2, 1.2f), 0.5f, 0.4f, k.wood, 0);   // shafts resting on the ground
  m.height = 13;
}

void signpost(Model& m, const Kit& k, Rng& r) {
  footRing(m, r, k, 2.2f, 4, 4);
  m.cone(V(0, 0, 0), V(0, 0, 18), 0.7f, 0.6f, k.wood, 0);
  m.box(V(4, 0, 15), V(4.6f, 0.4f, 1.3f), 0.15f, k.wood);                         // a board pointing east
  m.box(V(-3.6f, 0, 11.6f), V(4.2f, 0.4f, 1.2f), -0.25f, k.wood);                 // and one west
  m.cone(V(0, 0, 18), V(0, 0, 19.4f), 0.9f, 0.1f, k.roof, 0);
  m.ball(V(0, 0, 1), V(2.2f, 2.2f, 1), k.stone, 0);                               // stones at its foot
  m.height = 20;
}

void structureModel(Model& m, World w, int st, float ph) {
  const Kit k = kit(m, w == World::Dark);
  m.smooth = true;
  m.ground = true;
  Rng r(0x5eed00 + st * 977);   // the same footing stones and weeds every frame
  switch (st) {
    case 0: windmill(m, k, ph, r); break;
    case 1: farmhouse(m, k, r); break;
    case 2: barn(m, k, r); break;
    case 3: haystack(m, k, r); break;
    case 4: well(m, k, r); break;
    case 5: scarecrow(m, k, r); break;
    case 6: shrine(m, k, r); break;
    case 7: fence(m, k, r); break;
    case 8: haycart(m, k, r); break;
    default: signpost(m, k, r); break;
  }
}

} // namespace

bool structureLoops(World w, int style) { return style % VARIANTS == 0 && w == World::Light; }

Sheet structure(World w, int style, const Palette& p, uint64_t seed, Vector3 sun, int dirs) {
  (void)p;
  const int st = style % VARIANTS, frames = structureLoops(w, st) ? 4 : 1;
  return make(seed, frames, [&](Model& m, Rng&, int f, int n) {
    structureModel(m, w, st, (float)f / std::max(1, n));
    if (st <= 2) {   // the big buildings: built larger (in the model, so the pixel grid stays whole)
      const float k = 1.4f;
      for (auto& pr : m.prims) { pr.a = { pr.a.x * k, pr.a.y * k, pr.a.z * k }; pr.b = { pr.b.x * k, pr.b.y * k, pr.b.z * k }; pr.r = { pr.r.x * k, pr.r.y * k, pr.r.z * k }; }
      m.height *= k; m.light = { m.light.x * k, m.light.y * k, m.light.z * k };
    }
  }, sun, dirs, TILED);
}


// ================================================================ decor (Element::Decor)
// Small, quiet things that make the land feel lived in: beehives, a birdbath, a bench, stepping
// stones, a birdhouse, a barrow of flowers, prayer flags, a log pile, a picnic, a sundial. Dark
// world: the same things weathered and left behind.
namespace {
void beehives(Model& m, const Kit& k) {
  m.box(V(0, 0, 3.4f), V(9, 3.2f, 0.5f), 0, k.wood);                              // the plank stand
  for (int s = -1; s <= 1; s += 2) { m.box(V(s * 7, -2, 1.5f), V(0.6f, 0.6f, 1.5f), 0, k.timber); m.box(V(s * 7, 2, 1.5f), V(0.6f, 0.6f, 1.5f), 0, k.timber); }
  Mat sk; sk.ramp = ramp(k.burnt ? rgb(0x5a5040) : rgb(0xd8a850)); sk.speck = 0.08f;
  sk.paint = [](const Hit& h, int& sh, Color&, Color&) { if (std::fmod(h.p.z + 40, 1.3f) < 0.32f) sh = std::max(0, sh - 1); };   // coiled straw rings
  int skep = m.mat(sk);
  for (int i = 0; i < 3; i++) {
    float x = -6 + i * 6.0f;
    m.ball(V(x, 0, 6.6f), V(2.8f, 2.8f, 3.6f), skep, 0);
    m.box(V(x, -2.6f, 4.4f), V(0.8f, 0.3f, 0.5f), 0, k.dark);                   // the entrance
  }
  if (!k.burnt) { int bee = glowMat(m, rgb(0xffd860)); for (int i = 0; i < 4; i++) m.ball(V(-6 + i * 4.0f, -4.5f, 9 + (i % 2) * 2.0f), V(0.35f, 0.35f, 0.35f), bee, 0); }   // a few bees
  m.height = 12;
}
void birdbath(Model& m, const Kit& k) {
  m.cone(V(0, 0, 0), V(0, 0, 1), 3.2f, 2.8f, k.stone, 0);
  m.cone(V(0, 0, 1), V(0, 0, 7), 1.3f, 1.0f, k.stone, 0);                         // the stem
  m.cone(V(0, 0, 7), V(0, 0, 8.6f), 3.0f, 4.6f, k.stone, 0);                     // the basin
  m.cone(V(0, 0, 8.4f), V(0, 0, 8.7f), 3.8f, 3.8f, m.mat(ramp(k.burnt ? rgb(0x2a2440) : rgb(0x7ab0c8))), 0);   // water
  if (!k.burnt) { int bird = m.mat(ramp(rgb(0x8a6a4a))); m.ball(V(3.4f, 0.6f, 9.6f), V(0.9f, 0.6f, 0.7f), bird, 0); m.ball(V(3.9f, 0.4f, 10.3f), V(0.45f, 0.45f, 0.45f), bird, 0); }   // a sparrow on the rim
  m.height = 12;
}
void bench(Model& m, const Kit& k) {
  for (int s = -1; s <= 1; s += 2) { m.box(V(s * 6, 0, 1.7f), V(0.6f, 1.6f, 1.7f), 0, k.timber); m.box(V(s * 6, 1.6f, 4.6f), V(0.5f, 0.4f, 3.0f), 0, k.timber); }
  for (int i = 0; i < 3; i++) m.box(V(0, -1.0f + i * 1.0f, 3.6f), V(7, 0.42f, 0.25f), 0, k.wood);   // seat slats
  for (int i = 0; i < 2; i++) m.box(V(0, 1.8f, 5.6f + i * 1.4f), V(7, 0.25f, 0.45f), 0, k.wood);    // back slats
  if (k.burnt) m.box(V(3, -0.5f, 3.4f), V(3, 1.6f, 0.2f), 0.3f, k.dark);         // a broken slat
  m.height = 9;
}
void steppingStones(Model& m, const Kit& k) {
  Mat fs; fs.ramp = ramp(k.burnt ? rgb(0x4a4652) : rgb(0xc0b8a8)); fs.facets = 5; int flat = m.mat(fs);
  const Vector3 at[5] = { V(-9, 3, 0), V(-4, -1, 0), V(1, 2, 0), V(6, -2, 0), V(10, 1.5f, 0) };
  for (int i = 0; i < 5; i++) { m.ball(V(at[i].x, at[i].y, 0.3f), V(2.4f - (i % 2) * 0.4f, 1.8f, 0.7f), flat, 0); }
  m.height = 3;
}
void birdhouse(Model& m, const Kit& k) {
  m.cone(V(0, 0, 0), V(0, 0, 16), 0.6f, 0.5f, k.timber, 0);                      // the pole
  m.box(V(0, 0, 17.6f), V(2.2f, 2.0f, 2.0f), 0, k.wood);                          // the house
  m.box(V(0, -2.05f, 18), V(0.7f, 0.1f, 0.7f), 0, k.dark);                        // its door
  gable(m, V(0, 0, 19.4f), 2.8f, 2.6f, 2.2f, k.roof, 4);
  if (!k.burnt) { int bird = m.mat(ramp(rgb(0x5a7aa8))); m.ball(V(0, -2.6f, 16.6f), V(0.8f, 0.6f, 0.6f), bird, 0); }   // a bluebird on the perch
  m.height = 22;
}
void flowerBarrow(Model& m, const Kit& k) {
  m.box(V(0, 0, 3.4f), V(4.2f, 2.8f, 1.6f), 0, k.wood);                           // the tray
  m.cone(V(-5.2f, 0, 2.2f), V(-4.6f, 0, 2.2f), 2.2f, 2.2f, k.timber, 0);          // the wheel
  for (int s = -1; s <= 1; s += 2) m.cone(V(3.6f, s * 1.8f, 3.2f), V(8, s * 2.2f, 1.6f), 0.35f, 0.3f, k.timber, 0);   // handles
  static const unsigned FL[4] = { 0xd8405a, 0xf0c040, 0xe890c0, 0xf4f0e0 };
  const int leaf = m.mat(ramp(k.burnt ? rgb(0x3a3440) : rgb(0x4a8a44)));
  for (int i = 0; i < 9; i++) {
    float x = -3 + (i % 3) * 3.0f, y = -1.6f + (i / 3) * 1.6f;
    m.ball(V(x, y, 5.4f), V(1.2f, 1.2f, 0.9f), leaf, 0);
    m.ball(V(x + 0.3f, y - 0.2f, 6.2f), V(0.8f, 0.8f, 0.6f), m.mat(ramp(k.burnt ? rgb(0x5a4a60) : rgb(FL[i % 4]))), 0);
  }
  m.height = 9;
}
void prayerFlags(Model& m, const Kit& k, float ph) {
  for (int s = -1; s <= 1; s += 2) m.cone(V(s * 11, 0, 0), V(s * 11, 0, 15), 0.5f, 0.4f, k.timber, 0);
  static const unsigned FC[5] = { 0x4a7ac8, 0xf4f0e0, 0xd8483a, 0x5aa84a, 0xf0c840 };
  for (int i = 0; i < 9; i++) {
    float t = (i + 0.5f) / 9, x = -11 + 22 * t, z = 14.4f - std::sin(t * PIF) * 3.0f;   // the line sags
    float flut = 0.25f * std::sin(ph * TAU + i);
    m.box(V(x, 0, z - 1.3f), V(0.95f, 0.15f, 1.2f), flut, m.mat(ramp(k.burnt ? rgb(0x4a4450) : rgb(FC[i % 5]))), 0.6f);
  }
  m.height = 17;
}
void logPile(Model& m, const Kit& k) {
  Mat end; end.ramp = ramp(k.burnt ? rgb(0x3a3036) : rgb(0xc09060)); end.paint = [](const Hit& h, int& sh, Color&, Color&) { if (std::fmod(std::hypot(h.local.x, h.local.y) * 0 + std::abs(h.local.z) * 4, 1.0f) < 0.3f) sh = std::max(0, sh - 1); }; int ends = m.mat(end);
  for (int i = 0; i < 6; i++) {
    float z = 1.3f + (i < 3 ? 0 : (i < 5 ? 2.4f : 4.8f)), x = -2.6f + (i < 3 ? i * 2.6f : i < 5 ? (i - 3) * 2.6f + 1.3f : 2.6f);
    m.cone(V(x, -4, z), V(x, 4, z), 1.25f, 1.25f, k.wood, 0);
    m.cone(V(x, -4.05f, z), V(x, -3.95f, z), 1.0f, 1.0f, ends, 0);
  }
  m.cone(V(6.5f, -1, 0), V(6.5f, -1, 2.2f), 1.8f, 1.8f, k.wood, 0);              // a chopping block
  m.cone(V(6.2f, -1.2f, 2.2f), V(7.8f, -2.4f, 6), 0.3f, 0.3f, k.timber, 0);      // the axe in it
  m.box(V(6.4f, -1.1f, 2.6f), V(0.9f, 0.2f, 0.6f), 0.6f, k.iron);
  m.height = 8;
}
void picnic(Model& m, const Kit& k) {
  Mat bl; bl.ramp = ramp(k.burnt ? rgb(0x4a3a48) : rgb(0xd85a4a));
  bl.paint = [](const Hit& h, int&, Color& col, Color&) { bool a = std::fmod(h.p.x + 40, 3.0f) < 1.5f, b = std::fmod(h.p.y + 40, 3.0f) < 1.5f; if (a != b) col = { 244, 236, 222, 255 }; };   // gingham
  m.box(V(0, 0, 0.15f), V(7, 5, 0.15f), 0.15f, m.mat(bl), 0);
  m.box(V(-2, 0.5f, 1.6f), V(2.2f, 1.5f, 1.4f), 0, k.straw);                     // a basket
  m.cone(V(-4.2f, 0.5f, 3.0f), V(0.2f, 0.5f, 3.0f), 0.3f, 0.3f, k.wood, 0);     // its handle
  if (!k.burnt) { m.ball(V(3, -1.5f, 0.8f), V(1.0f, 1.0f, 0.8f), m.mat(ramp(rgb(0xd83a3a))), 0); m.ball(V(4.4f, -0.6f, 0.8f), V(1.0f, 1.0f, 0.8f), m.mat(ramp(rgb(0x9ac84a))), 0); }   // apples
  m.height = 5;
}
void sundial(Model& m, const Kit& k) {
  m.box(V(0, 0, 3), V(2.2f, 2.2f, 3), 0.785f, k.stone);                           // the plinth
  m.cone(V(0, 0, 6), V(0, 0, 6.6f), 3.4f, 3.4f, k.stone, 0);                     // the dial
  m.box(V(0, 0.6f, 7.4f), V(0.15f, 1.6f, 1.0f), 0, m.mat(ramp(k.burnt ? rgb(0x4a4448) : rgb(0xc89a4a))), 0);   // the gnomon
  m.height = 9;
}
} // namespace

void decorModel(Model& m, World w, int st, float ph) {
  const Kit k = kit(m, w == World::Dark);
  m.smooth = true;
  m.ground = true;
  switch (st % VARIANTS) {
    case 0: beehives(m, k); break;
    case 1: birdbath(m, k); break;
    case 2: bench(m, k); break;
    case 3: steppingStones(m, k); break;
    case 4: birdhouse(m, k); break;
    case 5: flowerBarrow(m, k); break;
    case 6: prayerFlags(m, k, ph); break;
    case 7: logPile(m, k); break;
    case 8: picnic(m, k); break;
    default: sundial(m, k); break;
  }
}

Sheet decor(World w, int style, const Palette& p, uint64_t seed, Vector3 sun, int dirs) {
  (void)p;
  const int st = style % VARIANTS, frames = st == 6 ? 4 : 1;   // the prayer flags flutter
  return make(seed, frames, [&](Model& m, Rng&, int f, int n) {
    decorModel(m, w, st, (float)f / std::max(1, n));
    const float k = 1.45f;   // built larger in the model (the pixel grid stays whole): small things still read at play zoom
    for (auto& pr : m.prims) { pr.a = { pr.a.x * k, pr.a.y * k, pr.a.z * k }; pr.b = { pr.b.x * k, pr.b.y * k, pr.b.z * k }; pr.r = { pr.r.x * k, pr.r.y * k, pr.r.z * k }; }
    m.height *= k; m.light = { m.light.x * k, m.light.y * k, m.light.z * k };
  }, sun, dirs, TILED);
}

} // namespace ew::pix3
