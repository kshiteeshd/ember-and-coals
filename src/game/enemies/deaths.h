#pragma once
// How foes die. The dead body is broken into its own pixels (small pieces of its sprite, 2–4 texels,
// read from the atlas) and each piece is moved: thrown, toppled, sliced, crushed, burnt to ash,
// blown away as motes, melted into a pool. Which way depends on what the foe is made of (ink, flesh,
// plant, bone, spirit, slime) and what killed it (the Hit kind). Flyers fall first, then break where
// they land; fire and lightning take them in the air. The pieces are lit like the body (they keep
// its glowing eyes) and end in the creature's own fluid on the ground.
// Design: docs/BALANCE.md "Deaths".
#include "game/enemies/enemy_art.h"
#include "game/fx/fluids.h"
#include "raylib.h"
#include <cstdint>
#include <vector>

namespace ew {

class Renderer;
class Particles;
class Atlas;

enum class Death : uint8_t {
  Topple,         // falls over like a cut tree, lies a moment, sinks into its fluid
  Slice,          // cut in two along the blow: the top slides off and falls, the stump slumps
  Crush,          // squashed flat, then thrown out low in heavy pieces
  Splat,          // swells, then pops: pieces fly and smear into stains
  Crumble,        // its pieces lose hold and fall in a heap (bones clatter, the skull rolls)
  Melt,           // slumps and pours out into a pool of ink
  Explode,        // thrown apart in every direction, away from the blast
  Burn,           // a glowing seam eats it from the ground up; ash rises (lightning: a blue seam)
  Disintegrate,   // swept away piece by piece into drifting motes, from the side struck
  COUNT
};
const char* deathName(Death d);
/** The way kind `k` dies when hit kind `h` kills it. */
Death deathOf(EnemyKind k, Hit h);

class Deaths {
public:
  const Atlas* atlas = nullptr;   // the sprites' pixels (set once with the art)
  Particles* fx = nullptr;
  int glowSprite = 0; float glowTexel = 1;   // a plain white square: hot seams and embers glow in their own light
  /** A foe dies: `sprite` is its last frame (as drawn), `dir` the ground direction of the killing blow. */
  /** fall / cut: the baked sheets' first sprite for its facing (0: none), played instead of the Crush / Slice break-up. */
  void spawn(EnemyKind kind, int sprite, Vector2 pos, float alt, Hit hit, Vector2 dir, float scorch, int fall = 0, int cut = 0);
  void update(float dt);
  void submit(Renderer& R) const;
  void clear() { bodies.clear(); flames.clear(); played.clear(); }
  int pieces() const;
  bool empty() const { return bodies.empty() && played.empty(); }

private:
  struct Bit {
    float x = 0, y = 0, z = 0;       // loose: ground position and height (world px)
    float vx = 0, vy = 0, vz = 0, rot = 0, spin = 0;
    float ox = 0, oz = 0;            // its place in the body: from the foot, world px (oz up)
    uint8_t sx = 0, sy = 0, w = 0, h = 0;   // the piece of the sprite (texels)
    float hn = 0;                    // height in the body, 0 feet .. 1 top
    float noise = 0;                 // 0..1, fixed per piece
    float delay = 0;                 // when it lets go (seconds after the style starts)
    float t = 0, life = 1;           // seconds loose; how long it lasts loose
    float a = 1, scale = 1;          // alpha, size
    float charred = 0, wet = 0, heat = 0;   // toward black, toward its fluid, glowing edge
    uint8_t state = 0;               // 0 on the body, 1 loose, 2 resting, 3 gone
    uint16_t piece = 0;              // the rigid piece it rides while on the body (0 body / stump, 1 top / skull, 2+ shards)
    bool mote = false;               // drifts (ash, motes): no gravity, shrinks away
    float restT = 0;
  };
  struct Piece {                     // a rigid part of the body while it holds together
    float x = 0, y = 0, z = 0, vx = 0, vy = 0, vz = 0, rot = 0, spin = 0;
    float px = 0, pz = 0;            // its pivot in the body (world px from the foot)
    float sqx = 1, sqz = 1;          // squash
    bool free = false, down = false; // moving on its own; has landed
    float cx = 0, cz = 0, rad = 4;   // shards: centre in the body (unsquashed), size
    float delay = 0, restT = 0;      // shards: wait before falling; time lying still
  };
  struct Body {
    Death style = Death::Topple;
    EnemyKind kind = EnemyKind::Gloamling;
    Hit hit = Hit::Pierce;
    int sprite = 0;
    Fluid fluid{};
    Vector2 pos{}, dir{ 1, 0 };
    float H = 20, R = 8, t = 0, k = 1;     // height, radius, time, size (bosses 1.5)
    float cut = 0, cutY = 0;               // Slice: the cut line's slope and height
    Color edge{ 255, 150, 60, 255 };       // the burning / dissolving seam
    bool flyer = false, falling = false, boss = false, started = false;
    float sideSign = 1;
    std::vector<Piece> pc = std::vector<Piece>(2);   // 0 body / stump, 1 top / skull, then the shards
    std::vector<Bit> bits;
    int events = 0;                        // one-shot effects done (bit flags)
  };
  std::vector<Body> bodies;
  struct Played { int first = 0; Vector2 pos{}; float alt = 0, t = 0; bool cut = false; };   // a baked death sheet playing
  std::vector<Played> played;
  struct Flame { float x, y, z, vx, vz, t, life, size, seed; Color hot; };   // a tongue of fire, drawn in light
  std::vector<Flame> flames;
  uint32_t seed = 0x51f3a7u;
  float rnd() { seed = seed * 1664525u + 1013904223u; return (seed >> 8) * (1.0f / 16777216.0f); }
  float rr(float a, float b) { return a + (b - a) * rnd(); }
  void start(Body& b);
  void step(Body& b, float dt);
  void release(Body& b, Bit& q, float vx, float vy, float vz, float spin, bool mote, float life);
  Vector3 placed(const Body& b, const Bit& q, float* rot) const { return at(b.pc[q.piece], q.ox, q.oz, rot); }   // where a bit on a piece is now (x, y ground, z)
  Vector3 at(const Piece& p, float ox, float oz, float* rot) const;
  /** Breaks the bits still on piece `from` into about `n` jagged shards (rigid pieces, `jag` 0 round .. 1 ragged);
   *  returns the first new piece's index. The shards start where they were, moving with `from`. */
  int shatter(Body& b, int from, int n, float jag);
  static float restFor(const Body& b);
};

} // namespace ew
