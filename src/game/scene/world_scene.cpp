#include "game/sound.h"
#include "game/scene/world_scene.h"
#include "game/art/pix3d.h"
#include "game/ui/theme.h"
#include "game/ui/notify.h"
#include "game/ui/pixui.h"
#include "raymath.h"
#include "engine/core/profiler.h"
#include "engine/core/gpu_timer.h"
#include "engine/core/rng.h"
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <cstdlib>
#include "rlgl.h"
#include <chrono>
static double profT[4]; static int profN = 0;

namespace ew {

namespace {
const Color UI_BG = { 18, 15, 24, 215 }, UI_BG_HOT = { 46, 38, 56, 235 }, UI_GOLD = { 240, 194, 122, 255 };
const Color UI_TEXT = { 236, 228, 212, 255 }, UI_DIM = { 150, 140, 128, 255 };
constexpr float TOP_H = 44, LEFT_W = 92, RIGHT_W = 300;   // the editor's frame (matches editor.cpp)
std::string levelsDir() {
#ifdef EW_SOURCE_DIR
  if (std::filesystem::exists(EW_SOURCE_DIR "/src")) return std::string(EW_SOURCE_DIR) + "/levels";   // development: in the project
#endif
  return "levels";
}
}

// Startup timing (EW_TIME=1): prints how long each loading step took.
void stamp(const char* what) {
  static bool on = std::getenv("EW_TIME") != nullptr;
  if (!on) return;
  using C = std::chrono::steady_clock;
  static C::time_point t0 = C::now(), last = t0;
  C::time_point n = C::now();
  std::printf("[time] %-28s %7.1f ms  (total %7.1f)%c", what, std::chrono::duration<double, std::milli>(n - last).count(), std::chrono::duration<double, std::milli>(n - t0).count(), 10);
  std::fflush(stdout); last = n;
}

// ---------------------------------------------------------------- setup
void WorldScene::onEnter() {
  stamp("window");
  // A plain launch opens with the studio intro; the game loads behind it.
  introOn = !noIntro && (forceIntro || (startScreen == Screen::Home && !app.capturePath));
  if (introOn) { intro.start(); BeginDrawing(); intro.draw(); EndDrawing(); }
  else if (!app.capturePath) { BeginDrawing(); bootFrame(0, "Waking the hearth"); EndDrawing(); }   // never a black window
  R.init();
  stamp("renderer init");
  gfx.load("settings.cfg");
  sound::init(!std::getenv("EW_BG") && !app.capturePath && !bot ? true : std::getenv("EW_SOUND") != nullptr);   // test runs stay silent
  sound::setVolumes(GfxSettings::level(gfx.musicVol), GfxSettings::level(gfx.fxVol), GfxSettings::level(gfx.sfxVol));
  ui::setFace(fontOverride >= -1 ? fontOverride : gfx.uiFont);
  if (gfx.fullscreen && !app.capturePath) app.setFullscreen(true);
  pix3::detail = gfx.detail;   // art detail (test switch): before any art is painted
  R.depthPerY = 10 / TH; R.depthBias = 5;   // matches depthAt()
  ground.init();
  lightSel = lightPicks();
  darkSel = darkPicks();
  stamp("ground init");
  loadBiomes("biomes.cfg");
  loadEcon("econ.cfg");
  map.biome = startBiome;
  if (startSeed) seed = startSeed;
  editMode = startEdit;
  if (startTool >= 1 && startTool <= 9) { static const Tool TT[] = { Tool::Select, Tool::Road, Tool::Plot, Tool::Terrain, Tool::Water, Tool::Grass, Tool::Place, Tool::Erase, Tool::Level }; tool = TT[startTool - 1]; waterMode = startSub; levelTab = startSub; terrainMode = startSub; }
  // The art (every sprite sheet: ~2 s of CPU painting) is painted on a worker thread while the
  // game loop runs the boot screen; the GPU upload and the rest happen back here (finishBoot).
  applyPalette(startWorld);
  booting = true; bootDone = false;
  bootJob = std::thread([this]() {
    bootArt = paintArt(R.atlas, pal, 1234, world, world == World::Dark ? darkSel : lightSel, false);
    bootDone = true;
  });
  if (app.capturePath) { bootJob.join(); finishBoot(); }   // screenshots: deterministic, no boot frames
}

// Back on the main thread once the art is painted: upload it, build what the first screen needs.
void WorldScene::finishBoot() {
  if (bootJob.joinable()) bootJob.join();
  art = std::move(bootArt);
  reserveBridgeSlots();
  { Canvas c(4, 4); for (Col& p : c.col) p = { 1, 1, 1, 1 }; enemies.deaths.glowSprite = R.atlas.add(c, { 2, 2 }); enemies.deaths.glowTexel = R.atlas[enemies.deaths.glowSprite].texel; }
  R.atlas.upload();
  stamp("paintArt (worker)");
  ground.setTuftArt(&R.atlas, art.tufts, art.tuftFrames);
  // Opening on the title or the map: no level is needed yet (it is built when one is chosen).
  if ((startScreen == Screen::Level && startPlay <= 0) || !startLevel.empty()) newLevel(seed);
  stamp("setWorld (art + level)");
  if (!startLevel.empty() && map.load(startLevel)) { if (map.world != world) setWorld(map.world), map.load(startLevel); rebuild(false); resetLights(); }
  R.debugView = startView;
  R.env.gloam = startGloam && world == World::Dark;   // the Gloam belongs to the dark world
  if (startClock >= 0) dayClock = startClock;
  if (startWave) enemies.testWave(7);
  if (startWeather >= 0) map.weather = (Weather)(startWeather % (int)Weather::COUNT);
  if (startPixel >= 0) R.env.pixel = startPixel;
  applyGfx(false);
  if (startPixel >= 0) R.env.pixel = startPixel;
  fitCamera();
  if (startZoom > 0) { zoomGoal = snapZoom(zoomGoal * startZoom); camGoal = { map.heart.x - 180, map.heart.y - 20 }; if (startFocusPond && !map.ponds.empty()) camGoal = map.ponds[0].c;
    if (startFocus == 1 && !map.branches.empty()) { auto& b = map.branches[startFocusIdx % map.branches.size()]; camGoal = b.entry ? b.line.back() : b.line.front(); }
    if (startFocus == 2) camGoal = map.heart;
    if (startFocus == 4) camGoal = { map.rift.x + 60, map.rift.y };
    if (startFocus == 3 && map.roadLine.size() > 40) camGoal = map.roadLine[std::min<size_t>(map.roadLine.size() - 1, 70)];
    if (startFocus == 5 && !map.bridges.empty()) camGoal = map.bridges[startFocusIdx % map.bridges.size()].pos;
    if (startFocus == 6 && map.coast.side) camGoal = { map.W * 0.5f, map.coast.shore + (map.coast.side == 1 ? 120.0f : -120.0f) };
    if (startFocus == 8 && !map.lakes.empty()) camGoal = map.lakes[0].c;
    if (startFocus == 7) {   // the longest stretch of cliff face in view
      float best = -1;
      for (float y = 100; y < map.H - 100; y += 40) for (float x = 100; x < map.W - 100; x += 40) {
        int n = 0; for (int k = 0; k < 9; k++) if (map.cliffAt({ x + (k - 4) * 30.0f, y })) n++;
        if (n > best) { best = (float)n; camGoal = { x, y }; }
      }
    } }
  if (startEditTest) {   // the editor's own calls, scripted: a raised patch, a river across the road, a lake
    const Vector2 c = camGoal;
    for (int k = 0; k < 40; k++) map.sculptAt({ c.x + 160, c.y - 120 }, 90, 0.08f);
    map.deriveTerrain();
    River rv; rv.half = 26; rv.ctrl = { { c.x - 420, c.y - 500 }, { c.x - 300, c.y - 120 }, { c.x - 340, c.y + 200 }, { c.x - 250, c.y + 600 } };
    map.rivers.push_back(rv);
    Lake l; l.c = { c.x + 260, c.y + 220 }; l.r = 120; l.shape = 77; map.lakes.push_back(l);
    rebuild(false);
  }
  cam = { { GetScreenWidth() / 2.f, GetScreenHeight() / 2.f }, camGoal, 0, zoomGoal };
  loadProgress();
  overworld.build(0xE3BE7A11);
  overworld.setUnlocked(UNLOCK_ALL || std::getenv("EW_ALLOPEN") ? (int)overworld.levels().size() : unlockedLevel);   // dev: EW_ALLOPEN=1 opens every stone
  overworld.setFlawless(stars, 64);
  stamp("overworld");
  screen = startScreen; settingsOpen = startSettings; paused = startPause; modalLevel = startModal; pendingLevel = startPlay; overworld.editing = startEditMap;
  if (startMapX >= 0) overworld.scrollX = startMapX;
  heroesOpen = startSheet == 1; upgradesOpen = startSheet == 2; bestiaryOpen = startSheet == 3;
  if (startScreen == Screen::Map && startModal) overworld.frame(0, false);
  booting = false;
}

bool WorldScene::stageLoadOn() const {   // EW_STAGELOAD wins, else the Settings choice; never in captures/bot runs
  if (bot) return false;
  const char* e = std::getenv("EW_STAGELOAD");
  if (e) return std::atoi(e) != 0;   // (EW_STAGELOAD=1 with --shot captures the live build)
  return !app.capturePath && gfx.stagedLoad;
}

// The start-up screen, drawn by the game loop while the worker paints the art (real progress).
void WorldScene::bootFrame(float progress, const char* what) {
  const int SW = GetScreenWidth(), SH = GetScreenHeight();
  DrawRectangleGradientV(0, 0, SW, SH, { 22, 17, 26, 255 }, { 10, 8, 14, 255 });
  ui::beginFrame();
  const int face = ui::face(); ui::setFace(-1);   // the loading screen keeps the pixel face (the user, 2026-12-13)
  ui::text("EMBER & COALS", SW / 2.0f, SH / 2.0f - 70, 30, ui::GILT, 1);
  ui::text(what, SW / 2.0f, SH / 2.0f + 6, 20, { 214, 200, 180, 255 }, 1);
  ui::setFace(face);
  const float bw = 320, bx = std::round(SW / 2.0f - bw / 2), by = std::round(SH / 2.0f + 50);
  DrawRectangle((int)bx, (int)by, (int)bw, 4, { 60, 46, 52, 255 });
  const float p = std::clamp(progress, 0.0f, 1.0f);
  DrawRectangle((int)bx, (int)by, (int)(bw * p), 4, { 240, 170, 90, 255 });
  const float t = (float)GetTime(), fl = 0.5f + 0.5f * std::sin(t * 13) * std::sin(t * 7.3f);   // a small flame riding the bar
  const int fx = (int)std::round(bx + bw * p);
  DrawRectangle(fx - 3, (int)by - 6, 6, 8, { 255, 190, 100, 255 });
  DrawRectangle(fx - 2, (int)by - 10 - (int)(fl * 3), 4, 5 + (int)(fl * 3), { 255, 226, 150, 255 });
}

void WorldScene::setWorld(World w, bool buildLevel) {
  applyPalette(w);
  art = paintArt(R.atlas, pal, 1234, w, w == World::Dark ? darkSel : lightSel);
  reserveBridgeSlots();
  R.atlas.upload();
  stamp("paintArt");
  ground.setTuftArt(&R.atlas, art.tufts, art.tuftFrames);
  if (buildLevel) {
    if (design && campaignLevel) { rebuild(false); resetLights(); }   // keep the designed level (art detail / snow changed)
    else newLevel(seed);
  }
}

void WorldScene::applyPalette(World w) {
  // Keep the player's view toggles across the palette swap.
  Lighting keep = R.env;
  bool first = art.lib[0][0].empty();
  world = w;
  pal = w == World::Dark ? inkwood() : emberwood();
  applySnow(pal, snowLevel, w == World::Dark);
  pix3::snow = snowLevel; pix3::snowDark = w == World::Dark;
  R.env = pal.light;
  if (!first) { R.env.cel = keep.cel; R.env.shadows = keep.shadows; R.env.tilt = keep.tilt; R.env.pixel = keep.pixel; R.env.contact = keep.contact; R.env.reflections = keep.reflections; }
  R.env.gloam = w == World::Dark && startGloam;   // the light world has no Gloam (--nogloam: none at all)
  stamp("palette");
  stamp("newLevel");
}

void WorldScene::newLevel(uint64_t s) {
  seed = s;
  design = nullptr;
  map.W = map.H = Map::WORLD_SIZE;
  map.generate(seed, world == World::Dark ? darkSel : lightSel);
  stamp("map.generate");
  afterMapBuilt();
}

void WorldScene::afterMapBuilt() {
  const uint64_t s = seed;
  undoStack.clear(); redoStack.clear();
  lives = startLives > 0 ? std::min(maxLives, startLives) : maxLives; heartWarn = 0; enemies.leakDamage = 0;
  towers.clear(); selTower = menuSite = hoverSite = -1; heartShown = lives / (float)maxLives; heartFlash = 0; heartOutT = -1; lastLives = lives; resultShown = false;
  if (std::getenv("EW_PROPS")) { int c[16] = {}; for (auto& p : map.props) c[(int)p.el % 16]++; std::printf("biome %s: tree %d conifer %d bush %d rock %d feature %d\n", biome(map.biome).key.c_str(), c[(int)Element::Tree], c[(int)Element::Conifer], c[(int)Element::Bush], c[(int)Element::Rock], c[(int)Element::Feature]); std::printf("  open grass %.0f%%\n", map.grassShare() * 100); std::fflush(stdout); }
  if (std::getenv("EW_SUGGEST") && map.designed && map.sites.empty()) {   // dev (with --plotcheck): plots for a road that has none, printed in design coords
    const Vector2 off = { (Map::WORLD_SIZE - Map::DESIGN_W) * 0.5f, (Map::WORLD_SIZE - Map::DESIGN_H) * 0.5f };
    const int lv = campaignLevel, want = std::atoi(std::getenv("EW_SUGGEST")) > 0 ? std::atoi(std::getenv("EW_SUGGEST")) : 8 + (lv - 11) / 5 + ((lv - 1) % 5 >= 2) + (lv % 5 == 0 ? 2 : 0);
    std::vector<Vector2> road; std::vector<float> wt;   // the road, every 20 px, inside the frame
    auto addLine = [&](const std::vector<Vector2>& l) { for (size_t i = 1; i < l.size(); i++) { const float len = groundDist(l[i - 1], l[i]); for (float t = 0; t < len; t += 20) { const Vector2 p = Vector2Lerp(l[i - 1], l[i], t / len); if (p.x > off.x && p.x < off.x + Map::DESIGN_W && p.y > off.y && p.y < off.y + Map::DESIGN_H) { road.push_back(p); wt.push_back(1); } } } };
    addLine(map.roadLine); for (auto& b : map.branches) addLine(b.line);
    std::vector<Vector2> cand;
    for (float y = off.y + 80; y < off.y + Map::DESIGN_H - 70; y += 12) for (float x = off.x + 70; x < off.x + Map::DESIGN_W - 70; x += 12) {
      const Vector2 c = { x, y }; const float gap = map.roadDist(c) - map.roadHalf;
      if (gap < Map::PLOT_CLEAR + 8 || gap > 105 || map.wetDist(c) < 60 || map.pondDist(c) < 1.4f || map.cliffAt(c, 14) || map.heartDist(c) < 110 || map.riftDist(c) < 110) continue;
      cand.push_back(c);
    }
    std::vector<Vector2> got;
    for (int n = 0; n < want; n++) {
      float best = 0; int bi = -1;
      for (int i = 0; i < (int)cand.size(); i++) {
        bool ok = true; for (auto& g : got) if (groundDist(g, cand[i]) < 130) { ok = false; break; }
        if (!ok) continue;
        float s = 0; for (size_t k = 0; k < road.size(); k++) if (groundDist(road[k], cand[i]) < 165) s += wt[k];
        s -= std::abs(map.roadDist(cand[i]) - map.roadHalf - 72) * 0.05f;   // beside the road, not far off it
        if (s > best) { best = s; bi = i; }
      }
      if (bi < 0) break;
      got.push_back(cand[bi]);
      for (size_t k = 0; k < road.size(); k++) if (groundDist(road[k], cand[bi]) < 165) wt[k] *= 0.35f;
    }
    std::printf("suggest level=%d plots=%zu/%d:", lv, got.size(), want);
    for (auto& g : got) std::printf(" { %d, %d },", (int)std::lround((g.x - off.x) / 5) * 5, (int)std::lround((g.y - off.y) / 5) * 5);
    std::printf("\n"); std::fflush(stdout);
    map.sites = got;
  }
  {   // plots first: nothing stands on a plot or where its tent would go (docs/TOWERS.md)
    const int cleared = map.clearPlots();
    towers.tents = &map.tents;
    if (std::getenv("EW_PLOTCHECK")) {
      int noTent = 0; for (auto& t : map.tents) if (t.x < 0) noTent++;
      float closest = 1e9f; for (size_t i = 0; i < map.sites.size(); i++) for (size_t j = i + 1; j < map.sites.size(); j++) closest = std::min(closest, groundDist(map.sites[i], map.sites[j]));
      float roadMin = 1e9f; for (auto& st : map.sites) roadMin = std::min(roadMin, map.roadDist(st) - map.roadHalf);
      std::printf("plotcheck level=%d plots=%zu cleared=%d noTent=%d closestPlots=%.0f plotRoadGap=%.0f\n", campaignLevel, map.sites.size(), cleared, noTent, closest, roadMin); std::fflush(stdout);
    }
  }
  fx.reset(subSeed(s, 4242));
  levelBuilt = true;
  rebuild(asyncNext);
  resetLights();
  autoBuild();   // test: towers on every site
}

void WorldScene::rebuild(bool async) {
  ground.density = gfx.grassScale();
  if (startNoProps) map.props.clear();   // test mode: the bare ground and roads
  map.deriveTerrain();                   // the field and the bridges follow any road edit
  if (editMode) map.props.erase(std::remove_if(map.props.begin(), map.props.end(), [&](const Prop& p) { return map.wetDist(p.pos) < 3; }), map.props.end());   // nothing stands in new water
  Palette groundPal = pal;
  if (world == World::Light && map.biome == Biome::Grassland && map.lush) {   // the green grassland: fresh, a little yellow in it
    groundPal.grass[0] = rgb(0x7f9a4a); groundPal.grass[1] = rgb(0x93ab55); groundPal.grass[2] = rgb(0x6c8540); groundPal.grass[3] = rgb(0xa5b862);
    groundPal.grassHi = rgb(0xbccb78);
  } else if (world == World::Light && map.biome == Biome::Grassland) {
    groundPal.grass[0] = rgb(0x8b7543); groundPal.grass[1] = rgb(0xa48b50);
    groundPal.grass[2] = rgb(0x77653b); groundPal.grass[3] = rgb(0xb49b5d);
    groundPal.grassHi = rgb(0xc9b36f);
    groundPal.dirt[0] = rgb(0xb08b5c); groundPal.dirt[1] = rgb(0x956f46); groundPal.dirt[2] = rgb(0xc3a16d);
    groundPal.earth[0] = rgb(0x8c6741); groundPal.earth[1] = rgb(0x715034); groundPal.earth[2] = rgb(0xa77f51);
    groundPal.pebble[0] = rgb(0xc3ad83); groundPal.pebble[1] = rgb(0x8b795e);
    groundPal.moss = rgb(0x98834b);
    for (Col& c : groundPal.foliage) c = rgb(0xa18a50);
    applySnow(groundPal, snowLevel, false);
  } else if (world == World::Light && map.biome == Biome::Forest) {   // Elderhollow: deep green under the canopy, dark loam (the world map's FOREST tones)
    groundPal.grass[0] = rgb(0x4a6e40); groundPal.grass[1] = rgb(0x557a46); groundPal.grass[2] = rgb(0x3e5e38); groundPal.grass[3] = rgb(0x608a50);
    groundPal.grassHi = rgb(0x7e9e62);
    groundPal.dirt[0] = rgb(0x9a7a56); groundPal.dirt[1] = rgb(0x7e6044); groundPal.dirt[2] = rgb(0xb09068);
    groundPal.earth[0] = rgb(0x6e4c34); groundPal.earth[1] = rgb(0x56392a); groundPal.earth[2] = rgb(0x86603f);
    groundPal.moss = rgb(0x5f7e40);
    applySnow(groundPal, snowLevel, false);
  } else if (world == World::Light && map.biome == Biome::Downs) {   // Stillmere: cool sage turf, pale chalky paths (DOWNS)
    groundPal.grass[0] = rgb(0x749879); groundPal.grass[1] = rgb(0x80a582); groundPal.grass[2] = rgb(0x698a6c); groundPal.grass[3] = rgb(0x8cb28c);
    groundPal.grassHi = rgb(0xaccaa4);
    groundPal.dirt[0] = rgb(0xb8a684); groundPal.dirt[1] = rgb(0x9c8b6c); groundPal.dirt[2] = rgb(0xcdbf9e);
    groundPal.earth[0] = rgb(0x86705a); groundPal.earth[1] = rgb(0x6c5946); groundPal.earth[2] = rgb(0x9f8a70);
    groundPal.pebble[0] = rgb(0xd2d0c6); groundPal.pebble[1] = rgb(0x9a9a92);
    groundPal.moss = rgb(0x7d9a6c);
    applySnow(groundPal, snowLevel, false);
  } else if (world == World::Light && map.biome == Biome::Heights) {   // Sunfall: thin slate-sage grass on scorched ochre ground (FEN)
    groundPal.grass[0] = rgb(0x6a7868); groundPal.grass[1] = rgb(0x768370); groundPal.grass[2] = rgb(0x5e6a62); groundPal.grass[3] = rgb(0x84907c);
    groundPal.grassHi = rgb(0x9fa892);
    groundPal.dirt[0] = rgb(0xb08a64); groundPal.dirt[1] = rgb(0x8f6a4c); groundPal.dirt[2] = rgb(0xc49e76);
    groundPal.earth[0] = rgb(0x7a5440); groundPal.earth[1] = rgb(0x5e3e30); groundPal.earth[2] = rgb(0x93684c);
    groundPal.moss = rgb(0x7a8460);
    applySnow(groundPal, snowLevel, false);
  }
  // the sweep (EW_JOBS) replays one level many times over: its ground is the same each time
  static bool sweep = std::getenv("EW_JOBS") != nullptr;
  if (sweep && bot && campaignLevel > 0 && groundLevel == campaignLevel && !editMode) {}
  else if (async) ground.buildAsync(map, groundPal);
  else ground.build(map, groundPal);
  groundLevel = campaignLevel;
  stamp("ground.build");
  view.outer = startNoProps ? std::vector<Prop>{} : map.surroundings(world == World::Dark ? darkSel : lightSel, gfx.surroundings, OUTER_X, OUTER_Y);
  stamp("surroundings");
  buildPuddles();
  view.bridges.clear();
  for (size_t i = 0; i < map.bridges.size() && i < BRIDGE_SLOTS; i++) view.bridges.push_back(paintBridgeSide(R.atlas, bridgeSlots[i], map.bridges[i], world, groundPal));
  R.atlas.upload();
  stamp("bridges");
  R.env.playRect = { 0, 0, map.W, map.H };
  enemies.setMap(map);
  enemies.fx = &fx;
  enemies.sheets = &art.enemies; enemies.deaths.atlas = &R.atlas;
}

// Graphics settings -> renderer / particles / ground.
void WorldScene::applyGfx(bool rebuildGround) {
  R.env.pixel = gfx.pixel ? 2.0f : 0.0f;
  zoomGoal = snapZoom(zoomGoal); cam.zoom = zoomGoal;
  R.env.shadows = gfx.shadows;
  R.env.contact = gfx.contact;
  R.env.tilt = gfx.tilt ? 0.85f : 0.0f;
  R.env.cel = gfx.cel;
  R.env.reflections = gfx.reflections;
  bloomOn = gfx.bloom;
  fx.density = gfx.particleScale();
  fx.weatherOn = gfx.weather;
  enemies.barMode = gfx.bars;
  if (!app.capturePath) {   // frame rate and v-sync (captures and turbo runs keep their own)
    const int hz = GetMonitorRefreshRate(GetCurrentMonitor());
    SetTargetFPS(gfx.fps == 0 ? 30 : gfx.fps == 1 ? 60 : gfx.fps == 2 ? (hz > 0 ? hz : 60) : 0);
    if (gfx.vsync) SetWindowState(FLAG_VSYNC_HINT); else ClearWindowState(FLAG_VSYNC_HINT);
  }
  gfx.save("settings.cfg");
  if (rebuildGround) rebuild(true);
}

void WorldScene::resetLights() {
  view.sources.clear();
  for (auto& h : map.hearts()) view.sources.push_back({ h, 4.6f * TW, true });
}

// The smallest crisp zoom at which the view lies wholly inside the level.
float WorldScene::coverZoom() const {
  float k = (float)GetRenderWidth() / std::max(1, GetScreenWidth()) * (R.env.pixel > 0 ? R.env.pixel : 2.0f);
  return std::max(1.0f, std::ceil(std::max(GetScreenWidth() / map.W, GetScreenHeight() / map.H) * k - 0.001f)) / k;
}

// Pixel art: zoom only to levels where one art pixel covers a whole number of screen pixels.
float WorldScene::snapZoom(float z) const {
  float k = (float)GetRenderWidth() / std::max(1, GetScreenWidth()) * (R.env.pixel > 0 ? R.env.pixel : 2.0f);   // whole screen px per art texel   // screen px per world px per zoom unit
  return std::max(1.0f, std::round(z * k)) / k;
}

void WorldScene::fitCamera() {
  zoomGoal = coverZoom();   // the level fills the screen: nothing outside it is ever seen
  camGoal = { map.W / 2, map.H / 2 + 10 };
}

void WorldScene::update(float dt) {
  if (booting) return;
  if (screen != Screen::Level || paused || settingsOpen || pendingLevel || storyCard || editMode) return;   // the pause menu, settings, the story card and the editor stop the world
  simT += dt;
  if (gfx.timeOfDay) dayClock = std::fmod(dayClock + dt / 300.0f, 1.0f);   // a full day in 5 minutes
  fx.walkers.clear();
  for (const Enemy& e : enemies.all()) if (e.alt < 4 && e.hp > 0) fx.walkers.push_back({ e.pos.x, e.pos.y, enemyDef(e.kind).radius * 0.8f });
  { double q0 = GetTime(); fx.update(dt, simT, map, view, art); profT[0] += GetTime() - q0; }
  if (!editMode) { enemies.weather = map.weather; enemies.bountyMul = bountyScale(campaignLevel, std::max(0, waves.wave - 1), waves.total()); enemies.update(dt); for (const Enemy& e : enemies.all()) if (const Vector2 q = GetWorldToScreen2D(e.pos, cam); q.x > 0 && q.y > 0 && q.x < GetScreenWidth() && q.y < GetScreenHeight()) meta().seen |= 1u << (int)e.kind;   /* the bestiary opens a foe's page once it is seen */ hero.wave = waves.wave; hero.update(dt, enemies, fx); aide.wave = waves.wave; aide.update(dt, enemies, fx); towers.update(dt, enemies, fx); gameUpdate(dt); if (bot) botStep(dt); }
  if (startFocus == 9 && hero.active) camGoal = hero.pet.on && hero.pet.holdId ? Vector2Lerp(hero.pos, hero.pet.pos, 0.5f) : hero.pos;   // dev: --focus=hero follows it
  if (const char* go = std::getenv("EW_HEROGO"); go && hero.active && !editMode) {   // dev: order the hero to x,y two seconds in
    static bool sent = false; static float wait = 2;
    float x, y;
    if (!sent && (wait -= dt) <= 0 && std::sscanf(go, "%f,%f", &x, &y) == 2) { hero.order({ x, y }); sent = true; }
  }
  if (const char* go = std::getenv("EW_PETGO"); go && hero.petReady() && !editMode) {   // dev: send the companion dx,dy from its hero two seconds in
    static bool sent = false; static float wait = 2;
    float x, y;
    if (!sent && (wait -= dt) <= 0 && std::sscanf(go, "%f,%f", &x, &y) == 2) { hero.petOrder({ hero.pos.x + x, hero.pos.y + y }); hero.pet.selected = true; sent = true; }
  }
  if (startDeathTest > -2 && !editMode) {   // dev: every kind in a row, all killed at once; again and again
    if (static bool baked = false; !baked) { baked = true; bool ch = false; for (int k = 0; k < ENEMY_KINDS; k++) ch |= art.ensureDeaths((EnemyKind)k, 0); if (ch) R.atlas.upload(); }   // their baked deaths
    if ((deathT -= dt) <= 0) {
      const int phase = deathN % 2;
      if (phase == 0) { enemies.showcase(camGoal); enemies.frozenHeal = false; deathT = 0.5f; }
      else { enemies.killAll((Hit)(startDeathTest >= 0 ? startDeathTest : (deathN / 2) % 6)); deathT = 3.2f; }
      deathN++;
    }
  }
  if (startHitTest && !editMode) {   // dev: every kind in a row, struck in turn by every hit kind
    if (hitTestN < 0) { enemies.showcase(camGoal); hitTestN = 0; smiteT = 1; }
    if ((smiteT -= dt) <= 0) { smiteT = 0.09f; enemies.hitTestStep(hitTestN++); }
  }
  if (startAutoSmite && !editMode) { smiteT -= dt; if (smiteT <= 0) { smiteT = 0.3f; enemies.smiteRandom(0.09f); } }   // test: something is "shooting"
}

// Puddles collect along the road when it rains (they reflect like ponds).
void WorldScene::buildPuddles() {
  puddles.clear();
  Rng r(subSeed(map.seed, 515));
  for (size_t i = 6; i + 6 < map.roadLine.size() && puddles.size() < 18; i += 9) {
    if (!r.chance(0.55f)) continue;
    Vector2 a = map.roadLine[i], b = map.roadLine[i + 1];
    bool onBridge = false; for (auto& br : map.bridges) if (groundDist(a, br.pos) < br.len * 0.5f + 10) onBridge = true;
    if (onBridge || map.wetDist(a) < map.roadHalf) continue;   // no puddles on a bridge deck or by the water
    Vector2 n = Vector2Normalize({ -(b.y - a.y), b.x - a.x });
    float off = r.range(-map.roadHalf * 0.5f, map.roadHalf * 0.5f), rx = r.range(7, 15);
    puddles.push_back({ a.x + n.x * off, a.y + n.y * off * 0.7f, rx, rx * r.range(0.42f, 0.55f) });
  }
}

// ---------------------------------------------------------------- undo
std::string WorldScene::levelPath(int level) const {
  return levelsDir() + (level > 0 ? TextFormat("/level_%02d.ewl", level) : "/sandbox.ewl");
}

void WorldScene::saveLevelNow() {
  std::filesystem::create_directories(levelsDir());
  if (map.save(levelPath(campaignLevel))) { levelEdited = true; savedFlash = 2; sound::play("editor_save", 0.85f); }
  else { status = "Could not save the level"; statusT = 3; }
  levelDirty = false;
}

// Back to the built-in design: the saved file is removed and the level rebuilt.
void WorldScene::resetLevel() {
  std::error_code ec;
  std::filesystem::remove(levelPath(campaignLevel), ec);
  levelEdited = false; levelDirty = false;
  undoStack.clear(); redoStack.clear();
  asyncNext = true;
  if (campaignLevel > 0) { startCampaign(campaignLevel); editMode = true; }
  else newLevel(hash64(seed + 1));
  asyncNext = false;
  status = "Level reset to its design"; statusT = 3;
}

void WorldScene::commit() {
  levelDirty = true;
  undoStack.push_back(map);
  if (undoStack.size() > 60) undoStack.erase(undoStack.begin());
  redoStack.clear();
}
void WorldScene::undo() {
  if (undoStack.empty()) return;
  sound::play("editor_undo", 0.85f);
  redoStack.push_back(map); map = undoStack.back(); undoStack.pop_back(); levelDirty = true; towers.clear();
  map.smoothRoad(); rebuild(true); resetLights();
}
void WorldScene::redo() {
  if (redoStack.empty()) return;
  sound::play("editor_redo", 0.85f);
  undoStack.push_back(map); map = redoStack.back(); redoStack.pop_back(); levelDirty = true; towers.clear();
  map.smoothRoad(); rebuild(true); resetLights();
}

// ---------------------------------------------------------------- input
void WorldScene::frame(float dt) {
  sound::update(dt);
  {   // away from the game (the window loses focus): pause a level, hush the sound (settings)
    static bool wasFocused = true;
    const bool focused = IsWindowFocused() || app.capturePath || bot || std::getenv("EW_BG");
    if (focused != wasFocused) {
      wasFocused = focused;
      if (!focused && gfx.awayPause && screen == Screen::Level && !paused && !editMode && !pendingLevel && !levelOver()) { paused = true; sound::play("pause", 0.9f); }
      if (gfx.awayQuiet) { const float k = focused ? 1.0f : 0.0f; sound::setVolumes(GfxSettings::level(gfx.musicVol) * k, GfxSettings::level(gfx.fxVol) * k, GfxSettings::level(gfx.sfxVol) * k); }
    }
  }
  if (introOn) {   // the intro plays to the end; the loading carries on behind it
    intro.update(app.capturePath ? 1.0f / 60 : dt);
    if (!intro.finished()) return;
    introOn = false; intro.unload();
    if (startScreen == Screen::Home) logoStage = 1; else fadeIn = 1;   // the game's own intro follows
  }
  if (logoStage == 1) {   // between the intros: the logo intro starts at once (the loading carries on behind it)
    if (booting && bootDone) finishBoot();
    logoIntro.start(); logoStage = 2;
    return;
  }
  if (logoStage == 2) {
    if (booting && bootDone) finishBoot();
    logoIntro.update(app.capturePath ? 1.0f / 60 : dt);
    if (booting) logoIntro.t = std::min(logoIntro.t, LogoIntro::HANDOFF - 0.01f);   // the title screen needs the loading done: hold just before the hand-off
    if (!logoIntro.finished()) return;
    logoStage = 0; logoIntro.unload(); fadeIn = 0;
  }
  if (fadeIn > 0) fadeIn = std::max(0.0f, fadeIn - dt / 0.7f);
  if (booting) { if (bootDone) finishBoot(); return; }
  cam.offset = { GetScreenWidth() / 2.f, GetScreenHeight() / 2.f };
  for (Heroes* h : { &hero, &aide }) if (h->shake > shakeAmp) { shakeAmp = h->shake; shakeHz = h->shakeHz; }   // an ability's kick, in its own kind
  hero.shake = aide.shake = 0;
  shakeAmp *= std::exp(-dt * (shakeHz < 30 ? 4.0f : 9.0f));   // a rumble lingers, a jolt is gone at once
  if (shakeAmp > 0.3f && gfx.shake) cam.offset = Vector2Add(cam.offset, { std::sin(uiT * shakeHz * 1.1f) * shakeAmp, std::cos(uiT * shakeHz * 0.83f) * shakeAmp * 0.7f });
  {   // the music for where we are; the battle layer while a wave is on the road
    using M = sound::Music;
    const bool over = levelOver();
    sound::setMusic(screen == Screen::Home ? M::Home : screen == Screen::Map ? M::Map : over ? M::None : M::Level);
    if (screen == Screen::Level && world == World::Light) sound::setNature((int)map.biome, fx.night, (int)map.weather);   // the land's own sounds
    else sound::setNature(-1, 0, 0);
    sound::setDuck(paused || settingsOpen || over ? 1 : 0);
  }
  if (IsKeyPressed(KEY_F1)) devUi = !devUi;
  if (IsKeyPressed(KEY_F11) || ((IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT)) && IsKeyPressed(KEY_ENTER))) {
    gfx.fullscreen = !gfx.fullscreen; app.setFullscreen(gfx.fullscreen); gfx.save("settings.cfg");
  }
  if (IsWindowResized()) fitCamera();
  if (ground.poll()) {}
  if (statusT > 0) statusT -= dt;
  if (pendingLevel) {   // the loading screen: build the level, painting its ground on the worker
    loadT += dt; loadStageT += dt;   // staged reveal clocks; render dresses the stages
    { const float k = std::clamp(loadT / 2.4f, 0.0f, 1.0f), e = k * k * (3 - 2 * k);
      cam.zoom = zoomGoal * (0.93f + 0.07f * e); cam.target = { camGoal.x - (1 - e) * 70, camGoal.y - (1 - e) * 30 }; }
    auto finishLoad = [&] {
      levelBuilding = false; pendingLevel = 0; loadingShown = false; loadT = 0; loadStageT = 0; loadStageI = 0; revealT = -1;
      ground.layer.hidden.clear(); ground.meadow.grow = 1; ground.layer.reedsOn = true;
      for (Texture2D* t : { &ground.layer.bare, &ground.layer.bareN }) if (t->id) { UnloadTexture(*t); *t = {}; }
      if (plotCheckTo) {   // --plotcheck: build each level in turn (its report prints from afterMapBuilt), then quit
        if (campaignLevel < plotCheckTo && levelDesign(campaignLevel + 1)) pendingLevel = campaignLevel + 1; else app.quit = true;
      }
    };
    if (levelBuilding) {
      if (!stageLoadOn()) { if (!ground.busy()) finishLoad(); }   // traditional: done when painted
      else {   // the live build: once the land is painted, the level assembles itself (any click skips to the end)
        if (revealT < 0) { if (!ground.busy()) revealT = 0; }
        else {
          const float before = revealT;
          revealT += dt;
          if (before < RV_LIGHT && revealT >= RV_LIGHT) { heartFlash = 1; sound::play("brazier_1", 0.8f); }   // the Heartflame kindles
          if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_ESCAPE)) revealT = std::max(revealT, RV_END);
        }
        if (revealT >= RV_END) finishLoad();
      }
      return;
    }
    if (!loadingShown && !stageLoadOn()) return;   // staged: build this very frame (loading begins at the click)
    asyncNext = !bot && !app.capturePath;
    if (pendingLevel < 0) {   // the sandbox: a generated level
      campaignLevel = 0; design = nullptr; screen = Screen::Level; paused = settingsOpen = false;
      if (world != startWorld) setWorld(startWorld, false);
      if (FileExists(levelPath(0).c_str()) && map.load(levelPath(0))) { design = nullptr; seed = map.seed; afterMapBuilt(); levelEdited = true; }
      else { newLevel(seed); levelEdited = false; }
      fitCamera(); cam.target = camGoal; cam.zoom = zoomGoal;
    } else { ground.wantBare = stageLoadOn(); startCampaign(pendingLevel); ground.wantBare = false; }
    asyncNext = false;
    loadT = 0; loadStageT = 0; loadStageI = 0; revealT = -1;
    if (ground.busy() || stageLoadOn()) levelBuilding = true; else { pendingLevel = 0; loadingShown = false; }   // the live build always plays out
    return;
  }
  if (IsKeyPressed(KEY_ESCAPE) && !showLoad) {   // back out of whatever is open
    if (settingsOpen) { settingsOpen = false; sound::play("ui_back", 0.85f); }
    else if (slotsOpen) { if (slotAsk) slotAsk = 0; else slotsOpen = false; sound::play("ui_back", 0.85f); }
    else if (heroesOpen) { heroesOpen = false; sound::play("ui_back", 0.85f); }
    else if (upgradesOpen) { upgradesOpen = false; sound::play("ui_back", 0.85f); }
    else if (bestiaryOpen) { bestiaryOpen = false; sound::play("ui_back", 0.85f); }
    else if (screen == Screen::Level && (menuSite >= 0 || selTower >= 0)) { menuSite = selTower = -1; sound::play("ui_back", 0.8f); }
    else if (modalLevel) { modalLevel = 0; sound::play("ui_back", 0.85f); }
    else if (screen == Screen::Map) { screen = Screen::Home; sound::play("ui_back", 0.85f); }
    else if (screen == Screen::Level) { paused = !paused; sound::play(paused ? "pause" : "resume", 0.9f); }
  }
  if (screen != Screen::Level) {
    if (screen == Screen::Map) { int lv = overworld.frame(dt, !modalLevel && !settingsOpen && !heroesOpen && !upgradesOpen && !bestiaryOpen && !ui::mouseConsumed()); if (lv) modalLevel = lv; }
    return;
  }
  if (settingsOpen || storyCard || paused) return;
  mouse = GetMousePosition();
  mouseW = GetScreenToWorld2D(mouse, cam);
  const int SW = GetScreenWidth();
  const bool overHud = !editMode && ((mouse.y < 150 && mouse.x > SW - 320)                                                  // gems, coins, speed, pause
                                     || (hero.active && Vector2Distance(mouse, { SW - 84.0f, GetScreenHeight() - 84.0f }) < 64)   // the hero's medallion
                                     || ((aide.active || hero.pet.on) && mouse.x > SW - 330 && mouse.y > GetScreenHeight() - 130.0f));   // the assistant's and the companion's
  uiHot = ((devUi || editMode) && mouse.y < TOP_H + 6) || overHud || (editMode && (mouse.x < LEFT_W + 14 || mouse.x > SW - RIGHT_W - 14 || mouse.y > GetScreenHeight() - 38)) || showLoad || (showGfx && mouse.x > 370 && mouse.x < 720 && mouse.y < 480);

  bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
  if (IsKeyPressed(KEY_F1)) app.showDebug = !app.showDebug;
  if (IsKeyPressed(KEY_F)) fitCamera();
  if (devUi || editMode) {   // developer keys: only with the F1 bar open (or already editing)
    if (IsKeyPressed(KEY_TAB)) editMode = !editMode;
    if (IsKeyPressed(KEY_F3)) map.weather = (Weather)(((int)map.weather + 1) % (int)Weather::COUNT);
    if (IsKeyPressed(KEY_F2)) R.debugView = (R.debugView + 1) % 7;
    if (IsKeyPressed(KEY_P)) { gfx.pixel = !gfx.pixel; gfx.preset = GfxSettings::Custom; applyGfx(false); }
    if (IsKeyPressed(KEY_B) && !ctrl) { gfx.tilt = !gfx.tilt; gfx.preset = GfxSettings::Custom; applyGfx(false); }
    if (IsKeyPressed(KEY_L)) { gfx.shadows = !gfx.shadows; gfx.preset = GfxSettings::Custom; applyGfx(false); }
    if (IsKeyPressed(KEY_C) && !ctrl) { gfx.cel = !gfx.cel; gfx.preset = GfxSettings::Custom; applyGfx(false); }
    if (IsKeyPressed(KEY_F4)) { showGfx = !showGfx; }
    if (IsKeyPressed(KEY_F9)) aide.brainView = hero.brainView = !hero.brainView;   // the hero brain, for tuning
    if (IsKeyPressed(KEY_G)) R.env.gloam = !R.env.gloam;
    if (ctrl && IsKeyPressed(KEY_Z)) undo();
    if (ctrl && IsKeyPressed(KEY_Y)) redo();
    if (ctrl && IsKeyPressed(KEY_S)) saveLevelNow();
  }

  cameraInput(dt, uiHot);
  if (editMode) editInput(dt); else playInput();
  { static Tool lastTool = tool;   // editor tool-switch tick
    if (tool != lastTool) { lastTool = tool; sound::play("editor_tool_tick", 0.8f); } }
  // autosave: once the change is finished (no button held), the level is written to its file
  if (levelDirty && !IsMouseButtonDown(MOUSE_BUTTON_LEFT) && !IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) saveLevelNow();
  if (savedFlash > 0) savedFlash -= dt;
  if (resetArm > 0) resetArm -= dt;
}

