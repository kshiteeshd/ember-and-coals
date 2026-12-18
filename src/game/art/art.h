#pragma once
// The sprite library for one world: every style of every element, several painted instances
// each (procedural levels use the picks; the level editor can place any style).
#include "game/heroes/hero_art.h"
#include "game/art/art_parts.h"
#include "game/art/pix3d_fx.h"
#include "game/enemies/enemies.h"
#include "game/towers/towers.h"
#include "game/art/styles.h"
#include <algorithm>
#include <vector>

namespace ew {

struct ArtSet {
  World world = World::Light;
  std::vector<int> lib[ELEMENTS][VARIANTS];      // sprite elements: [element][style] -> instances (first frame)
  int frames[ELEMENTS][VARIANTS] = {};           // frames per direction (0/1 = still)
  int dirs[ELEMENTS][VARIANTS] = {};             // 16 for 3D sheets (0 = single view)
  HeartArt hearts[VARIANTS];
  RiftArt rifts[VARIANTS];
  LanternArt lanterns[VARIANTS];
  int tufts[GRASS_STYLES][4] = {};                  // grass tuft frame sheets: [grass style][variant]
  int tuftFrames = 1;
  int hover = 0, hoverBad = 0;                  // footprint rings (valid / blocked)
  pix3::FxArt fx;                               // particle sheets
  EnemySheets enemies;                          // 16-direction animation sheets per enemy kind
  TowerArt towers;                              // arrow keep (levels, specialisations), archer, arrow
  HeroArt heroes;                               // the heroes, 16 directions
  double paintMs = 0;
  int sprite(Element e, int style, int variant) const {
    const auto& v = lib[(int)e][style % VARIANTS];
    return v.empty() ? 0 : v[variant % v.size()];
  }
  /** Frame f of an instance's strip (wind lean for flora), seen from direction d (0..15). */
  int sprite(Element e, int style, int variant, int f, int d = 0) const {
    int n = std::max(1, frames[(int)e][style % VARIANTS]), nd = dirs[(int)e][style % VARIANTS];
    return sprite(e, style, variant) + (nd > 0 ? (d % nd) * n : 0) + (n > 1 ? std::clamp(f, 0, n - 1) : 0);
  }
  bool has(Element e, int style) const { return !lib[(int)e][style % VARIANTS].empty(); }

  // ---- lazy generation (3D sheets are generated for the picks up front, the rest on first use)
  Atlas* atlas = nullptr;
  Palette pal{};
  uint64_t seed = 0;
  Vector3 sun{ 0, 0, 1 };
  int heartRing = 0;
  int mandala = -1, mandalaFrames = 0;
  /** Generates the 3D sheet(s) of a style if missing; true if the atlas changed (call upload). */
  bool ensure(Element e, int style);
  /** Generates an enemy kind's sheet in a strength tier's colours if missing (blue is made at boot);
   *  true if the atlas changed (call upload). */
  bool ensureEnemy(EnemyKind k, int tier);
  bool ensureDeaths(EnemyKind k, int tier);   // its baked fall and cut sheets (after ensureEnemy)
};

/** Builds the library for a world (3D sheets for the picked styles) and uploads the atlas. */
/** Paints every sheet into the atlas images; `upload` sends them to the GPU (main thread only).
 *  With upload = false it is pure CPU and may run on a worker (artProgress() reports how far). */
ArtSet paintArt(Atlas& atlas, const Palette& p, uint64_t seed, World w, const Selection& picks, bool upload = true);
float artProgress();

} // namespace ew
