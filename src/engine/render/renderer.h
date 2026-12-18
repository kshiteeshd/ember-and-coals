#pragma once
// 2.5D deferred sprite renderer.
//
// Pixel art: the whole world renders into a low-resolution "art pixel" buffer (one buffer pixel =
// env.pixel world px, snapped to an integer number of screen pixels), every sprite box-filtered
// down to it with a hard alpha edge, then upscaled with nearest sampling in the grade pass.
// Layering: a depth buffer orders ground, grass blades and standing sprites per pixel by their
// ground position (foot y), so grass in front of a tree's foot hides it and grass behind doesn't.
//
// Per frame the game submits sprites (depth-sorted here), point lights and territory sources;
// end() runs:
//   1. albedo   : sky gradient + backdrop sprites + ground + grass + standing sprites + decals
//   2. normal   : same (lit only) from the normal atlas (coverage in alpha, painted height in B)
//   3. emissive : glowing sprites and the glow overlays of lit sprites, additive
//   4. mask     : territory (soft ellipses around light sources), additive
//   5. shadows  : hard sprite silhouettes projected away from the sun, and away from the nearest
//                 point light, MIN-blended; each shadow pixel carries the ground depth it lands on
//   6. light    : ambient + sun (cloud + cast shadows), then each point light (point shadows)
//   7. composite: albedo x light, height AO, Gloam ink, outlines, atmospheric haze, + emissive
//   8. bloom / blur: bright pass + blur (bloom), half-res blur of the frame (tilt-shift)
//   9. grade    : bloom, tilt-shift, tonemap, saturation, paper, vignette, optional pixel filter
#include "engine/render/atlas.h"
#include "engine/render/grass.h"
#include "engine/render/meadow.h"
#include "engine/render/tufts.h"
#include <vector>

namespace ew {

/** Items with depth below this are backdrop (drawn behind the ground, unlit by depth). Painter's
 *  depth for real ground positions north of the play area is negative, so the cut is far below. */
constexpr float BACKDROP = -5000;

enum DrawLayer : uint8_t {
  LAYER_STAND = 0,     // stands on the ground at its foot (pos): depth-tested against grass and others
  LAYER_DECAL = 1,     // lies flat on the ground (rings, stains): grass grows over it
  LAYER_OVERLAY = 2,   // always on top (hover markers)
};

struct DrawItem {
  int sprite = 0;
  Vector2 pos{};         // world position of the sprite's pivot
  float depth = 0;       // painter's order (higher = in front)
  float scale = 1;
  float sway = 0;        // world px horizontal offset of the sprite's top edge (wind)
  float stretchY = 1;    // squash & stretch around the pivot
  Color tint = WHITE;
  Color glowTint = WHITE;  // extra tint for the glowing (emissive) parts only: a flame can redden while its stone stays
  bool flip = false;
  float shadow = 0;      // cast-shadow opacity (0 = casts none); sprite pivot = its foot
  uint8_t layer = LAYER_STAND;
  float contact = 0;     // contact-shadow radius on the ground (world px; 0 = none): grounds the object
  float flash = 0;       // 0..1: the whole sprite glows (a hit), coloured by flashTint
  Color flashTint = WHITE;
  Rectangle part{};      // a piece of the sprite (texels within it; width 0 = all of it): drawn
                         // centred on pos, scaled by `scale` even for pixel art (death remains)
  float rot = 0;         // radians, about the pivot (or the piece's centre)
  float lift = 0;        // height above the ground (world px) of an airborne item (particles): its
                         // ground point is pos + (0, lift); the shadow lands there, pushed along the sun
};

struct PointLight {
  Vector2 ground{};      // world position on the ground
  float z = 40;          // height above ground, world px
  float radius = 200;    // world px
  Col color{ 1, 0.8f, 0.5f, 1 };
  float intensity = 1;
  bool shadows = true;   // objects near it cast shadows away from it
};

/** A painted ground texture pair covering `world`, plus the grass field growing on it.
 *  Drawn after backdrop sprites (depth < 0) and before everything standing on the ground. */
struct GroundLayer {
  Texture2D albedo{}, normal{};
  Rectangle world{};
  Texture2D outerAlbedo{}, outerNormal{};   // the land around the play area (drawn first, coarser)
  Rectangle outer{};
  const GrassField* grass = nullptr;
  const TuftField* tufts = nullptr;   // pixel-art grass tufts (atlas frame sheets; the old grass)
  MeadowField* meadow = nullptr;      // the ray-marched grass volume
  float wind = 1;
  // the load reveal: the land before its roads, laid over the parts of the road not drawn in yet
  Texture2D bare{}, bareN{};
  std::vector<std::vector<Vector2>> hidden;   // world polylines still covered
  float hideHalf = 0;                         // their half-width (ground px)
  bool reedsOn = true;                        // the reeds (shown with the grass)
};

struct Lighting {
  Vector3 sunDir{ -0.4f, 0.15f, 0.9f };   // camera space, normalised in end()
  Col sun{ 1, 0.95f, 0.85f, 1 }, skyAmb{ 0.45f, 0.5f, 0.62f, 1 }, groundAmb{ 0.3f, 0.26f, 0.22f, 1 };
  Col skyTop{ 0.3f, 0.5f, 0.8f, 1 }, skyBottom{ 0.9f, 0.8f, 0.7f, 1 };
  Col gloamTint{ 0.42f, 0.3f, 0.62f, 1 }, gloamInk{ 0.05f, 0.03f, 0.09f, 1 }, rim{ 1.0f, 0.62f, 0.25f, 1 };
  Col haze{ 0.75f, 0.8f, 0.9f, 1 };
  float exposure = 1.0f, saturation = 0.8f, bloom = 0.2f, bloomThreshold = 0.85f, paper = 1.0f;
  bool gloam = true;
  bool cel = false;                       // false: realistic soft lighting; true: banded cel look
  bool shadows = true;
  float hazeAmt = 0.15f, ao = 0.0f;   // screen-space AO: off (it drew a dark rim round every tree and prop); EW_AO=1 brings it back
  float tilt = 0.8f;                      // tilt-shift blur strength (0 = off)
  float pixel = 2.0f;                     // pixel art: world px per art pixel (0 = full resolution)
  float pixelLevels = 18;                 // colour levels per channel when pixelated
  Vector2 sunShadow{ 0.46f, 0.30f };         // screen-space shadow offset per unit of object height
  float sunShadowAlpha = 0.9f;
  float northScale = 0.6875f;             // screen-y per world-north unit (tile depth / tile width)
  Rectangle playRect{ 0, 0, 1280, 528 };   // play area (world); distance fog beyond it
  float fog = 1.0f;
  bool contact = true;                    // contact-shadow ellipses
  bool reflections = true;                // water reflections
  int waterCount = 0;                     // ponds / puddles (world ellipses: cx, cy, rx, ry), max 32
  Vector4 water[32]{};
  float wetness = 0;                      // rain: puddles darker + reflections stronger
};

class Renderer {
public:
  void init();
  void shutdown();
  void begin(const Camera2D& cam, float time);
  void draw(const DrawItem& d) { items.push_back(d); }
  void light(const PointLight& l) { lights.push_back(l); }
  /** Territory source: soft ellipse (radii in world px) feeding the Gloam mask. */
  void territory(Vector2 world, float rx, float ry) { terr.push_back({ world.x, world.y, rx, ry }); }
  void ground(const GroundLayer* g) { groundLayer = g; }
  /** A fine particle: drawn after the art-pixel buffer is upscaled, at its own size in world px
   *  (finer than one art pixel), so sparks, embers, motes and pollen stay specks, not blocks.
   *  `glow` adds it (and a faint soft halo); otherwise it is laid on with alpha. */
  void dot(Vector2 world, Color c, float size, bool glow) { dots.push_back({ world, c, size, glow }); }
  /** A soft round point of light (a firefly): drawn smooth at screen resolution, a bright core in a short glow; `size` is the core radius in world px. */
  void spark(Vector2 world, Color c, float size) { dots.push_back({ world, c, size, true, true }); }
  void end();

