#pragma once
#include <string>
// The campaign: hand-designed levels (docs/CAMPAIGN.md). Each level is written here, not generated:
// its road (control points rift -> Heartflame, plus any extra entry lanes), its build plots, its
// ponds and landmark buildings, its waves (every pack written out), and its story beats. The
// vegetation round the layout grows from the realm's biome rules (seeded, so the level always
// looks the same), keeping off the road, the plots and the landmarks.
//
// Levels live in 2000 x 2000 worlds. Hand-authored layouts use a centered 1600 x 900 design inset.
// Distances that matter for play are in ground px: screen y is 44/64 of ground length.
#include "game/enemies/waves.h"
#include "game/world/map.h"
#include <vector>

namespace ew {

/** A line of story at a moment in the level, shown as a side notification. */
struct StoryBeat {
  enum When { Start, FirstBuild, WaveStart, FirstUpgradeReady, LevelThree, Victory } when;
  int wave = 0;                 // WaveStart: 0-based wave
  const char* who;              // "Maren", "Wren", ...
  const char* text;
};

struct LevelDesign {
  int number = 0;
  const char* name = "";        // "The Last Lane"
  const char* chapter = "";     // "Chapter I: Kindling"
  const char* realm = "";       // "Hearthmeadow"
  const char* line = "";        // Wren's line on the level card and the story card
  const char* lesson = "";      // what the level teaches (level card)
  Biome biome = Biome::Meadow;
  uint64_t seed = 1;            // vegetation and art variation
  Weather weather = Weather::Clear;
  int purse = 0;                // starting embers (0: the economy's default for the level)
  Map::Layout layout;
  std::vector<WaveSpec> waves;
  std::vector<StoryBeat> beats;
};

/** The designed level n (1-based), or nullptr if it hasn't been built yet. */
const LevelDesign* levelDesign(int n);
/** Level n's name, or null if it isn't designed yet. */
const char* levelName(int n);
/** The wave plan for a designed level: its wave file (levels/waves/level_NN.waves) when there is
 *  one, else the waves written in the code. */
LevelPlan planFor(const LevelDesign& d);
/** Where a level's wave file lives. */
std::string wavesPath(int level);

} // namespace ew
