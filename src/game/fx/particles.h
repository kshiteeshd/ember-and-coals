#pragma once
// World particles, simulated in 3D: ground position (x, y) + height z (world px), moved by the
// shared wind field (the same gusts that sway grass and trees), gravity / buoyancy, flutter and
// curl noise; shaped ones tumble (their 16-heading × 4-frame sheets) and land, settle and fade.
// Every shaped particle above the ground casts its own projected shadow (renderer: DrawItem::lift).
//
// Spawners come from the level itself: trees shed leaves (blossoms shed petals, conifers needles),
// meadows release pollen (the dark world: ink spores from the Gloam), fireflies gather around light,
// the Heartflame throws embers, lanterns spark, the rift sucks in shards, the island rim crumbles
// into the clouds, butterflies (moths in the dark world) flutter between flowers and lamps.
#include "engine/core/rng.h"
#include "game/fx/fluids.h"
#include "game/art/art.h"
#include "game/world/map.h"
#include "game/world/world_view.h"
#include <functional>
#include <vector>

namespace ew {

class Renderer;

class Particles {
public:
  enum Kind : uint8_t { Leaf, Petal, Needle, Crumb, Shard, Critter, Firefly, Ember, Spark, Spore, Pollen, Wisp,
                        Rain, Snow, Ash, Splash, Ripple, Glint, Fish, Bubble, Mist, Frost, Lava, Streak,
                        Bird, Crow, Bloom, Crawler, Ink, Drop, Stain, Dust, Flash, Smoke, Coal, Fleck, Puff, SlagDrop, Slag, Flame, Swipe };
  void reset(uint64_t seed) { ps.clear(); r.reseed(seed); acc = 0; }
  void update(float dt, float t, const Map& m, const ViewState& v, const ArtSet& a);
  void submit(Renderer& R, const ArtSet& a, float t) const;
  int count() const { return (int)ps.size(); }
  float density = 1;        // graphics setting (0 = off)
  bool weatherOn = true;
  float night = 0;          // 0 day .. 1 night (more fireflies, moths)
  bool darkWorld = false;      // the dark world's colours for the fine specks
  float heartHp = 1;        // Heartflame health: its embers redden as it weakens
  bool gloam = true;        // Gloam tendrils crawl from the rift
  /** A lantern lights up here: flowers and light spring up in a ring, birds take off nearby. */
  void bloom(Vector2 at, const Map& m);
  /** A hit: a spray of the creature's fluid along `dir` (ground direction the blow travelled). */
  void bleed(Vector2 at, float alt, Vector2 dir, const Fluid& f, float amount);
  /** A blow lands (every hit on a foe): the effect of what struck it (Hit) in the foe's own fluid.
   *  `dir`: the ground direction the blow travelled; `amount`: how hard (2..10); `radius`, `height`:
   *  the body's size (world px). */
  void impact(Hit h, Vector2 at, float alt, Vector2 dir, const Fluid& f, float amount, float radius, float height);
  /** A wounded foe drips: one drop from its body. `trail`: it lands as a short-lived stain on the
   *  road (badly wounded walkers leave a trail; capped at TRAILS at once). */
  void drip(Vector2 at, float alt, const Fluid& f, bool trail);
  static constexpr int TRAILS = 40;
  /** A death: a burst of the fluid and a pool spreading on the ground. */
  void gush(Vector2 at, float alt, const Fluid& f, float size);
  /** Fire / poison / blast effects on a hit (arrow specialisations): kind 1 fire, 2 poison, 3 blast. */
  void flare(Vector2 at, float alt, int kind, float size);
  /** A burning patch on the ground (a rolling coal's trail, a slag pool): a glowing scorch that
   *  lasts `secs`. Call cinder() on it now and then for the embers rising off it. */
  void scorch(Vector2 at, float size, float secs, bool slag);
  /** A mortar coal bursting: a brief flash, coal chunks thrown out on arcs that land and smoulder
   *  (orange, red, then black), a spray of falling sparks, small soot puffs and a scorch.
   *  k scales it (1 a full burst, ~0.5 a skip or a crumbling coal). */
  void coalBurst(Vector2 at, float radius, float k);
  /** The mortar firing: a small puff and a few sparks at the muzzle. */
  void muzzle(Vector2 at, float z);
  /** A bolt strikes: a few pale blue sparks leap off the foe. */
  void zap(Vector2 at, float z);
  /** A coal melting into slag: heavy molten drops splash out and splat into pools, and a main
   *  pool spreads, bubbles, and crusts over as it cools (lasts `secs`). */
  void slagSplash(Vector2 at, float radius, float secs);
  /** Feet on the ground this frame (x, y, radius): landed coals and sparks get kicked aside. */
  std::vector<Vector3> walkers;
  /** A burning body: a tongue of flame licks up from a point on it (z: its height there). */
  void flameLick(Vector2 at, float z, bool smoke);
  void cinder(Vector2 at, bool slag);
  /** A runner's foot: a small puff of dust kicked up. */
  void footDust(Vector2 at);
  /** Smoke rising (the Heartflame going out): n puffs that swell, rise, drift and thin. */
  void smoke(Vector2 at, float z, int n, float spread);
  /** A tower raised / upgraded / sold: a ring of dust and rising motes. */
  void dustRing(Vector2 at, float radius, bool motes);
  /** Things currently pressing through the grass (for the tuft shader). */
  int pushers(Vector4* out, int max) const;
  static constexpr int BUDGET = 3200;

private:
  struct P {
    Vector3 p, v;            // x, y on the ground plane, z height (world px)
    float life, max;
    float yaw, yawRate;      // heading (radians) and spin
    float pitch, pitchRate;  // tumble
    float seed;
    uint8_t kind, sheet;     // sheet: leaf colour 0..2 (fluids: 1 = glows)
    bool landed;
    Color tint;              // fluids: their colour
    float visc;              // fluids: viscosity (0 thin .. 1 thick)
  };
  void spawn(const P& q) { if ((int)ps.size() < BUDGET) ps.push_back(q); }
  void water(float dt, float t, const Map& m, const std::function<int(float)>& chance);
  void weather(float dt, float t, const Map& m, const Rectangle& visible, const std::function<int(float)>& chance);
  void ripple(Vector2 at, float size = 1);
  void splash(Vector2 at);
  void spray(Vector2 at, float alt, float ang, float spread, int n, float spMin, float spMax, float upMin, float upMax, const Fluid& f, float stainK);
  std::vector<P> ps;
  int trails = 0;           // trail stains alive (counted each update)
  Rng r;
  float acc = 0;
};

} // namespace ew
