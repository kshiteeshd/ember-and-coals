#pragma once
// Tower and crew art. Towers and the people in them are separate entities:
//   - a tower is a static building (16 directions, a few frames for its banner and lanterns) with
//     mount points where its crew stands (level 1: one archer, level 2: two, level 3: three);
//   - an archer is a small person (48-texel frame, 16 directions: idle, drawing, release) that
//     turns to aim on its own and is drawn standing at a mount point.
// The arrow tower comes in five base designs to choose from; levels 2-3 and the three
// specialisations (fire, poison, exploding arrows: same body as level 3, a different emblem on
// its banner) are built from the chosen one.
#include "game/art/pix3d.h"
#include "game/art/palette.h"

namespace ew {

enum class ArrowDesign : uint8_t { Watchtower, Keep, Oak, Outpost, Spire, COUNT };
constexpr int ARROW_DESIGNS = (int)ArrowDesign::COUNT;
const char* arrowDesignName(int design);

/** Where the crew stands (model space, texels): level n uses the first n. */
struct TowerMounts { Vector3 at[3]; };
TowerMounts arrowMounts(int design, int level = 1);

constexpr int TOWER_FRAMES = 4;      // banner flutter / lantern flicker
constexpr int ARCHER_FRAMES = 6;     // 0-1 idle, 2-4 draw, 5 release
constexpr int ARCHER_SIZE = 48, TOWER_SIZE = 256;
constexpr float TOWER_DETAIL = 2;     // tower texels per world texel: 256 frames, same size in the world, twice the detail
constexpr float TOWER_SCALE = 0.5f;   // the standard tower height: every tower is built, then its height halved (width kept)

/** A base (level 1) arrow tower of a design. */
/** An arrow tower of a design at a level (1-3) and specialisation (0 none, 1 fire, 2 poison,
 *  3 exploding; a specialisation implies the level-3 body). Levels and specs: Stone Keep (chosen). */
pix3::Sheet arrowTowerSheet(int design, const Palette& p, Vector3 sun, int dirs = pix3::DIRS, int level = 1, int spec = 0);
constexpr int ARROW_CHOSEN = 1;   // the Stone Keep
/** The archer: a hooded bowman of the Heartflame's watch. */
pix3::Sheet archerSheet(const Palette& p, Vector3 sun, int dirs = pix3::DIRS);
/** An arrow in flight (16 headings, 1 frame). */
pix3::Sheet arrowSheet(Vector3 sun);
constexpr int ARROW_PITCHES = 9;          // -64 deg (diving) .. +64 deg (climbing)
constexpr float ARROW_MID = 10;           // texels: the arrow's middle above its sprite foot
inline float arrowPitchOf(int f) { return (-64.0f + 128.0f * f / (ARROW_PITCHES - 1)) * 3.14159265f / 180.0f; }

// ---- the Cinder Mortar: a body (16 dirs, TOWER_FRAMES), a separate gun that turns on its deck
// (16 dirs: loaded, firing, settling; two barrels at level 3) and a tumbling coal. Five designs.
constexpr int GUN_FRAMES = 3, COAL_FRAMES = 4, MORTAR_DESIGNS = 5;
constexpr float GUN_SCALE = 1.3f;
constexpr float MORTAR_DETAIL = 2;      // texels per model unit: as clean as the keep
constexpr float MORTAR_WIDTH = 0.82f;   // the drum is narrower than its model (radius)
inline int MORTAR_CHOSEN = 0;       // the design in play (until one is chosen: the Furnace Drum)
const char* mortarDesignName(int design);
pix3::Sheet mortarSheet(const Palette& p, Vector3 sun, int level, int spec, int design = MORTAR_CHOSEN, int dirs = pix3::DIRS);
pix3::Sheet mortarGunSheet(const Palette& p, Vector3 sun, int level, int spec, int design = MORTAR_CHOSEN);
pix3::Sheet coalSheet(Vector3 sun);
/** Where the gun stands (model texels; at[0]), at the standard height. */
TowerMounts mortarMount(int level, int design = MORTAR_CHOSEN);
/** Dev tool: the five mortar designs, four views each, to dir/mortar_designs.png. */
int exportMortarDesigns(const char* dir);

/** Screen offset (texels, from a sprite's pivot) of a model-space point seen from direction d. */
Vector2 projectModel(Vector3 q, int d, int dirs = pix3::DIRS);

/** Dev tool: renders every design with an archer at its mount, several directions each, to `dir`. */
int exportTowerDesigns(const char* dir);

} // namespace ew
