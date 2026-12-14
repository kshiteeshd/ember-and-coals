#include "game/heroes/hero_art.h"
#include "game/enemies/waves.h"
#include "game/campaign/campaign.h"
#include "game/ui/intro.h"
#include "game/ui/cursor.h"
#include "engine/app.h"
#include "game/tools/sprite_sheets.h"
#include <filesystem>
#include <cstdlib>
#include "game/scene/world_scene.h"
#include "game/ui/logo.h"
#include "game/towers/tower_art.h"
#include <string>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// Ask hybrid-graphics laptops (NVIDIA Optimus / AMD PowerXpress) for the discrete GPU instead of
// the integrated one.
#ifdef _WIN32
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

int main(int argc, char** argv) {
  ew::stamp("process start");
  // Dev runs stay out of the way: a --shot run opens behind other windows without focus (EW_BG=1
  // does the same for any run); export tools (--content, --sprites, ...) show no window at all.
  bool quiet = std::getenv("EW_BG") != nullptr, hidden = false;
  for (int i = 1; i < argc; i++) {
    if (!std::strncmp(argv[i], "--shot=", 7) || !std::strncmp(argv[i], "--simulate=", 11) || !std::strncmp(argv[i], "--plotcheck=", 12)) quiet = true;   // dev runs: behind, unfocused
    for (const char* t : { "--content=", "--enemies=", "--enemyanim=", "--sprites=", "--introsheet=", "--mortars=", "--towers=", "--logos=", "--heroes=", "--cursorpng=" })
      if (!std::strncmp(argv[i], t, std::strlen(t))) hidden = true;
  }
  int winW = 1600, winH = 900;
  for (int i = 1; i < argc; i++)
    if (!std::strncmp(argv[i], "--size=", 7)) std::sscanf(argv[i] + 7, "%dx%d", &winW, &winH);   // dev: the window size (e.g. --size=1920x1080)
  ew::App app(winW, winH, "Ember & Coals", quiet, hidden);
  ew::World world = ew::World::Light;
  for (int i = 1; i < argc; i++)
    if (!std::strcmp(argv[i], "--world=dark")) world = ew::World::Dark;
  for (int i = 1; i < argc; i++)
    if (!std::strncmp(argv[i], "--enemies=", 10)) {   // dev tool: the enemy collection (every kind x colour variant), then exit
      std::printf("enemies: %d sheets\n", ew::exportEnemyCollection(argv[i] + 10));
      return 0;
    }
  for (int i = 1; i < argc; i++)
    if (!std::strncmp(argv[i], "--enemyanim=", 12)) { std::printf("enemy anims: %d\n", ew::exportEnemyAnims(argv[i] + 12)); return 0; }   // dev tool: every frame of each kind
  for (int i = 1; i < argc; i++)
    if (!std::strncmp(argv[i], "--sprites=", 10)) {   // dev tool: export every pixel sprite sheet, then exit
      std::filesystem::create_directories(argv[i] + 10);
      std::printf("sprites: %d sheets\n", ew::exportSpriteSheets(argv[i] + 10));
      return 0;
    }
  for (int i = 1; i < argc; i++)
    if (!std::strncmp(argv[i], "--introsheet=", 13)) {   // dev tool: the intro's sprite sheet, then exit
      Image sh = ew::introart::buildSheet();
      ExportImage(sh, argv[i] + 13);
      UnloadImage(sh);
      return 0;
    }
  for (int i = 1; i < argc; i++)
    if (!std::strncmp(argv[i], "--cursorpng=", 12)) { ew::cursor::exportPreview(argv[i] + 12); return 0; }   // dev tool: the cursor's two poses, large
  for (int i = 1; i < argc; i++)
    if (!std::strncmp(argv[i], "--content=", 10)) { std::printf("content: %d\n", ew::exportContent(argv[i] + 10)); return 0; }
  for (int i = 1; i < argc; i++)
    if (!std::strncmp(argv[i], "--mortars=", 10)) { std::printf("mortars: %d designs\n", ew::exportMortarDesigns(argv[i] + 10)); return 0; }
  for (int i = 1; i < argc; i++)
    if (!std::strncmp(argv[i], "--heroes=", 9)) { ew::exportHeroSheets(argv[i] + 9); std::printf("heroes: sheet written\n"); return 0; }
  for (int i = 1; i < argc; i++)
    if (!std::strncmp(argv[i], "--towers=", 9)) {   // dev tool: the arrow tower design sheet, then exit
      std::printf("towers: %d designs\n", ew::exportTowerDesigns(argv[i] + 9));
      return 0;
    }
  for (int i = 1; i < argc; i++)
    if (!std::strncmp(argv[i], "--logos=", 8)) {   // dev tool: every logo design (base + level 1), then exit
      std::string dir = argv[i] + 8;
      std::filesystem::create_directories(dir);
      const int S = 4;
      std::vector<Image> tiles;
      int sw = 0, sh = 40;
      for (int bd = 0; bd < ew::logo::BODIES; bd++) {
        Image im = ew::logo::build(bd, 0);
        ImageResizeNN(&im, im.width * S, im.height * S);
        ExportImage(im, (dir + "/logo_body_" + std::to_string(bd) + ".png").c_str());
        sw = std::max(sw, im.width); sh += im.height + 70;
        tiles.push_back(im);
      }
      {   // the chosen body, dressed for level 1
        Image lv1 = ew::logo::build(ew::logo::Hand, 1);
        ImageResizeNN(&lv1, lv1.width * S, lv1.height * S);
        ExportImage(lv1, (dir + "/logo_hand_level1.png").c_str());
        UnloadImage(lv1);
      }
      Image sheet = GenImageColor(sw + 80, sh, { 24, 20, 30, 255 });
      int y = 40;
      for (size_t k = 0; k < tiles.size(); k++) {
        ImageDrawText(&sheet, TextFormat("%d  %s", (int)k + 1, ew::logo::bodyName((int)k)), 40, y, 30, { 240, 194, 122, 255 });
        y += 40;
        ImageDraw(&sheet, tiles[k], { 0, 0, (float)tiles[k].width, (float)tiles[k].height }, { (float)(40 + (sw - tiles[k].width) / 2), (float)y, (float)tiles[k].width, (float)tiles[k].height }, WHITE);
        y += tiles[k].height + 30;
        UnloadImage(tiles[k]);
      }
      ExportImage(sheet, (dir + "/logo_sheet.png").c_str());
      UnloadImage(sheet);
      return 0;
    }
  ew::WorldScene scene(app);
  scene.startWorld = world;
  if (argc == 1) scene.startScreen = ew::WorldScene::Screen::Home;   // a plain launch opens the title screen
  for (int i = 1; i < argc; i++) {
    if (!std::strncmp(argv[i], "--shot=", 7)) { app.capturePath = argv[i] + 7; if (!app.captureFrame) app.captureFrame = 90; }
    else if (!std::strncmp(argv[i], "--frames=", 9)) {   // N, or a,b,c (the last ends the run)
      const char* p = argv[i] + 9; int v[17]; int n = 0;
      while (*p && n < 17) { v[n++] = std::atoi(p); while (*p && *p != ',') p++; if (*p == ',') p++; }
      app.captureFrame = v[n - 1];
      for (int k = 0; k + 1 < n && k < 16; k++) app.captureMore[app.captureMoreN++] = v[k];
    }
    else if (!std::strncmp(argv[i], "--seed=", 7)) scene.startSeed = std::strtoull(argv[i] + 7, nullptr, 16);
    else if (!std::strncmp(argv[i], "--view=", 7)) scene.startView = std::atoi(argv[i] + 7);
    else if (!std::strcmp(argv[i], "--debug")) app.showDebug = true;
    else if (!std::strcmp(argv[i], "--dev")) scene.devUi = true;
    else if (!std::strcmp(argv[i], "--story")) scene.forceStory = true;
    else if (!std::strcmp(argv[i], "--intro")) scene.forceIntro = true;
    else if (!std::strcmp(argv[i], "--nointro")) scene.noIntro = true;
    else if (!std::strcmp(argv[i], "--savelevel")) scene.startSaveLevel = true;
    else if (!std::strcmp(argv[i], "--nogloam")) scene.startGloam = false;
    else if (!std::strcmp(argv[i], "--edit")) scene.startEdit = true;
    else if (!std::strcmp(argv[i], "--edittest")) scene.startEditTest = true;
    else if (!std::strcmp(argv[i], "--wavereport")) {   // every designed level's waves: size, threat, length
      for (int k = 0; k < ew::ENEMY_KINDS; k++) { const ew::EnemyDef& d = ew::enemyDef((ew::EnemyKind)k); std::printf("%-13s hp %5.0f  speed %4.0f  armour %.2f  threat %3d  spacing %.2fs\n", d.name, d.hp, d.speed, d.armor, ew::threatOf((ew::EnemyKind)k), ew::defaultSpacing((ew::EnemyKind)k)); }
      for (int n = 1; n <= 50; n++) if (const ew::LevelDesign* d = ew::levelDesign(n)) {
        ew::LevelPlan p = ew::planFor(*d);
        std::printf("\nLevel %d %s  (%s)  build %.0fs breather %.0fs\n", n, d->name, p.source.c_str(), p.build, p.breather);
        for (int w = 0; w < p.waves; w++) {
          ew::WavePlan wp = ew::generateWave(p, w, 2);
          int c = 0; for (int k = 0; k < ew::ENEMY_KINDS; k++) c += wp.count[k];
          std::printf("  %d %-26s foes %3d  threat %4d  lasts %5.1fs\n", w + 1, wp.name.c_str(), c, wp.threat, wp.duration);
        }
      }
      return 0;
    }
    else if (!std::strcmp(argv[i], "--exportwaves")) {   // write levels/waves/level_NN.waves from the code's waves (never over a file)
      std::filesystem::create_directories(std::filesystem::path(ew::wavesPath(1)).parent_path());
      for (int n = 1; n <= 50; n++) if (const ew::LevelDesign* d = ew::levelDesign(n)) {
        const std::string path = ew::wavesPath(n);
        if (std::filesystem::exists(path)) { std::printf("kept %s\n", path.c_str()); continue; }
        ew::LevelPlan p = ew::planFor(*d);
        ew::saveWaveFile(path, p, TextFormat("Level %d: %s", n, d->name));
        std::printf("wrote %s\n", path.c_str());
      }
      return 0;
    }
    else if (!std::strncmp(argv[i], "--edittool=", 11)) { scene.startEdit = true; scene.startTool = std::atoi(argv[i] + 11); const char* d = std::strchr(argv[i] + 11, (int)46); if (d) scene.startSub = std::atoi(d + 1); }
    else if (!std::strncmp(argv[i], "--pixel=", 8)) scene.startPixel = (float)std::atof(argv[i] + 8);
    else if (!std::strncmp(argv[i], "--font=", 7)) scene.fontOverride = std::atoi(argv[i] + 7);
    else if (!std::strncmp(argv[i], "--zoom=", 7)) scene.startZoom = (float)std::atof(argv[i] + 7);
    else if (!std::strncmp(argv[i], "--level=", 8)) scene.startLevel = argv[i] + 8;
    else if (!std::strcmp(argv[i], "--focus=pond")) scene.startFocusPond = true;
    else if (!std::strcmp(argv[i], "--focus=junction")) scene.startFocus = 1;
    else if (!std::strcmp(argv[i], "--focus=junction2")) { scene.startFocus = 1; scene.startFocusIdx = 1; }
    else if (!std::strcmp(argv[i], "--focus=heart")) scene.startFocus = 2;
    else if (!std::strcmp(argv[i], "--focus=hero")) scene.startFocus = 9;   // follows the hero (with --zoom)
    else if (!std::strcmp(argv[i], "--focus=road")) scene.startFocus = 3;
    else if (!std::strcmp(argv[i], "--focus=rift")) scene.startFocus = 4;
    else if (!std::strcmp(argv[i], "--focus=bridge")) scene.startFocus = 5;
    else if (!std::strcmp(argv[i], "--focus=coast")) scene.startFocus = 6;
    else if (!std::strcmp(argv[i], "--focus=cliff")) scene.startFocus = 7;
    else if (!std::strcmp(argv[i], "--focus=lake")) scene.startFocus = 8;
    else if (!std::strcmp(argv[i], "--noprops")) scene.startNoProps = true;
    else if (!std::strcmp(argv[i], "--wave")) scene.startWave = true;
    else if (!std::strcmp(argv[i], "--home")) scene.startScreen = ew::WorldScene::Screen::Home;
    else if (!std::strcmp(argv[i], "--map")) scene.startScreen = ew::WorldScene::Screen::Map;
    else if (!std::strcmp(argv[i], "--heroscreen")) { scene.startScreen = ew::WorldScene::Screen::Map; scene.startSheet = 1; }
    else if (!std::strcmp(argv[i], "--upgradescreen")) { scene.startScreen = ew::WorldScene::Screen::Map; scene.startSheet = 2; }
    else if (!std::strcmp(argv[i], "--bestiary")) { scene.startScreen = ew::WorldScene::Screen::Map; scene.startSheet = 3; }
    else if (!std::strncmp(argv[i], "--mapx=", 7)) { scene.startScreen = ew::WorldScene::Screen::Map; scene.startMapX = (float)std::atof(argv[i] + 7); }
    else if (!std::strncmp(argv[i], "--card=", 7)) { scene.startScreen = ew::WorldScene::Screen::Map; scene.startModal = std::atoi(argv[i] + 7); }
    else if (!std::strncmp(argv[i], "--play=", 7)) scene.startPlay = std::atoi(argv[i] + 7);
    else if (!std::strncmp(argv[i], "--biome=", 8)) scene.startBiome = ew::biomeFromKey(argv[i] + 8);
    else if (!std::strcmp(argv[i], "--editmap")) { scene.startScreen = ew::WorldScene::Screen::Map; scene.startEditMap = true; }
    else if (!std::strncmp(argv[i], "--lives=", 8)) scene.startLives = std::atoi(argv[i] + 8);
    else if (!std::strncmp(argv[i], "--autobuild=", 12)) scene.startAutoBuild = std::atoi(argv[i] + 12);
    else if (!std::strcmp(argv[i], "--select")) scene.startSelect = true;
    else if (!std::strncmp(argv[i], "--snow=", 7)) scene.snowLevel = std::atoi(argv[i] + 7) % 4;
    else if (!std::strncmp(argv[i], "--mode=", 7)) scene.mode = ew::modeFromKey(argv[i] + 7);
    else if (!std::strncmp(argv[i], "--simulate=", 11)) {   // balance bot: --simulate=1-25 (or one level)
      int a = 1, b = 0;
      if (std::sscanf(argv[i] + 11, "%d-%d", &a, &b) < 2) b = a;
      scene.simFrom = std::max(1, a); scene.simTo = std::max(scene.simFrom, b); scene.bot = true; scene.startPlay = scene.simFrom;
      app.timeScale = 40; app.maxSteps = 48;
      if (!std::getenv("EW_SLOWBOT")) app.turbo = true;   // flat out (EW_SLOWBOT=1: the old 40x, drawn every frame)
    }
    else if (!std::strncmp(argv[i], "--coins=", 8)) scene.startCoins = std::atoi(argv[i] + 8);
    else if (!std::strcmp(argv[i], "--buildmenu")) scene.startBuildMenu = true;
    else if (!std::strncmp(argv[i], "--plotcheck=", 12)) {   // every plot's clear ground and tent spot, levels a..b
      int a = 1, b = 0;
      if (std::sscanf(argv[i] + 12, "%d-%d", &a, &b) < 2) b = a;
      scene.startPlay = std::max(1, a); scene.plotCheckTo = std::max(a, b); scene.noIntro = true;
#ifdef _WIN32
      _putenv("EW_PLOTCHECK=1");
#endif
    }
    else if (!std::strncmp(argv[i], "--speed=", 8)) app.timeScale = (float)std::atof(argv[i] + 8);
    else if (!std::strcmp(argv[i], "--settings")) scene.startSettings = true;
    else if (!std::strcmp(argv[i], "--pause")) scene.startPause = true;
    else if (!std::strcmp(argv[i], "--autosmite")) scene.startAutoSmite = true;
    else if (!std::strcmp(argv[i], "--hittest")) scene.startHitTest = true;
    else if (!std::strncmp(argv[i], "--deathtest", 11)) scene.startDeathTest = argv[i][11] == '=' ? std::atoi(argv[i] + 12) : -1;   // dev: every kind killed at once (=0..5: one hit kind)   // dev: every enemy kind in a row, struck by every hit kind
    else if (!std::strncmp(argv[i], "--time=", 7)) scene.setStartClock((float)std::atof(argv[i] + 7));
    else if (!std::strncmp(argv[i], "--weather=", 10)) {
      const char* w = argv[i] + 10;
      scene.startWeather = !std::strcmp(w, "rain") ? 1 : !std::strcmp(w, "snow") ? 2 : !std::strcmp(w, "ash") ? 3 : !std::strcmp(w, "windy") ? 4 : 0;
    }
  }
  app.overlay = ew::cursor::draw;   // the hand cursor
  app.run(scene);
  return 0;
}
