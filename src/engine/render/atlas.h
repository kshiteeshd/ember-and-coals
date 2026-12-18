#pragma once
// Sprite atlas: every painted canvas is packed (shelf packing) into one albedo texture and one
// normal texture with identical layouts, so a sprite draws with one rect in either pass.
#include "engine/render/canvas.h"
#include <string>
#include <vector>

namespace ew {

enum SpriteFlags : uint8_t {
  SPR_LIT = 0,         // normal sprite: albedo + normal passes, lit and Gloam-tinted
  SPR_EMISSIVE = 1,    // glows: additive emissive pass only (flames, glyphs, lamp glass)
  SPR_UNLIT = 2,       // backdrop: albedo only, never lit or tinted (sky, clouds)
  SPR_SHADOW = 3,      // shadow mask: only drawn (flat on the ground) by the shadow pass
};

struct Sprite {
  Rectangle src{};     // texels in the atlas
  Vector2 pivot{};     // texels, relative to src (the point placed at the draw position)
  float worldW = 0, worldH = 0;   // size in world units at scale 1
  uint8_t flags = SPR_LIT;
  int glow = -1;       // optional emissive overlay (same size/pivot), drawn with the sprite
  int shadow = -1;     // optional baked shadow mask (silhouette projected along the sun)
  float texel = 0.5f;  // world px per texel at scale 1 (painted sprites: 1 / PAINT_SCALE)
  bool pixel = false;  // pixel art: drawn at scale 1, snapped to the texel grid
  uint8_t page = 0;    // atlas page (texture) holding it
};

class Atlas {
public:
  static constexpr int SIZE = 4096;
  Atlas();
  ~Atlas();
  /** Adds a painted canvas; pivot in canvas pixels. Returns the sprite id. */
  int add(const Canvas& c, Vector2 pivot, uint8_t flags = SPR_LIT, float bump = 1.0f);
  /** Adds ready-made images (pixel art). normal may be null (emissive/unlit). texel = world px
   *  per texel. Returns the sprite id. */
  int addImages(const Image& albedo, const Image* normal, Vector2 pivot, uint8_t flags, float texel);
  /** Reserves an empty lit slot of w x h texels to be repainted later (replace): sprites that follow
   *  the level (bridges) reuse their slots instead of filling the atlas. Returns the sprite id. */
  int reserve(int w, int h);
  /** Repaints a reserved slot with a canvas (clipped to the slot); updates the GPU copy in place. */
  void replace(int id, const Canvas& c, Vector2 pivot, float bump = 1.0f);
  /** Attach an emissive sprite as the glow overlay of a lit sprite. */
  void linkGlow(int lit, int glow) { sprites[lit].glow = glow; }
  void linkShadow(int lit, int sh) { sprites[lit].shadow = sh; }
  /** Uploads both atlas images to the GPU (call once after all adds; can be called again). */
  void upload();
  void clear();
  const Sprite& operator[](int id) const { return sprites[id]; }
  /** The albedo alpha of a sprite's texel (x, y within it), 0..255 (CPU copy; for breaking it apart). */
  unsigned char alphaAt(int id, int x, int y) const;
  /** A sprite's texel (x, y within it) from the CPU copies: albedo, and the packed normal (r, g = n.xy, b = bump). Out of range: clear. */
  Color albedoAt(int id, int x, int y) const;
  Color normalAt(int id, int x, int y) const;
  int count() const { return (int)sprites.size(); }

  Texture2D albedo{}, normal{};          // page 0 (world art; grass tufts must live here)
  Texture2D albedoOf(int page) const { return page < (int)texA.size() ? texA[page] : albedo; }
  Texture2D normalOf(int page) const { return page < (int)texN.size() ? texN[page] : normal; }
  /** Continue packing on page p (>= the current page): e.g. enemies get their own page. */
  void usePage(int p);
  int pages() const { return (int)imgA.size(); }
  float fill() const { return (float)(shelfY + shelfH) / SIZE; }   // of the current page
  int page() const { return cur; }

private:
  bool place(int w, int h, int& x, int& y);
  std::vector<Image> imgA, imgN;
  std::vector<Texture2D> texA, texN;
  std::vector<bool> dirty;
  std::vector<Sprite> sprites;
  std::vector<Rectangle> slots;   // per sprite id: its reserved area (width 0 = not a slot)
  int cur = 0, shelfX = 0, shelfY = 0, shelfH = 0;
};

} // namespace ew
