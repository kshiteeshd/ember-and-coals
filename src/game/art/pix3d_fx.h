#pragma once
// Particle art (see pix3d_fx.cpp): 3D-modelled shaped particles with 16 headings × 4 frames
// (+ baked shadows) and pixel glow blobs.
#include "game/art/pix3d.h"
#include "game/art/palette.h"
#include "game/art/styles.h"
#include <string>
#include <utility>
#include <vector>

namespace ew::pix3 {

enum FxBlob { FX_FIREFLY, FX_EMBER_HOT, FX_EMBER_MID, FX_EMBER_COOL, FX_SPORE, FX_SPARK, FX_POLLEN, FX_WISP, FX_SNOW, FX_GLINT, FX_FROST, FX_INK, FX_MOTE_HOT, FX_MOTE_MID, FX_DROP, FX_DROP_GLOW, FX_STAIN, FX_COAL_HOT, FX_COAL_WARM, FX_COAL_COLD, FX_BLOBS };

struct FxArt {
  bool ok = false;
  int leaf[3] = {}, petal = 0, needle = 0, crumb = 0, shard = 0;   // tumble sheets: first + dir * 4 + frame
  int critter = 0;                                                 // butterfly (light) / moth (dark): first + heading * 4 + flap
  int fish = 0, ash = 0, bird = 0;                                           // 16 headings x 4 (bend / tumble)
  int rain = 0;                                                    // 1 direction x 4 wind slants
  int site = 0, siteRing = 0;                                      // build site: a flagstone plot (decal) and its glowing ring
  int ripple = 0, splash = 0, mist = 0, bubble = 0, streak = 0;    // 2D strips (ripple 6 frames, splash 4)
  int blob[FX_BLOBS] = {};
  int coal[3][4] = {};   // coal lumps: [hot, warm, cold][four shapes: the lump turned different ways]
  static constexpr int FRAMES = 4;
};

/** Adds the particle art to the atlas. If `out` is given, also returns the named 3D sheets
 *  (16 headings × 4 frames, for the sprite-sheet export). */
/** Ground rune mandala, emissive, ellipse-rule proportions: an 8-frame loop, then MANDALA_FORM
 *  frames of it drawing itself (played backwards, it unravels). */
constexpr int MANDALA_FORM = 12;
int makeMandala(Atlas& at, Col glow, int& frames);

FxArt makeFxArt(Atlas& at, const Palette& p, World w, uint64_t seed, Vector3 sun, std::vector<std::pair<std::string, Sheet>>* out = nullptr);

} // namespace ew::pix3
