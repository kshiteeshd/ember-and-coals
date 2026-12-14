#pragma once
// Biomes: the vegetation rules of each region of the world map. A level is generated from its
// region's biome: how much of the land is wooded, how far apart trees stand, lone trees in the open,
// conifer share, bushes, rocks, ponds, the grass mix and how wooded the land round the play area is.
// The numbers live in biomes.cfg (written with the defaults on first run; edit and restart).
// Rules and reasoning: docs/VEGETATION.md.
#include <cstdint>
#include <string>
#include <vector>
#include "game/art/styles.h"

namespace ew {

enum class Biome : uint8_t { Meadow, Grassland, Forest, Downs, Heights, COUNT };
constexpr int BIOMES = (int)Biome::COUNT;

struct BiomeProfile {
  std::string key, name;
  float wood = 0.2f;          // share of the play area under groves / woodland (0..1)
  float treeGap = 34;         // min ground distance between trees inside a grove (world px)
  int loneTrees = 6;          // solitary trees standing in the open
  float conifer = 0.3f;       // share of conifers among trees
  int fringe = 60;            // bushes along grove edges (at most)
  int bankBushes = 6;         // bushes per pond bank
  int rocks = 6, features = 3;
  int pondsMin = 1, pondsMax = 2;
  float longGrass = 0.3f;     // share of open country in long grass / grassland
  float outer = 0.5f;         // how wooded the land round the play area is (0..1)
  // Grass mix for ordinary ground, as weights: lawn (the world's own lawn styles), short, medium,
  // patchy, long, grassland.
  float mix[6] = { 3, 2, 2, 1, 1, 0 };
};

/** What a light-world biome may show of an element: its allowed styles (empty list: none of that
 *  element at all; nullptr: anything the picks allow). Planned per biome so every level reads as one
 *  place: the dry grassland has no green plants, no moss, no glowing stones; the forest keeps its
 *  ferns and mossy logs; the heights are bare rock (docs/VEGETATION.md, "What each biome shows"). */
const std::vector<int>* biomeStyles(Biome b, Element e);
/** The profiles (defaults, then biomes.cfg on top). */
const BiomeProfile& biome(Biome b);
/** Loads biomes.cfg; writes it with the defaults if it does not exist. Returns false on a bad file. */
bool loadBiomes(const std::string& path);
Biome biomeFromKey(const std::string& key);

} // namespace ew
