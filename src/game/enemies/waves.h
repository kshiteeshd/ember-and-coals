#pragma once
// The wave generator. A level fixes only WHICH enemies can come (its roster) and how hard it is;
// every wave (how many, which kinds, in what packs, with what gaps, from which rift) is generated
// from a threat budget, so no wave is hand-written:
//   - each kind has a threat cost from its stats (HP x armour x speed, flyers a bit more);
//   - wave w gets a budget that grows with w and the level's difficulty, with a breather every
//     fourth wave and a boss on the last wave when the roster has a large kind;
//   - roster kinds are introduced one by one across the level (cheapest first);
//   - each wave picks a theme (swarm, mixed, heavy, air) that weights the kinds it buys;
//   - the bought enemies form packs (cheap ones in groups, heavy ones alone or escorted), spaced
//     by their size and speed, with gaps between packs that shrink in later waves.
// Same seed + wave = same wave. The director runs the level: countdowns, sending waves, clearing.
#include "game/enemies/enemy_art.h"
#include <cstdint>
#include <string>
#include <vector>

namespace ew {

class Enemies;

/** A written pack: `count` of one kind from one rift (-1: alternate the rifts), `gap` seconds
 *  between them (0: by their size and speed), `pause` seconds of quiet before the pack. */
struct WavePack { EnemyKind kind; int count = 1; int entry = 0; float gap = 0; float pause = 5.0f; int tier = 0; /* strength tier: 0 blue .. 4 purple */ int from = 0; /* how they arrive: ARRIVE_* */ bool fixed = false; /* a count as written (crowd does not scale it): the strong ones walking among a pack */ };
struct WaveSpec { std::vector<WavePack> packs; std::string name; float breather = -1; /* seconds of quiet after it (-1: the level's) */ };

struct LevelPlan {
  std::vector<EnemyKind> roster;   // who can come (generated waves buy from it)
  int waves = 6;
  float difficulty = 1;            // budget multiplier (generated waves)
  uint64_t seed = 1;
  std::vector<WaveSpec> written;   // designed levels: every wave written out (used instead of generating)
  // the level's curated tuning (its wave file, levels/waves/level_NN.waves)
  int tier = 0;                    // the level's usual strength tier (generated waves; a wave file's default)
  float build = 30;                // seconds to build before wave 1 (it can be called sooner)
  float breather = 16;             // seconds between a wave clearing and the next
  int lives = 0, purse = 0;        // 0: the mode's / the economy's default
  std::string source;              // where it came from (the file, or "code")
};
/** Reads a level's wave file into p (waves, tuning). False if there is none or it is broken. */
bool loadWaveFile(const std::string& path, LevelPlan& p);
/** Writes p as a wave file (used to start a level's file from the code's waves). */
bool saveWaveFile(const std::string& path, const LevelPlan& p, const char* title);
/** The enemy kind for a key in a wave file ("gloamling", "husk"...). */
bool kindFromKey(const std::string& key, EnemyKind& out);
const char* kindKey(EnemyKind k);
/** Seconds between two enemies of a pack when the file gives no gap: room to breathe. */
float defaultSpacing(EnemyKind k);

struct SpawnEvent { float t; EnemyKind kind; int entry; int tier = 0; int from = 0; };
struct WavePlan {
  int index = 0;                   // 0-based
  std::string name;                // the wave's title (written waves)
  const char* theme = "";
  bool boss = false;
  int threat = 0;
  std::vector<SpawnEvent> events;  // times relative to the wave's start
  int count[ENEMY_KINDS] = {};
  int tierCount[ENEMY_TIERS][ENEMY_KINDS] = {};   // the same, by strength tier
  /** Every (tier, kind) in the wave, weakest tier first. */
  std::vector<std::pair<int, EnemyKind>> groups() const { std::vector<std::pair<int, EnemyKind>> g; for (int t = 0; t < ENEMY_TIERS; t++) for (int k = 0; k < ENEMY_KINDS; k++) if (tierCount[t][k]) g.push_back({ t, (EnemyKind)k }); return g; }
  std::vector<EnemyKind> newKinds; // first appearance in this level
  std::vector<std::pair<int, EnemyKind>> newTiers;   // a kind first seen in this colour (it was seen in a weaker one)
  float duration = 0;
};

/** Threat cost of one enemy of a kind. */
int threatOf(EnemyKind k);
/** Generates wave `w` (0-based) of a level with `entries` spawn points. */
WavePlan generateWave(const LevelPlan& plan, int w, int entries);

/** Runs a level's waves: countdown, sending, clearing; reports what happened as events. */
class WaveDirector {
public:
  enum class State { Idle, Countdown, Spawning, Clearing, Won };
  struct Event { enum Type { Incoming, Started, Cleared, NewEnemy, NewTier, Boss, AllCleared } type; int wave; std::string text; EnemyKind kind = EnemyKind::Gloamling; int tier = 0; };

  void start(const LevelPlan& p, int entries, float firstDelay = -1);   // firstDelay -1: the plan's build time
  void stop() { state = State::Idle; }
  /** Sends the next wave now (early call: returns the ember bonus). */
  int callEarly();
  void update(float dt, Enemies& e);
  std::vector<Event> events;       // drained by the UI each frame

  State state = State::Idle;
  int wave = 0;                    // next wave to send (0-based); after sending, the current one + 1
  int total() const { return plan.waves; }
  float countdown = 0, countdownTotal = 1;   // the countdown and what it started from (bars, rings)
  float waveT = 0;                 // seconds since the current wave was sent
  const LevelPlan& levelPlan() const { return plan; }
  const WavePlan& current() const { return cur; }
  const WavePlan& next() const { return upcoming; }
private:
  LevelPlan plan;
  WavePlan cur, upcoming;
  int entries = 1;
  void prepare();
  void send(Enemies& e);
  bool seen[ENEMY_KINDS] = {};
  bool pendingSend = false;
};

} // namespace ew
