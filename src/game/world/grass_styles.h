#pragma once
// Grass styles (10 per world): blade sizes, clumping, colours. Shared by the ground painter (where
// tufts grow) and the pixel-art tuft sprites (what they look like).
#include "engine/core/mathx.h"
#include "game/art/styles.h"

namespace ew {

// ---------------------------------------------------------------- grass styles
struct GrassStyle {
  float hMin, hMax, wMin, wMax;   // blade height / base width (world px)
  int perClump[2];                // blades per clump
  float spread, lean, bias;       // clump radius, curvature, constant wind-swept lean
  float spacing;                  // >1: sparser clumps
  float flower, clearings;        // flower-tip chance, chance to skip in low-meadow areas
  float tipLight;                 // how much brighter the tip is
  bool custom = false; Col base{}, tip{};   // explicit colours (else from the ground)
  Col tint{}; float tintAmt = 0;            // ground recolour
  float bare = 0;                           // fraction of bare-soil patches (no grass)
  float mud = 0;                            // wet mud showing through
  int species = 0;                          // flower fields: 1 tulip, 2 sunflower, 3 lavender, 4 poppy, 10 bluebell, 11 heather, 12 alpine
};

inline GrassStyle grassStyle(World w, int s) {
  GrassStyle g{};
  if (w == World::Light) switch (s) {
    default:
    case 0: g = { 6, 9, 3.2f, 4.2f, { 5, 7 }, 3.0f, 1.6f, 0, 1.0f, 0.01f, 0.0f, 0.35f }; break;            // short lawn
    case 1: g = { 15, 24, 3.6f, 4.6f, { 5, 8 }, 4.0f, 4.5f, 0, 1.0f, 0.02f, 0.2f, 0.45f }; break;          // tall meadow
    case 2: g = { 7, 22, 3.2f, 4.8f, { 4, 8 }, 4.5f, 5.0f, 0, 1.0f, 0.04f, 0.3f, 0.45f, false, {}, {}, rgb(0xb8b04a), 0.25f }; break;   // wild mix
    case 3: g = { 12, 17, 4.0f, 5.0f, { 6, 9 }, 3.6f, 3.0f, 0, 0.85f, 0.01f, 0.0f, 0.5f, false, {}, {}, rgb(0x3f9a4a), 0.2f }; break;   // lush dense
    case 4: g = { 9, 15, 3.0f, 3.8f, { 3, 5 }, 4.0f, 4.0f, 0, 1.45f, 0.0f, 0.45f, 0.3f, false, {}, {}, rgb(0xc9b25a), 0.55f }; break;  // dry sparse
    case 5: g = { 11, 17, 3.4f, 4.4f, { 5, 7 }, 3.8f, 3.5f, 0, 1.0f, 0.14f, 0.1f, 0.45f }; break;          // flowery
    case 6: g = { 12, 17, 4.0f, 5.0f, { 5, 7 }, 3.6f, 8.0f, 0, 1.0f, 0.02f, 0.15f, 0.7f }; break;          // two-tone curl
    case 7: g = { 13, 19, 2.2f, 2.8f, { 7, 10 }, 3.2f, 3.0f, 0, 0.8f, 0.01f, 0.1f, 0.45f }; break;         // fine silk
    case 8: g = { 10, 14, 5.6f, 7.0f, { 3, 5 }, 3.4f, 2.5f, 0, 1.25f, 0.02f, 0.15f, 0.4f }; break;         // broad blades
    case 9: g = { 16, 25, 3.4f, 4.4f, { 5, 8 }, 4.0f, 3.0f, 9.0f, 1.0f, 0.02f, 0.15f, 0.5f }; break;       // windswept
    case G_TULIPS: g = { 9, 13, 2.6f, 3.2f, { 3, 4 }, 2.6f, 1.2f, 0, 0.85f, 0, 0, 0.3f, true, rgb(0x3f7a3a), rgb(0x7ab05a) }; g.species = 1; break;
    case G_SUNFLOWERS: g = { 19, 24, 3.2f, 3.8f, { 1, 2 }, 2.0f, 0.8f, 0, 1.25f, 0, 0, 0.3f, true, rgb(0x3e6e30), rgb(0x6aa04a) }; g.species = 2; break;
    case G_LAVENDER: g = { 8, 12, 2.2f, 2.6f, { 6, 9 }, 3.0f, 2.2f, 0, 0.85f, 0, 0, 0.25f, true, rgb(0x5e7a62), rgb(0x8aa48a) }; g.species = 3; break;
    case G_POPPIES: g = { 7, 11, 2.6f, 3.2f, { 3, 5 }, 3.0f, 2.0f, 0, 0.95f, 0, 0, 0.35f, true, rgb(0x4a8a44), rgb(0x86b862) }; g.species = 4; break;
    case G_CUT: g = { 3, 5, 3.0f, 3.6f, { 5, 7 }, 2.6f, 1.0f, 0, 1.0f, 0, 0, 0.25f, false, {}, {}, rgb(0x6aa84a), 0.3f }; break;
    case G_SHORT: g = { 2, 3.5f, 2.4f, 3.0f, { 6, 8 }, 2.2f, 0.6f, 0, 0.9f, 0.01f, 0, 0.2f, false, {}, {}, rgb(0x5e9a48), 0.3f }; break;
    case G_MEDIUM: g = { 8, 12, 3.2f, 4.2f, { 5, 7 }, 3.4f, 2.6f, 0, 1.0f, 0.02f, 0.05f, 0.4f }; break;
    case G_PATCHY: g = { 5, 10, 3.0f, 4.0f, { 3, 6 }, 3.6f, 3.0f, 0, 1.4f, 0.01f, 0.3f, 0.35f, false, {}, {}, rgb(0x8aa050), 0.3f }; g.bare = 0.42f; break;
    case G_MUDDY: g = { 4, 9, 2.8f, 3.6f, { 3, 5 }, 3.4f, 2.0f, 0, 1.6f, 0, 0.4f, 0.25f, false, {}, {}, rgb(0x6a6a3a), 0.4f }; g.bare = 0.3f; g.mud = 0.7f; break;
    case G_LONG: g = { 16, 24, 3.4f, 4.4f, { 5, 8 }, 4.2f, 4.5f, 2, 1.0f, 0.02f, 0.1f, 0.45f }; break;
    case G_GRASSLAND: g = { 12, 20, 3.0f, 4.0f, { 6, 9 }, 4.0f, 3.5f, 3, 0.95f, 0.0f, 0.05f, 0.55f, false, {}, {}, rgb(0xb8b050), 0.35f }; break;
    case G_PRAIRIE: g = { 14, 23, 3.2f, 4.4f, { 5, 8 }, 4.4f, 4.0f, 3, 1.0f, 0.0f, 0.05f, 0.75f, true, rgb(0x987a32), rgb(0xd0b85c) }; g.species = 5; break;
    case G_PRAIRIE_CUT: g = { 3, 5, 3.0f, 3.6f, { 5, 7 }, 2.6f, 1.0f, 0, 1.0f, 0, 0, 0.25f, true, rgb(0x806338), rgb(0xb39655) }; break;
    // Farm crops, planted in rows over tilled soil (heights relative to a walker of ~30 px):
    //   wheat ~1 m, golden ears, close drilled rows; maize ~2 m, broad leaves, a tassel, cobs, rows
    //   ~75 cm apart; sugarcane 3-4 m, dense jointed stalks; rice short and bright, in a grid of hills
    //   standing in flooded paddies behind low bunds.
    case G_WHEAT: g = { 13, 18, 2.0f, 2.6f, { 6, 9 }, 2.8f, 2.6f, 0, 0.6f, 0, 0, 0.3f, true, rgb(0xa08840), rgb(0xd2b866), rgb(0x8a6a3e), 0.5f }; g.species = 6; break;
    case G_MAIZE: g = { 34, 44, 4.0f, 5.0f, { 3, 4 }, 3.0f, 5.0f, 0, 0.5f, 0, 0, 0.3f, true, rgb(0x4a6e2e), rgb(0x8aa64c), rgb(0x7a5c38), 0.55f }; g.species = 7; break;
    case G_SUGARCANE: g = { 40, 46, 3.0f, 3.6f, { 5, 7 }, 2.0f, 3.5f, 0, 0.45f, 0, 0, 0.3f, true, rgb(0x5e6a3c), rgb(0x9cb45c), rgb(0x765a3a), 0.5f }; g.species = 8; break;
    case G_RICE: g = { 7, 10, 2.0f, 2.4f, { 5, 7 }, 1.6f, 2.5f, 0, 0.5f, 0, 0, 0.3f, true, rgb(0x55943a), rgb(0x9ccf5a), rgb(0x6a6a48), 0.5f }; g.species = 9; break;
    // The realms' own (2026-12-13): a carpet of bluebells and a moss floor under the old wood; heather
    // on the downs; alpine flowers in stony turf and wind-bent tussock on the heights.
    case G_BLUEBELLS: g = { 6, 9, 2.2f, 2.8f, { 3, 5 }, 2.6f, 1.6f, 0, 0.8f, 0, 0, 0.3f }; g.species = 10; break;
    case G_HEATHER: g = { 6, 9, 2.0f, 2.4f, { 7, 10 }, 2.8f, 1.6f, 0, 0.75f, 0, 0, 0.25f }; g.species = 11; break;
    case G_ALPINE: g = { 3, 6, 2.6f, 3.2f, { 4, 6 }, 2.6f, 1.2f, 0, 1.1f, 0, 0.2f, 0.3f }; g.species = 12; g.bare = 0.2f; break;
    case G_MOSS: g = { 1.5f, 2.5f, 2.6f, 3.2f, { 7, 9 }, 2.0f, 0.4f, 0, 0.8f, 0, 0, 0.15f, false, {}, {}, rgb(0x4f7a3a), 0.25f }; break;
    case G_TUSSOCK: g = { 12, 19, 2.6f, 3.4f, { 7, 10 }, 2.4f, 6.0f, 2.0f, 1.5f, 0, 0.35f, 0.6f }; break;
  }
  else switch (s) {
    default:
    case 0: g = { 4, 7, 3.0f, 3.8f, { 4, 6 }, 3.0f, 2.0f, 0, 1.1f, 0, 0.3f, 0.2f, true, rgb(0x3a3a42), rgb(0x8d8a92) }; break;        // ash stubble
    case 1: g = { 20, 30, 2.4f, 3.0f, { 4, 6 }, 2.6f, 2.0f, 0, 1.2f, 0, 0.2f, 0.3f, true, rgb(0x101828), rgb(0x3a5478) }; break;      // ink reeds
    case 2: g = { 11, 17, 3.4f, 4.4f, { 5, 8 }, 3.8f, 3.5f, 0, 1.0f, 0, 0.1f, 0.5f, true, rgb(0x2a1a44), rgb(0xc9a0ff) }; break;      // violet glowgrass
    case 3: g = { 10, 16, 3.0f, 3.8f, { 3, 5 }, 4.0f, 6.0f, 0, 1.3f, 0, 0.35f, 0.3f, true, rgb(0x5a4e3a), rgb(0xc8b88a) }; break;     // dead straw
    case 4: g = { 6, 10, 2.0f, 2.6f, { 3, 5 }, 4.0f, 1.0f, 0, 1.5f, 0, 0.4f, 0.1f, true, rgb(0x0e0a12), rgb(0x3a2a40) }; break;       // black thorns
    case 5: g = { 10, 15, 3.4f, 4.4f, { 5, 7 }, 3.6f, 3.5f, 0, 1.0f, 0, 0.1f, 0.6f, true, rgb(0x14262c), rgb(0x7ff0e6) }; break;     // glowing tips
    case 6: g = { 9, 14, 3.2f, 4.0f, { 5, 7 }, 3.6f, 3.0f, 0, 1.0f, 0, 0.1f, 0.7f, true, rgb(0x10141c), rgb(0xe8f4ff) }; break;       // frost-black
    case 7: g = { 13, 19, 2.4f, 3.0f, { 6, 9 }, 3.4f, 3.5f, 0, 0.9f, 0, 0.1f, 0.5f, true, rgb(0x4a5260), rgb(0xdfe6f2) }; break;      // silver ghost
    case 8: g = { 10, 15, 3.4f, 4.4f, { 5, 7 }, 3.6f, 3.0f, 0, 1.0f, 0, 0.1f, 0.6f, true, rgb(0x140c0c), rgb(0xff8a3a) }; break;     // ember-tipped
    case 9: g = { 18, 27, 3.4f, 4.4f, { 5, 8 }, 4.0f, 3.0f, 8.0f, 1.0f, 0, 0.15f, 0.4f, true, rgb(0x120c22), rgb(0x5a3a8a) }; break;  // shadow tall
    case G_CUT: g = { 3, 5, 3.0f, 3.6f, { 5, 7 }, 2.6f, 1.0f, 0, 1.0f, 0, 0, 0.25f, true, rgb(0x203a40), rgb(0x4f7686) }; break;
    case G_SHORT: g = { 2, 3.5f, 2.4f, 3.0f, { 6, 8 }, 2.2f, 0.6f, 0, 0.9f, 0, 0, 0.2f, true, rgb(0x1c3038), rgb(0x3b5c69) }; break;
    case G_MEDIUM: g = { 8, 12, 3.2f, 4.2f, { 5, 7 }, 3.4f, 2.6f, 0, 1.0f, 0, 0.05f, 0.4f, true, rgb(0x203440), rgb(0x5a8a98) }; break;
    case G_PATCHY: g = { 5, 10, 3.0f, 4.0f, { 3, 6 }, 3.6f, 3.0f, 0, 1.4f, 0, 0.3f, 0.35f, true, rgb(0x2a3440), rgb(0x4f6a76) }; g.bare = 0.42f; break;
    case G_MUDDY: g = { 4, 9, 2.8f, 3.6f, { 3, 5 }, 3.4f, 2.0f, 0, 1.6f, 0, 0.4f, 0.25f, true, rgb(0x262230), rgb(0x4a4a58) }; g.bare = 0.3f; g.mud = 0.7f; break;
    case G_LONG: g = { 16, 24, 3.4f, 4.4f, { 5, 8 }, 4.2f, 4.5f, 2, 1.0f, 0, 0.1f, 0.45f, true, rgb(0x1a2a38), rgb(0x6a8aa0) }; break;
    case G_GRASSLAND: g = { 12, 20, 3.0f, 4.0f, { 6, 9 }, 4.0f, 3.5f, 3, 0.95f, 0, 0.05f, 0.55f, true, rgb(0x2a2440), rgb(0x8a7ab0) }; break;
    case G_PRAIRIE: g = { 14, 23, 3.2f, 4.4f, { 5, 8 }, 4.4f, 4.0f, 3, 1.0f, 0, 0.05f, 0.75f, true, rgb(0x302640), rgb(0xb49a70) }; break;
    case G_PRAIRIE_CUT: g = { 3, 5, 3.0f, 3.6f, { 5, 7 }, 2.6f, 1.0f, 0, 1.0f, 0, 0, 0.25f, true, rgb(0x302640), rgb(0x86745a) }; break;
  }
  return g;
}

} // namespace ew
