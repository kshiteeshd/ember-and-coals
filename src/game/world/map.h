#pragma once
// A level, free-form (no grid): the road is a smooth spline, ponds are ellipses, props are placed
// anywhere, grass styles live in a painted zone map. Generated procedurally or drawn in the level
// editor, and saved/loaded as a small text file.
#include "game/art/styles.h"
#include "game/world/grid.h"
#include "game/world/biome.h"
#include <cmath>
#include "engine/core/rng.h"
#include "engine/core/noise.h"
#include <cstdint>
#include <string>
#include <vector>

namespace ew {

/** One placed world object: element + actual style id (0..9) + painted variant. */
struct Prop {
  Element el = Element::Tree;
  uint8_t style = 0, variant = 0;
  Vector2 pos{};
  float scale = 1;
  bool flip = false;
  float phase = 0;         // wind phase
  int8_t dir = -1;         // facing 0..15 (-1: from its position)
  float radius() const;    // footprint on the ground (world px), blocks building
};

bool fronted(Element e, int style, World w);

/** Placeable particle emitter (editor). */
enum class EmitterKind : uint8_t { Fireflies, Mist, Embers, Leaves, Spores, Sparkles, COUNT };
inline const char* emitterName(int k) { static const char* N[] = { "Fireflies", "Mist", "Embers", "Falling leaves", "Ink spores", "Sparkles" }; return N[k % 6]; }
struct Emitter { Vector2 pos{}; uint8_t kind = 0; };

/** An extra path: an entry branch runs from its own rift (extraRifts[portal]) into the trunk; an
 *  exit branch leaves the trunk for its own Heartflame (extraHearts[portal]). */
struct Branch { std::vector<Vector2> ctrl, line; bool entry = true; int portal = 0; };

/** Facing (0..15) whose front looks along a screen-space vector (front = toward the camera at 0). */
inline int dirToward(Vector2 v) {
  float vx = v.x, vn = -v.y * (64.0f / 44.0f);
  float yaw = std::atan2(vx, -vn);
  int d = (int)std::lround(yaw / (6.2831853f / 16)) % 16;
  return d < 0 ? d + 16 : d;
}

struct PondShape { Vector2 c{}; float rx = 70, ry = 40; uint8_t style = 0; };

/** A river across the land: a smooth ribbon from one edge of the land to another (or into the sea),
 *  running in its own valley. Every road that meets it crosses on a bridge. */
struct River { std::vector<Vector2> ctrl, line; float half = 24; };
/** A lake: a large organic body of water (a wandering shore round c, average radius r in ground
 *  px; `shape` seeds the outline). Rivers may run through it. */
struct Lake { Vector2 c{}; float r = 150; uint32_t shape = 1; uint8_t style = 0; };
/** A bridge carrying a road over a river (derived from where they cross). */
struct Bridge { Vector2 pos{}, dir{ 1, 0 }; float len = 90, half = 26; bool stone = false; };
/** The sea along one edge of the land: side 0 none, 1 north (the far edge), 2 south. The shore
 *  wanders round world y `shore`. */
struct Coast { int side = 0; float shore = 0; };

/** Level weather (particles + lighting mood). */
enum class Weather : uint8_t { Clear, Rain, Snow, Ash, Windy, COUNT };
inline const char* weatherName(Weather w) { static const char* N[] = { "Clear", "Rain", "Snow", "Ash", "Windy" }; return N[(int)w % 5]; }

struct GenStats { int attempts = 0; float roadLen = 0; double ms = 0; int failLen = 0, failEdge = 0, failSelf = 0, failOther = 0; };

/** The path materials (entrance -> Heartflame) a biome wears; one of its several sets, by seed. */
std::vector<uint8_t> biomeRoad(Biome b, World w, uint64_t seed);

class Map {
public:
  Noise tnoise{ 1 };                        // terrain edge jitter (seeded by deriveTerrain)
  static constexpr float WORLD_SIZE = 2000;
  static constexpr float DESIGN_W = 1600, DESIGN_H = 900;
  float W = WORLD_SIZE, H = WORLD_SIZE;
  static constexpr float ZONE = 8;          // grass zone cell size (world px)
  World world = World::Light;
  uint64_t seed = 0;

