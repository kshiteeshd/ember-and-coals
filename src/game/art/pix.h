#pragma once
// Procedural pixel art. Every world element is drawn pixel by pixel into 64x64 frames (one texel =
// pix::TEXEL world px): hard pixels, 5-tone colour ramps per material (cool violet shadows, warm
// lights), light from the upper left quantised into bands with an ordered dither at the band
// edges, a 1-px selective outline, and an emissive (glow) layer. Animations are frame strips
// drawn by the same generator with the same random seed and a different phase (wind lean,
// flicker, swirl), so the shape stays identical and only the motion changes.
#include "engine/core/rng.h"
#include "engine/render/atlas.h"
#include "game/art/palette.h"
#include <functional>
#include <string>
#include <vector>

namespace ew::pix {

constexpr int SIZE = 64;           // frame size in texels
constexpr float TEXEL = 2.0f;      // world px per texel (= Lighting::pixel, so 1 texel = 1 screen art pixel)

struct Ramp { Color c[5]; };       // 0 darkest .. 4 lightest
/** Material ramp from a base colour: shadows shift cool/violet, lights warm. */
Ramp ramp(Col base, float contrast = 1.0f);
Color rgba(Col c, float a = 1);
Color mulC(Color c, float k);
Color mixC(Color a, Color b, float t);

/** Ordered-dither threshold (-0.5..0.5) of a texel. */
float bayer(int x, int y);
/** Stable 0..1 hash of a texel (+ salt): texture detail that doesn't change between frames. */
float hashf(int x, int y, uint32_t salt);

struct Frame {
  int w = SIZE, h = SIZE;
  std::vector<Color> col, glow;
  std::vector<Vector3> nrm;
  std::vector<float> bump;         // 0..1 "how round": feeds AO / point lights
  explicit Frame(int w = SIZE, int h = SIZE);
  bool in(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h; }
  int idx(int x, int y) const { return y * w + x; }
  bool solid(int x, int y) const { return in(x, y) && col[idx(x, y)].a > 0; }
  void put(int x, int y, Color c, Vector3 n = { 0, 0.3f, 0.95f }, float b = 0.3f);
  void glowPx(int x, int y, Color c);
  void erase(int x, int y) { if (in(x, y)) { col[idx(x, y)] = BLANK; } }

  /** Shade index (0..4) for a surface normal at a texel: lambert from the upper left, banded,
   *  dithered at band edges. bias shifts the result (+ lighter). */
  static int shadeAt(Vector3 n, int x, int y, float bias = 0);

  // ---- Fills: the callback receives the texel and a local coordinate.
  void fillEllipse(float cx, float cy, float rx, float ry, const std::function<void(int, int, float, float)>& f);
  void fillPoly(const std::vector<Vector2>& pts, const std::function<void(int, int)>& f);

  // ---- Shaded primitives
  /** Shaded sphere / blob. speck: chance of a leafy +-1 tone flip per texel. */
  void ball(float cx, float cy, float rx, float ry, const Ramp& r, float bias = 0, float speck = 0, uint32_t seed = 0);
  /** Cylinder along a segment (trunks, branches, logs, posts): lit on the left. */
  void cyl(float x0, float y0, float x1, float y1, float w0, float w1, const Ramp& r, float bias = 0);
  /** Faceted stone inside an ellipse-ish outline: Voronoi facets with their own flat normals. */
  void rock(float cx, float cy, float rx, float ry, const Ramp& r, Rng& rng, int facets = 7, float jag = 0.18f, float bias = 0);
  /** Isometric prism standing on a diamond footprint (half-diagonals wx across, wy deep, wy ~ wx/2):
   *  lit top, mid left face, dark right face. taper = top size / base size; tip > 0 adds a
   *  pyramid point of that height (obelisks, crystals). */
  void prism(float cx, float footY, float wx, float wy, float h, const Ramp& r, float taper = 1, float tip = 0);
  /** Upright cylinder at (cx, footY): radius rx, height h, elliptical cap (ry = rx * capK) and a
   *  curved bottom edge, sides banded lit-left. Returns nothing; the cap is drawn lit. */
  void column(float cx, float footY, float rx, float h, const Ramp& r, float capK = 0.45f, bool cap = true);
  /** Mushroom / umbrella cap seen from above (2.5D): a dome over an elliptical rim whose front
   *  lip curves toward the viewer (a darker band = the cap's thickness). rimY = rim centre row,
   *  rx = half width, domeH = dome height above the rim. Draw the (short) stem first. */
  void cap(float cx, float rimY, float rx, float domeH, const Ramp& r, float lipK = 0.38f, Color lipGlow = BLANK);
  /** Flat-shaded polygon with a fixed normal. */
  void flat(const std::vector<Vector2>& pts, const Ramp& r, Vector3 n, float bias = 0);
  /** 1-px line (Bresenham), optional thickness. */
  void line(float x0, float y0, float x1, float y1, Color c, int thick = 1, bool glowing = false);
  /** Selective outline: transparent texels touching the sprite get a dark, hue-tinted copy of
   *  their neighbour (lighter on the sunlit upper left, darkest lower right). */
  void outline(float k = 0.42f);
  /** Soft glow halo around emissive texels, quantised to 3 levels (pixel bloom). */
  void halo(int radius, float strength);
};

/** A generated animation strip. */
struct Strip {
  std::vector<Frame> frames;
  Vector2 pivot{ SIZE / 2.0f, SIZE - 4.0f };   // texel placed at the object's foot
  bool hasGlow = false;
};

/** Generator: draws frame `f` of `n` (phase = f / n; lean = -1..1 for wind strips). */
using Gen = std::function<void(Frame& fr, Rng& r, int f, int n)>;
Strip make(uint64_t seed, int frames, const Gen& g, Vector2 pivot = { SIZE / 2.0f, SIZE - 4.0f }, int w = SIZE, int h = SIZE);
/** Wind lean of frame f in a strip of n (n = 5: -1, -0.5, 0, 0.5, 1). */
inline float leanOf(int f, int n) { return n <= 1 ? 0.0f : -1.0f + 2.0f * f / (n - 1); }

/** Adds a strip's frames to the atlas as consecutive sprites (glow overlays linked). Returns the
 *  first frame's id. */
int addStrip(Atlas& at, const Strip& s, uint8_t flags = SPR_LIT);

/** Adds a strip as ONE atlas sprite: its frames side by side (GPU tufts pick the frame by u
 *  offset). Returns the sprite id. */
int addSheet(Atlas& at, const Strip& s, float texel = 2.0f);

/** Writes a sprite sheet PNG (frames across, rows down, scaled `zoom`x nearest). */
bool writeSheet(const std::vector<Strip>& rows, const std::string& path, int zoom, Color bg);

} // namespace ew::pix
