#pragma once
// The campaign's second economy: gems. Embers are spent inside a level; gems are earned by winning
// levels and spent between them, in the world map's Hero Hall and Tower Upgrades screens:
//   - heroes: one hero walks the field with you; more are unlocked with gems as the campaign opens,
//     and each has five ranks (L1..L5);
//   - towers: five upgrades each (L1..L5), bought in order and kept for good.
// Earning: the first win of a level pays FIRST_WIN; every flame won for the first time pays
// PER_FLAME (so a level gives at most 1 + 2 x 3 = 7). Replays pay only for flames newly won.
// Saved with the campaign (progress.txt: gems, hero, owned, tup, hup, seen). Design: docs/HEROES.md.
#include "raylib.h"
#include "game/towers/roster.h"
#include <cstdio>

namespace ew {

// ---------------------------------------------------------------- heroes
enum HeroId { HERO_MAREN, HERO_CORVIN, HERO_OTTILIE, HERO_GORRAN, HEROES };

struct HeroDef {
  const char* name;
  const char* title;       // "the Lampwarden"
  const char* role;        // a short line for the card
  const char* blurb;       // what it does, two lines
  const char* skill;       // its skill (cast by itself when ready)
  const char* skillBlurb;
  bool ranged;             // shoots (hits flyers too) instead of holding foes in melee
  float hp, damage, rate;  // level 1: health, damage per blow, seconds between blows
  float range;             // ranged: reach; melee: how far from its post it goes to meet a foe
  int block;               // foes it holds at once (melee); ranged heroes hold one when cornered
  float speed;             // walk, world px / s
  float skillCd;           // seconds between skill casts
  int unlockLevel;         // the level that must be won before it can be bought (0: from the start)
  int gems;                // price (0: free)
  Color tint;              // its colour on cards
};
const HeroDef& heroDef(int h);
constexpr int HERO_MAX_LEVEL = 10;
/** Experience to reach level l+1 from l (in-level levels: 1..10). */
inline float heroXpFor(int l) { return 30.0f + 22.0f * (l - 1) * (l - 1) * 0.6f + 18.0f * (l - 1); }

// ---------------------------------------------------------------- gem upgrades
// Each tower has five upgrades (L1..L5) and each hero five ranks, bought in order and kept for good
// (the Tower Upgrades screen and the Hero Hall). The rule (docs/PROGRESSION.md): the first three are
// bought with gems, the last two with Heartflames, the three flames each level awards; flames won are
// kept and spent here. Towers not built yet show theirs, closed.
constexpr int UP_STEPS = 5, GEM_STEPS = 3;
/** `gems` is the step's price: in gems for steps 0..2, in Heartflames for steps 3..4. */
struct UpStep { const char* name; const char* blurb; int gems; };
inline bool flameStep(int step) { return step >= GEM_STEPS; }
const UpStep& towerStep(int tower, int step);
/** Hero `hero`'s upgrade `step` (0..4): I stats, II companion, III ability, IV assistant, V stats and
 *  an ability (docs/HERO_UPGRADES.md). */
const UpStep& heroStep(int hero, int step);
/** A hero's health and damage after `up` upgrades: I +20%, V a further 25%. */
inline float heroUpMul(int up) { return up >= 5 ? 1.5f : up >= 1 ? 1.2f : 1.0f; }

// ---------------------------------------------------------------- the saved state
/** For now (testing): every map level open and every hero yours. Not saved: turning it off restores the real progress. */
inline constexpr bool UNLOCK_ALL = true;

struct Meta {
  static constexpr int FIRST_WIN = 3, PER_FLAME = 2;
  int gems = 0;
  int flamesEarned = 0;             // the best flames of every level, summed (set from the saved stars)
  int flamesSpent = 0;              // spent on upgrades IV and V (saved)
  int flames() const { return flamesEarned > flamesSpent ? flamesEarned - flamesSpent : 0; }
  /** Pays for step `step` priced `cost`: gems for I..III, Heartflames for IV..V. False if short. */
  bool pay(int step, int cost) { if (flameStep(step)) { if (flames() < cost) return false; flamesSpent += cost; } else { if (gems < cost) return false; gems -= cost; } return true; }
  int hero = HERO_MAREN;            // the hero taken into levels
  bool owned[HEROES] = { true };    // bought (Maren is free)
  int towerUp[TOWER_TYPES] = {};    // upgrades bought per tower (0..5)
  int heroUp[HEROES] = {};          // ranks bought per hero (0..5)
  unsigned seen = 0;                // enemy kinds met (bit per EnemyKind): the bestiary opens their pages
  bool seenSaved = false;
  bool has(int h) const { return UNLOCK_ALL || owned[h]; }   // the hero is yours           // the save had a "seen" line (else it is filled from the levels won)
  /** Gems for a win: first time, plus the flames above the old best. */
  static int reward(bool firstWin, int oldFlames, int newFlames) { return (firstWin ? FIRST_WIN : 0) + PER_FLAME * (newFlames > oldFlames ? newFlames - oldFlames : 0); }
  /** Gems earned so far by a campaign's best flames (to seed an old save that predates gems). */
  static int earnedBy(const int* stars, int unlocked) { int g = 0; for (int i = 1; i < unlocked && i < 64; i++) g += FIRST_WIN + PER_FLAME * stars[i]; return g; }
  void save(std::FILE* f) const;
  bool parse(const char* line);     // one progress.txt line; true if it was ours
  // ---- what the upgrades do (multipliers read by towers and heroes)
  bool tw(int t, int step) const { return towerUp[t] > step; }
  float keepRange() const   { return tw(TW_KEEP, 0) ? 1.10f : 1; }
  float keepDamage() const  { return tw(TW_KEEP, 1) ? 1.15f : 1; }
  float keepReload() const  { return tw(TW_KEEP, 2) ? 0.88f : 1; }
  float keepCost() const    { return tw(TW_KEEP, 3) ? 0.90f : 1; }
  float keepSpec() const    { return tw(TW_KEEP, 4) ? 1.25f : 1; }   // fire / venom / blast stronger
  float mortarSplash() const { return tw(TW_MORTAR, 0) ? 1.12f : 1; }
  float mortarDamage() const { return tw(TW_MORTAR, 1) ? 1.15f : 1; }
  float mortarRange() const  { return tw(TW_MORTAR, 2) ? 1.12f : 1; }
  float mortarReload() const { return tw(TW_MORTAR, 3) ? 0.88f : 1; }
  bool mortarTwin() const    { return tw(TW_MORTAR, 4); }             // two coals from level 2
  int stormJumps() const     { return tw(TW_STORM, 0) ? 1 : 0; }       // the Crystal Spire tree
  float stormDamage() const  { return tw(TW_STORM, 1) ? 1.15f : 1; }
  float stormReload() const  { return tw(TW_STORM, 2) ? 0.88f : 1; }
  float stormCharge() const  { return tw(TW_STORM, 3) ? 1.3f : 1; }
  bool stormStatic() const   { return tw(TW_STORM, 4); }
};
Meta& meta();

} // namespace ew