  std::vector<Vector2> roadCtrl;            // control points, rift -> heart (editable)
  std::vector<Vector2> roadLine;            // smoothed polyline (derived)
  std::vector<Vector2> roadLead, roadTail;  // the road running on beyond its ends (behind the spawn, past the Heartflame) off the map: painted, kept clear; nothing walks it
  std::vector<Vector3> widen;               // wide stretches of road (widenAt): designed levels only
  std::vector<std::vector<Vector2>> roadRuns;  // the same run-on for the side entries and exits (branches)
  std::vector<float> roadRunU;              // each run-on's road-material position: 0 entry, 1 exit
  bool designed = false;                    // a hand-designed level: its play area is the centred DESIGN_W x DESIGN_H frame
  float roadHalf = 36;                      // road half-width (world px): wide enough for enemy columns
  Vector2 rift{}, heart{};                  // the main entry and exit (trunk ends)
  std::vector<Vector2> extraRifts, extraHearts;
  std::vector<Branch> branches;
  std::vector<PondShape> ponds;
  // ---- Terrain (docs/TERRAIN.md): raised ground in tiers with cliff faces, rivers, the sea.
  std::vector<River> rivers;
  std::vector<Lake> lakes;
  Coast coast;
  std::vector<int8_t> sculpt;               // hand-raised (+) / lowered (-) ground per field cell (editor); empty = none
  float hills = 0;                          // 0 flat .. 1 high country (share of land raised, and a second tier)
  int leadEl = -1, leadStyle = 0; float leadShare = 0.65f;   // designed levels: the leading tree (Layout::lead)
  int riverMode = -1;                       // designed levels: -1 the biome's chance, 0 none, 1 the designed river (riverCtrl)
  std::vector<Vector2> riverCtrl;           // a designed river's course
  Vector4 rim{};                            // a crater rim: centre x, y and radii (ground px; z 0: none), raised as a ring
  std::vector<Bridge> bridges;              // derived: where roads cross rivers
  static constexpr float CLIFF = 40;        // how tall a tier's cliff face shows (world px)
  static constexpr float FCELL = 12;        // terrain field cell (world px)
  int fgw = 0, fgh = 0; Vector2 forg{};     // derived terrain field (covers the land round the play area too)
  std::vector<float> field;
  float tierT[2] = { 9, 9 };                // field thresholds of tier 1 and 2
  std::vector<Prop> props;
  std::vector<Vector2> sites;               // build sites: fixed stone plots beside the road where towers go
  std::vector<Vector2> tents;               // per site: where a Big Top's tent would stand beside it ({-1,-1}: no room)
  static constexpr float PLOT_CLEAR = 46;   // nothing stands within this of a plot (world px, ground)
  static constexpr float TENT_CLEAR = 30;   // nor within this of its tent spot
  static constexpr float TENT_OFF = 50;     // the tent stands this far from its plot
  /** Levels are built path first, then plots, then everything else: finds each plot's tent spot
   *  (off the road, the water, the flames and other plots) and clears every prop from round the plot
   *  and the tent spot. Returns the props removed. */
  int clearPlots();
  int zw = 0, zh = 0;
  std::vector<uint8_t> zones;               // grass style id per cell
  uint8_t heartStyle = 0, riftStyle = 0, lanternStyle = 0, edgeStyle = 0;   // actual style ids
  std::vector<uint8_t> roadStyles;          // road materials along its length, rift -> heart
  std::vector<uint8_t> cloudStyles;
  Weather weather = Weather::Clear;
  Biome biome = Biome::Meadow;             // vegetation rules the level is grown from (biomes.cfg)
  std::vector<Emitter> emitters;
  GenStats stats;

