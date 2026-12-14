#pragma once
// The campaign map: a wide, procedurally painted pixel-art land you scroll across. Five realms in
// story order (Hearthmeadow plains, the Goldensweep grasslands, Elderhollow forest, Stillmere Downs,
// Sunfall Heights), then, as dusk falls, their five dark mirrors (Act II): 50 levels in all. The layout is data you can edit in the game (Edit map):
//   - the road: control points through which a Catmull-Rom curve runs; a point marked as a stone is
//     a level (numbered in order along the road);
//   - realm anchors: realms are a Voronoi of anchors in warped space, so borders are organic and
//     realms reach into each other; move, add or delete anchors to reshape them;
//   - features: trees, pines, bushes, rocks, ponds.
// Flowers and grass tufts are sprinkled by the painter. The layout is saved to worldmap.txt; with
// no file it is generated from the seed. A level is grown from its realm's biome.
#include "raylib.h"
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace ew {

struct Region {
  const char* name;
  const char* blurb;
  float x0, x1;          // nominal span (generation, mist)
  bool fogged;           // not reached yet: painted under mist
  int biome;             // the vegetation rules its levels are grown from (game/world/biome.h)
  bool dark = false;     // a realm of the dark world (Act II)
  Vector2 label{};       // where its name is written (art pixels)
};

struct LevelNode {
  int number;            // 1-based
  int region;
  Vector2 pos;           // art pixels on the map
  bool open;             // playable
};

class Overworld {
public:
  static constexpr int MAP_W = 3000, MAP_H = 300;   // art pixels (one art pixel = `scale` screen px)
  /** The map's top and bottom on screen (it is letterboxed when the window is taller than it). */
  float mapTop() const { return offY; }
  float mapBottom() const { return offY + MAP_H * scale; }
  enum FeatureKind { F_TREE, F_PINE, F_BUSH, F_ROCK, F_POND, F_KINDS };
  struct PathPoint { Vector2 p; bool stone; };
  struct Anchor { Vector2 p; int region; };
  struct Feature { int kind; Vector2 p; float r; };

  /** Loads worldmap.txt, or generates the layout from the seed; then paints. */
  void build(uint64_t seed);
  /** Input and scrolling; returns the level number clicked (0 = none). */
  int frame(float dt, bool input = true);
  /** chrome = false: just the painted land (a backdrop for the title screen). */
  void render(bool chrome = true);
  /** Bottom scroll strip: region bands, the view window; click or drag to travel. */
  void drawStrip(float cx, float y, float w);
  void unload();
  const std::vector<Region>& regions() const { return regs; }
  /** How far into the dark world map column x is: 0 in the light realms, 1 in the dark ones, a
   *  slow dusk across Sunfall Heights between. */
  static float darknessAt(float x);
  /** The darkness under the middle of the view (the UI follows it). */
  float viewDarkness() const;
  const std::vector<LevelNode>& levels() const { return nodes; }
  float scrollX = 0;     // art pixels
  /** Levels up to n are open (campaign progress). */
  void setUnlocked(int n) { unlocked = n; for (auto& nd : nodes) nd.open = nd.number <= n; }
  int unlocked = 1;
  /** Flames won per level (0..3), lit under its stone on the map. */
  void setFlawless(const int* stars, int n) { flawless.assign(n, 0); for (int i = 0; i < n; i++) flawless[i] = (uint8_t)std::clamp(stars[i], 0, 3); }
  std::vector<uint8_t> flawless;
  bool built = false;

  // ---- editor
  bool editing = false;
  enum Tool { T_MOVE, T_ROAD, T_STONE, T_REGION, T_PLACE, T_TOOLS };
  void drawEditor();     // the tool panel + hover help (call from render while editing)
  bool save(const std::string& path) const;
  bool load(const std::string& path);
  std::string file = "worldmap.txt";

private:
  // layout (editable, saved)
  uint64_t seed = 1;
  std::vector<PathPoint> path;
  std::vector<Anchor> anchors;
  std::vector<Feature> feats;
  // derived by paint()
  std::vector<Region> regs;
  std::vector<LevelNode> nodes;
  std::vector<Vector2> road;   // art-pixel polyline
  std::vector<uint8_t> regMap;
  float fogMinX = 1250;
  void initRegions();
  void generate(uint64_t seed);
  void paint();
  std::vector<Vector2> curve() const;
  void computeRegions();

  Texture2D tex{};
  float vel = 0, t = 0, scale = 3;
  bool dragging = false; float dragFrom = 0, dragScroll = 0, dragMoved = 0;
  float dragFromY = 0, dragScrollY = 0;
  int zoomStep = 0;      // 0: fully out (the map fills the screen's height); the wheel zooms in up to ZOOM_STEPS, like a level's camera
  float scrollY = 0;     // art pixels (zoomed in: the map is taller than the screen)
  static constexpr int ZOOM_STEPS = 2;
  int hover = -1;
  bool stripDrag = false;
  Vector2 toScreen(Vector2 a) const { return { (a.x - scrollX) * scale, a.y * scale + offY }; }
  float offY = 0;

  // editor state
  struct Hit { int type = 0, index = -1; };   // type: 0 none, 1 road point, 2 anchor, 3 feature
  Tool tool = T_MOVE;
  int placeKind = F_TREE, regionPick = 0;
  Hit hot, held;
  Vector2 heldOff{};
  bool dirty = false, panelHot = false;
  std::string note; float noteT = 0;
  struct Snapshot { std::vector<PathPoint> path; std::vector<Anchor> anchors; std::vector<Feature> feats; };
  std::vector<Snapshot> undo;
  void pushUndo() { undo.push_back({ path, anchors, feats }); if (undo.size() > 60) undo.erase(undo.begin()); }
  Vector2 mouseArt() const;
  Hit hitTest(Vector2 a) const;
  void editFrame();
  void editOverlay();
};

} // namespace ew
