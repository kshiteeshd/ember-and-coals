#pragma once
// The towers of Ember & Coals (design: docs/TOWERS.md, "The roster"). Each has one verb no other
// tower has. Every tower unlocked by the level (`unlock`) is on the build wheel. Only built towers
// are in the game; the seven designed-but-unbuilt ones were removed 2026-12-12 (docs/archive/TOWERS_UNBUILT.md).
#include "raylib.h"

namespace ew {

enum TowerType {
  TW_KEEP, TW_MORTAR, TW_STORM, TW_BIGTOP, TW_FIREFLY, TOWER_TYPES
};

struct TowerInfo {
  const char* key;
  const char* name;
  const char* verb;        // the one thing only it does
  const char* role;        // a short line for cards
  const char* blurb;       // two lines of what it does
  int unlock;              // the level that introduces it
  int cost;                // level I
  bool built;              // playable (all of them now)
  Color tint;              // its colour on cards
};

const TowerInfo& towerInfo(int t);
/** The tower's emblem: a 12 x 12 pixel picture at `px` screen px per pixel (greyed when off). */
void drawTowerEmblem(int t, float x, float y, float px, bool enabled = true);

} // namespace ew
