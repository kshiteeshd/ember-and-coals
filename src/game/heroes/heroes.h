#pragma once
// The hero on the field: one unit you command (click it, then click the ground: it runs there and
// makes that its post). Melee heroes go out from their post to meet foes and HOLD them (a held foe
// stops walking and fights back); ranged heroes shoot from the post (flyers too) and hold one foe
// only when it reaches them. Within a leash round its post a BRAIN decides what to do (hero_brain.cpp):
// it senses how likely each foe is to get past the towers, weighs its moves and commits to one.
// Its upgrades (0..5, the Hero Hall) add stats (I, V), a companion animal (II), abilities (III, V)
// and an assistant (IV: a second, smaller Heroes with the base kit, sent on its own); in a level it
// also grows 1..10 from the damage it deals. When it falls it rises again at its post after a while.
// Design: docs/HEROES.md, docs/HERO_UPGRADES.md.
#include "game/heroes/hero_art.h"
#include "game/enemies/enemies.h"
#include "game/towers/towers.h"
#include <vector>

namespace ew {

class Map;
class Towers;

/** What the brain has chosen to do. Skills are moves too (cast at once, then it holds). */
enum class Move : uint8_t { Hold, Intercept, Return, FallBack, Skill1, Skill2, Skill3, COUNT };
const char* moveName(Move m, int hero);
const char* heroSkillName(int hero, int k);   // k 0..2 ("" if it has none)
/** Each hero's stats after `up` upgrades (0..5; hero_moves.cpp): health, damage per blow, reach (ranged). */
float heroRankHp(int hero, int up);
float heroRankDamage(int hero, int up);
float heroRankReach(int hero, int up);
/** The companion (upgrade II) and the assistant (upgrade IV) of each hero. */
const char* heroPetName(int hero);
const char* heroAideName(int hero);
constexpr float AIDE_SHARE = 0.55f;   // the assistant's health and damage, of the hero's

class Renderer;
class Particles;

class Heroes {
public:
  bool active = false;            // a hero is on the field this level
  int id = HERO_MAREN;
  Vector2 pos{}, post{};
  float yaw = 0, anim = 0;
  float hp = 1, maxHp = 1;
  int level = 1; float xp = 0;
  int rank = 0;                   // upgrades bought, 0..5 (the Hero Hall): what it knows (the assistant: 0)
  bool aide = false;              // the assistant (upgrade IV): smaller, the base kit at its own post
  int up = 0;                     // the hero's upgrades (its stats; the assistant's are a share of them)
  int wave = 0;                   // the wave being fought (the game sets it): once-a-wave moves come back
  bool brainView = false;         // dev (F9): the brain's choice, scores, leash and the danger of each foe
  float respawnT = 0;             // > 0: fallen, rising again in this many seconds
  float skillCd = 0;              // seconds until the skill is ready
  bool selected = false;
  float levelFlash = 0, castFlash = 0;
  // an upgrade ability's moment: its name rises over the hero, the screen kicks, light bursts
  // an upgrade ability's moment, each in its own way: a rumble for the earth, a jolt for an arrow
  float shake = 0, shakeHz = 60;    // the scene reads them (and clears shake) each frame
  Color flashCol{ 255, 217, 140, 255 };
  void impact(float kick, float hz);

