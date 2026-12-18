#pragma once
// The ground of one level, painted as a single seamless canvas (grass patches by zone, the spline
// road, ponds, the Heartflame's flagstones, the rift's scorch) plus the GPU grass field on it.
// Painting is pure CPU (thread-safe) so the level editor rebuilds it in the background; only
// the texture/mesh upload happens on the main thread.
#include "engine/render/renderer.h"
#include "game/art/palette.h"
#include "game/art/styles.h"
#include "game/world/map.h"
#include <atomic>
#include <memory>
#include <thread>

namespace ew {

/** CPU result of painting a ground (images + blades), ready to upload. */
/** The land painted around the play area (world px beyond each edge). */
// The camera never leaves the level, so only a margin is painted (the feathered edge, screen shake).
constexpr float OUTER_X = 420, OUTER_Y = 280;   // the land round the playable area: wide enough that the view never runs off it

struct GroundData {
  Image albedo{}, normal{};
  Image outerAlbedo{}, outerNormal{};   // the surroundings (coarser)
  Rectangle outer{};
  std::vector<Blade> blades;           // reeds (and the gallery's swatches)
  struct TuftSeed { Vector2 pos; uint8_t style, variant; bool flip; uint8_t shade; };
  std::vector<TuftSeed> tufts;         // pixel grass tufts (the old grass: EW_TUFTS=1)
  Image field{};                       // the meadow: where grass grows, one texel per art px
  Image bare{}, bareN{};                        // the land before its roads, half size (the load reveal draws the road in over it)
  std::vector<MeadowStyle> styles;     // the meadow: each grass style
  Color grassHi{}, flowers[4]{};
  Vector3 tierLift{ 0.14f, 0.1f, 0.02f };   // the meadow on raised ground
  float W = 0, H = 0;
  double ms = 0;
};

GroundData paintGround(const Map& m, const Palette& p);
GroundData paintGround(const Map& m, const Palette& p, float tuftDensity);
/** How far the ground being painted has got (0..1), for the loading screen. */
float paintProgress();

class Ground {
public:
  ~Ground() { if (worker.joinable()) worker.join(); }
  void init() { grass.init(); tufts.init(); meadow.init(); }
  /** Tuft sprites per grass style (from the world's ArtSet); needed before build(). */
  void setTuftArt(const Atlas* atlas, const int (*ids)[4], int frames) { tuftAtlas = atlas; tuftIds = ids; tuftFrames = frames; }
  /** Paint + upload now (blocking). */
  void build(const Map& m, const Palette& p);
  /** Paint on a worker thread; poll() uploads when ready. Newer requests supersede older ones. */
  void buildAsync(const Map& m, const Palette& p);
  bool poll();                       // true when a new ground was uploaded this call
  bool busy() const { return running.load() || ready.load() || pending; }
  /** Gallery: a 5 x 2 grid of cells (each cellW x cellH world px), style i in cell i. */
  void buildSwatches(Element e, World w, const Palette& p, float cellW, float cellH);
  void unload();
  void shutdown() { if (worker.joinable()) worker.join(); unload(); grass.shutdown(); tufts.shutdown(); meadow.shutdown(); }

  GroundLayer layer;
  float density = 1;                 // grass tuft density (graphics setting)
  bool wantBare = false;             // keep the land before its roads (the load reveal); set before building
  GrassField grass;
  TuftField tufts;
  MeadowField meadow;
  double paintMs = 0;

private:
  void upload(GroundData& d);
  const Atlas* tuftAtlas = nullptr; const int (*tuftIds)[4] = nullptr; int tuftFrames = 1;
  std::thread worker;
  std::atomic<bool> running{ false }, ready{ false };
  bool pending = false;
  Map pendingMap; Palette pendingPal{};
  std::unique_ptr<GroundData> result;
};

} // namespace ew