void WorldScene::cameraInput(float dt, bool hot) {
  Vector2 move{};
  bool typing = false;
  if (!typing) {
    if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP)) move.y -= 1;
    if (IsKeyDown(KEY_S) && !IsKeyDown(KEY_LEFT_CONTROL)) move.y += 1;
    if (IsKeyDown(KEY_DOWN)) move.y += 1;
    if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT)) move.x -= 1;
    if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) move.x += 1;
  }
  camGoal = Vector2Add(camGoal, Vector2Scale(move, 700 * dt / cam.zoom));
  // Pan: middle drag (always), right drag in Play mode.
  bool panBtn = IsMouseButtonDown(MOUSE_BUTTON_MIDDLE) || (!editMode && IsMouseButtonDown(MOUSE_BUTTON_RIGHT));
  if (IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE) || (!editMode && IsMouseButtonPressed(MOUSE_BUTTON_RIGHT))) { dragStart = mouse; dragCam = camGoal; dragging = false; }
  if (panBtn) {
    Vector2 d = Vector2Subtract(mouse, dragStart);
    if (Vector2Length(d) > 6) dragging = true;
    if (dragging) camGoal = Vector2Subtract(dragCam, Vector2Scale(d, 1 / cam.zoom));
  }
  float wheel = hot ? 0 : GetMouseWheelMove();
  bool brushWheel = editMode && (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT));
  if (wheel != 0 && brushWheel) brush = std::clamp(brush * (wheel > 0 ? 1.15f : 1 / 1.15f), 8.0f, 220.0f);
  else if (wheel != 0) {
    Vector2 before = GetScreenToWorld2D(mouse, { cam.offset, camGoal, 0, zoomGoal });
    float minZoom = coverZoom();
    {   // step whole pixel scales: every sprite pixel stays crisp
      float k = (float)GetRenderWidth() / std::max(1, GetScreenWidth()) * (R.env.pixel > 0 ? R.env.pixel : 2.0f);
      float n = std::round(zoomGoal * k) + (wheel > 0 ? 1 : -1);
      zoomGoal = std::clamp(n, std::ceil(minZoom * k), std::ceil(minZoom * k) + ZOOM_STEPS) / k;   // fully out, and two steps in (as on the world map)
    }
    Vector2 after = GetScreenToWorld2D(mouse, { cam.offset, camGoal, 0, zoomGoal });
    camGoal = Vector2Add(camGoal, Vector2Subtract(before, after));
  }
  if (IsKeyPressed(KEY_LEFT_BRACKET)) brush = std::max(8.0f, brush / 1.2f);
  if (IsKeyPressed(KEY_RIGHT_BRACKET)) brush = std::min(220.0f, brush * 1.2f);
  zoomGoal = std::max(zoomGoal, coverZoom());   // (window resized)
  float hw = GetScreenWidth() * 0.5f / zoomGoal, hh = GetScreenHeight() * 0.5f / zoomGoal;
  camGoal.x = hw * 2 >= map.W ? map.W / 2 : std::clamp(camGoal.x, hw, map.W - hw);
  camGoal.y = hh * 2 >= map.H ? map.H / 2 : std::clamp(camGoal.y, hh, map.H - hh);
  cam.target = panBtn && dragging ? camGoal : damp(cam.target, camGoal, 14, dt);
  cam.target.x = hw * 2 >= map.W ? map.W / 2 : std::clamp(cam.target.x, hw, map.W - hw);
  cam.target.y = hh * 2 >= map.H ? map.H / 2 : std::clamp(cam.target.y, hh, map.H - hh);
  cam.zoom = zoomGoal;   // no in-between (blurry) scales
}