  Atlas atlas;
  Lighting env;
  /** Painter's depth as a function of ground y (depth = y * depthPerY + depthBias); used to give
   *  grass blades and ground pixels the same depth scale as DrawItem::depth. */
  float depthPerY = 1, depthBias = 0;
  float pixelScale() const { return scaleF; }    // screen px per art pixel this frame
  bool emisPass = false;   // drawing the emissive layer (glowTint applies)
  bool flashPass = false;  // drawing hit flashes: the sprite itself into the emissive layer
  int debugView = 0;     // 0 final, 1 albedo, 2 normals, 3 light, 4 territory, 5 emissive, 6 shadows
  int lastSprites = 0, lastLights = 0;

private:
  struct Dot { Vector2 p; Color c; float size; bool glow; bool soft = false; };
  std::vector<Dot> dots;
  void drawDots(const Camera2D& view);
  void ensureTargets();
  template <class F> void sprites(bool normalPass, Texture2D tex, int zMode, F take);
  void scenePass(bool normalPass);   // backdrop sprites, ground, grass, standing sprites, decals
  void shadowPass(RenderTexture2D& dst, bool sun);
  void blurInto(RenderTexture2D& a, RenderTexture2D& b, int passes);
  void fill(RenderTexture2D& dst, Color c);   // colour-only clear (keeps a shared depth buffer)
  const GroundLayer* groundLayer = nullptr;
  void fullscreen(RenderTexture2D& dst, Shader& sh, Texture2D input);
  void quad(const Sprite& s, const DrawItem& d, Color c, float zTop, float zBot);
  float zOf(float depth) const;          // painter's depth -> clip z (-1 far .. 0 near)
  float zAtY(float y) const { return zOf(y * depthPerY + depthBias); }

  std::vector<DrawItem> items;
  std::vector<PointLight> lights;
  std::vector<Rectangle> terr;   // x, y = centre, width/height = radii
  Camera2D cam{};
  float time = 0;
  int W = 0, H = 0;          // framebuffer
  int BW = 0, BH = 0, S = 1; // art-pixel buffer and its (rounded) upscale
  float scaleF = 1;          // exact upscale: screen px per art pixel
  Vector2 shift{};           // sub-pixel scroll of the buffer (smooth panning of snapped pixels)
  unsigned int depthA = 0, depthN = 0;
  RenderTexture2D rtAlbedo{}, rtNormal{}, rtEmis{}, rtMask{}, rtLight{}, rtComp{}, rtBloomA{}, rtBloomB{};
  RenderTexture2D rtShadow{}, rtPShadow{}, rtShadowTmp{}, rtBlurA{}, rtBlurB{};
  Shader shSun{}, shPoint{}, shComp{}, shBright{}, shBlur{}, shGrade{}, shShadow{}, shCopy{}, shSprite{};
  Texture2D softDisc{}, hardDisc{};
};

} // namespace ew