  /** A designed level's layout: the road (control points rift -> Heartflame), extra entry lanes
   *  (control points from their rift to where they join the road), the build plots, the ponds
   *  and the landmark props. Everything else (vegetation, zones, styles) grows from the seed. */
  struct Layout {
    std::vector<Vector2> road;
    std::vector<std::vector<Vector2>> entries;
    std::vector<std::vector<Vector2>> exits;   // forks: from a point on the road to another Heartflame (its last point)
    std::vector<Vector2> plots;
    std::vector<PondShape> ponds;  // style 255: the realm's pick (a big one beside the road is a lake spawn: waves' `from lake`)
    std::vector<Vector3> widen;    // wide stretches of road: x, y on the road, z extra half-width (widenAt)
    float roadHalf = 36;           // the road's usual half-width (the dark world's roads run thicker)
    std::vector<Prop> props;       // landmarks: vegetation keeps clear of them
    int spawn = 1;                 // 1 rune mandala on the road, 3 off screen, 4 a rift in the land (the dark world)
    bool lush = false;             // grassland: green instead of golden
    float wood = -1;               // share of land under trees (-1: the biome's)
    float clutter = 1;             // lone trees, grove fringes, rocks and features (x the biome's counts)
    int river = -1;                // -1 the biome's chance of a river, 0 none; or the course below (river = 1)
    std::vector<Vector2> riverLine;
    Vector3 lead{ -1, 0, 0.65f };   // the level's leading tree: x 0 broadleaf / 1 conifer, y its style, z its share of the land (in patches, VEGETATION.md)
    Vector2 coast{};               // a sea with its beach: x 1 north / 2 south, y the shore (design px); 0: none (the seed may still pick one)
    Vector4 rim{};                 // a crater: centre, radii (x, y, rx, ry) of a raised ring of ground
    bool bare = false;             // stage 1 of a new level (docs/LEVEL_PIPELINE.md): the road alone on the
                                   // biome's ground: no sea, river or hills, no vegetation, no props
  };
  /** Builds a designed level: the layout exactly, the countryside round it from the seed. */
  void buildDesigned(uint64_t seed, const Layout& L, const Selection& sel);

  /** Procedural level from a seed, zoning the selection's picks (no grid anywhere). */
  void generate(uint64_t seed, const Selection& sel);
  /** Empty level (grass, a straight road) for the editor's "New". */
  void blank(World w, const Selection& sel);

  void smoothRoad();                         // roadCtrl -> roadLine (Catmull-Rom), branches too
  void keepSitesOffRoad();                   // step build plots back off the road's verge
  float roadDist(Vector2 p) const;           // ground-space distance to any road centreline
  /** Nearest point on any road; `dir` (optional) gets that segment's screen direction. */
  Vector2 nearestRoad(Vector2 p, Vector2* dir = nullptr) const;
  std::vector<Vector2> rifts() const { std::vector<Vector2> v = { rift }; v.insert(v.end(), extraRifts.begin(), extraRifts.end()); return v; }
  std::vector<Vector2> hearts() const { std::vector<Vector2> v = { heart }; v.insert(v.end(), extraHearts.begin(), extraHearts.end()); return v; }
  float heartDist(Vector2 p) const { float b = 1e9f; for (auto& h : hearts()) b = std::min(b, groundDist2(p, h)); return b; }
  float riftDist(Vector2 p) const { float b = 1e9f; for (auto& h : rifts()) b = std::min(b, groundDist2(p, h)); return b; }
  /** Spawn look for this level: a rune mandala on the road, or (from the seed) the dark world's rift. */
  bool spawnIsMandala() const { return spawnKind ? spawnKind == 1 : (hash64(seed * 31 + 7) >> 7) & 1; }
  /** Foes walk in from off screen along the road: no structure at the spawn. The light world has
   *  no spawn structure at all: when it has no mandala, they walk in. */
  bool spawnIsEdge() const { return spawnKind == 3 || (spawnKind == 0 && world == World::Light && !spawnIsMandala()); }
  bool lush = false;                         // grassland: the green version (after rain) instead of the golden, dry one
  int spawnKind = 0;                         // designed levels: 1 mandala, 3 off screen, 4 a rift standing in the land (0: from the seed; 2 was a cave, now read as 3)
  /** Facing of a portal so its opening lines up with its road. */
  int portalDir(Vector2 at) const { Vector2 d{ 1, 0 }; nearestRoad(at, &d); return dirToward(d); }
  /** Adds an entry (rift at p, path merging into the trunk) or an exit (path forking to a Heartflame at p). */
  void addPortal(Vector2 p, bool entry);
  void removePortal(int branch);
  /** Arches, rune stones, statues, obelisks turn their front to the nearest road. */
  void faceFronted(World w);
  float pondDist(Vector2 p) const;           // < 1 inside a pond (normalised ellipse distance)
  /** Terrain (terrain.cpp). growTerrain picks the river and the hills for a level whose roads are
   *  laid; pickCoast picks the sea (before the roads of a generated level: it sets their margins);
   *  deriveTerrain recomputes the field and the bridges from the rest (after any road edit). */
  void pickCoast(Rng& r, bool designed);
  void growTerrain(Rng& r);
  void deriveTerrain();
  float shoreY(float x) const;               // world y of the shore at x
  float seaDist(Vector2 p) const;            // ground px inland from the shore (< 0 at sea; huge without a coast)
  float riverDist(Vector2 p) const;          // ground px from the nearest river's bank (< 0 in the water)
  float lakeDist(Vector2 p) const;           // ground px from the nearest lake shore (< 0 in the water)
  float lakeRadius(const Lake& l, float angle) const;   // the shore's distance from the centre at an angle
  float wetDist(Vector2 p) const { return std::min({ seaDist(p), riverDist(p), lakeDist(p) }); }
  /** Editor: raise (amount > 0) or lower the ground under a soft round brush. */
  void sculptAt(Vector2 p, float radius, float amount);
  void clearSculpt() { sculpt.clear(); }
  int sculptIndex(Vector2 p) const;         // field cell under p (-1 outside)
  float fieldRaw(Vector2 p) const;           // the terrain field (smooth)
  float fieldAt(Vector2 p) const;            // the same with ragged edge detail (what the tiers follow)
  int tierAt(Vector2 p) const;               // 0 low ground, 1 / 2 raised
  bool cliffAt(Vector2 p, float pad = 0) const;   // on (or within pad below) a cliff face
  float mTop = 46, mBot = 46;                // road margins from the north / south edge (a coast widens one)
  bool buildable(Vector2 p, float r) const;  // free ground for a tower/lantern footprint
  void autoZones(const Selection& sel);      // grass zones from the zoning rules
  void paintZone(Vector2 c, float radius, uint8_t style);
  /** Flood-fills the connected zone region under p (same style) with `style`. */
  void fillZone(Vector2 p, uint8_t style);
  uint8_t zoneAt(float x, float y) const;