void WorldScene::playInput() {
  if (devUi) {   // developer keys (F1 bar open): a new random level, lights reset, damage at the cursor (Shift: kill)
    if (IsKeyPressed(KEY_R)) newLevel(hash64(seed + 1));
    if (IsKeyPressed(KEY_X)) resetLights();
    if (IsKeyPressed(KEY_K)) enemies.smite(mouseW, 46, IsKeyDown(KEY_LEFT_SHIFT) ? 1.0f : 0.34f);
  }
  if (IsKeyPressed(KEY_N)) sendWave();
  view.hoverOn = !uiHot && mouseW.x > 0 && mouseW.x < map.W && mouseW.y > 0 && mouseW.y < map.H;
  view.hover = mouseW;
  bool clear = true;
  for (auto& s : view.sources) if (groundDist(s.pos, mouseW) < 30) clear = false;
  view.hoverValid = view.hoverOn && clear && map.buildable(mouseW, 12) && isLit(view.sources, mouseW);
  towerInput();
  if (campaignLevel || hoverSite >= 0 || menuSite >= 0 || selTower >= 0) view.hoverOn = false;   // the lantern ghost only in the sandbox, off the sites
  if (uiHot || ui::mouseConsumed()) return;
  if (!campaignLevel && hoverSite < 0 && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && view.hoverValid) { view.sources.push_back({ mouseW, 3.3f * TW, false }); fx.bloom(mouseW, map); }
  if (IsMouseButtonReleased(MOUSE_BUTTON_RIGHT) && !dragging)
    for (size_t i = 1; i < view.sources.size(); i++) if (groundDist(view.sources[i].pos, mouseW) < 24) { view.sources.erase(view.sources.begin() + i); break; }
}

