#pragma once
// Towers in play. A tower stands on a build site; its crew (one archer per level) are separate
// figures standing at the tower's mount points: each turns toward its own target, draws, looses and
// reloads on its own timer. Arrows fly a real arc to where the target will be (its route ahead),
// strike its body and make it bleed its own fluid; specialised arrows burn, poison (and slow) or
// burst. Towers rise out of the ground when built, settle when upgraded and sink when sold.
#include "game/enemies/enemies.h"
#include "game/towers/tower_art.h"
#include "game/towers/roster.h"
#include <vector>

namespace ew {

class Renderer;
class Particles;
class Atlas;

struct TowerArt {
  int keep[6] = {}; int archer = 0, arrow = 0;   // keep: L1, L2, L3, fire, poison, blast
  int mortar[5] = {}, gun[5] = {}, coal = 0;     // mortar body and gun: L1, L2, L3, skipping, slag
  int spire[3] = { -1, -1, -1 };                 // Crystal Spire L1..L3 (painted strips from art/towers): SPIRE_FRAMES each
  // the Big Top (art/towers/big_top, docs/designs/CIRCUS_TOWER.md): the perch per level, the tent,
  // Pip's acts (attacks: PIP_ACT_FRAMES x 16 directions; idles: one row facing the camera), the lobs
  int perch[3] = { -1, -1, -1 }, tent = -1, card = -1;
  int pip[3] = { -1, -1, -1 };                   // balloon, slime, wand
  int pipIdle[7] = { -1, -1, -1, -1, -1, -1, -1 };   // PIP_IDLES
  int lob[2] = { -1, -1 }, puddle = -1;          // balloon, slime (4 frames each)
  int firefly[3] = { -1, -1, -1 };               // Firefly Jar L1..L3 (art/towers/firefly_jar, docs/designs/lantern_post/firefly.py): FIREFLY_FRAMES each
  bool ok = false;
};
TowerArt makeTowerArt(Atlas& at, const Palette& p, Vector3 sun);

enum class Targeting : uint8_t { First, Strong, Near, COUNT };
inline const char* targetingName(int t) { static const char* N[] = { "First", "Strong", "Near" }; return N[t % 3]; }

struct TowerStats {
  float range;        // world px (ground)
  float damage;       // per arrow
  float reload;       // seconds per archer between shots
  float arrowSpeed;   // world px / s
  float splash;       // blast radius (0 none)
  float pierce;       // armour ignored 0..1
};
TowerStats arrowStats(int level, int spec);
int buildCost();                           // a level-1 arrow tower
int upgradeCost(int toLevel);              // 2 or 3
int specCost(int spec);
const char* specName(int spec);            // "" for none
const char* specBlurb(int spec);

// The Cinder Mortar: lobs a burning shell high over the field. It bursts the moment it lands,
// hurting and scorching everything in the blast. Ground only; not close in.
struct MortarStats {
  float range, minRange;   // world px (ground)
  float damage, splash;    // the burst
  float reload;            // seconds per volley
  int shells;              // shells per volley (level 3: two)
  int cluster;             // Cluster Shell: bomblets it scatters on impact, each bursting where it lands
  bool slag;               // Slag Pit: melts into a burning, slowing pool where it lands
};
MortarStats mortarStats(int level, int spec);

// The Crystal Spire: a column of glass that zaps a bolt at a foe, which leaps on to the nearest
// foes it hasn't struck, weaker each leap. Ground or sky. Idle, it charges: the first strike after a
// lull hits hardest.
struct StormStats {
  float range, damage, reload;   // world px (ground); per strike on the first foe; seconds
  int jumps;                     // leaps after the first foe
  float jumpRange, falloff;      // how far a leap reaches; damage kept per leap
  float pierce;                  // armour ignored 0..1
  float chargeTime, chargeBonus; // seconds idle to full charge; extra damage at full charge
  bool staticSlow;               // gem: struck foes slowed
};
StormStats stormStats(int level, int spec);
constexpr int SPIRE_FRAMES = 8;

// The Big Top: a circus tent beside its plot and a tall perch on it, where Pip the monkey stands.
// He lobs water balloons (I) or slime (II, III) that splash and slow what they hit (slows never
// stack: the strongest holds); slime leaves a sticky puddle on the road. At III, every few seconds
// his wand sends one foe back along its own road (never a boss, never twice, never one fighting
// the hero). Little damage: it buys time for the other towers.
struct BigTopStats {
  float range, reload;            // world px (ground); seconds between throws
  float splash, slow, slowT;      // the splash: radius, speed lost 0..1, seconds
  float damage;                   // a token amount
  bool slime;                     // II+: slime (and puddles)
  float puddleT, puddleSlow;      // the puddle: seconds, speed lost while in it
  bool wand;                      // III: the wand
  float wandCd, backMin, backMax; // seconds between spells; share of the road walked it is sent back
};
BigTopStats bigTopStats(int level);
float perchTopZ(int level);       // world px: the platform Pip stands on
enum PipAct : uint8_t { PIP_REST, PIP_BALLOON, PIP_SLIME, PIP_WAND, PIP_IDLE0 };   // PIP_IDLE0 + k: idle stunt k
constexpr int PIP_IDLES = 7;      // juggle, handstand, banana, tipfez, sit, scratch, backflip
constexpr int PIP_ACT_FRAMES[3] = { 8, 8, 10 }, PIP_RELEASE[3] = { 4, 5, 6 };
constexpr int PIP_IDLE_FRAMES[PIP_IDLES] = { 12, 10, 12, 8, 8, 8, 10 };
float spireTipZ(int level);      // world px: the orb / star the bolts leave from
// The Firefly Jar: a mason jar of fireflies on an old stump. Its fireflies fly out one by one and
// settle on foes in reach; while one sits on a foe, everything strikes that foe harder (a Hunter's
// Mark and a firefly don't stack) and it cannot sidestep. No damage of its own: it makes the others count.
struct FireflyStats {
  float range;      // world px (ground)
  int flies;        // out at once
  float markT;      // seconds a firefly stays on its foe
  float bonus;      // extra damage the lit foe takes (0.2: +20%)
  float speed;      // world px / s
  float rest;       // seconds back in the jar before it flies again
};
FireflyStats fireflyStats(int level);
constexpr int FIREFLY_FRAMES = 6;
constexpr float FIREFLY_UNIT = 2.0833f;   // world px per design unit of firefly.py (T texels a unit, 1 world px a texel)
// Per tower type (TowerType): costs, specialisations, reach.
int towerBuildCost(int type);
int towerUpgradeCost(int type, int toLevel);
int towerSpecCost(int type, int spec);
int towerSpecCount(int type);
const char* towerSpecName(int type, int spec);
const char* towerSpecBlurb(int type, int spec);

// An archer on the tower top: it has a place on the deck (model texels from the tower's centre),
// strolls between spots when idle, and walks to the parapet facing its target before it shoots.
struct Archer {
  float yaw = 0, cd = 0, drawT = -1, loosedT = 1, idleT = 0; uint32_t target = 0;
  Vector2 at{}, goal{};           // deck position and where it is walking to
  float wanderT = 0, walk = 0;    // time to the next stroll; walk cycle phase
  bool moving = false;
};
constexpr float DECK_EDGE = 11.5f, DECK_IDLE = 7.0f, ARCHER_WALK = 9.0f;   // texels; texels / s
struct Tower {
  int type = TW_KEEP;            // TowerType
  int site = -1;
  Vector2 pos{};
  int dir = 0;                   // facing (16 directions): toward the road
  int level = 1, spec = 0;
  float build = 0;               // 0..1 rising out of the ground
  float bump = 0;                // upgrade settle
  float sinking = -1;            // >= 0: being sold (0..1 sinking)
  Archer crew[3];
  int invested = 0, kills = 0;
  float dealt = 0;               // damage its own blows dealt (not burning or venom over time)
  bool fired = false;            // has loosed an arrow: selling no longer refunds in full
  Targeting targeting = Targeting::First;
  // the mortar's gun: it turns slowly (heavy), fires a volley, kicks back
  float gunYaw = 0, gunCd = 1.2f, recoil = 0;
  float idle = 0;                // the Crystal Spire: seconds without a target (its charge)
  // the Big Top: its tent's spot, and Pip
  Vector2 tentPos{};
  float pipYaw = 0, pipT = 0, restT = 2, wandCd = 4;
  uint8_t pipAct = PIP_REST, lastIdle = 255;
  bool released = false;
  uint32_t pipTarget = 0;
};
float towerRange(const Tower& t);
struct Arrow {
  Vector2 from, to; float z0, z1, arc, t = 0, T = 1;
  uint32_t target; float damage, splash, pierce; int spec; int tower;
};

// A coal from the mortar: flying, then (Skipping Coals) hopping, then rolling back up the road.
struct Coal {
  Vector2 from{}, to{}; float z0 = 0, arc = 0, t = 0, T = 1;
  float damage = 0, splash = 0; int tower = -1, spec = 0;
  int route = -1; float s = 0;        // the road it rolls along, and where on it
  int phase = 0;                      // 0 flying, 1 hopping, 2 rolling, 3 done
  float rollLeft = 0, sinceFire = 0, hopT = 0, spin = 0;
  int hops = 0; bool slag = false;
  int cluster = 0; float fxScale = 1;  // bomblets to scatter on impact; the burst's size (bomblets: smaller)
  Vector2 pos{}, hopFrom{}, hopTo{};
  std::vector<uint32_t> hit;           // foes it has rolled over (each once)
};
// A bolt from a Crystal Spire: points in the world (ground x, y and height z), fading fast.
struct Bolt { std::vector<Vector3> pts; float life = 0, max = 0.24f; uint32_t seed = 0; bool charged = false; };

// A balloon or slime ball from Pip: a high, wobbling lob to where its target will be.
struct Lob { Vector2 from{}, to{}; float z0 = 0, arc = 0, t = 0, T = 1; bool slime = false; int tower = -1; BigTopStats S{}; };
// A firefly from a Firefly Jar: resting in the jar, flying to a foe, sitting on it, flying home.
struct Firefly { Vector3 p{}, v{}; uint32_t target = 0; int site = -1, state = 0; float t = 0, seed = 0; };
// Slime on the road: whatever walks through it is slowed.
struct Puddle { Vector2 pos{}; float life = 0, max = 1, slow = 0; };

// Fire on the ground: a rolling coal's trail (short, small) or a slag pool (long, wide, slows).
struct FirePatch { Vector2 pos; float life, max, dps, radius; bool slag, lit; float emit = 0; };

class Towers {
public:
  std::vector<Tower> list;
  std::vector<Arrow> arrows;
  std::vector<Coal> coals;
  std::vector<FirePatch> fires;
  std::vector<Bolt> bolts;
  std::vector<Lob> lobs;
  std::vector<Puddle> puddles;
  std::vector<Firefly> flies;
  const std::vector<Vector2>* tents = nullptr;   // the map's tent spots per site (Map::clearPlots)
  void clear() { list.clear(); arrows.clear(); coals.clear(); fires.clear(); bolts.clear(); lobs.clear(); puddles.clear(); flies.clear(); }
  int onSite(int site) const { for (int i = 0; i < (int)list.size(); i++) if (list[i].site == site && list[i].sinking < 0) return i; return -1; }
  void build(int site, Vector2 pos, int dir, int paid, Particles& fx, int type = TW_KEEP);
  void upgrade(int i, int paid, Particles& fx);
  void specialise(int i, int spec, int paid, Particles& fx);
  int sell(int i, Particles& fx);   // refund (all of it until it has fired, then econ().refund)
  int refundOf(int i) const;
  void update(float dt, Enemies& e, Particles& fx);
  void submit(Renderer& R, const TowerArt& art, float t, float lightK = 1) const;
  /** World position of archer a's hand on tower i (ground point and height). */
  void handOf(const Tower& t, int a, Vector2& ground, float& z) const;
private:
  void updateMortar(int ti, float dt, Enemies& E, Particles& fx);
  void updateStorm(int ti, float dt, Enemies& E, Particles& fx);
  void updateBigTop(int ti, float dt, Enemies& E, Particles& fx);
  void updateLobs(float dt, Enemies& E, Particles& fx);
  void updateFireflies(float dt, Enemies& E);
  void updateCoals(float dt, Enemies& E, Particles& fx);
  void burst(Vector2 at, float damage, float radius, int tower, Enemies& E, Particles& fx, float scale = 1);
  /** Where the mortar's gun is (ground point under it, its height) and its muzzle. */
  void gunOf(const Tower& t, Vector2& ground, float& z) const;
  void muzzleOf(const Tower& t, int barrel, Vector2& ground, float& z) const;
};

} // namespace ew
