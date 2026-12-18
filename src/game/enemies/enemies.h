#pragma once
// The enemy engine: spawns enemies at the rifts, walks them along the road network (an entry path
// merges into the trunk, exits fork off it: each enemy picks its exit at spawn), spreads them across
// the road's width, and turns them smoothly as the path bends; the facing picks one of 16 sheet
// directions and the distance walked drives the walk cycle, so they turn like 3D figures. Flyers
// take curved sky-lanes straight to a Heartflame.
#include "engine/core/rng.h"
#include <algorithm>
#include "game/enemies/enemy_art.h"
#include "game/world/map.h"
#include "game/fx/fluids.h"
#include "game/enemies/deaths.h"
#include <string>
#include <vector>

namespace ew {

class Renderer;

/** Atlas sprites of the enemy sheets: first[tier][kind] (0 = not made yet; tiers are made per level
 *  as its waves need them, see ArtSet::ensureEnemy). */
struct EnemySheets {
  int first[ENEMY_TIERS][ENEMY_KINDS] = {};
  int death[2][2][ENEMY_KINDS] = {};   // baked deaths [DeathSheet][tier: base, enhanced][kind] (ArtSet::ensureDeaths); 0 = not baked
  bool ok = false;
  int parachute = 0;   // the canopy sky-borne enemies drift down under
  int of(EnemyKind k, int tier) const { int s = first[std::clamp(tier, 0, (int)ENHANCED)][(int)k]; return s ? s : first[0][(int)k]; }
};


struct Enemy {
  EnemyKind kind;
  int tier = 0;           // strength tier (colour): 0 blue .. 4 purple
  int route = 0;
  float s = 0;            // distance travelled along the route (world px)
  float lane = 0, laneGoal = 0, laneT = 0;
  Vector2 pos{};          // ground position
  float alt = 0;          // flyers
  float yaw = 0;          // facing (radians, 0 = toward the camera), smoothed
  float anim = 0;         // walk-cycle phase (cycles)
  float hp = 1, maxHp = 1, hitFlash = 0, seed = 0;
  float trail = 1;        // health shown by the bar's pale "chip" segment, draining after a hit
  float barT = 0;         // seconds the bar stays visible
  float vz = 0;           // flyers: fall speed once killed
  float rise = 1;         // 0..1 rising out of a spawn mandala (holds still until risen)
  uint32_t id = 0;        // stable handle (arrows track their target by it)
  // status effects (arrow specialisations)
  float burnT = 0, burnDps = 0;      // fire: damage over time
  float poisonT = 0, poisonDps = 0;  // poison: damage over time + slow
  float slowT = 0, slow = 0;         // 0..1 speed lost
  float tick = 0;                    // damage-over-time drip timer (blood every so often)
  float chargeT = 0, chargeCd = 0;   // Charge trait: seconds of charging left / until it can again
  Vector2 fA{}, fB{}, fC{}; float ft = 0, fLen = 1;   // flyer bezier lane
  float downT = 0; bool revived = false;   // Revive: seconds left lying as bones (it rises once)
  float phaseT = 0, fade = 1;              // Phase: its cycle clock; how solid it looks (0..1)
  bool hidden = false;                     // down or phased out: towers cannot see or hurt it
  bool packed = false;                     // Pack: running with its pack (faster)
  int arrive = 0;                          // arriving: ARRIVE_LAKE climbing out of the water, ARRIVE_SKY under a parachute (0: on the road)
  Vector2 from{};                          // lake: where it climbs out
  float heldT = 0;                         // held in melee by a hero (renewed every frame it holds): it stands and fights
  Vector2 holdAt{};                        // who holds it (it turns to face them)
  float stunT = 0;                         // stunned: stands still
  uint8_t stunN = 0; float stunWin = 0, stunImmune = 0;   // repeat stuns: 100%, 50%, 25%, then 4 s immune (docs/BALANCE.md)
  float atkT = -1, atkGap = 0;             // fighting a hero: time into the attack cycle (-1: not fighting)
  uint8_t atk = 1;                         // which attack (1 or 2) this cycle plays
  // how it takes a blow (docs/archive/PLAN_HEROES_AND_HITS_2026-12-18.md, section 1)
  float whiteT = 0, shockT = 0;            // the white-hot blink of a hit / a lightning strike's blue outline
  float flinch = 0; Vector2 flinchDir{};   // world px pushed away from the blow (eases back)
  float squash = 0;                        // a heavy blow's squash (1 → 0)
  float scorch = 0;                        // darkened by fire (0..0.35)
  float exposedT = 0;                      // in Maren's Lamp Ward light: towers strike it 15% harder
  float markedT = 0;                       // Corvin's Hunter's Mark: everything strikes it 20% harder
  float litT = 0, litBonus = 0;            // a Firefly Jar's firefly sits on it: everything strikes it harder, and it cannot sidestep
  uint8_t burnStacks = 0;                  // Ottilie's embers: burning stacks up to 3 and grows hotter
  float knock = 0;                         // being thrown back along the road (world px still to go)
  float bleedT = 0, bleedDps = 0; uint8_t bleedStacks = 0;   // an open wound: damage over time, ignores armour
  float dripT = 0;                         // to the next drop (wounded)
  Hit lastHit = Hit::Pierce;               // the latest blow (the killing one picks the death's look)
  uint8_t coatKind = 0; float coatT = 0, coatMax = 1, coatDrip = 0;   // splashed by the Big Top: 1 wet, 2 slime (seconds left)
  bool sentBack = false;                   // sent back by Pip's wand (only ever once)
  float dizzyT = 0;                        // just popped out of the wand's puff: a little wobble
  // the folk of legend
  float ward = 0, wardT = 0, wardCd = 2;   // a Magus's ward on it (damage it soaks up, seconds left); the Magus's own cast clock
  float dodgeT = 0;                        // a Shinobi's sidestep (an afterimage)
  uint8_t stunt = 0, stuntN = 0;           // the Old Yogi: 0 walking, 1 on his stick (tree pose), 2 floating cross-legged
  float stuntT = 0, stuntCd = 3;
  static constexpr float TREE_T = 1.9f, LOTUS_T = 2.0f;
  float lotusT() const { return LOTUS_T * (folkVariant(kind) ? 1.3f : 1.0f); }
  /** Floating cross-legged: above slows, puddles and mortar shells. */
  bool airborne() const { return stunt == 2 && stuntT > lotusT() * 0.12f && stuntT < lotusT() * 0.88f; }
  /** Its sheet frame now: a walk (or flap) frame, or an attack while it fights a hero. */
  int frame() const;
  /** Towers may aim at it and hurt it. */
  bool targetable() const { return rise >= 1 && hp > 0 && !hidden; }
};

/** A killed enemy, collapsing into ink. */
struct Corpse { EnemyKind kind; int tier; Vector2 pos; float alt, vz; int dir, frame; float t; };

/** A foe's own name (the same every time for one id): one word of 2-8 letters, or two words of
 *  2-5 each, built from syllables so it can be said aloud ("Vesk", "Morai", "Drel Uth"). */
std::string enemyName(uint32_t id);

/** A floating "+N" ember bounty. */
struct Floater { Vector2 pos; float t; int amount; };

class Particles;

/** The balance bots' ledger per kind (the Proving Ground): damage taken by kind of blow (after
 *  armour, weakness and wards), what its gifts turned away (dodged, warded, immune), how many came
 *  and how many reached the Heartflame. */
struct KindStats { float dmg[6] = {}; float dodged = 0, warded = 0, immune = 0; int spawned = 0, leaked = 0;
                   float bySrc[6] = {};   // by source: keep, mortar, spire, big top (TowerType), hero, burns/poison/bleeds
                 };
KindStats& kindStats(EnemyKind k);
void resetKindStats();

class Enemies {
public:
  /** Deals damage (physical, reduced by armor). Returns true if it killed. `from`: where the blow
   *  came from (its fluid sprays away from it); `pierce`: armour ignored (0..1). */
  bool damage(int i, float amount, Vector2 from = { -1e9f, 0 }, float pierce = 0, Hit hit = Hit::Pierce);
  /** Opens a wound (blades, crits): `dps` per stack for `secs`, armour ignored, up to 3 stacks. */
  void bleed(int i, float dps, float secs) { if (i >= 0 && i < (int)list.size()) { Enemy& e = list[i]; if (isSpecial(e.tier)) dps *= 0.5f; e.bleedStacks = (uint8_t)std::min(3, e.bleedStacks + 1); e.bleedDps = dps * e.bleedStacks; e.bleedT = std::max(e.bleedT, secs); } }
  /** Status effects from specialised arrows. */
  void burn(int i, float dps, float secs) { if (i >= 0 && i < (int)list.size() && !isIfrit(list[i].kind)) { fireOn(list[i], dps, secs); list[i].burnT = std::max(list[i].burnT, secs); list[i].burnDps = std::max(list[i].burnDps, dps); } }
  void poison(int i, float dps, float secs, float slowBy) { if (i >= 0 && i < (int)list.size() && !isSerpent(list[i].kind)) { Enemy& e = list[i]; if (isSpecial(e.tier)) dps *= 0.5f; e.poisonT = secs; e.poisonDps = std::min(e.poisonDps + dps * 0.5f, dps * 2.5f) + (e.poisonDps <= 0 ? dps * 0.5f : 0); e.slowT = secs; e.slow = std::max(e.slow, slowBy * ccTake(enemyDef(e.kind), e.tier)); } }
  /** Read access for towers: the live enemies, an index by id, a predicted position. */
  const std::vector<Enemy>& all() const { return list; }
  int find(uint32_t id) const { for (int i = 0; i < (int)list.size(); i++) if (list[i].id == id) return i; return -1; }
  /** Ground position of enemy i in `secs` seconds (its route ahead). */
  Vector2 predict(int i, float secs) const;
  /** A point on a route `s` world px from its start (a rolling coal follows the road); false if no such route. */
  bool routePoint(int route, float s, Vector2& out) const { if (route < 0 || route >= (int)routes.size() || routes[route].pts.size() < 2) return false; out = at(routes[route], std::clamp(s, 0.0f, routes[route].len), nullptr); return true; }
  /** A hero holds enemy i in melee (call every frame it holds): it stops and faces `by`. */
  float* sink = nullptr;   // where the next blow's damage is added up (a tower's `dealt`; the bots' sweep), cleared by the blow
  int src = -1;            // the tower type about to strike (set by the towers before each blow; the bots' ledger)
  void reseed(uint64_t s) { r.reseed(s); }
  bool heroBlow = false;   // set by the hero around its own blows (the Lamp Ward helps towers only)
  void light(int i, float secs, float bonus) { if (i >= 0 && i < (int)list.size()) { list[i].litT = std::max(list[i].litT, secs); list[i].litBonus = std::max(list[i].litBonus, bonus); } }
  void mark(int i, float secs) { if (i >= 0 && i < (int)list.size()) list[i].markedT = std::max(list[i].markedT, secs); }
  /** Burning that stacks (up to 3): each stack adds `dps`. */
  void burnStack(int i, float dps, float secs) { if (i >= 0 && i < (int)list.size() && !isIfrit(list[i].kind)) { Enemy& e = list[i]; fireOn(e, dps, secs); e.burnStacks = (uint8_t)std::min(3, e.burnStacks + 1); e.burnDps = std::max(e.burnDps, dps * e.burnStacks); e.burnT = std::max(e.burnT, secs); } }
  /** Thrown back `px` along its road (it loses ground), sliding over a moment. Not flyers. */
  void knockBack(int i, float px) { if (i >= 0 && i < (int)list.size() && !enemyDef(list[i].kind).flying) list[i].knock += px * ccTake(enemyDef(list[i].kind), list[i].tier); }
  /** Made to stand and face `by` for `secs` (a taunt). */
  void taunt(int i, Vector2 by, float secs) { if (i >= 0 && i < (int)list.size() && !enemyDef(list[i].kind).flying) { list[i].heldT = std::max(list[i].heldT, secs); list[i].holdAt = by; } }
  bool kindling = false;            // Ottilie's Kindling: a burning foe that dies leaves its spot here
  std::vector<Vector2> kindled;     // (the hero consumes them)
  void expose(int i, float secs) { if (i >= 0 && i < (int)list.size()) list[i].exposedT = std::max(list[i].exposedT, secs); }
  void hold(int i, Vector2 by) { if (i >= 0 && i < (int)list.size()) { list[i].heldT = 0.2f; list[i].holdAt = by; } }
  /** Stuns enemy i (ground only) for `secs`. */
  void stun(int i, float secs);
  /** A route's length (world px); 0 if none. */
  float routeLen(int route) const { return route >= 0 && route < (int)routes.size() ? routes[route].len : 0; }
  int routeCount() const { return (int)routes.size(); }
  /** Slows enemy i by `by` (0..1) for `secs` (molten slag). */
  /** Coats enemy i in water (1) or slime (2) for secs: tinted, dripping, drying off. */
  void coat(int i, int kind, float secs) { if (i >= 0 && i < (int)list.size()) { Enemy& e = list[i]; if (kind >= e.coatKind || e.coatT <= 0) e.coatKind = (uint8_t)kind; if (secs > e.coatT) { e.coatT = secs; e.coatMax = secs; } } }
  /** Sends enemy i back along its own road by `dist` world px at once (Pip's wand). */
  void sendBack(int i, float dist);
  void slowDown(int i, float by, float secs) {
    if (i < 0 || i >= (int)list.size()) return;
    Enemy& e = list[i]; const Trait t = enemyDef(e.kind).trait;
    if (e.airborne()) return;                           // the Yogi floats above it
    if (t == Trait::Brute) by *= 0.5f;                  // the Rakshasa shrugs half of it off
    by *= ccTake(enemyDef(e.kind), e.tier);             // bosses half, the crowned a third
    if (t == Trait::Dodge) secs *= 1.5f;                // a slowed Shinobi stays slowed
    if (t == Trait::Slip) { secs *= 0.25f; if (e.slowT <= 0) slipped(e); }   // the Mongoose slips out of it
    e.slowT = std::max(e.slowT, secs); e.slow = std::max(e.slow, by);
  }
  void slipped(const Enemy& e);   // (its sound)
  // ---- the weather and the small chemistry (docs/BALANCE.md section D)
  Weather weather = Weather::Clear;   // the level's: set each frame from the map
  /** Wet: splashed by the Big Top, or on the ground in the rain. */
  bool wet(const Enemy& e) const { return (e.coatKind == 1 && e.coatT > 0) || (weather == Weather::Rain && !enemyDef(e.kind).flying && !e.airborne()); }
  /** Pace from the weather: snow slows the ground 10%, wind speeds flyers 20%. */
  float paceMul(const Enemy& e) const { return enemyDef(e.kind).flying ? (weather == Weather::Windy ? 1.2f : 1.0f) : (weather == Weather::Snow ? 0.9f : 1.0f); }
  /** A burn landing: wet steams (half as long, a moment's slow), slime and ash burn hotter, snow shorter, the crowned half. */
  void fireOn(Enemy& e, float& dps, float& secs);
  /** How far along its way to the Heartflame (0..1): "first" targeting. */
  float progress(int i) const;
  /** World height of the middle of its body (where arrows strike). */
  float bodyZ(int i) const { const Enemy& e = list[i]; return e.alt + enemyDef(e.kind).height * 0.45f; }
  /** Debug: damage every enemy within `radius` world px of p by `frac` of its max HP. */
  void smite(Vector2 p, float radius, float frac);
  /** Dev (--hittest): every kind stands in two rows round `c`, frozen in place, and is healed when
   *  low, so blows, wounds and drips can be looked at. */
  void showcase(Vector2 c);
  bool frozen = false;
  bool frozenHeal = true;   // (the death test lets them die)
  /** Dev (--deathtest): every foe killed at once by hit kind h, struck from the camera's side. */
  void killAll(Hit h) { for (int i = 0; i < (int)list.size(); i++) { list[i].revived = true; const float a = 2.2f + 0.3f * std::sin(i * 2.3f); damage(i, list[i].hp * 50 + 9999, { list[i].pos.x + std::cos(a) * 60, list[i].pos.y + std::sin(a) * 40 }, 1, h); } }
  /** Dev (--hittest): strikes the n-th showcase foe with a hit kind that cycles per foe. */
  void hitTestStep(int n);
  void smiteRandom(float frac) {   // dev (--autosmite): random blows, every hit kind in turn, from a random side
    if (list.empty()) return;
    static int k = 0;
    const int i = r.rangei(0, (int)list.size() - 1); const float a = r.range(0, 6.2831853f);
    damage(i, list[i].maxHp * frac, { list[i].pos.x + std::cos(a) * 60, list[i].pos.y + std::sin(a) * 40 }, 0, (Hit)(k++ % 6));
  }
  Particles* fx = nullptr;     // death bursts
  int embers = 0, kills = 0, earned = 0;   // earned: embers from kills this level
  float hpScale = 1;           // difficulty mode: enemy health multiplier
  float bountyMul = 1;         // the level's bounty scale for this wave (economy.h bountyScale)
  float speedScale = 1;        // the level's tuning: enemy pace multiplier
  /** Builds the routes (every entry to every exit) from the map's road network. */
  void setMap(const Map& m);
  void clear() { list.clear(); queue.clear(); corpses.clear(); floaters.clear(); deaths.clear(); clock = 0; for (float& l : lastSpawn) l = -1e9f; }   // the clock restarts: a float past ~500k s stops counting ticks (the sweep plays hundreds of levels)
  /** Queues a test wave (all four kinds, from every rift). */
  void testWave(uint64_t seed);
  void spawn(EnemyKind k, int entry, int tier = 0, int from = ARRIVE_ROAD);
  void update(float dt);
  void submit(Renderer& R, const EnemySheets& art, float t) const;
  /** Screen-space health bars (after the world is drawn). */
  void drawBars(const Camera2D& cam) const;
  int barMode = 1;   // health bars: 0 off, 1 when hurt, 2 always (settings)
  /** Ground enemies pressing the grass: (x, y, radius, strength). */
  int pushers(Vector4* out, int max) const;
  int count() const { return (int)list.size(); }
  int pending() const { return (int)queue.size(); }
  float now() const { return clock; }
  void enqueue(float t, EnemyKind k, int entry, int tier = 0, int from = 0) { queue.push_back({ t, k, entry, tier, from }); }
  int leakDamage = 0;   // Heartflame damage from enemies that reached it (drained by the game)
  /** How formed each rift's mandala is (0 closed .. 1 formed): it draws itself ahead of a spawn,
   *  stays while the wave pours out, then unravels. */
  void riftOpen(std::vector<float>& out) const;
  static constexpr float FORM_T = 1.4f, HOLD_T = 2.5f, UNFORM_T = 1.2f, RISE_T = 1.1f;
  int leaked = 0;

private:
  struct Route { std::vector<Vector2> pts; std::vector<float> acc; float len = 0; int entry = 0, exit = 0; };
  std::vector<Route> routes;
  std::vector<Vector2> rifts, hearts;
  std::vector<Enemy> list;
  std::vector<Corpse> corpses;   // (without the atlas: the old collapse-and-fade)
public:
  Deaths deaths;                 // how they die: broken into their own pixels (deaths.h)
  const EnemySheets* sheets = nullptr;   // the sprites (set with the art): a death breaks the frame it died in
private:
  std::vector<Floater> floaters;
  void kill(size_t i);
  uint32_t nextId = 1;
  struct Pending { float t; EnemyKind k; int entry; int tier; int from; };
  std::vector<Pending> queue;
  float clock = 0, roadHalf = 20;
  std::vector<Vector3> widen;   // the map's wide stretches: the columns spread to fill them
  World world = World::Light;
  std::vector<Enemy> born;         // spawned mid-update (Inklets from a split), added after it
  void split(const Enemy& parent);
  bool mandala = false;            // spawn points are mandalas: enemies rise out of the ground
  bool edge = false;               // spawn: they walk in from off screen along the road
  std::vector<Vector2> water;      // points on the water's edge (lakes, ponds, rivers): lake arrivals
  std::vector<float> lastSpawn;
  Rng r{ 77 };
  Vector2 at(const Route& ro, float s, Vector2* tangent) const;
};

} // namespace ew