// ---------------------------------------------------------------- render
// Every style on the map (and the one being placed) needs its 3D sheets; unpicked styles are
// generated on first use.
void WorldScene::ensureArt() {
  bool changed = false;
  for (auto& pr : map.props) changed |= art.ensure(pr.el, pr.style);
  changed |= art.ensure(Element::Heart, map.heartStyle);
  changed |= art.ensure(Element::Lantern, map.lanternStyle);
  changed |= art.ensure(Element::Rift, map.riftStyle);
  if (editMode && tool == Tool::Place && placeEl != Element::COUNT) for (int s = 0; s < VARIANTS; s++) changed |= art.ensure(placeEl, s);   // thumbnails
  if (changed) { R.atlas.upload(); static int n = 0; if (++n % 50 == 0) std::printf("atlas uploads: %d\n", n); }
}

void WorldScene::render(float alpha) {
  renderScene(alpha);
  if (!gfx.emberCursor || introOn || logoStage) return;
  // the ember cursor (settings, for fun): sparks shed by the cursor drift up and fade
  struct Spark { Vector2 p, v; float life; };
  static Spark sp[48]; static int n = 0; static Vector2 last = GetMousePosition();
  const float dt = GetFrameTime(); const Vector2 m = GetMousePosition();
  const float moved = Vector2Distance(m, last);
  for (int k = 0; k < std::min(4, (int)(moved / 6) + (GetRandomValue(0, 9) == 0)); k++) {
    Spark& s = sp[n++ % 48];
    s.p = Vector2Lerp(last, m, GetRandomValue(0, 100) / 100.0f); s.v = { GetRandomValue(-20, 20) * 1.0f, -GetRandomValue(20, 60) * 1.0f }; s.life = 1;
  }
  last = m;
  BeginBlendMode(BLEND_ADDITIVE);
  for (Spark& s : sp) {
    if (s.life <= 0) continue;
    s.life -= dt * 1.4f; s.p = Vector2Add(s.p, Vector2Scale(s.v, dt)); s.v.x *= 0.96f;
    const float a = std::max(0.0f, s.life), z = std::max(2.0f, (float)pui::P() * (a > 0.6f ? 1.0f : 0.67f));
    DrawRectangle((int)s.p.x, (int)s.p.y, (int)z, (int)z, { 255, (unsigned char)(120 + 100 * a), (unsigned char)(50 * a), (unsigned char)(255 * a) });
  }
  EndBlendMode();
}

