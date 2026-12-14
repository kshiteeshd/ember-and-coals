#pragma once
// 3D pixel art. Every world element is a small procedural 3D model (ellipsoids, capped cones /
// cylinders, boxes) ray-cast into 64x64 pixel-art frames from 16 directions (yaw steps of 22.5°)
// under the game's camera (looking down ~50°, ground depth squashed by K). Shading uses the
// world's single sun, quantised into 5-tone material ramps with dithered band edges, then the
// same 1-px selective outline and glow layer as the 2D kit.
//
// Each direction is a strip of animation frames (wind lean or a time loop). For every frame we
// also bake its shadow: the model's silhouette projected along the sun onto the ground plane,
// in screen space, as a separate mask sprite the renderer lays flat on the ground.
//
// Model space: x east, y north, z up; units = texels (1 texel = 2 world px); the foot is (0,0,0).
#include "game/art/pix.h"
#include <functional>
#include <vector>

namespace ew::pix3 {

using pix::Frame;
using pix::Ramp;
using pix::Strip;

constexpr int DIRS = 16;
/** The world's tile: 64 texels = 128 world px. World assets (vegetation, stone, structures) are
 *  built on whole tiles (make with size TILED) and share one pixel size. */
constexpr int TILE = 64;
constexpr int TILED = 0;
/** Art detail (test switch, Settings > Art detail): 1 = standard, 2 = every 3D element renders
 *  at twice the texels each way (same size in the world), with clean, gentle shading. */
extern int detail;
/** Snow (0 none, 1 dusting, 2 snowy, 3 deep): settles on every up-facing surface of every 3D
 *  element as it renders; white in the light world, blue in the dark (snowDark). */
extern int snow;
extern bool snowDark;
constexpr float K = 0.6875f;                 // screen-y per unit of ground depth (Lighting::northScale)
constexpr int SHADOW_W = 128, SHADOW_H = 64; // shadow mask frame
constexpr float SHADOW_PX = 64, SHADOW_PY = 24;

struct Hit {
  Vector3 p;        // model-space hit point
  Vector3 n;        // model-space normal
  Vector3 local;    // primitive-local coordinates (ellipsoid: unit sphere; cone: (along 0..1, angle, r); box: -1..1)
  int prim;
};

struct Mat {
  Ramp ramp{};
  bool emissive = false;   // shines: bright tone + glow everywhere
  Color glow = BLANK;      // if set (alpha > 0): glow overlay over the whole surface
  float speck = 0;         // leafy tone flips
  int facets = 0;          // > 0: flat facets (stone, crystal)
  float bias = 0;          // band shift (+ lighter)
  /** Optional pattern: may change the shade index, the colour and the glow of a texel. */
  std::function<void(const Hit&, int& shade, Color& col, Color& glow)> paint;
};

enum class Kind : uint8_t { Ellipsoid, Cone, Box };

struct Prim {
  Kind kind;
  Vector3 a{}, b{};        // Ellipsoid: a = centre. Cone: a -> b axis. Box: a = centre.
  Vector3 r{};             // Ellipsoid radii; Cone: r.x = radius at a, r.y = radius at b; Box: half extents
  float yaw = 0;           // Box rotation about z
  int mat = 0;
  float wind = 1;          // how much it sways (0 = rigid)
  uint32_t seed = 0;
  bool shadow = true;      // casts a shadow
};

struct Overlay {
  Vector3 at;              // model-space anchor
  std::function<void(Frame& f, float x, float y)> draw;   // draw at the projected texel (x, y)
};

struct Model {
  std::vector<Mat> mats;
  std::vector<Prim> prims;
  std::vector<Overlay> overlays;
  bool outline = false;    // 1-px selective outline (off: objects blend into the world without ink lines)
  bool smooth = false;     // clean shading: no dither at band edges, no speckle (towers, people)
  /** Grounded: nothing below the ground plane (z < 0) is drawn, so a rock or mound sunk into the
   *  earth shows only what stands above it; texels just above the ground are shaded (contact). */
  bool ground = false;
  /** Drawn (creatures): the parts melt into one body instead of meeting at seams (a smooth union
   *  of the primitives, `blend` texels wide), then a drawing pass inks it like a hand-made sprite:
   *  contour lines where a part passes in front of another, a rim of light on the lit edge, clean
   *  flat tones with no stray pixels, and a soft coloured outline. 0 = off. */
  float blend = 0;
  float swayAmp = 0;       // wind: texels of lean at `height` (flora); 0 = no wind
  float height = 50;
  Vector3 light{ 0, 0, 30 };   // light anchor (props)

  int mat(Mat m) { mats.push_back(std::move(m)); return (int)mats.size() - 1; }
  int mat(const Ramp& r, float speck = 0, int facets = 0, float bias = 0) { Mat m; m.ramp = r; m.speck = speck; m.facets = facets; m.bias = bias; return mat(m); }
  void ball(Vector3 c, Vector3 r, int m, float wind = 1) { prims.push_back({ Kind::Ellipsoid, c, {}, r, 0, m, wind, (uint32_t)prims.size() * 7919u + 3 }); }
  void cone(Vector3 a, Vector3 b, float ra, float rb, int m, float wind = 1) { prims.push_back({ Kind::Cone, a, b, { ra, rb, 0 }, 0, m, wind, (uint32_t)prims.size() * 7919u + 5 }); }
  void box(Vector3 c, Vector3 half, float yaw, int m, float wind = 0) { prims.push_back({ Kind::Box, c, {}, half, yaw, m, wind, (uint32_t)prims.size() * 7919u + 7 }); }
  /** Tapered limb through points (chain of cones), radius r0 -> r1. */
  void limb(const std::vector<Vector3>& pts, float r0, float r1, int m, float wind = 1) {
    for (size_t i = 1; i < pts.size(); i++) {
      float t0 = (i - 1) / (float)(pts.size() - 1), t1 = i / (float)(pts.size() - 1);
      cone(pts[i - 1], pts[i], r0 + (r1 - r0) * t0, r0 + (r1 - r0) * t1, m, wind);
    }
  }
  void overlay(Vector3 at, std::function<void(Frame&, float, float)> d) { overlays.push_back({ at, std::move(d) }); }
};

/** Fills the model for frame f of n (the renderer applies wind lean to flora itself). */
using Build = std::function<void(Model&, Rng&, int f, int n)>;

struct Sheet {
  std::vector<Strip> dirs;      // [direction] -> frames
  std::vector<Strip> shadows;   // [direction] -> shadow masks per frame
  Vector2 light[DIRS]{};        // light anchor per direction (texels from the pivot)
  int frames = 1;
  int size = pix::SIZE;
  float texel = pix::TEXEL;     // world px per texel (high-detail sheets: smaller)
};

/** World direction toward the sun from the renderer's screen-space shadow vector. */
Vector3 sunFromShadow(Vector2 sunShadow);

/** Renders a model from `dirs` directions × `frames` frames (+ shadows). Thread-safe. */
Sheet make(uint64_t seed, int frames, const Build& b, Vector3 sun, int dirs = DIRS, int size = pix::SIZE);

/** Adds a sheet to the atlas (frames trimmed to their pixels). Sprite ids: first + dir * frames
 *  + frame; glow overlays and shadow masks are linked to each frame. Returns the first id. */
int addSheet(Atlas& at, const Sheet& s);

/** Pivot of every 3D frame (the model's foot). */
constexpr float PIVOT_X = 32, PIVOT_Y = 58;

} // namespace ew::pix3
