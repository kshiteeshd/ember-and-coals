#pragma once
// The world scene: Play mode (explore the level, place lanterns, see the Gloam) and Edit mode
// (the level editor: draw the road, ponds, paint grass zones, place / scatter / erase every world
// element in any style, move the Heartflame and the rift, save / load levels).
#include "game/sound.h"
#include "game/heroes/heroes.h"
#include "engine/app.h"
#include "engine/render/renderer.h"
#include "game/art/art.h"
#include "game/fx/particles.h"
#include "game/overworld/overworld.h"
#include "game/enemies/waves.h"
#include "game/economy/economy.h"
#include "game/campaign/campaign.h"
#include <algorithm>
#include <cstring>
#include "game/scene/settings.h"
#include "game/ui/intro.h"
#include "game/ui/logo_intro.h"
#include "game/world/ground.h"
#include "game/world/map.h"
#include "game/world/world_view.h"
#include <atomic>
#include <string>
#include <thread>
#include <vector>

namespace ew {
void stamp(const char* what);   // EW_TIME=1 startup timing

class WorldScene : public Scene {
public:
  explicit WorldScene(App& app) : app(app) {}
  ~WorldScene() override { if (bootJob.joinable()) bootJob.join(); ground.shutdown(); R.shutdown(); sound::shutdown(); }
  void onEnter() override;
  void update(float dt) override;
  void frame(float realDt) override;
  void render(float alpha) override;
  void renderScene(float alpha);   // render() draws this, then the ember cursor
  void ensureArt();
  float snapZoom(float z) const;
  float coverZoom() const;