void WorldScene::renderScene(float alpha) {
  if (std::getenv("EW_PROF") && ++profN % 120 == 0) { std::printf("cpu: fx %.2f  submit %.2f  end %.2f  ui %.2f ms | gpu: meadow %.2f  gbuffer %.2f  frame %.2f ms\n", profT[0] * 1000 / 120, profT[1] * 1000 / 120, profT[2] * 1000 / 120, profT[3] * 1000 / 120, gpu::ms(0), gpu::ms(1), gpu::ms(0) + gpu::ms(1) + gpu::ms(2)); for (double& v : profT) v = 0; }
  if (introOn) { intro.draw(); return; }
  if (logoStage == 1) { ClearBackground({ 10, 7, 12, 255 }); return; }
  if (logoStage == 2) {   // the game's logo intro; at the end the title screen fades in round it
    ui::beginFrame();
    if (logoIntro.handoff() > 0) { uiT += GetFrameTime(); drawHome(); }
    logoIntro.draw();
    return;
  }
  struct FadeOver {   // after the intro, the first screen fades in from black
    float a;
    ~FadeOver() { if (a > 0) DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), { 10, 7, 12, (unsigned char)(255 * a) }); }
  } fadeOver{ fadeIn };
  if (booting) {
    static const char* WHAT[] = { "Painting the meadow", "Waking the Gloamlings", "Raising the keeps", "Growing the trees" };
    const float p = artProgress();
    bootFrame(p, WHAT[std::min(3, (int)(p * 4))]);
    return;
  }
  ui::beginFrame();
  ui::setDark(world == World::Dark ? 1.0f : 0.0f);   // in a level the UI is its world's; the map screens follow the view
  uiT += GetFrameTime();
  {   // the blurred backdrop lives while the pause menu or a gem screen is up
    const bool blurred = (screen == Screen::Level && (paused || (!editMode && levelOver()))) || (screen == Screen::Map && (heroesOpen || upgradesOpen || bestiaryOpen || settingsOpen));
    if (!blurred) releaseBlur();
  }
  if (const char* dl = std::getenv("EW_LOADING"); dl && !pendingLevel) { pendingLevel = std::atoi(dl); drawLoading(); pendingLevel = 0; return; }   // dev: hold the loading screen (level number) for a capture
  const bool loading = pendingLevel && stageLoadOn();   // staged reveal: scene renders, dressed by drawLoadReveal
  if (pendingLevel && (!loading || screen != Screen::Level)) { drawLoading(); return; }
  if (screen == Screen::Home) { drawHome(); if (settingsOpen) drawSettings(); return; }
  if (screen == Screen::Map) { drawMapUi(); if (modalLevel) drawLevelModal(); if (heroesOpen) drawHeroes(); if (upgradesOpen) drawUpgrades(); if (bestiaryOpen) drawBestiary(); if (settingsOpen) drawSettings(); return; }
  ensureArt();
  const float rv = loading ? revealT : 1e9f;   // the live build's clock
  const bool envReady = rv >= RV_LIGHT;         // the hero, plots and the rest come with the lights
  view.reveal = rv;
  revealHeads.clear();
  if (loading && rv >= 0) {   // the road draws itself in behind an ember; the grass sprouts after it
    const float f = std::clamp((rv - RV_PATH) / (RV_GRASS - RV_PATH - 0.2f), 0.0f, 1.0f), e = f * f * (3 - 2 * f);
    auto& hid = ground.layer.hidden; hid.clear();
    float widest = 0; for (auto& w : map.widen) widest = std::max(widest, w.z);
    ground.layer.hideHalf = map.roadHalf + 1 + std::min(widest, 40.0f) * 0.5f;   // the road itself (its verges come with the land)
    auto cover = [&](const std::vector<Vector2>& L, bool head) {   // the part of L past e of its length
      if (L.size() < 2) return;
      if (e <= 0) { hid.push_back(L); return; }
      if (e >= 1) return;
      float T = 0; for (size_t i = 1; i < L.size(); i++) T += Vector2Distance(L[i - 1], L[i]);
      float at = T * e, acc = 0;
      for (size_t i = 1; i < L.size(); i++) {
        const float l = Vector2Distance(L[i - 1], L[i]);
        if (acc + l >= at) {
          const Vector2 c = Vector2Lerp(L[i - 1], L[i], l > 0 ? (at - acc) / l : 0);
          std::vector<Vector2> rest = { c }; rest.insert(rest.end(), L.begin() + i, L.end()); hid.push_back(rest);
          if (head) revealHeads.push_back(c);
          return;
        }
        acc += l;
      }
    };
    cover(map.roadLine, true);
    for (auto& b : map.branches) cover(b.line, true);
    cover(map.roadLead, false); cover(map.roadTail, false);
    for (auto& r : map.roadRuns) cover(r, false);
    if (e < 1) for (const Vector2 h : map.hearts()) hid.push_back({ { h.x - 46, h.y }, { h.x + 46, h.y } });   // the plaza waits for the road
    const float g = std::clamp((rv - RV_GRASS) / 1.2f, 0.0f, 1.0f);
    ground.meadow.grow = g; ground.layer.reedsOn = g > 0.6f;
  } else if (!loading) { ground.layer.hidden.clear(); ground.meadow.grow = 1; ground.layer.reedsOn = true; }
  if (loading) view.hoverOn = false;
  view.time = simT + alpha * App::SIM_DT;
  enemies.riftOpen(view.riftOpen);
  {   // the Heartflame's shown health eases toward the real one (each blow visible as a step), flares when struck
    float rdt = std::min(GetFrameTime(), 0.05f);
    float target = maxLives > 0 ? std::max(0, lives) / (float)maxLives : 1;
    heartShown += (target - heartShown) * std::min(1.0f, rdt * 1.4f);
    heartFlash = std::max(0.0f, heartFlash - rdt * 2.2f);
    view.heartHp = fx.heartHp = heartShown;
    view.heartFlash = heartFlash;
    view.heartOut = heartOutT >= 0 ? std::clamp(heartOutT / 1.6f, 0.0f, 1.0f) : 0;
  }
  view.camTarget = cam.target;
  {
    Vector2 a = GetScreenToWorld2D({ 0, 0 }, cam), b = GetScreenToWorld2D({ (float)GetScreenWidth(), (float)GetScreenHeight() }, cam);
    view.visible = { a.x, a.y, b.x - a.x, b.y - a.y };
  }
  R.begin(cam, view.time);
  R.ground(loading && (ground.busy() || rv < 0) ? &emptyGround : &ground.layer);   // painting: no ground yet
  const Lighting keepEnv = R.env;
  // Weather mood: rain dims and cools the sun (softer shadows, more haze), snow brightens and
  // cools the ambient, ash fall turns the light warm, low and hazy.
  // Time of day (light world: a full cycle; the dark world is a perpetual moonlit night whose moon
  // waxes and wanes gently). Lamps and the Heartflame swell as the light fails.
  float night = 0;
  if (world == World::Light) {
    float sunUp = std::sin((dayClock - 0.25f) * TAU);                 // -1 midnight .. 1 noon
    float day = smooth(-0.18f, 0.3f, sunUp), golden = smooth(0.45f, 0.05f, std::abs(sunUp)) * smooth(-0.2f, 0.05f, sunUp);
    night = 1 - day;
    Col dawn = { 1.0f, 0.55f, 0.32f, 1 };
    R.env.sun = scale(mix(R.env.sun, dawn, golden * 0.7f), 0.08f + 0.92f * day);
    R.env.skyAmb = mix({ 0.07f, 0.09f, 0.2f, 1 }, mix(R.env.skyAmb, { 0.6f, 0.45f, 0.5f, 1 }, golden * 0.4f), day);
    R.env.groundAmb = mix({ 0.05f, 0.05f, 0.1f, 1 }, R.env.groundAmb, day);
    R.env.haze = mix({ 0.16f, 0.18f, 0.32f, 1 }, mix(R.env.haze, { 1.0f, 0.7f, 0.55f, 1 }, golden * 0.5f), day);
    R.env.sunShadowAlpha *= 0.35f + 0.65f * day;
    R.env.bloom += night * 0.15f;
    R.env.exposure *= 1 + night * 0.15f;
  } else {
    float moon = 0.8f + 0.2f * std::sin(dayClock * TAU);
    R.env.sun = scale(R.env.sun, moon);
    night = 1;
  }
  view.lightK = 1 + night * 0.35f;
  fx.night = night;
  fx.gloam = R.env.gloam && !editMode;
  {   // grass parts around the cursor and anything pressing through it
    int n = 0;
    if (!uiHot && mouseW.x > -OUTER_X && mouseW.x < map.W + OUTER_X) ground.tufts.push[n++] = { mouseW.x, mouseW.y, 30, 0.7f };
    for (const FirePatch& f : towers.fires)   // molten slag lies flat on the grass and presses it down
      if (f.slag && n < 8) ground.tufts.push[n++] = { f.pos.x, f.pos.y, f.radius * 1.15f, std::min(1.0f, f.life / 1.5f) };
    n += enemies.pushers(ground.tufts.push + n, 12 - n);
    n += fx.pushers(ground.tufts.push + n, 16 - n);
    ground.tufts.pushCount = n;
    for (int k = 0; k < n; k++) ground.meadow.push[k] = ground.tufts.push[k];
    ground.meadow.pushCount = n;
  }
  // Water reflections: ponds, and puddles when it rains.
  R.env.waterCount = 0;
  for (auto& pd : map.ponds) if (R.env.waterCount < 32) R.env.water[R.env.waterCount++] = { pd.c.x, pd.c.y, pd.rx, pd.ry };
  if (map.weather == Weather::Rain && gfx.weather) for (auto& pz : puddles) if (R.env.waterCount < 32) R.env.water[R.env.waterCount++] = pz;
  R.env.wetness = map.weather == Weather::Rain ? 1.0f : 0.0f;
  if (!bloomOn) R.env.bloom = 0;
  if (world == World::Light && screen == Screen::Level) switch (map.biome) {   // each realm's own light (the world map's look)
    case Biome::Forest:    // green-gold light through the canopy, a green haze in the shade
      R.env.sun = scale(mix(R.env.sun, { 1.0f, 0.93f, 0.72f, 1 }, 0.4f), 0.92f); R.env.skyAmb = mix(R.env.skyAmb, { 0.36f, 0.5f, 0.42f, 1 }, 0.5f);
      R.env.haze = mix(R.env.haze, { 0.52f, 0.66f, 0.56f, 1 }, 0.6f); R.env.hazeAmt += 0.05f; break;
    case Biome::Downs:     // clear, cool and still
      R.env.sun = mix(R.env.sun, { 0.94f, 0.96f, 0.98f, 1 }, 0.45f); R.env.skyAmb = mix(R.env.skyAmb, { 0.5f, 0.57f, 0.68f, 1 }, 0.5f);
      R.env.haze = mix(R.env.haze, { 0.74f, 0.82f, 0.88f, 1 }, 0.6f); R.env.saturation *= 0.9f; break;
    case Biome::Heights: { // the light thins: a low warm sun, a violet sky, deeper toward the dark world (21 → 25)
      const float d = std::clamp((campaignLevel - 21) / 4.0f, 0.0f, 1.0f);
      R.env.sun = scale(mix(R.env.sun, { 1.0f, 0.66f, 0.46f, 1 }, 0.35f + 0.25f * d), 0.95f - 0.2f * d);
      R.env.skyAmb = mix(R.env.skyAmb, { 0.44f, 0.42f, 0.62f, 1 }, 0.45f + 0.25f * d);
      R.env.haze = mix(R.env.haze, { 0.78f, 0.62f, 0.62f, 1 }, 0.55f); R.env.hazeAmt += 0.06f + 0.06f * d; R.env.saturation *= 0.88f; break; }
    default: break;
  }
  if (gfx.weather) switch (map.weather) {
    case Weather::Rain:
      R.env.sun = scale(mix(R.env.sun, { 0.7f, 0.78f, 0.95f, 1 }, 0.5f), 0.5f); R.env.skyAmb = scale(mix(R.env.skyAmb, { 0.45f, 0.5f, 0.62f, 1 }, 0.4f), 0.95f);
      R.env.saturation *= 0.82f; R.env.hazeAmt += 0.12f; R.env.sunShadowAlpha *= 0.45f; break;
    case Weather::Snow:
      R.env.sun = mix(R.env.sun, { 0.85f, 0.9f, 1.0f, 1 }, 0.6f); R.env.skyAmb = scale(mix(R.env.skyAmb, { 0.7f, 0.76f, 0.9f, 1 }, 0.5f), 1.15f);
      R.env.saturation *= 0.75f; R.env.hazeAmt += 0.1f; break;
    case Weather::Ash:
      R.env.sun = scale(mix(R.env.sun, { 1.0f, 0.6f, 0.35f, 1 }, 0.5f), 0.65f); R.env.haze = mix(R.env.haze, { 0.55f, 0.48f, 0.45f, 1 }, 0.6f);
      R.env.hazeAmt += 0.14f; R.env.saturation *= 0.85f; break;
    default: break;
  }
  const bool gloam = R.env.gloam;
  if (editMode) R.env.gloam = false;   // edit in daylight; the Gloam shows in Play
  { double q0 = GetTime(); submitWorld(R, map, art, view); profT[1] += GetTime() - q0; }
  if (envReady) {   // environment stage of the reveal (pendingLevel input is still gated in frame())
  fx.submit(R, art, view.time);
  enemies.submit(R, art.enemies, view.time);
  if (!editMode) { hero.submit(R, art.heroes, art.towers, view.time); aide.submit(R, art.heroes, art.towers, view.time); }
  if (!editMode && art.fx.ok) {   // build sites: a flagstone plot where no tower stands; a glowing ring on hover / selection
    for (int i = 0; i < (int)map.sites.size(); i++) {
      if (towers.onSite(i) >= 0) continue;
      DrawItem s; s.sprite = art.fx.site; s.pos = map.sites[i]; s.depth = depthAt(map.sites[i].y) - 1; s.layer = LAYER_DECAL; R.draw(s);
      if (i == hoverSite || i == menuSite) {
        DrawItem g; g.sprite = art.fx.siteRing; g.pos = map.sites[i]; g.depth = depthAt(map.sites[i].y) - 0.9f; g.layer = LAYER_OVERLAY;   // over trees and grass
        g.tint = { 255, 255, 255, (unsigned char)(170 + 70 * std::sin(view.time * 5)) }; R.draw(g);
      }
    }
    if (selTower >= 0 && selTower < (int)towers.list.size()) {
      DrawItem g; g.sprite = art.fx.siteRing; g.pos = towers.list[selTower].pos; g.depth = depthAt(g.pos.y) - 0.9f; g.layer = LAYER_DECAL; g.scale = 1.15f; R.draw(g);
    }
    if (hoverTower >= 0 && hoverTower < (int)towers.list.size()) {   // the hovered tower: a warm light behind it, and its ground lit
      const Vector2 p = towers.list[hoverTower].pos;
      R.light({ { p.x, p.y - 14 }, 70, 170, { 1.0f, 0.78f, 0.45f, 1 }, 0.9f + 0.15f * std::sin(view.time * 4), false });
      DrawItem g; g.sprite = art.fx.siteRing; g.pos = p; g.depth = depthAt(p.y) - 0.9f; g.layer = LAYER_DECAL; g.scale = 1.15f;
      g.tint = { 255, 255, 255, 150 }; R.draw(g);
    }
  }
  towers.submit(R, art.towers, view.time, view.lightK);
  }   // envReady
  // Placement preview (ghost) in Edit mode
  if (editMode && !uiHot && tool == Tool::Place && !scatter) {
    if (placeEl != Element::COUNT) {
      Prop ghost; ghost.el = placeEl; ghost.style = (uint8_t)placeStyle; ghost.variant = 1; ghost.pos = mouseW; ghost.dir = (int8_t)(placeDir >= 0 ? placeDir : 0);
      submitProp(R, art, ghost, view.time, 150);
    }
  }
  { double q0 = GetTime(); R.end(); rlDrawRenderBatchActive(); profT[2] += GetTime() - q0; }
  R.env = keepEnv;
  R.env.gloam = gloam;
  if (!editMode && envReady) { enemies.drawBars(cam); hero.drawOverlay(cam, mouseW); aide.drawOverlay(cam, mouseW); }
  if (editMode) drawEditorOverlay();
  if (devUi || editMode) { double q0 = GetTime(); drawUi(); profT[3] += GetTime() - q0; }
  drawStatus();
  if (paused && !editMode) {   // the pause menu: the scene behind it caught once and blurred
    if (!blurTex.id) captureBlur();
    drawBlur(0.22f);
    drawPause();
    return;
  }
  if (!editMode && levelOver()) {   // the level's end: the scene caught once and blurred under the result
    if (!blurTex.id) captureBlur();
    drawBlur(0.12f);
    drawResult();
    return;
  }
  resultT = 0;
  const bool uiReady = rv >= RV_UI;   // the interface comes last
  if (!editMode && uiReady) { drawEntranceMarkers(); drawTowerUi(); drawHud(); drawWaveBanner(); }
  if (!editMode && uiReady) drawStoryCard();   // the guiding lines along the bottom (drawLines) are not shown
  drawPause();
  if (loading) drawLoadReveal();
}

