#pragma once
// Baked death animations, two per foe and facing (16 facings, DEATH_FRAMES frames each), cut from
// the foe's standing frame in the atlas:
//   Fall: the body buckles at the knees, then topples over sideways onto the ground.
//   Cut:  sliced through on a slant; the top slides off the cut, turns over and drops; the stump slumps.
// The normals turn with the texels, so the frames are lit like the living foe.
namespace ew {

class Atlas;

constexpr int DEATH_FRAMES = 8;
enum DeathSheet { DS_FALL, DS_CUT, DEATH_SHEETS };

/** Bakes one death sheet from a foe's sheet (`first` sprite, `framesPerDir` frames per facing; frame 0
 *  of each facing is used). Returns the first sprite: facing d, frame f is first + d * DEATH_FRAMES + f. */
int bakeDeathSheet(Atlas& at, int first, int framesPerDir, DeathSheet style);

} // namespace ew