  // Start options (command line)
  uint64_t startSeed = 0;
  int startView = 0;
  bool startGloam = true, startEdit = false;
  int startTool = -1, startSub = 0;
  bool startEditTest = false;   // --edittest: sculpt a plateau, lay a river and a lake by the editor's calls (screenshot check)   // --edittool=N[.sub]: open the editor on tool N (1..9), sub-mode sub
  float startZoom = 0;
  float startPixel = -1;   // world px per art pixel (0 = off, < 0 = default)
  int fontOverride = -2;   // --font=N: UI type for this run (-1 pixel, 0..9 smooth faces; -2: settings)
  World startWorld = World::Light;
  std::string startLevel;
  int startWeather = -1;   // -1 = the level's own
  bool startFocusPond = false;
  int startFocus = 0, startFocusIdx = 0;
  bool startNoProps = false;   // test: no trees / objects
  bool startWave = false, startAutoSmite = false, startHitTest = false; int hitTestN = -1;
  int startDeathTest = -2; float deathT = 0; int deathN = 0;   // dev --deathtest[=hit]: -1 cycles the hit kinds
  float smiteT = 0;   // 1 junction, 2 heart
  enum class Screen { Home, Map, Level };
  Screen startScreen = Screen::Level;
  bool startSettings = false, startPause = false;
  int startModal = 0, startPlay = 0;
  Biome startBiome = Biome::Meadow;
  bool startEditMap = false;
  float startMapX = -1;   // --mapx=: the map screen opens scrolled here (art px)
  int startSheet = 0;   // --heroscreen / --upgradescreen / --bestiary
  int startLives = 0;   // test: begin with this much Heartflame health
  int startCoins = -1;
  int snowLevel = 0;   // 0 none .. 3 deep (Snow button / --snow=N)
  bool startBuildMenu = false;
  int startAutoBuild = 0;   // test: towers on every site (1-3: that level; 4: level 3 with each specialisation)
  bool startSelect = false;
  int plotCheckTo = 0;          // --plotcheck=a-b: build levels a..b, report their plots, quit
  void autoBuild();
  Mode mode = Mode::Normal;
  bool devUi = false;
  bool forceStory = false;    // --story: show the story card even when capturing         // the dev bar and key hints (F1, --dev; always in Edit mode)
  bool forceIntro = false, noIntro = false;   // --intro / --nointro
  bool startSaveLevel = false;                // --savelevel: write the opened level to its file
  float hudTop() const { return devUi || editMode ? 40.0f : 14.0f; }   // difficulty (--mode=casual|normal|veteran)
  // Balance bot (--simulate=A-B): plays campaign levels A..B at speed like a thoughtful player
  // (every tower, upgrade and specialisation, aiming, early calls, the hero; EW_BOT=casual plays
  // like a beginner) and logs every wave to balance.csv / balance_waves.csv, then quits.
  int simFrom = 0, simTo = 0;
  bool bot = false;

private:
  // front end: title screen, world map, settings, pause
  Screen screen = Screen::Level;
  Overworld overworld;
  bool settingsOpen = false, paused = false, loadingShown = false;
  float loadT = 0, loadStageT = 0;     // staged load reveal: total clock + time in the current stage
  int loadStageI = 0;                  // (unused: the live build below)
  float revealT = -1;                  // the live build: seconds into it once the land is painted (-1: painting); RV_* in world_view.h
  std::vector<Vector2> revealHeads;    // the embers drawing the roads in (world), this frame
  static constexpr float LOAD_STAGE_T = 1.1f;   // each stage gets this long (terrain also waits for the paint)
  GroundLayer emptyGround;             // bound while painting (no ground quad; the plain stage)
  bool stageLoadOn() const;            // EW_STAGELOAD=0 / capture / bot → the old hearth loading screen
  void drawLoadReveal();               // the staged reveal's screen-space dressing + card (world_menus.cpp)
  // the world map's gem screens (meta_screens.cpp): Tower Upgrades, the Hero Hall, the Enemy Encyclopedia
  bool heroesOpen = false, upgradesOpen = false, bestiaryOpen = false;
  int heroPage = 0, upPage = 0, bookPage = 0;
  void drawHeroes();
  void drawUpgrades();
  void drawBestiary();
  Rectangle sheet(const char* title, bool& back);
  std::string sheetMsg; float sheetMsgT = 0;
  void note(const std::string& s);
  // the blurred backdrop behind the pause menu and the gem screens: the screen, caught once and blurred
  Texture2D blurTex{};
  void captureBlur();
  void drawBlur(float darken);
  void releaseBlur();
  int modalLevel = 0, pendingLevel = 0, campaignLevel = 0;
  float uiT = 0;
  void startCampaign(int level);
  void drawHome();
  void drawSlots();   // the saves: their own screen
  void drawMapUi();
  void drawLevelModal();
  void drawSettings();
  void drawPause();
  float quickT = 0;   // the quick settings strip: 0 hidden .. 1 shown
  float hoverT[4] = {};   // entrance beacons: how far each has opened under the mouse
  void drawLoading();
  void bootFrame(float progress, const char* what);   // a loading frame drawn while starting up
  bool levelBuilt = false;      // a level has been built (none at boot when the game opens on the title)
  bool levelBuilding = false;   // the pending level's ground is painting on a worker thread
  bool asyncNext = false;       // the next rebuild runs on the worker (loading screen stays animated)
  // towers and their build sites
  Towers towers;
  Heroes hero;                                        // the hero on the field (campaign levels)
  Heroes aide;                                        // its assistant (upgrade IV): sent on its own (J)
  Vector2 heroPost() const;                           // where the hero stands at the start: on the road, toward the Heartflame
  void heroPicture(int h, Rectangle box, int dir = 1, int frame = 0, Color tint = WHITE, bool aide = false);
  void drawHeroPortrait();                            // the HUD: bottom right (the assistant's beside it)
  void drawUnitDisc(Heroes& u, Vector2 c, int R, bool pet);   // pet: its companion's disc
  int hoverSite = -1, menuSite = -1, selTower = -1;   // build menu on a site / a selected tower
  int hoverTower = -1;                                // tower under the whole-sprite click box
  int groundLevel = -1;                               // the level whose ground is painted (the sweep reuses it)
  bool infiniteCoins = true;                          // testing: every build and upgrade is free
  int drawBuildWheel(Vector2 centre);                 // returns the picked option (-1 none)
  void towerPortrait(Rectangle box, bool enabled);
  /** A tower's picture: its real sprite when built, else a placeholder (the base tower's
   *  silhouette in its colour, with its emblem as a badge). */
  void towerPicture(int type, Rectangle box, bool enabled);
  bool pay(int cost);
  int siteAt(Vector2 w) const;
  void towerInput();
  void drawTowerUi();
  void drawResult();
  void brazier(float cx, float cy, bool lit, float litT, float t, Color tint);
  // the Heartflame, shown: its colour eases to its health; it flares when struck and dies in smoke
  float heartShown = 1, heartFlash = 0, heartOutT = -1;
  int lastLives = 20;
  // campaign progress, in one of three save slots (save1.txt .. save3.txt): highest open level and stars per level.
  // slot 0: none chosen (dev runs straight into a level or the map), nothing is loaded or saved.
  int slot = 0;
  uint32_t selEnemy = 0;   // the foe clicked (its id; 0 none): its name shows at the bottom
  bool slotsOpen = false;   // the title's slot chooser
  int slotAsk = 0;          // the slot whose delete waits for a yes
  static const char* slotPath(int s);
  void openSlot(int s, bool fresh);   // continue (or start anew in) a slot, then to the map
  int unlockedLevel = 1, stars[64] = {};
  bool resultShown = false;
  int gemsWon = 0;   // gems paid by this win (the result card shows them)
  int prevStars = 0;  // the level's best flames before this win ("a new best")
  float resultT = 0;  // seconds the result has been up (its entrance)
  bool levelOver() const;
  void loadProgress(); void saveProgress();
  // the level's run: waves, the Heartflame's health
  WaveDirector waves;
  int lives = 20, maxLives = 20, bonusLives = 0;   // bonusLives: from the Heartflame tree (not counted for flames)
  /** Flames for a win: by the Heartflame left, scaled to 20 (18-20 three, 13-17 two, 9-12 one, else none). */
  static int flamesFor(int lives, int maxLives) {
    const float l = lives * 20.0f / std::max(1, maxLives);
    return l >= 17.5f ? 3 : l >= 12.5f ? 2 : l >= 8.5f ? 1 : 0;
  }
  // wave indication (wave_ui.cpp): the banner across the screen and the markers at the entrances
  float waveBannerT = -1;          // seconds since the banner rose (-1: none)
  int waveBannerKind = 0;          // 0 a wave starts, 1 cleared, 2 the final wave, 3 a boss, 4 the first wave is ready
  int waveBannerWave = 0;
  std::string waveBannerSub;
  void showWaveBanner(int kind, int wave, const std::string& sub) { waveBannerT = 0; waveBannerKind = kind; waveBannerWave = wave; waveBannerSub = sub; }
  void drawWaveBanner();
  void drawEntranceMarkers();      // incoming foes and the countdown at each entrance; click to call early
  void enemyPortrait(EnemyKind k, int tier, Vector2 c, float h, unsigned char a = 255);
  int heartWarn = 0;               // 0 none, 1 low shown, 2 critical shown, 3 out
  void gameUpdate(float dt);       // waves, leaks, notifications
  void sendWave();                 // N / the Wave button: call the next wave (campaign) or a test wave
  void drawHud();
  // the story in a level (story.cpp): the card before it, spoken lines during it
  const LevelDesign* design = nullptr;      // the designed level being played (nullptr: sandbox)
  bool storyCard = false, saidBuild = false, saidThree = false;
  float storyT = 0, storyOut = -1;   // the opening title: seconds up; seconds fading out (-1: not leaving)
  std::vector<EnemyKind> introduced;        // kinds met in earlier levels (the card marks new ones)
  struct Line { const char* who; const char* text; float t; };
  std::vector<Line> lines;
  void say(const char* who, const char* text);
  void beat(int when, int wave = 0);
  void storyUpdate(float dt);
  void drawLines();
  void drawStoryCard();
  void afterMapBuilt();                     // reset the run round a freshly built map
  struct BotWave { int threat; float hp; int invested, towers, embers, livesAt; float closest = 0;
                   int buys = 0, spent = 0, earnedAt = 0; float clock = 0; };   // closest: how far down the road the deepest foe got (0..1)   // closest: how far down the road the deepest foe got (0..1)
  std::vector<BotWave> botLog;
  float botT = 0, botClock = 0;
  int botSpent = 0;
  bool botDone = false;
  void botLevelStart();
  void botWaveStarted();
  void botStep(float dt);
  void botFinish(bool won);
public:
  enum class Tool { Select, Road, Water, Grass, Place, Erase, Heart, Rift, Plot, Terrain, Level };
private:
  // setup
  void setWorld(World w, bool buildLevel = true);
  void applyPalette(World w);   // the world's palette and lighting (no art)
  void finishBoot();            // main thread, once the boot worker has painted the art
  bool booting = false;
  Intro intro;                  // the studio intro, played while the game loads behind it
  bool introOn = false;
  int logoStage = 0;            // the game's logo intro after the studio's: 0 off, 1 waiting for the load, 2 playing
  LogoIntro logoIntro;
  float fadeIn = 0;             // black over the first screen after the intro, fading out
  std::atomic<bool> bootDone{ false };
  std::thread bootJob;
  ArtSet bootArt;
  void newLevel(uint64_t seed);
  void rebuild(bool async);
  void resetLights();
  void fitCamera();
  // input
  void cameraInput(float dt, bool uiHot);
  void playInput();
  void editInput(float dt);
  void commit();                 // push an undo snapshot after an edit
  void undo(); void redo();
  // ui
  bool button(Rectangle r, const char* label, bool active = false, bool enabled = true);
  void drawUi();
  void drawEditorOverlay();
  void drawStatus();

