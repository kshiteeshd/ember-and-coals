#pragma once
// The economy and difficulty numbers, in one place (design: docs/ECONOMY.md).
//
// Everything hangs off one number per enemy kind, its threat (HP x armour x speed, flyers a bit
// more): the wave generator spends a threat budget on enemies, and killing an enemy pays embers in
// proportion to its threat. So income always follows what was sent, and adding a kind can't drift
// the two apart. The budget grows geometrically per wave (a bit faster than income can buy
// defence), with a breather every fourth wave and a push on the last.
//
// Income: kill bounties, a wave-clear bonus, and an early-call bonus. No interest (it snowballs).
// Selling refunds everything until a tower has loosed its first arrow (a misclick is free), then a
// part. Defaults live here; econ.cfg next to the game (optional, `key value` lines) overrides them
// for tuning.
#include "game/enemies/enemy_art.h"
#include <cstdint>

namespace ew {

enum class Mode : uint8_t { Casual, Normal, Veteran, COUNT };
struct ModeDef { const char* name; float hp, purse; int lives; };

struct EconConfig {
  float bountyPerThreat = 4.0f;    // embers per point of threat killed
  int clearBase = 15;              // wave-clear bonus: clearBase + clearPerWave * wave (0-based)
  int clearPerWave = 3;
  float purseTowers = 3.5f;           // starting purse: this many base towers...
  float pursePerRealm = 1;         // ...plus one more per realm (5 levels)...
  int purseExtra = 20;             // ...plus change
  float refund = 0.6f;             // sell refund once the tower has fired (Kingdom Rush: 60%)
  float budgetBase = 8;           // threat of the first wave at difficulty 1
  float growthShort = 1.22f;       // budget growth per wave on a 6-wave level...
  float growthLong = 1.11f;        // ...and on an 18-wave level (between: interpolated)
  float breather = 0.75f;          // every fourth wave
  float finale = 1.3f;             // the last wave
  float earlyPerSecond = 0.5f;     // early-call bonus per second left on the countdown
  float levelRamp = 0.2f;          // level difficulty: 1 + levelRamp * (level - 1), times the realm cadence
  float crowd = 1.6f;              // curated waves: every group's count times this (the campaign's density)
  float pace = 0.7f;               // curated waves: gaps and pauses times this (tighter = the packs overlap)
  float tierBounty[5] = { 0.75f, 0.92f, 0.85f, 0.8f, 0.75f };  // kill bounty (and wave-clear bonus) by curve tier; the first ten levels pay least: they are easy
  float lateBounty = 0.8f;         // kill bounty in the last third of a level of 9+ waves (no snowball)
  ModeDef modes[3] = { { "Casual", 0.8f, 1.2f, 30 }, { "Normal", 1.0f, 1.0f, 20 }, { "Veteran", 1.2f, 0.85f, 10 } };
};

EconConfig& econ();
/** Reads overrides from a `key value` file if it exists (missing file: defaults, true). */
bool loadEcon(const char* path);

const ModeDef& modeDef(Mode m);
Mode modeFromKey(const char* s);
/** Threat of one enemy of a kind (unrounded). */
float threatValue(EnemyKind k);
/** The same for a strength tier (health, armour and pace multiply it). */
float threatValue(EnemyKind k, int tier);
float tierThreat(int tier);
/** Embers for killing one (before the level's bounty scale). */
int bountyOf(EnemyKind k, int tier = 0);
/** The bounty scale for wave w (0-based) of a level of `waves` waves: its tier, thinner late in long levels. */
float bountyScale(int level, int w, int waves);
/** Embers for clearing wave w (0-based). */
int clearBonus(int w);
/** Embers to start campaign level n with. */
int startingPurse(int level, Mode m);
/** The campaign's difficulty curve (an internal design target, never shown in the game; docs/DIFFICULTY.md):
 *  five tiers of ten levels (Easy, Not easy, Medium, Not medium, Hard). Inside a tier it climbs
 *  from very easy for the tier to hard for it; the next tier opens a little below where the last ended.
 *  `target` is the strain (0..100) the balance bots should measure on that level. */
struct CurveSlot { int tier, pos; const char* tierName; float target; };
CurveSlot curveSlot(int level);
/** Threat budget of wave w (0-based) of a level of `waves` waves at `difficulty`. */
float waveBudget(float difficulty, int w, int waves);

} // namespace ew
