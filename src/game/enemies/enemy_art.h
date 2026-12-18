#pragma once
#include <string>
#include <algorithm>
// Enemy art: every enemy is an articulated procedural 3D model (body, head, legs, wings...) posed
// per animation frame and rendered by pix3d in 16 directions, so an enemy turning along the road
// rotates like a 3D figure. Frame size by class: 48 (small), 64 (medium), 128 (large) texels.
#include "game/art/pix3d.h"
#include "game/art/palette.h"
#include "game/art/styles.h"

namespace ew {

// The ten categories (docs/BALANCE.md "The ten categories"): light world Gloamlings (Gloamling,
// Skitterling), Husks, Bramblehorns (Thornboar, Old Bramblehorn), Bogspawn (Bog Hopper), Duskmoths;
// dark world Inkborn (Ink Slime, Inklet), Bonewalkers, Shades, Hollow Hounds, Voidrays.
// Then the wild folk and beasts of the light world: Elves, Goblins, Wolves, Mongooses, Bats.
enum class EnemyKind : uint8_t { Gloamling, Husk, Duskmoth, ElderBramble, Skitterling, Thornboar,
                                 BogHopper, InkSlime, Inklet, Bonewalker, Shade, HollowHound, Voidray,
                                 Elf, Goblin, Wolf, Mongoose, Bat,
                                 // the folk of legend (docs/designs/FOLK_ENEMIES.md): painted sheets from art/enemies/folk,
                                 // each with a stronger variant in other colours
                                 Ifrit, AzureIfrit, Magus, UmbralMagus, Shinobi, CrimsonShinobi,
                                 Rakshasa, WhiteRakshasa, Nehebkau, BloodNehebkau, Yogi, EmberYogi, COUNT };
/** Behaviour beyond walking:
 *  Weave  darts across the road (hard to lead)        Charge  struck, it runs at 2.6x for a moment
 *  Hop    moves in leaps; in the air it is above ground fire and slows
 *  Split  dies into two Inklets                        Revive  falls apart once, rises at half health
 *  Phase  fades out of the world now and then (cannot be hit)
 *  Pack   runs faster with two or more of its kind near */
enum class Trait : uint8_t { None, Weave, Charge, Hop, Split, Revive, Phase, Pack,
 /*  Ward      every few seconds shields the foes around it (not itself); immune to Pip's wand
  *  Dodge     weaves, and sidesteps a share of arrows and bolts (not bursts or splashes)
  *  Brute     slows hold it half as hard; hurt badly, it rages on faster
  *  Levitate  stops to stand on its stick (struck for half), or floats along cross-legged (no slows,
  *            no puddles, no mortar) */
                            Ward, Dodge, Brute, Levitate,
 /*  Slip      slows hold it a quarter as long (the Mongoose) */
                            Slip };
/** The folk of legend: painted, not modelled (no tier recolour: their colours are their own). */
inline bool folkKind(EnemyKind k) { return k >= EnemyKind::Ifrit && k < EnemyKind::COUNT; }
inline bool folkVariant(EnemyKind k) { return folkKind(k) && ((int)k - (int)EnemyKind::Ifrit) % 2 == 1; }
inline bool isIfrit(EnemyKind k) { return k == EnemyKind::Ifrit || k == EnemyKind::AzureIfrit; }
inline bool isMagus(EnemyKind k) { return k == EnemyKind::Magus || k == EnemyKind::UmbralMagus; }
inline bool isYogi(EnemyKind k) { return k == EnemyKind::Yogi || k == EnemyKind::EmberYogi; }
inline bool isSerpent(EnemyKind k) { return k == EnemyKind::Nehebkau || k == EnemyKind::BloodNehebkau; }
enum class Hit : uint8_t;
/** How hard each kind of blow lands on a kind (1 = as dealt; 0 = immune): the folk's weaknesses. */
float hitMul(EnemyKind k, Hit h);
/** Extra sheet frames after the attacks (the Old Yogi's stunts: the tree pose, then the lotus). */
constexpr int YOGI_TREE = 10, YOGI_LOTUS = 8;
inline int enemyExtraFrames(EnemyKind k) { return isYogi(k) ? YOGI_TREE + YOGI_LOTUS : 0; }
/** Which world a kind belongs to (its category's home): spawning keeps to it. */
bool darkKind(EnemyKind k);
/** The category a kind belongs to (0..14) and its name. */
int enemyCategory(EnemyKind k);
const char* categoryName(int c);
constexpr int ENEMY_KINDS = (int)EnemyKind::COUNT;

struct EnemyDef {
  const char* name;
  int size;            // frame texels: 48 / 64 / 128
  int frames;          // walk / flap cycle frames per direction
  float speed;         // world px per second
  float hp;
  bool flying;
  float alt;           // cruise height (world px) for flyers
  float radius;        // ground footprint (world px): grass parting, spacing
  float stride;        // world px travelled per walk cycle
  float armor;         // the table holds a rating 0..500 (docs/BALANCE.md); at load it becomes the share blocked, r / (r + 300)
  float height;        // world px from the foot to the top of the head (health bar, floaters)
  Trait trait = Trait::None;
  float rating = 0;    // the armour rating as written (0..500)
};
const EnemyDef& enemyDef(EnemyKind k);
/** Armour on the one scale: a rating 0..500 blocks r / (r + 300) of each blow (100: 25%, 300: 50%, 500: 62%). */
inline float armorShare(float rating) { return rating > 0 ? rating / (rating + 300) : 0; }
/** Damage per second a foe deals to a hero or companion holding it (on the same 1-500 scale as health). */
float enemyAttack(EnemyKind k, int tier);

/** Fighting a hero, ground kinds play one of two attacks (animals bite, the rest strike with their
 *  hands): each ATK_FRAMES frames after the walk cycle in every direction of the sheet. Attack a
 *  (1 or 2), frame f: sprite first + dir * enemyFrames(k) + frames + (a - 1) * ATK_FRAMES + f. */
constexpr int ATK_FRAMES = 4;
constexpr float ATK_DUR[ATK_FRAMES] = { 0.17f, 0.08f, 0.12f, 0.13f };   // wind-up held, a snap, follow through, recover
constexpr float ATK_TIME = ATK_DUR[0] + ATK_DUR[1] + ATK_DUR[2] + ATK_DUR[3];
inline bool enemyAttacks(EnemyKind k) { return !enemyDef(k).flying; }
/** Frames per direction in the kind's sheet (walk cycle, then the attacks). */
inline int enemyFrames(EnemyKind k) { return enemyDef(k).frames + (enemyAttacks(k) ? 2 * ATK_FRAMES : 0) + enemyExtraFrames(k); }

/** Two variants (docs/BALANCE.md): 0 the base, in the model's own colours; 1 the enhanced form,
 *  x2.25 health, x1.1 pace, +0.1 armour, its own colours, 10% bigger, a gold-rimmed health bar.
 *  (The field is still called `tier` in the code.) The folk's enhanced forms are their own painted
 *  kinds (Azure Ifrit...), so for them the variant multipliers don't apply: see enhancedKind(). */
constexpr int ENEMY_TIERS = 3;
/** SPECIAL: the special grade ("Crowned"): the enhanced form crowned by the Gloam, 500 health, +250
 *  armour, shrugs off two thirds of any slow or stun and half of any burn: stronger than any boss. */
constexpr int BASE = 0, ENHANCED = 1, SPECIAL = 2;
inline bool isSpecial(int tier) { return tier >= SPECIAL; }
/** Enhanced: a variant-1 foe, or a folk variant kind. */
inline bool isEnhanced(EnemyKind k, int tier) { return tier >= ENHANCED || folkVariant(k); }
/** The family's enhanced name ("Ironbark" for the Husk). */
const char* enhancedName(EnemyKind k);
/** Spacing inside a group by the family's class (world px, centre to centre): docs/CAMPAIGN.md section 2. */
float spacingPx(EnemyKind k);
/** How an enemy arrives: at the level's spawn (a mandala, a rift, or walking in from off screen), out of
 *  the water nearest the road, or parachuting down from the sky onto the road. */
enum Arrive { ARRIVE_ROAD = 0, ARRIVE_LAKE = 1, ARRIVE_SKY = 2 };
struct TierDef { const char* name; float hp, speed, armor; Color ui; };   // hp: a multiplier; armor: rating added
/** The variant's multipliers (never used with tier 1 on the folk: the wave file maps a folk
 *  "enhanced" group to its variant kind at tier 0). */
const TierDef& tierDef(int tier);
/** "base" or "enhanced" -> 0 or 1; -1 if neither. */
int tierFromName(const std::string& s);
inline float tierArmor(const EnemyDef& d, int tier) { return armorShare(d.rating + tierDef(tier).armor); }
/** A foe's health on the scale: base as written; enhanced x2 capped at 400 (450 for a boss); special 500. */
inline float tierHp(const EnemyDef& d, int tier) { return tier >= SPECIAL ? std::max(500.0f, d.hp * 3.0f) : tier == ENHANCED ? d.hp * tierDef(tier).hp : d.hp; }   // enhanced x2.5; crowned above it
/** How much of a slow or stun lands: bosses shrug half, the special grade two thirds. */
inline float ccTake(const EnemyDef& d, int tier) { return tier >= SPECIAL ? 0.34f : d.size >= 128 ? 0.5f : 1.0f; }
/** Renders the 16-direction animation sheet of one enemy kind for a world in a tier's colours
 *  (tier -1: the model's own colours, used only by the dev tools). */
pix3::Sheet enemySheet(EnemyKind k, World w, const Palette& p, Vector3 sun, int tier = 0);
struct Fluid;
/** What a kind bleeds (see game/fx/fluids.h). */
Fluid fluidOf(EnemyKind k);

} // namespace ew