  App& app;
  Renderer R;
  Palette pal;
  ArtSet art;
  int bridgeSlots[BRIDGE_SLOTS] = {};   // reserved atlas slots for the bridges' near railings
  void reserveBridgeSlots() { for (int& s : bridgeSlots) s = R.atlas.reserve(BRIDGE_SLOT_W, BRIDGE_SLOT_H); }
  Ground ground;
  Particles fx;
  Enemies enemies;
  GfxSettings gfx;
  bool showGfx = false;
  bool showCheck = false;          // editor validation overlay
  // Edited levels save themselves: one file per level (levels/level_NN.ewl, levels/sandbox.ewl in
  // the project folder) that replaces the built-in design when the level is opened.
  bool levelDirty = false;         // changed since the last save
  bool levelEdited = false;        // this level comes from (or has been saved to) its file
  float savedFlash = 0;            // "Saved" shows for a moment after each save
  float resetArm = 0;              // "Reset level" asks for a second click
  int armPortal = 0;               // Path tool: the next click adds an entrance (1) or an exit (2)
  int dragPortal = -1, dragPortalIdx = -1, dragSite = -1;
  std::string levelPath(int level) const;
  void saveLevelNow();
  void resetLevel();
  void drawEditBar();
  void drawEditPanels();           // the tool palette and the inspector
  void drawEditStatus();
  void editKeepWorld(World w);     // switch the level's world, keeping the level
  // the new editor's state
  int waterMode = 0;               // Water tool: 0 river, 1 lake, 2 pond, 3 coast
  int terrainMode = 0;             // Terrain tool: 0 raise, 1 lower, 2 smooth
  float terrainStrength = 0.5f;
  int dragRiver = -1, dragRiverPt = -1, drawRiver = -1, dragLake = -1;
  bool sizingLake = false, dragShore = false, sculpting = false;
  int hoverProp = -1;
  float toolAnim[11] = {};         // hover glow per palette tool
  float editT = 0;                 // the editor's clock (handle pulses)
  float placePop = 0; Vector2 placePopAt{};
  int levelTab = 0;
  int dragPath = 0;                // road tool: which path (0 trunk, 1.. branches)
  int placeDir = -1;               // facing for new objects (-1 auto)
  int emitterKind = 0;
  std::vector<Prop> clipboard;
  bool bloomOn = true;
  float dayClock = 0.42f;    // 0 midnight, 0.25 dawn, 0.5 noon, 0.75 dusk
  float startClock = -1;
  std::vector<Vector4> puddles;
  void buildPuddles();
public:
  void setStartClock(float c) { startClock = c; }
private:
  void applyGfx(bool rebuildGround);
  Map map;
  Selection lightSel, darkSel;
  ViewState view;
  Camera2D cam{};
  float shakeAmp = 0, shakeHz = 60;   // screen shake, px (an upgrade ability's kick) and how fast it shakes
  Vector2 camGoal{};
  float zoomGoal = 1, simT = 0;
  static constexpr int ZOOM_STEPS = 2;   // the camera: a level opens fully zoomed out; the wheel zooms in two whole-pixel steps
  uint64_t seed = 0x5EED0001;
  World world = World::Light;
  bool editMode = false;
  // editor state
  Tool tool = Tool::Place;
  Element placeEl = Element::Tree;
  int placeStyle = 0, grassStyle = 0, pondStyle = 0;
  float brush = 40;
  bool scatter = false;
  int dragPoint = -1, dragPond = -1, dragProp = -1;
  bool painting = false, dirtyGround = false;
  Vector2 pondStart{}; bool makingPond = false;
  float scatterT = 0;
  std::vector<Map> undoStack, redoStack;
  std::vector<std::string> levelFiles;
  bool showLoad = false;
  std::string status; float statusT = 0;
  // ui state
  bool uiHot = false, mouseConsumed = false;
  Vector2 mouse{}, mouseW{};
  bool dragging = false; Vector2 dragStart{}, dragCam{};
};

} // namespace ew
