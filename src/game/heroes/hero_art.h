#pragma once
// Hero sprites: each hero is a small person modelled in 3D like the archers (game/towers/tower_art)
// and rendered to a 16-direction sheet. Frames: 0-1 idle (breathing), 2-5 walk, 6-8 attack
// (wind-up, blow, recover), 9 casting its skill, 10-13 run (a long stride, arms pumping).
#include "game/art/pix3d.h"
#include "game/meta/meta.h"

namespace ew {

constexpr int HERO_FRAMES = 14, HERO_SIZE = 64;
enum HeroFrame { HF_IDLE = 0, HF_WALK = 2, HF_ATTACK = 6, HF_CAST = 9, HF_RUN = 10 };

// Companions (upgrade II): lion, wolf, parrot, armadillo. Frames: 0-1 idle, 2-5 run (the parrot
// flaps through 0-5), 6-8 attack (pounce or bite, peck, butt), 9 its move (roar, howl, dive, curled).
constexpr int PET_FRAMES = 10;
enum PetFrame { PF_IDLE = 0, PF_RUN = 2, PF_ATTACK = 6, PF_MOVE = 9 };

struct HeroArt { int first[HEROES] = {}, aide[HEROES] = {}, pet[HEROES] = {}; bool ok = false; };

/** A hero's sheet; `aide`: its assistant (upgrade IV), smaller and dressed differently. */
pix3::Sheet heroSheet(int hero, Vector3 sun, int dirs = pix3::DIRS, bool aide = false);
/** The companion's round emblem (lion, wolf, parrot, armadillo), `px` across, smooth: its HUD disc. */
Image petPortrait(int hero, int px);
pix3::Sheet petSheet(int hero, Vector3 sun, int dirs = pix3::DIRS);
HeroArt makeHeroArt(Atlas& at, Vector3 sun);
/** Dev tool (--heroes=dir): every hero, every frame, a few directions, to dir/heroes.png. */
int exportHeroSheets(const char* dir);

} // namespace ew
