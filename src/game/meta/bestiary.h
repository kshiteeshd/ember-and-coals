#pragma once
// The bestiary (Enemy Encyclopedia on the world map): a page for every foe, in the order the
// campaign brings them, with what it is good at and how to beat it. A page opens once the foe has
// been met in a level (Meta::seen); until then it keeps its place, blank.
#include "game/enemies/enemy_art.h"

namespace ew {

struct Lore {
  EnemyKind kind;
  const char* kindLine;    // "Ground, in packs"
  const char* strength;
  const char* weakness;
};
constexpr int LORE_PAGES = ENEMY_KINDS;
/** Page i of the bestiary (0..LORE_PAGES-1), in the order they are met. */
const Lore& lore(int i);

} // namespace ew