  /** Trees, conifers, bushes and rocks on the land around the play area (from the seed; not
   *  saved). detail: 0 none, 1 sparse, 2 full forests. */
  std::vector<Prop> surroundings(const Selection& sel, int detail, float outerX, float outerY) const;

  /** Share of the play area that reads as open grass (not road, water, or under a canopy / bush /
   *  rock as seen from the camera). The plains biomes aim for 0.6-0.8. */
  float grassShare() const;
  bool save(const std::string& path) const;
  bool load(const std::string& path);
  /** Center older saved maps in the square world; larger maps scale down to fit. */
  void fitToWorld();
  /** Editor: clear the decoration and grow it afresh from a seed (keeps roads, water, plots). */
  void redress(uint64_t sd, const Selection& sel) { props.clear(); scatter(sd, sel); }

private:
  bool attempt(uint64_t seed, const Selection& sel);
  bool meander(Rng& r, float margin);              // the winding trunk + extra portals; false = rejected
  bool finishAttempt(Rng& r, const Selection& sel); // ponds (after the roads)
  static float groundDist2(Vector2 a, Vector2 b) { float dx = a.x - b.x, dy = (a.y - b.y) * (64.0f / 44.0f); return std::sqrt(dx * dx + dy * dy); }
  void scatter(uint64_t seed, const Selection& sel);
  /** Light world: drops what the biome would not have and turns other styles into its own
   *  (biomeStyles); the dry grassland gains its haystacks. */
  void biomeTidy();
  const Layout* design = nullptr;            // set while a designed level grows its countryside
};

/** Ground-space distance (screen y stretched back to ground units). */
inline float groundDist(Vector2 a, Vector2 b) { float dx = a.x - b.x, dy = (a.y - b.y) * (TW / TH); return std::sqrt(dx * dx + dy * dy); }
/** How much wider than its usual half-width the road is at p: each wide stretch (x, y on the road,
 *  z extra half-width) swells the road smoothly over WIDEN_REACH ground px either side of it. */
constexpr float WIDEN_REACH = 230;
inline float widenAt(const std::vector<Vector3>& W, Vector2 p) {
  float e = 0;
  for (auto& w : W) {
    float t = 1 - std::min(1.0f, groundDist(p, { w.x, w.y }) / WIDEN_REACH);
    e = std::max(e, w.z * t * t * (3 - 2 * t));
  }
  return e;
}

} // namespace ew