bool WorldScene::button(Rectangle r, const char* label, bool active, bool enabled) {
  bool hot = enabled && CheckCollisionPointRec(mouse, r);
  DrawRectangleRounded(r, 0.25f, 6, hot ? UI_BG_HOT : UI_BG);
  if (active) DrawRectangleRoundedLinesEx(r, 0.25f, 6, 1.5f, UI_GOLD);
  int fs = 14, tw = (int)ui::measure(label, fs).x;
  ui::drawText(label, (int)(r.x + (r.width - tw) / 2), (int)(r.y + (r.height - fs) / 2), fs, enabled ? (active ? UI_GOLD : UI_TEXT) : UI_DIM);
  const bool clicked = hot && IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
  if (clicked) sound::playVar("ui_click", 3, 0.9f);
  return clicked;
}

void WorldScene::drawUi() {
  const int SW = GetScreenWidth();
  if (editMode) drawEditBar();
  // ---- Top bar (developer: F1)
  float x = 10;
  if (!editMode) {
  auto top = [&](const char* label, float w, bool active = false) { Rectangle r = { x, 6, w, 26 }; x += w + 4; return button(r, label, active); };
  if (top("Edit  (Tab)", 100, editMode)) editMode = true;
  x += 10;
  if (top("New", 50)) { commit(); map.blank(world, world == World::Dark ? darkSel : lightSel); rebuild(true); resetLights(); }
  if (top("Generate", 80)) newLevel(hash64(seed + 1));
  if (top("Save", 50)) saveLevelNow();
  if (top("Load", 50)) {
    showLoad = !showLoad;
    levelFiles.clear();
    if (std::filesystem::exists("levels"))
      for (auto& e : std::filesystem::directory_iterator("levels")) if (e.path().extension() == ".ewl") levelFiles.push_back(e.path().string());
  }
  if (top("Undo", 50)) undo();
  if (top("Redo", 50)) redo();
  x += 10;
  if (top(world == World::Dark ? "World: Dark" : "World: Light", 100)) setWorld(world == World::Dark ? World::Light : World::Dark);
  x += 10;
  { static const char* PN[] = { "Low", "Medium", "High", "Custom" };
    if (top(TextFormat("Graphics: %s", PN[std::clamp(gfx.preset, 0, 3)]), 136, showGfx)) showGfx = !showGfx; }
  if (top(TextFormat("Biome: %s", biome(map.biome).name.c_str()), 168)) { map.biome = (Biome)(((int)map.biome + 1) % BIOMES); newLevel(seed); }
  if (top(TextFormat("Snow: %d", snowLevel), 70, snowLevel > 0)) { snowLevel = (snowLevel + 1) % 4; setWorld(world); }
  if (top("Gloam", 60, R.env.gloam)) R.env.gloam = !R.env.gloam;
  if (!editMode && top(TextFormat("Wave (N)  %d", enemies.count()), 104)) sendWave();
  if (!editMode) { ui::drawText(TextFormat("Embers %d   Kills %d   Leaked %d", enemies.embers, enemies.kills, enemies.leaked), (int)x + 8, 12, 14, UI_GOLD); }
  { const char* tn = world == World::Dark ? "Night" : dayClock < 0.2f || dayClock > 0.82f ? "Night" : dayClock < 0.32f ? "Dawn" : dayClock < 0.68f ? "Day" : "Dusk";
    if (top(TextFormat("Time: %s", tn), 96, gfx.timeOfDay)) dayClock = std::fmod(dayClock + 0.125f, 1.0f); }
  if (top(TextFormat("Weather: %s", weatherName(map.weather)), 120, map.weather != Weather::Clear)) map.weather = (Weather)(((int)map.weather + 1) % (int)Weather::COUNT);
  }

  // ---- Graphics panel
  if (showGfx) {
    Rectangle box = { 380, 40, 330, 430 };
    DrawRectangleRounded(box, 0.06f, 6, UI_BG);
    ui::drawText("Graphics", (int)box.x + 14, (int)box.y + 10, 16, UI_GOLD);
    float bx = box.x + 14, by = box.y + 38;
    static const char* PN[] = { "Low", "Medium", "High" };
    for (int i = 0; i < 3; i++) if (button({ bx + i * 102, by, 96, 26 }, PN[i], gfx.preset == i)) { int old = gfx.grass, olds = gfx.surroundings; gfx.applyPreset(i); applyGfx(old != gfx.grass || olds != gfx.surroundings); }
    by += 40;
    auto toggle = [&](const char* label, bool& v) { if (button({ bx, by, 300, 24 }, TextFormat("%s: %s", label, v ? "on" : "off"), v)) { v = !v; gfx.preset = GfxSettings::Custom; applyGfx(false); } by += 28; };
    auto level = [&](const char* label, int& v, const char* const* names, bool ground) { if (button({ bx, by, 300, 24 }, TextFormat("%s: %s", label, names[v]), v > 0)) { v = (v + 1) % 3; gfx.preset = GfxSettings::Custom; applyGfx(ground); } by += 28; };
    static const char* LMH[] = { "low", "medium", "high" };
    static const char* PART[] = { "off", "reduced", "full" };
    toggle("Pixel art", gfx.pixel); toggle("Sun shadows", gfx.shadows); toggle("Contact shadows", gfx.contact);
    toggle("Bloom", gfx.bloom); toggle("Tilt-shift blur", gfx.tilt); toggle("Water reflections", gfx.reflections);
    toggle("Weather effects", gfx.weather); toggle("Time of day", gfx.timeOfDay); toggle("Cel lighting", gfx.cel);
    level("Particles", gfx.particles, PART, false); level("Grass density", gfx.grass, LMH, true); level("Surroundings", gfx.surroundings, LMH, true);
  }

  // ---- Load list
  if (showLoad) {
    Rectangle box = { (float)SW / 2 - 180, 60, 360, 40.f + 30 * std::max<size_t>(1, levelFiles.size()) };
    DrawRectangleRounded(box, 0.08f, 6, UI_BG);
    ui::drawText("Load level", (int)box.x + 14, (int)box.y + 10, 16, UI_GOLD);
    if (levelFiles.empty()) ui::drawText("No saved levels yet (Save writes levels/custom.ewl)", (int)box.x + 14, (int)box.y + 40, 14, UI_DIM);
    for (size_t i = 0; i < levelFiles.size(); i++)
      if (button({ box.x + 10, box.y + 36 + i * 30, box.width - 20, 26 }, levelFiles[i].c_str())) {
        Map m;
        if (m.load(levelFiles[i])) {
          commit();
          if (m.world != world) setWorld(m.world);
          map = m; rebuild(true); resetLights(); status = "Loaded " + levelFiles[i]; statusT = 3;
        }
        showLoad = false;
      }
    if (IsKeyPressed(KEY_ESCAPE)) showLoad = false;
  }
  if (editMode) drawEditPanels();
}