  /** Puts hero `h` (or, `asAide`, its assistant) on the field at `post` (level start). `upgrades`
   *  < 0: as bought in the Hero Hall. */
  void begin(int h, Vector2 post, bool asAide = false, int upgrades = -1);
  void clear() { active = false; held.clear(); shots.clear(); selected = false; pet.on = false; }
  /** Runs to `to` (or the nearest ground it can stand on), round water and cliffs, and makes it the
   *  new post (drops what it holds). */
  void order(Vector2 to);
  /** Its sounds (audio/sfx/hero_<name>_<ev>[_n], pet_<kind>_<ev>[_n]): the assistant's are softer. */
  void sfx(const char* ev, int variants = 1, float vol = 0.8f) const;
  void petSfx(const char* ev, int variants = 1, float vol = 0.8f) const;
  const Map* map = nullptr;       // the level: where the hero can stand (set with begin)
  const Towers* towers = nullptr; // the towers: how well each stretch of road is covered (the brain)
  float leash() const;            // how far from its post it goes by itself (grows with rank)
  int holds() const;              // foes it holds at once (melee)
  float reach() const;            // ranged: how far it shoots
  /** Can the hero stand here: on the map, not in water, not on a cliff face (roads always). */
  bool standable(Vector2 p) const;
  void update(float dt, Enemies& E, Particles& fx);
  void submit(Renderer& R, const HeroArt& art, const TowerArt& towerArt, float t) const;
  /** Screen-space: its health bar, the selection ring, the move target (after the world). */
  void drawOverlay(const Camera2D& cam, Vector2 mouseWorld) const;
  /** True if the world point is on the hero (click to select). */
  bool hit(Vector2 w) const;
  float damage() const;           // per blow, at its level
  float skillMax() const;         // the skill's full cooldown
  bool down() const { return respawnT > 0; }
  float respawnMax() const;
  float scale() const { return aide ? 0.935f : 1.1f; }   // the hero 10% larger than first drawn; the aide 85% of the hero
  void strike(Enemies& E, Particles& fx, int i, float dmg, Hit hit);

