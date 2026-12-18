#pragma once
// The meadow: grass with no meshes and no sprites. A per-pixel ray-marched grass volume.
//
// Grass grows in clumps on a jittered grid (one clump per CX x CY art pixels). Each clump fans
// out 3-9 tapering, curving blades. For every art pixel on screen, the volume shader walks the
// clumps rooted at or below that pixel (a blade rooted lower on screen stands nearer the camera)
// and resolves the front-most blade that reaches up through it. So the field is unlimited,
// costs no CPU, and uploads nothing per level but a small "where grass grows" field texture.
//
// Everything a blade does is analytic in the shader:
//   * shape: height from the zone's style and a meadow-wide swell, centre blades tallest, lean,
//     curvature, width tapering to a point;
//   * colour: taken from the painted ground under the clump (blurred, so tones stay gradual),
//     shaded root -> tip in a few soft bands, the sun-facing edge a touch lighter;
//   * wind: slow noise plus gust fronts rolling across the field, whose crest brightens the tips
//     (the visible "wave through the meadow");
//   * contact: anything walking through (enemies, the cursor, effects) parts the clumps;
//   * grounding: the ground darkens softly round each clump's foot.
//
// The volume runs once per frame into two textures at once (MRT: colour, and blade info = height
// along the blade + root offset). The albedo and normal passes then composite it cheaply; each
// blade pixel gets the depth of its root, so it layers per pixel with everything standing.
#include "raylib.h"
#include <vector>

namespace ew {

/** One grass style as the meadow sees it (sizes in world px). */
struct MeadowStyle {
  float hMin = 6, hMax = 10;     // blade height
  float spread = 3, lean = 2;    // clump radius, outward fan at the tip
  float bias = 0;                // constant wind-swept lean
  float spacing = 1;             // > 1: sparser clumps
  float flower = 0;              // chance a clump carries a flower
  float tipLight = 0.4f;         // how much lighter the tip is
  float width = 3.6f;            // blade base width
  int perClump[2] = { 5, 7 };
  bool custom = false;           // fixed colours (else from the ground under it)
  int species = 0;               // flower fields: 1 tulip, 2 sunflower, 3 lavender, 4 poppy, 5 prairie; crops (in rows): 6 wheat, 7 maize, 8 sugarcane, 9 rice
  Color base{}, tip{};
};

class MeadowField {
public:
  static constexpr int STYLES = 17;
  static constexpr int MAX_STYLES = 32;

  void init();
  void shutdown();
  /** field: one texel per art pixel over the level (r = how much grass, g = style index,
   *  b = meadow swell 0..1). Takes ownership of nothing; the image is uploaded. */
  void build(const Image& field, float artPx, const std::vector<MeadowStyle>& styles, Color grassHi, const Color flowers[4]);
  void unload();
  bool ready() const { return fieldTex.id != 0; }

  /** Runs the volume for this frame into the meadow targets (w x h = the art-pixel buffer). */
  void render(const Camera2D& cam, int w, int h, float time, float wind, Vector2 sunShadow, Texture2D groundAlbedo, Rectangle world);
  /** Into the current target (albedo or normal), inside BeginMode2D: blades with their root depth. */
  void composite(bool normalPass, Vector4 depthMap, Rectangle world) const;

  float density = 1;              // graphics setting: fewer clumps
  Vector3 tierLift{ 0.14f, 0.1f, 0.02f };   // how much lighter grass grows on each tier of raised ground
  float sizeK = 1.5f;             // blade size multiplier (the old tufts were ~1)
  float grow = 1;                 // 0..1 the load reveal: clumps sprout and grow (0: none drawn)
  mutable Vector4 push[16]{};     // things pressing through the grass: (x, y, radius, strength)
  mutable int pushCount = 0;

private:
  void ensureTargets(int w, int h);
  void ensureClumps();
  void setStyles(Shader sh);
  unsigned int cfbo = 0;          // the clump pass: two float textures, one texel per clump
  Texture2D clumpA{}, clumpB{};
  int cw = 0, ch = 0;
  Vector2 gridOff{}, gridSize{};
  Shader shClump{};
  Texture2D fieldTex{};
  unsigned int fbo = 0;
  Texture2D colTex{}, infoTex{};
  int tw = 0, th = 0;
  Shader shVol{}, shAlb{}, shNrm{};
  float px = 2;
  Camera2D lastCam{}; unsigned skipN = 0;   // render(): skip every other redraw while the camera is still
  int nStyles = 0;
  Vector4 sA[MAX_STYLES]{}, sB[MAX_STYLES]{}, sC[MAX_STYLES]{}, sD[MAX_STYLES]{}, sE[MAX_STYLES]{};
  Vector3 hi{}, fl[4]{};
};

} // namespace ew