void WorldScene::drawStatus() {
  const int SH = GetScreenHeight();
  if (editMode) drawEditStatus();
  else if (devUi) ui::drawText("PLAY  Tab edit | wheel zoom, RMB drag pan | P pixel  B blur  L shadows  C cel  G gloam", 14, SH - 24, 14, { 255, 246, 228, 200 });
  if (statusT > 0) ui::drawText(status.c_str(), GetScreenWidth() / 2 - (int)ui::measure(status.c_str(), 16).x / 2, SH - 52, 16, UI_GOLD);
  if (!app.showDebug) return;
  auto& P = Profiler::get();
  DrawRectangle(GetScreenWidth() / 2 - 230, (int)TOP_H + 40, 460, 86, { 12, 10, 18, 190 });
  int x0 = GetScreenWidth() / 2 - 220, y = (int)TOP_H + 48;
  ui::drawText(TextFormat("FPS %d  frame %.2f ms  sprites %d  lights %d  atlas %d pages %.0f%%", GetFPS(), P.avgFrameMs, R.lastSprites, R.lastLights, R.atlas.pages(), R.atlas.fill() * 100), x0, y, 14, UI_TEXT); y += 18;
  ui::drawText(TextFormat("gbuffer %.2f  light %.2f  post %.2f ms   view %d", P.scopes[P_DRAW].avg, P.scopes[P_LIGHT].avg, P.scopes[P_POST].avg, R.debugView), x0, y, 14, UI_TEXT); y += 18;
  ui::drawText(TextFormat("seed %llx  gen %d tries %.1f ms  road %.0f px  props %d  ponds %d  fail L%d E%d S%d", (unsigned long long)seed, map.stats.attempts, map.stats.ms, map.stats.roadLen, (int)map.props.size(), (int)map.ponds.size(), map.stats.failLen, map.stats.failEdge, map.stats.failSelf), x0, y, 14, UI_TEXT); y += 18;
  ui::drawText(TextFormat("ground %.0f ms  tufts %d  particles %d  art %.0f ms", ground.paintMs, ground.tufts.count, fx.count(), art.paintMs), x0, y, 14, UI_TEXT);
}

} // namespace ew