  /** The companion (upgrade II): an animal at the hero's side with one move of its own. Lion
   *  (Maren) pounces on a foe slipping past and roars; wolf (Corvin) holds a foe for him and howls
   *  (both attack faster); parrot (Ottilie) drops coals and dives at flyers; armadillo (Gorran)
   *  curls into a wall and rolls down the road. */
  struct Pet {
    bool on = false;
    Vector2 pos{}; float yaw = 0, anim = 0, z = 0;
    float hp = 1, maxHp = 1, downT = 0;
    uint32_t holdId = 0, target = 0;
    float atkCd = 0, atkT = -1, moveCd = 6, moveT = -1;   // moveT >= 0: its special move playing
    bool moving = false, running = false, rolling = false, curled = false;
    Vector2 rollTo{}; int rolledN = 0; std::vector<uint32_t> rolled;
    float circleA = 0, dropCd = 1, dustT = 0;
    bool selected = false, posted = false, going = false;   // posted: it holds a spot you sent it to (else it keeps by its hero)
    Vector2 post{}, markAt{}; float markT = 0;
    float hurtCd = 0;
  } pet;
  bool petReady() const { return active && pet.on && pet.downT <= 0; }
  bool petHit(Vector2 w) const;
  void petOrder(Vector2 to);   // send it somewhere; onto its hero, it follows again
  float hasteT = 0;               // the wolf's howl: attacks 25% faster
private:
  // kind 0 arrow, 1 ember, 2 piercing shaft (through everything on its line); rain: falls on a spot
  // (an area); mod 1 a pinning shot, 2 a crit; fixed: lands where aimed (led), not on the target
  struct Shot { Vector2 from, to; float z0, t = 0, T = 0.4f; uint32_t target; float dmg; int kind; bool rain = false; int mod = 0; bool fixed = false; std::vector<uint32_t> pierced{}; };
  std::vector<uint32_t> held;     // foes it holds (melee)
  std::vector<Shot> shots;
  Vector2 goal{}; bool walking = false;   // an order: it runs there
  std::vector<Vector2> path;              // the way there, round water and cliffs (next point first)
  float markT = 0; Vector2 markAt{};      // the clicked spot's marker, fading
  float dustT = 0;                        // to the next puff of dust at its feet (running)
  bool runningNow = false;
  std::vector<uint8_t> walkGrid; int gw = 0, gh = 0;   // standable cells (16 world px), built on the first order
  void planPath(Vector2 to);
  float atkCd = 0, atkT = -1, castT = -1, outOfFight = 0;
  float hurtCd = 0;               // its voice when hurt, now and then
  bool struck = false;            // this swing has landed
  bool walkingNow = false;
  uint32_t target = 0;
  int rainLeft = 0; float rainT = 0; Vector2 rainAt{};
  // ---- the brain (hero_brain.cpp)
  struct Seen { uint32_t id; Vector2 at; float danger; };
  struct Brain {
    Move move = Move::Hold;
    float commitT = 0, senseT = 0;
    float score[(int)Move::COUNT] = {};
    float leak = 0, self = 0, duty = 0;   // needs, 0..1
    int engaged = 0;                      // ground foes inside the leash
    uint32_t focus = 0;                   // the foe it would cut off
    Vector2 retreat{}, lean{};
    float skillValue[3] = {};             // each skill's evaluator, 0..1 (0: not now)
    Vector2 skillSpot[3] = {}, skillDir[3] = {};
    uint32_t skillTarget[3] = {};
    std::vector<Seen> seen;               // foes it is aware of, with their danger
    std::vector<std::vector<float>> cover;   // tower damage per second along each route (40 px steps)
    std::vector<uint32_t> inside;         // foes inside the leash at the last look (to notice who slips past)
    int lastWave = -1;
  } brain;
  void sense(const Enemies& E);
  void think(float dt, Enemies& E, Particles& fx);
  float dangerOf(uint32_t id) const;
  // ---- moves (hero_moves.cpp)
  bool knows(int k) const;                // the skill is unlocked at its rank
  float cdMax(int k) const;
  void evalSkills(const Enemies& E);      // the brain's evaluator for each skill
  void cast(int k, Enemies& E, Particles& fx);
  void reflexes(Enemies& E, Particles& fx);         // Corvin's leap, Ottilie's Hearth Ring
  void effects(float dt, Enemies& E, Particles& fx);   // what lingers: ward, mark, firewall, fissure, kindling, volley
  int pickTarget(const Enemies& E, int skip = -1) const;   // ranged: what to shoot
  void loose(Enemies& E, Particles& fx, int i);     // a ranged attack at foe i
  void blow(Enemies& E, Particles& fx, int i);      // a melee attack at foe i
  bool survive(Enemies& E, Particles& fx);          // at 0 health: Last Light, Phoenix Cinder
  void flare(Enemies& E, Particles& fx);
  int combo = 0;                          // Maren: two slashes, then the shield; Gorran: every third an overhead
  float incomingDps = 0, blowAcc = 0, invulnT = 0;
  bool lastLightUsed = false;             // the once-a-wave save (Last Light, Phoenix Cinder)
  float cd2 = 0, cd3 = 0;                 // the second and third skills' cooldowns
  Vector2 wardAt{}; float wardT = 0;      // Maren's Lamp Ward: her lantern planted in the road
  int shotN = 0; uint32_t markId = 0;     // Corvin: shots loosed (every 4th pierces); the marked foe
  float leapCd = 0, leapT = -1; Vector2 leapFrom{}, leapTo{};   // Corvin's leap back
  int volleyLeft = 0; float volleyT = 0; Vector2 volleyAt{};    // Corvin's Rain of the Long Grass
  float ringCd = 0;                       // Ottilie's Hearth Ring
  Vector2 wallA{}, wallB{}; float wallT = 0, wallTick = 0;     // Ottilie's Firewall
  float chargeCd = 0; bool charging = false;                    // Gorran's Charge
  float barkT = 0, barkCd = 0;            // Gorran's Barkskin (rooted)
  Vector2 crackA{}, crackB{}; float crackT = 0;                // Gorran's Earthsplitter
  uint32_t rng = 0x9e3779b9u;
  float rnd() { rng = rng * 1664525u + 1013904223u; return (rng >> 8) * (1.0f / 16777216.0f); }
  void gainXp(float x, Particles& fx);
  float rateMul() const;          // its attack interval: upgrade V and the wolf's howl
  // ---- the companion (hero_pet.cpp)
  void petBegin();
  void petUpdate(float dt, Enemies& E, Particles& fx);
  void petSubmit(Renderer& R, const HeroArt& art, float t) const;
  float petDamage() const;
};

} // namespace ew
