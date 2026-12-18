// The front end around the world: title screen, world map chrome, level card, settings, pause menu
// and the loading card, all drawn with the shared UI kit (game/ui/theme.h).
#include "game/sound.h"
#include "game/meta/meta.h"
#include "game/meta/bestiary.h"
#include "game/towers/roster.h"
#include "game/scene/world_scene.h"
#include "game/art/pix3d.h"
#include "game/ui/theme.h"
#include "game/ui/pixui.h"
#include "raymath.h"
#include "game/ui/notify.h"
#include "engine/core/rng.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <string>

namespace ew {

void WorldScene::startCampaign(int n) {
  const LevelDesign* d = levelDesign(n);
  if (!d) { screen = Screen::Map; return; }   // not built yet
  campaignLevel = n; screen = Screen::Level;
  paused = startPause; startPause = false;   // --pause: the level opens paused (screenshots)
  settingsOpen = false; modalLevel = 0; editMode = false;
  enemies.clear();
  const World want = n > 25 && n <= 50 ? World::Dark : World::Light;   // Act II (26-50) is under the world
  if (world != want) setWorld(want, false);
  // the designed level: its layout exactly, the countryside round it from its seed
  design = d;
  seed = d->seed;
  map.biome = d->biome;
  stamp("campaign: start");
  // the level as last edited (its saved file), else the built-in design
  const std::string saved = levelPath(n);
  if (FileExists(saved.c_str()) && map.load(saved)) {
    levelEdited = true;
    if (d->biome == Biome::Grassland) {
      const Vector2 offset = { (Map::WORLD_SIZE - Map::DESIGN_W) * 0.5f, (Map::WORLD_SIZE - Map::DESIGN_H) * 0.5f };
      for (Prop p : d->layout.props) {
        p.pos = Vector2Add(p.pos, offset);
        if (std::none_of(map.props.begin(), map.props.end(), [&](const Prop& old) {
              return old.el == p.el && old.style == p.style && Vector2Distance(old.pos, p.pos) < 1;
            })) map.props.push_back(p);
      }
    }
  }
  else { map.buildDesigned(d->seed, d->layout, want == World::Dark ? darkSel : lightSel); map.weather = d->weather; levelEdited = false; }
  levelDirty = false; undoStack.clear(); redoStack.clear();
  stamp("buildDesigned");
  afterMapBuilt();
  stamp("campaign: afterMapBuilt");
  fitCamera(); cam.target = camGoal; cam.zoom = zoomGoal;
  // the run
  const LevelPlan plan = planFor(*d);   // the level's curated waves and tuning (its wave file)
  lives = maxLives = plan.lives > 0 ? std::max(1, (int)std::lround(plan.lives * modeDef(mode).lives / 20.0f)) : modeDef(mode).lives;
  heartWarn = 0; lastLives = lives; heartShown = 1; heartOutT = -1; resultShown = false; gemsWon = 0;
  bonusLives = 0;
  enemies.embers = plan.purse > 0 ? (int)std::lround(plan.purse * modeDef(mode).purse) : startingPurse(n, mode); enemies.earned = 0;
  enemies.hpScale = modeDef(mode).hp;   // enemy stats are fixed game-wide: only the difficulty mode scales them
  enemies.speedScale = 1;
  infiniteCoins = false;
  hero.map = &map; hero.towers = &towers;
  if (const char* hn = std::getenv("EW_HERO")) hero.begin(std::clamp(std::atoi(hn), 0, HEROES - 1), heroPost());   // dev: 0 Maren, 1 Corvin, 2 Ottilie, 3 Gorran
  else if (meta().has(meta().hero)) hero.begin(meta().hero, heroPost()); else hero.begin(HERO_MAREN, heroPost());
  if (std::getenv("EW_NOHERO")) hero.clear();   // balance runs without the hero
  aide.clear(); aide.map = &map; aide.towers = &towers;
  if (hero.active && hero.up >= 4) {   // the assistant (IV) starts further up the road
    Vector2 p = hero.post;
    if (enemies.routeCount() > 0) enemies.routePoint(enemies.routeCount() > 1 ? 1 : 0, enemies.routeLen(enemies.routeCount() > 1 ? 1 : 0) * 0.45f, p);
    aide.begin(hero.id, p, true, hero.up);
  }
  notify::clear();
  lines.clear(); saidBuild = saidThree = false;
  introduced.clear();
  for (int i = 1; i < n; i++) if (const LevelDesign* e = levelDesign(i)) for (EnemyKind k : planFor(*e).roster) introduced.push_back(k);
  {   // the strength tiers its waves bring: their sheets (blue is always there)
    bool changed = false;
    for (int w = 0; w < plan.waves; w++)
      for (auto [t, k] : generateWave(plan, w, (int)map.rifts().size()).groups()) {
        changed |= art.ensureEnemy(k, t);
        if (k == EnemyKind::InkSlime) changed |= art.ensureEnemy(EnemyKind::Inklet, t);   // it splits into its own colour
      }
    if (changed) R.atlas.upload();
  }
  waves.start(plan, (int)map.rifts().size(), bot ? 6.0f : -1.0f);
  waveBannerT = -1;
  if (startLives > 0) lives = std::min(maxLives, startLives);
  autoBuild();
  if (startCoins >= 0) { infiniteCoins = false; enemies.embers = startCoins; }
  storyCard = !bot && (!app.capturePath || forceStory); storyT = 0; storyOut = -1;   // the card first (not for the bot or screenshots)
  if (!storyCard && !bot) beat(StoryBeat::Start);
  if (bot) botLevelStart();
  if (startEdit && !bot) { editMode = true; storyCard = false; }   // --edit: straight into the editor
  if (startSaveLevel) { saveLevelNow(); startSaveLevel = false; }
}

// ---------------------------------------------------------------- the run
static const char* traitOf(EnemyKind k) {
  switch (k) {
    case EnemyKind::Gloamling: return "Small and quick. Comes in packs.";
    case EnemyKind::Husk: return "Slow bark golem. Armour turns a third of each hit.";
    case EnemyKind::Duskmoth: return "Flies straight for the Heartflame, over everything.";
    case EnemyKind::Skitterling: return "Weaves across the road: arrows miss it. Keeps that overlap catch it.";
    case EnemyKind::Thornboar: return "Charges when struck. Hit it hard, all at once.";
    case EnemyKind::BogHopper: return "Moves in leaps. In the air it clears mortar fire and slag.";
    case EnemyKind::InkSlime: return "Crawls slowly. Bursts into two Inklets when it dies.";
    case EnemyKind::Inklet: return "A drop of ink, quick and weak.";
    case EnemyKind::Bonewalker: return "Falls apart once, then gets up again at half health.";
    case EnemyKind::Shade: return "Fades out of the world now and then: nothing can touch it.";
    case EnemyKind::HollowHound: return "Runs faster in a pack. Split them up.";
    case EnemyKind::Voidray: return "A great armoured flyer. Costs the Heartflame two.";
    case EnemyKind::Elf: return "Quick, with a blade. Leather turns a little of each hit.";
    case EnemyKind::Goblin: return "Cheap and many. Comes in mobs.";
    case EnemyKind::Wolf: return "Runs faster in a pack, and bites hard.";
    case EnemyKind::Mongoose: return "Very fast. Darts across the road: arrows miss it.";
    case EnemyKind::Bat: return "Small flyer in swarms. Straight for the Heartflame.";
    case EnemyKind::Ifrit: return "Living fire: fireproof. Water from the Big Top scalds it.";
    case EnemyKind::AzureIfrit: return "Blue fire, much tougher. Fireproof; water scalds it.";
    case EnemyKind::Magus: return "Wards the foes around it. Frail to arrows; shrugs off lightning.";
    case EnemyKind::UmbralMagus: return "Stronger wards, much tougher. Arrows first.";
    case EnemyKind::Shinobi: return "Very fast; dodges arrows and bolts. Bursts and splashes catch it.";
    case EnemyKind::CrimsonShinobi: return "Faster, dodges half of all shots. Use bursts.";
    case EnemyKind::Rakshasa: return "Armoured brute, half-slowed, rages when hurt. Fire and lightning.";
    case EnemyKind::WhiteRakshasa: return "A giant brute. Fire, lightning, and a hero to hold it.";
    case EnemyKind::Nehebkau: return "Sheds its skin and rises once. Blows and bursts crack its scales.";
    case EnemyKind::BloodNehebkau: return "Tougher serpent-walker: rises once. Blows and bursts.";
    case EnemyKind::Yogi: return "Stands on his stick, floats cross-legged. Lightning finds him.";
    case EnemyKind::EmberYogi: return "Quicker, tougher, longer aloft. Lightning finds him.";
    default: return "A walking thicket: huge, armoured, relentless.";
  }
}

void WorldScene::sendWave() {
  if (campaignLevel && waves.state != WaveDirector::State::Idle && waves.state != WaveDirector::State::Won) {
    int bonus = waves.callEarly();
    if (bonus > 0) { enemies.embers += bonus; sound::play("wave_early", 0.9f);
      notify::push(notify::Embers, TextFormat("+%d embers", bonus), "Called the wave early", "early"); }
    return;
  }
  enemies.testWave(hash64(seed + (uint64_t)simT));   // sandbox: a test wave
}

void WorldScene::gameUpdate(float dt) {
  waves.update(dt, enemies);
  storyUpdate(dt);
  for (auto& ev : waves.events) {
    switch (ev.type) {
      case WaveDirector::Event::Incoming:
        // (no "Build your defence" banner: the players find their own way)
        break;
      case WaveDirector::Event::Started:
        for (int k = 0; k < ENEMY_KINDS; k++) if (waves.current().count[k]) meta().seen |= 1u << k;   // the bestiary opens their pages
        if (waves.current().count[(int)EnemyKind::InkSlime]) meta().seen |= 1u << (int)EnemyKind::Inklet;
        if (bot) botWaveStarted();
        if (!bot) beat(StoryBeat::WaveStart, ev.wave);
        showWaveBanner(waves.current().boss ? 3 : ev.wave + 1 == waves.total() ? 2 : 0, ev.wave, waves.current().name);
        sound::play(ev.wave + 1 == waves.total() ? "wave_final" : "wave_started", 0.95f);
        break;
      case WaveDirector::Event::NewEnemy: notify::push(notify::NewEnemy, std::string("New enemy: ") + ev.text, traitOf(ev.kind)); break;
      case WaveDirector::Event::NewTier: notify::push(notify::NewEnemy, ev.text, TextFormat("An enhanced %s: %.2gx health", enemyDef(ev.kind).name, tierDef(ev.tier).hp)); break;
      case WaveDirector::Event::Boss: notify::push(notify::Boss, std::string("Boss: ") + ev.text, "It will not stop at the road's end."); break;
      case WaveDirector::Event::Cleared: {
        sound::play("wave_cleared", 0.9f);
        int bonus = std::max(1, (int)std::lround(clearBonus(ev.wave) * enemies.bountyMul));   // thins with the bounty
        enemies.embers += bonus;
        if (ev.wave + 1 < waves.total()) showWaveBanner(1, ev.wave, TextFormat("+%d embers    the next wave in %ds", bonus, (int)std::ceil(waves.countdownTotal)));
        break; }
      case WaveDirector::Event::AllCleared: notify::push(notify::Victory, TextFormat("Level %d complete", campaignLevel), "The Heartflame holds."); if (!bot) beat(StoryBeat::Victory); break;
    }
  }
  waves.events.clear();
  // enemies that reached the Heartflame
  if (enemies.leakDamage > 0 && heartWarn < 3) {
    int dmg = enemies.leakDamage; enemies.leakDamage = 0;
    lives = std::max(0, lives - dmg);
    sound::play("heart_breach", 1.0f, 0, 1, 0.15f, "breach");
    notify::pushCount(notify::HeartHurt, "leak", dmg, "Heartflame  -%d", TextFormat("%d of %d left", lives, maxLives));
    heartFlash = 1;
    if (lives == 0) {
      heartWarn = 3; waves.stop(); heartOutT = 0;
      fx.smoke(map.heart, 40, 30, 14);
      notify::push(notify::Defeat, "The Heartflame went out", "Restart from the menu (Esc).");
    } else if (lives * 4 <= maxLives && heartWarn < 2) { heartWarn = 2; notify::push(notify::HeartCritical, "Heartflame failing", "It is guttering. Hold the road!"); }
    else if (lives * 2 <= maxLives && heartWarn < 1) { heartWarn = 1; notify::push(notify::HeartLow, "Heartflame weakening", "Half its light is gone."); }
  } else enemies.leakDamage = 0;
  // the Heartflame going out: it gutters for a moment, then smoke pours off it
  if (heartOutT >= 0) {
    heartOutT += dt;
    if (heartOutT < 6) fx.smoke(map.heart, 30 + std::min(heartOutT, 2.0f) * 10, heartOutT < 1.6f ? 2 : 4, 10 + heartOutT * 3);
    if (heartOutT > 1.6f && heartOutT - dt <= 1.6f) { fx.smoke(map.heart, 40, 60, 22); fx.dustRing(map.heart, 60, false); }   // the last of it: a great plume
  }
  {   // Heartflame + rift + march loops follow lives/waves/enemy count
    const float hfrac = maxLives > 0 ? lives / (float)maxLives : 1.0f;
    sound::loopSet("heart_crackle", heartOutT >= 0 ? 0.0f : 0.75f);
    sound::loopSet("heartbeat_low", (heartOutT < 0 && hfrac <= 0.5f && hfrac > 0.25f) ? 0.9f : 0.0f);
    sound::loopSet("heartbeat_critical", (heartOutT < 0 && hfrac <= 0.25f) ? 0.95f : 0.0f);
    // (enemy march/rift loop channels removed with the enemy sound set)
  }
}

// ================================================================ the in-level HUD
// Minimal and bare on the world: no boards. One thing to each corner: the level (top left), gems and
// coins and the Heartflame with pause and fast forward under them (top right), the wave (bottom
// left), the hero (bottom right). A faint shade in each corner keeps the text clear of the grass.
void WorldScene::drawHud() {
  const float SW = (float)GetScreenWidth(), SH = (float)GetScreenHeight(), pad = 28;
  const int p = pui::P();
  for (Vector2 c : { Vector2{ 0, 0 }, Vector2{ SW, 0 }, Vector2{ 0, SH }, Vector2{ SW, SH } })   // soft corner shades
    DrawCircleGradient((int)c.x, (int)c.y, 300, { 10, 8, 14, 96 }, { 10, 8, 14, 0 });
  const float row = pui::snap(pad + 18);   // the top row's centre line
  // the HUD's words and numbers are in the game's pixel type
  const int oldFace = ui::face();
  ui::setFace(-1);
  // ---- top left: the level
  if (campaignLevel) {
    const char* num = TextFormat("%d", campaignLevel);
    const float nw = ui::measure(num, 30).x;
    pui::label(num, pad, row, 30, ui::GILT);
    DrawRectangle((int)pui::snap(pad + nw + 14), (int)pui::snap(row - 5 * p), p, 10 * p, { 246, 236, 214, 120 });
    pui::label(design ? design->name : "", pad + nw + 30, row, 30, ui::CREAM);
  } else pui::label(TextFormat("Sandbox   %d foes", enemies.count()), pad, row, 30, ui::CREAM);
  // ---- top right: the coins, and the Heartflame beside them (gems belong to the map's screens)
  {
    float x = SW - pad;
    const char* coins = infiniteCoins ? "INF" : TextFormat("%d", enemies.embers);
    pui::label(coins, x, row, 30, ui::GILT, 2);
    x -= ui::measure(coins, 30).x + 26;
    pui::coin(x, row);
    if (devUi && ui::button({ x - 300, row - 15, 52, 30 }, infiniteCoins ? "Inf" : "Real", infiniteCoins ? ui::Primary : ui::Normal, true, 10)) infiniteCoins = !infiniteCoins;
    x -= 44;
    const float hp = maxLives > 0 ? lives / (float)maxLives : 1;
    const Color fc = hp > 0.5f ? ui::CREAM : hp > 0.25f ? Color{ 255, 160, 90, 255 } : Color{ 245, 86, 64, 255 };
    const char* lv = TextFormat("%d", lives);
    pui::label(lv, x, row, 30, fc, 2);
    x -= ui::measure(lv, 30).x + 12 + 7.0f * p;
    pui::heartflame(x, row - 2 * p, uiT, hp, heartFlash);
  }
  // ---- under them: fast forward (each click a step: normal, 2x, 4x, then normal again; the speed
  // shows beside it), and pause below it
  {
    const bool fast = app.timeScale > 1.5f;
    const float by = pui::snap(row + 64), bx = SW - pad - 8.0f * p;
    if (pui::iconButton({ bx, by }, pui::G_FFWD, fast, uiT)) app.timeScale = app.timeScale > 3 ? 1.0f : app.timeScale > 1.5f ? 4.0f : 2.0f;
    if (fast) pui::label(app.timeScale > 3 ? "4x" : "2x", bx - 12.0f * p, by, 20, ui::GILT, 2);
    if (pui::iconButton({ bx, pui::snap(by + 22.0f * p) }, pui::G_PAUSE, false, uiT)) paused = true;
  }
  // ---- bottom left: the wave. Its number large, then a pip for every wave: held ones gilt, the one
  // being fought filling with embers as its foes fall, the next glowing in as its countdown runs.
  if (campaignLevel) {
    const float base = pui::snap(SH - pad - 6);
    const bool count = waves.state == WaveDirector::State::Countdown, won = waves.state == WaveDirector::State::Won;
    const int total = waves.total(), wn = count ? waves.wave + 1 : std::max(1, waves.wave);
    if (won) pui::label("ALL WAVES HELD", pad, base - 46, 30, ui::GILT);
    else {
      pui::label("WAVE", pad, base - 46, 20, Fade(ui::GILT, 0.9f));
      const float ww = ui::measure("WAVE", 20).x + 14;
      const char* n = TextFormat("%d", wn);
      pui::label(n, pad + ww, base - 48, 30, ui::GILT);
      pui::label(TextFormat("/ %d", total), pad + ww + ui::measure(n, 30).x + 8, base - 46, 20, Fade(ui::CREAM, 0.8f));
    }
    float f = 0;   // the current pip's fill
    if (count) f = 1 - std::clamp(waves.countdown / std::max(1.0f, waves.countdownTotal), 0.0f, 1.0f);
    else if (!won) { int tot = 0; for (int k = 0; k < ENEMY_KINDS; k++) tot += waves.current().count[k]; f = tot ? 1 - std::clamp((enemies.count() + enemies.pending()) / (float)tot, 0.0f, 1.0f) : 0; }
    const int sz = (total > 12 ? 4 : 6) * p, gap = 2 * p;
    for (int i = 0; i < total; i++) {
      const float x = pad + i * (sz + gap), y = base - sz;
      const bool held = won || i < wn - 1, cur = !won && i == wn - 1;
      DrawRectangle((int)x - p, (int)y - p, sz + 2 * p, sz + 2 * p, ui::tone({ 20, 14, 12, 200 }, { 14, 12, 24, 210 }));   // a dark rim keeps them clear of the grass
      DrawRectangle((int)x, (int)y, sz, sz, held ? ui::GILT : ui::tone({ 70, 56, 48, 230 }, { 52, 50, 70, 230 }));
      if (cur) {
        const int fh = (int)std::lround(sz * f / p) * p;
        const float pulse = 0.75f + 0.25f * std::sin(uiT * 4);
        DrawRectangle((int)x, (int)(y + sz - fh), sz, fh, ColorBrightness(ui::tone({ 240, 140, 80, 255 }, { 170, 140, 250, 255 }), (pulse - 1) * 0.6f));
      }
    }
  }
  // ---- bottom centre, by the edge: what is selected, small. "Kind - name".
  {
    const char *kind = nullptr; std::string name;
    if (!selEnemy && std::getenv("EW_SELENEMY") && !enemies.all().empty()) selEnemy = enemies.all().front().id;   // dev: select a foe for a capture
    if (hero.selected) { kind = "Hero"; name = heroDef(hero.id).name; }
    else if (aide.selected) { kind = "Assistant"; name = heroStep(hero.id, 3).name; }
    else if (hero.pet.selected) { kind = "Companion"; name = heroStep(hero.id, 1).name; }
    else if (selEnemy) {
      const Enemy* sel = nullptr;
      for (const Enemy& e : enemies.all()) if (e.id == selEnemy && e.hp > 0) sel = &e;
      if (!sel) selEnemy = 0;
      else {
        kind = enemyDef(sel->kind).name; name = enemyName(sel->id);
        const Vector2 s = GetWorldToScreen2D(sel->pos, cam);   // a gilt ring at its feet
        const float rx = 13 * cam.zoom;
        DrawEllipseLines((int)s.x, (int)s.y, rx, rx * 0.69f, ui::GILT);
        DrawEllipseLines((int)s.x, (int)s.y, rx + 1, rx * 0.69f + 1, { 30, 20, 14, 140 });
      }
    }
    if (kind) {
      const char* sep = "  -  ";
      const float w1 = ui::measure(kind, 20).x, w2 = ui::measure(sep, 20).x, w3 = ui::measure(name.c_str(), 20).x;
      float x = std::round(SW / 2 - (w1 + w2 + w3) / 2);
      const float y = pui::snap(SH - pad - 2);
      pui::label(kind, x, y, 20, ui::GILT); x += w1;
      pui::label(sep, x, y, 20, ui::DIM); x += w2;
      pui::label(name.c_str(), x, y, 20, ui::CREAM);
    }
  }
  ui::setFace(oldFace);
  drawHeroPortrait();
}

// Where the hero stands when a level begins: on the main road, about two thirds of the way to the
// Heartflame (it meets what gets past the first towers).
Vector2 WorldScene::heroPost() const {
  Vector2 p = map.hearts().empty() ? Vector2{ map.W / 2, map.H / 2 } : map.hearts()[0];
  if (enemies.routeCount() > 0) enemies.routePoint(0, enemies.routeLen(0) * 0.66f, p);
  return p;
}

// A hero's sprite (direction, frame) fitted into a box, bottom-centred.
void WorldScene::heroPicture(int h, Rectangle box, int dir, int frame, Color tint, bool asAide) {
  if (!art.heroes.ok) return;
  const int hh0 = std::clamp(h, 0, HEROES - 1);
  const Sprite& s = R.atlas[(asAide ? art.heroes.aide[hh0] : art.heroes.first[hh0]) + (dir % 16) * HERO_FRAMES + frame];
  const float k = std::floor(std::min(box.width / s.src.width, box.height / s.src.height) * 2) / 2;
  const float w = s.src.width * k, hh = s.src.height * k;
  DrawTexturePro(R.atlas.albedoOf(s.page), s.src, { std::round(box.x + (box.width - w) / 2), std::round(box.y + box.height - hh), std::round(w), std::round(hh) }, { 0, 0 }, 0, tint);
}

// The hero in the HUD (bottom right): a wooden medallion in an iron ring with the hero in it, its
// health as a ring of pixels round it, its skill's charge in a small slot, its level on a tag.
// Click it (or H) to select the hero; while it is down it greys and counts down to its return.
void WorldScene::drawHeroPortrait() {
  if (!hero.active || !campaignLevel) return;
  const int p = pui::P(), R = 16;
  const float SW = (float)GetScreenWidth(), SH = (float)GetScreenHeight();
  const Vector2 c = { pui::snap(SW - 26 - (R + 3) * p), pui::snap(SH - 26 - (R + 3) * p) };
  drawUnitDisc(hero, c, R, false);   // the hero, then (as the Hero Hall unlocks them) its assistant and its companion
  float x = c.x - (R + 3) * p - 16 - 15 * p;
  if (aide.active) { drawUnitDisc(aide, { pui::snap(x), pui::snap(c.y + 4 * p) }, 12, false); x -= 30 * p; }
  if (hero.pet.on) drawUnitDisc(hero, { pui::snap(x), pui::snap(c.y + 4 * p) }, 12, true);
}

void WorldScene::drawUnitDisc(Heroes& hero, Vector2 c, int R, bool pet) {
  const int p = pui::P();
  const bool down = pet ? hero.pet.downT > 0 : hero.down();
  bool& selected = pet ? hero.pet.selected : hero.selected;
  const bool over = Vector2Distance(GetMousePosition(), c) < (R + 2) * p;
  if (over) ui::markConsumed();
  if (over && IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && !down) { const bool was = selected; this->hero.selected = aide.selected = this->hero.pet.selected = false; selected = !was; menuSite = selTower = -1; }
  // smooth, not pixel: the hero's own sprite (or the companion's emblem) in a gilt ring, its health
  // an arc round it, its skill a small ember that fills, its level a small coin
  const float rr = R * p;
  static Texture2D emblem[HEROES] = {};
  static int emblemPx[HEROES] = {};
  const int px = (int)std::round(rr * 2), hi = std::clamp(hero.id, 0, HEROES - 1);
  if (pet && emblemPx[hi] != px) {   // painted once per size
    if (emblem[hi].id) UnloadTexture(emblem[hi]);
    Image im = petPortrait(hi, px);
    emblem[hi] = LoadTextureFromImage(im);
    SetTextureFilter(emblem[hi], TEXTURE_FILTER_BILINEAR);
    UnloadImage(im);
    emblemPx[hi] = px;
  }
  const float f = down ? 0 : pet ? std::clamp(hero.pet.hp / hero.pet.maxHp, 0.0f, 1.0f) : std::clamp(hero.hp / hero.maxHp, 0.0f, 1.0f);
  const Color hc = f > 0.3f ? Color{ 156, 214, 120, 255 } : Color{ 232, 104, 80, 255 };
  // the hero's rim gilt, the assistant's orange, the companion's pale silver
  const Color rimC = pet ? Color{ 190, 196, 204, 255 } : hero.aide ? Color{ 230, 128, 56, 255 } : Color{ 206, 166, 98, 255 };
  const Color glintC = pet ? Color{ 240, 244, 250, 170 } : hero.aide ? Color{ 255, 190, 120, 170 } : Color{ 255, 226, 160, 160 };
  const float th = std::max(3.0f, rr * 0.11f);   // the health arc's width
  DrawCircleV({ c.x + 2, c.y + 4 }, rr + th + 3, { 0, 0, 0, 70 });                    // its shadow
  DrawCircleV(c, rr + th + 2, { 30, 24, 28, 245 });                                   // the iron back
  DrawRing(c, rr + 1.5f, rr + 1.5f + th, 0, 360, 72, { 58, 46, 46, 255 });             // the empty arc
  if (f > 0) DrawRing(c, rr + 1.5f, rr + 1.5f + th, -90, -90 + 360 * f, 72, hc);
  const Texture2D& t = emblem[hi];
  const Color tint = down ? Color{ 110, 104, 112, 255 } : over ? WHITE : Color{ 236, 230, 224, 255 };
  if (pet) DrawTexturePro(t, { 0, 0, (float)t.width, (float)t.height }, { c.x - rr, c.y - rr, rr * 2, rr * 2 }, { 0, 0 }, 0, tint);
  else {   // a smooth ground (warm dusk for the hero, orange for the assistant), the game's own sprite on it
    DrawCircleV(c, rr, hero.aide ? Color{ 110, 52, 24, 255 } : Color{ 38, 28, 30, 255 });
    DrawCircleGradient((int)(c.x - rr * 0.25f), (int)(c.y - rr * 0.3f), rr * 0.95f, hero.aide ? Color{ 176, 92, 44, 255 } : Color{ 86, 64, 58, 255 }, hero.aide ? Color{ 110, 52, 24, 0 } : Color{ 38, 28, 30, 0 });
    heroPicture(hero.id, { c.x - rr * 0.8f, c.y - rr * 0.92f, rr * 1.6f, rr * 1.62f }, 1, down ? 0 : (int)(uiT * 1.6f) % 2, tint, hero.aide);
  }
  DrawRing(c, rr - 1.5f, rr + 1.5f, 0, 360, 72, rimC);               // the gilt rim
  DrawRing(c, rr - 1.5f, rr - 0.5f, 200, 340, 36, glintC);             // its glint, upper left
  if (selected) {
    const float a = 0.65f + 0.35f * std::sin(uiT * 5);
    DrawRing(c, rr + th + 3, rr + th + 5.5f, 0, 360, 72, { 255, 232, 180, (unsigned char)(230 * a) });
  }
  if (pet) {   // the companion: no skill or level, only its return
    if (down) ui::text(TextFormat("%d", (int)std::ceil(hero.pet.downT)), c.x, c.y - 12, 20, { 255, 236, 200, 255 }, 1);
    return;
  }
  // the skill: an ember that fills from below; ready, it glows and a flame stands on it
  const float sk = hero.down() ? 0 : std::clamp(1 - hero.skillCd / std::max(0.1f, hero.skillMax()), 0.0f, 1.0f);
  {
    const float sr = std::max(7.0f, rr * 0.27f);
    const Vector2 sc = { c.x - rr * 0.78f, c.y - rr * 0.78f };
    if (sk >= 1) {
      BeginBlendMode(BLEND_ADDITIVE);
      DrawCircleGradient((int)sc.x, (int)sc.y, sr * (2.2f + 0.25f * std::sin(uiT * 4)), { 120, 60, 20, 255 }, { 0, 0, 0, 255 });
      EndBlendMode();
    }
    DrawCircleV(sc, sr + 2, { 30, 24, 28, 245 });
    DrawCircleV(sc, sr, { 52, 34, 30, 255 });
    if (sk > 0) {   // the fill: a level rising in the round
      const float lvl = sc.y + sr - 2 * sr * sk;
      for (float y = std::max(lvl, sc.y - sr); y < sc.y + sr; y += 1) {
        const float hw = std::sqrt(std::max(0.0f, sr * sr - (y + 0.5f - sc.y) * (y + 0.5f - sc.y)));
        DrawRectangleV({ sc.x - hw, y }, { 2 * hw, 1 }, sk >= 1 ? Color{ 246, 150, 64, 255 } : Color{ 196, 96, 44, 255 });
      }
    }
    if (sk >= 1) {   // a small flame: a teardrop of three layers, flickering
      const float fl = 1 + 0.08f * std::sin(uiT * 11), fh = sr * 1.25f * fl;
      const Color L[3] = { { 230, 96, 40, 255 }, { 255, 170, 70, 255 }, { 255, 236, 170, 255 } };
      for (int k = 0; k < 3; k++) {
        const float s2 = 1 - k * 0.3f, w = sr * 0.62f * s2, base = sc.y + sr * 0.35f - k * sr * 0.08f;
        DrawCircleV({ sc.x, base - w * 0.4f }, w, L[k]);
        DrawTriangle({ sc.x - w, base - w * 0.4f }, { sc.x + w, base - w * 0.4f }, { sc.x + std::sin(uiT * 7) * sr * 0.12f, base - fh * s2 }, L[k]);
      }
    }
    DrawRing(sc, sr - 0.5f, sr + 1.2f, 0, 360, 40, rimC);
  }
  {   // its level: a numeral on a small dark coin with a gilt edge
    const float lr = std::max(8.0f, rr * 0.3f);
    const Vector2 lc = { c.x + rr * 0.76f, c.y + rr * 0.76f };
    DrawCircleV(lc, lr + 2, { 30, 24, 28, 245 });
    DrawCircleV(lc, lr, { 66, 46, 36, 255 });
    DrawRing(lc, lr - 0.5f, lr + 1.2f, 0, 360, 40, rimC);
    ui::text(TextFormat("%d", hero.level), lc.x, lc.y - lr * 0.62f, lr > 12 ? 20 : 10, ui::CREAM, 1);
  }
  if (hero.down()) ui::text(TextFormat("%d", (int)std::ceil(hero.respawnT)), c.x, c.y - 18, 30, { 255, 236, 200, 255 }, 1);
}

// ================================================================ the title screen
// The realm drifts behind. On the left a signpost: four plates nailed to a walnut post (the hovered
// one slides out and a flame lights beside it); on the right the title.
void WorldScene::drawHome() {
  // The title screen: one centred column. The map drifts behind under a dusk veil, embers rise
  // from a hearth glow below; the logo (where the intro leaves it) above a short list of words:
  // Play large, the rest small. The word under the hand (or chosen with the arrow keys) turns
  // gold between two small flames.
  const float SW = (float)GetScreenWidth(), SH = (float)GetScreenHeight();
  const int p = pui::P();
  overworld.frame(GetFrameTime(), false);
  float sc = std::max(1.0f, std::floor(SH / Overworld::MAP_H));
  overworld.scrollX = (0.5f + 0.5f * std::sin(uiT * 0.03f - 1.2f)) * std::max(0.0f, Overworld::MAP_W - SW / sc);
  overworld.render(false);
  ui::setDark(overworld.viewDarkness());
  // the veil: dark at the edges and the top, a warm hearth light rising from below
  DrawRectangle(0, 0, (int)SW, (int)SH, { 12, 9, 18, 120 });
  DrawRectangleGradientV(0, 0, (int)SW, (int)(SH * 0.5f), { 12, 9, 18, 170 }, { 12, 9, 18, 0 });
  DrawRectangleGradientV(0, (int)(SH * 0.55f), (int)SW, (int)(SH * 0.45f) + 1, { 12, 9, 18, 0 }, { 12, 9, 18, 190 });
  DrawRectangleGradientH(0, 0, (int)(SW * 0.25f), (int)SH, { 12, 9, 18, 150 }, { 12, 9, 18, 0 });
  DrawRectangleGradientH((int)(SW * 0.75f), 0, (int)(SW * 0.25f) + 1, (int)SH, { 12, 9, 18, 0 }, { 12, 9, 18, 150 });
  BeginBlendMode(BLEND_ADDITIVE);
  const float breathe = 0.85f + 0.15f * std::sin(uiT * 0.9f);
  // the hearth light rises from the map's lower edge (the top of the bottom letterbox strip, if any); the strip stays dark
  const float mb = std::min(SH, overworld.mapBottom());
  BeginScissorMode(0, 0, (int)SW, (int)mb);
  DrawCircleGradient((int)(SW / 2), (int)(mb + SH * 0.08f), SH * 0.62f, { (unsigned char)(120 * breathe), (unsigned char)(52 * breathe), 14, 255 }, { 0, 0, 0, 255 });
  EndBlendMode();
  EndScissorMode();
  // embers drifting up (no state: each one's path is a function of time), only over the map, never on the strips
  BeginScissorMode(0, (int)std::max(0.0f, overworld.mapTop()), (int)SW, (int)(mb - std::max(0.0f, overworld.mapTop())));
  for (int i = 0; i < 46; i++) {
    const float h1 = std::fmod(i * 0.6180339f, 1.0f), h2 = std::fmod(i * 0.4142135f + 0.3f, 1.0f), h3 = std::fmod(i * 0.7320508f + 0.1f, 1.0f);
    const float mt = std::max(0.0f, overworld.mapTop());
    const float speed = 18 + 34 * h2, life = (mb - mt) * (0.55f + 0.4f * h1);   // each fades out before the map's top edge
    const float k = std::fmod(uiT * speed + h3 * life, life);   // height risen
    const float x = SW * (0.2f + 0.6f * h1) + std::sin(uiT * (0.5f + h2) + i) * 22;
    const float y = mb - k;   // from the map's lower edge
    const float fade = 1 - k / life;
    const Color c = h3 > 0.5f ? Color{ 255, 190, 110, (unsigned char)(220 * fade) } : Color{ 240, 110, 60, (unsigned char)(200 * fade) };
    const int sz = h2 > 0.7f ? 2 * p : p;
    DrawRectangle((int)pui::snap(x), (int)pui::snap(y), sz, sz, c);
  }
  EndScissorMode();
  // everything on the title screen is in the game's own pixel type
  const int oldFace = ui::face();
  ui::setFace(-1);
  // the title: exactly where the logo intro leaves it (LogoIntro::TITLE_CX / TITLE_Y)
  const float tcx = SW * LogoIntro::TITLE_CX, ty = std::round(SH * LogoIntro::TITLE_Y);
  const float lh = ui::logo(tcx, ty, 0, uiT);
  const float sy = ty + lh + 8;
  const float tw = ui::measure("KEEPERS OF THE HEARTFLAME", 20).x;
  ui::text("KEEPERS OF THE HEARTFLAME", tcx - tw / 2, sy, 20, { 232, 214, 182, 230 }, 0);
  pui::rule(tcx, sy, tw);
  // the words
  if (static bool devSlots = std::getenv("EW_SLOTS") != nullptr; devSlots) { devSlots = false; slotsOpen = true; slotAsk = std::atoi(std::getenv("EW_SLOTS")) > 1 ? std::atoi(std::getenv("EW_SLOTS")) - 1 : 0; }   // dev: start with the slots open (2/3/4: a delete asked)
  if (slotsOpen && !settingsOpen) {
    // three save slots as cards side by side: a saved game shows how far it got, with Continue and
    // Delete (which asks first); an empty one offers a new game
    const float cw = 300, ch = 270, gap = 36, x0 = std::round(tcx - (3 * cw + 2 * gap) / 2), y0 = std::round(std::max(sy + 70, SH * 0.45f));
    for (int s = 1; s <= 3; s++) {
      const Rectangle r = { x0 + (s - 1) * (cw + gap), y0, cw, ch };
      pui::frame(r);
      const float cx = r.x + cw / 2;
      pui::label(TextFormat("SLOT %d", s), cx, r.y + 44, 30, { 240, 226, 200, 245 }, 1);
      int level = 0, flames = 0, gems = 0;
      bool saved = false;
      if (std::FILE* f = std::fopen(slotPath(s), "r")) {
        saved = true;
        char line[128]; int a, b;
        while (std::fgets(line, sizeof line, f)) {
          if (std::sscanf(line, "unlocked %d", &a) == 1) level = a;
          else if (std::sscanf(line, "stars %d %d", &a, &b) == 2) flames += b;
          else if (std::sscanf(line, "gems %d", &a) == 1) gems = a;
        }
        std::fclose(f);
      }
      const Rectangle b1 = { cx - 110, r.y + ch - 112, 220, 44 }, b2 = { cx - 110, r.y + ch - 60, 220, 40 };
      if (slotAsk == s) {
        pui::label("Delete this save?", cx, r.y + 110, 20, { 236, 200, 170, 240 }, 1);
        pui::label("It cannot be undone.", cx, r.y + 138, 12, { 170, 150, 135, 230 }, 1);
        if (pui::plateButton(b1, "DELETE", pui::OAK, true, 20)) { std::remove(slotPath(s)); slotAsk = 0; }
        if (pui::plateButton(b2, "KEEP", pui::OAK, true, 20)) slotAsk = 0;
      } else if (saved) {
        pui::label(level > 50 ? "All fifty levels" : TextFormat("Level %d", std::max(1, level)), cx, r.y + 100, 20, { 236, 220, 196, 240 }, 1);
        pui::flame(cx - 60, r.y + 140, uiT);
        pui::label(TextFormat("%d", flames), cx - 44, r.y + 140, 20, { 255, 214, 150, 240 });
        pui::gem(cx + 34, r.y + 140);
        pui::label(TextFormat("%d", gems), cx + 50, r.y + 140, 20, { 200, 226, 240, 240 });
        if (pui::plateButton(b1, "CONTINUE", pui::EMBER, true, 20)) openSlot(s, false);
        if (pui::plateButton(b2, "DELETE", pui::OAK, true, 20)) slotAsk = s;
      } else {
        pui::label("Empty", cx, r.y + 120, 20, { 150, 140, 130, 220 }, 1);
        if (pui::plateButton(b1, "NEW GAME", pui::EMBER, true, 20)) openSlot(s, true);
      }
    }
    if (pui::plateButton({ tcx - 80, y0 + ch + 34, 160, 40 }, "BACK", pui::OAK, true, 20)) { slotsOpen = false; slotAsk = 0; }
  } else if (!settingsOpen) {
    struct Item { const char* label; int size; };
    const Item items[] = { { "PLAY", 50 }, { "SETTINGS", 50 }, { "EXIT", 50 } };   // all large, as Play is; the chosen one grows a step more
    constexpr int N = 3;
    static int sel = std::getenv("EW_HOMESEL") ? std::atoi(std::getenv("EW_HOMESEL")) : 0;   // (dev: start on another item)
    static float ease[3] = {};   // each item's own grow (0..1), eased toward chosen / not
    sel = std::clamp(sel, 0, N - 1);
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) sel = (sel + 1) % N;
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) sel = (sel + N - 1) % N;
    const Vector2 m = GetMousePosition();
    float y = std::round(std::max(sy + 90, SH * 0.6f));
    int go = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE) ? sel : -1;
    for (int i = 0; i < N; i++) {
      const Item& it = items[i];
      const float h = 84.0f;   // every row the same height: nothing shifts as one grows
      const Rectangle hit = { tcx - 240, y, 480, h };   // a wide band: anywhere along the row picks it
      const bool over = CheckCollisionPointRec(m, hit);
      if (over) { ui::markConsumed(); sel = i; if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) go = i; }
      float& a = ease[i];
      a = std::clamp(a + (sel == i ? 1.0f : -1.0f) * std::min(0.1f, GetFrameTime()) * 9, 0.0f, 1.0f);
      const int size = it.size + (int)std::lround(a) * 10;   // 50 -> 60 (a whole step of the pixel type)
      const float w = ui::measure(it.label, size).x;
      const float cy = y + h / 2;
      if (a > 0.01f) {   // a soft glow behind, a flame either side
        BeginBlendMode(BLEND_ADDITIVE);
        DrawCircleGradient((int)tcx, (int)cy, w * 0.75f + 30, { (unsigned char)(70 * a), (unsigned char)(34 * a), 10, 255 }, { 0, 0, 0, 255 });
        EndBlendMode();
        const float fx = w / 2 + 28;
        if (a > 0.5f) { pui::flame(tcx - fx, cy, uiT); pui::flame(tcx + fx, cy, uiT + 0.25f); }   // only on the chosen one (none lingering on the last)
      }
      const Color base = { 226, 214, 196, 235 };
      const Color c = { (unsigned char)(base.r + (255 - base.r) * a), (unsigned char)(base.g + (220 - base.g) * a), (unsigned char)(base.b + (150 - base.b) * a), 255 };
      pui::label(it.label, tcx, cy, size, c, 1);
      y += h;
    }
    switch (go) {
      case 0: slotsOpen = true; slotAsk = 0; break;
      case 1: settingsOpen = true; break;
      case 2: app.quit = true; break;
      default: break;
    }
  }
  ui::text("v" EW_VERSION, SW - 24, SH - 30, 10, ui::DIM, 2);
  ui::setFace(oldFace);
}

// ================================================================ the world map
// The map itself, and three medallions in its corners: Tower Upgrades (top left), the Hero Hall
// (top right), the Enemy Encyclopedia (bottom right). Esc goes back to the title.
void WorldScene::drawMapUi() {
  const float SW = (float)GetScreenWidth(), SH = (float)GetScreenHeight();
  const bool sheet = heroesOpen || upgradesOpen || bestiaryOpen || settingsOpen;
  if (sheet) {   // the gem screens stand on the map, blurred
    if (!blurTex.id) { overworld.render(false); captureBlur(); }
    ui::setDark(overworld.viewDarkness());
    drawBlur(0.3f);
    return;
  }
  overworld.render(true);
  ui::setDark(overworld.viewDarkness());
  const bool live = !modalLevel && !settingsOpen;
  const int p = pui::P();
  {   // the foe on the encyclopedia's shield: the first one (its art loaded once)
    static bool loaded = false;
    if (!loaded) { if (art.ensureEnemy(lore(0).kind, 0)) R.atlas.upload(); loaded = true; }
  }
  // Three flat pedestals, each with what it opens standing on it: a tower, your hero, a foe.
  const float boxS = 38.0f * p, side = 19.0f * p + 14;
  struct Corner { Vector2 base; bool* open; int id; };
  Corner cs[] = { { { side, SH - 13.0f * p - 14 }, &upgradesOpen, 0 },   // bottom left (back stands top left)
                  { { SW - side, boxS + 16 }, &heroesOpen, 1 },
                  { { SW - side, SH - 13.0f * p - 14 }, &bestiaryOpen, 2 } };
  for (Corner& k : cs) {
    k.base = { pui::snap(k.base.x), pui::snap(k.base.y) };
    Rectangle pic{};
    if (pui::pedestal(k.base, k.id, &pic, live)) *k.open = true;
    // all three the same height above the pedestal, facing you, each stood by its own foot point (the
    // sprite's pivot) on the pedestal's middle, so it is centred whatever margins its art has
    const float feet = pic.y + pic.height, cx = pic.x + pic.width / 2, fh = pic.height;
    auto stand = [&](const Sprite& sp, float height) {
      const float kk = height / sp.src.height;
      const Rectangle dst = { std::round(cx - sp.pivot.x * kk), std::round(feet - sp.pivot.y * kk), std::round(sp.src.width * kk), std::round(sp.src.height * kk) };
      DrawTexturePro(R.atlas.albedoOf(sp.page), sp.src, dst, { 0, 0 }, 0, WHITE);
    };
    if (k.id == 0) { if (art.towers.ok) stand(R.atlas[art.towers.keep[0]], fh * 0.82f); }
    else if (k.id == 1) { if (art.heroes.ok) stand(R.atlas[art.heroes.first[std::clamp(meta().hero, 0, HEROES - 1)] + (int)(uiT * 1.6f) % 2], fh * 0.95f); }   // direction 0: toward the camera
    else { const float eh = fh * 0.66f; enemyPortrait(lore(0).kind, 0, { cx, feet - eh * 0.5f + fh * 0.02f }, eh); }
  }
  if (live && pui::iconButton({ pui::snap(SW * 0.05f), pui::snap(SH * 0.075f) }, pui::G_LEFT, false, uiT)) { screen = Screen::Home; sound::play("ui_back", 0.85f); }   // back home, as on the sheets
  if (live && !overworld.editing) overworld.drawStrip(SW / 2, pui::snap(SH - 36), std::round(std::min(560.0f, SW * 0.38f)));   // the road in one bar, bottom centre
  if (devUi) {
    if (ui::button({ SW / 2 - 80, 20, 160, 46 }, overworld.editing ? "Done" : "Edit map", overworld.editing ? ui::Primary : ui::Normal, live)) overworld.editing = !overworld.editing;
    if (overworld.editing) overworld.drawEditor();
  }
}

void WorldScene::drawLevelModal() {
  // As the pause screen: the map under a quiet dark veil, the level's name large in the pixel type,
  // its land beneath between gilt rules, the flames won, then two shields: Back and Begin.
  const float SW = (float)GetScreenWidth(), SH = (float)GetScreenHeight();
  const int p = pui::P();
  const auto& lv = overworld.levels();
  if (modalLevel < 1 || modalLevel > (int)lv.size()) { modalLevel = 0; return; }
  const LevelNode& nd = lv[modalLevel - 1];
  const LevelDesign* d = levelDesign(nd.number);
  DrawRectangle(0, 0, (int)SW, (int)SH, { 10, 8, 14, 195 });
  const float cy = std::round(SH * 0.56f), ty = cy - 22.0f * p - 150;
  const int oldFace = ui::face();
  ui::setFace(-1);
  ui::text(TextFormat("LEVEL %d", nd.number), SW / 2, ty - 34, 20, Fade(ui::GILT, 0.92f), 1, true);
  ui::text(d ? d->name : "The road ends here", SW / 2, ty, 60, ui::CREAM, 1, true);
  ui::setFace(oldFace);
  const char* land = d ? d->realm : "not built yet";
  const float lw = ui::measure(land, 20).x, ly = ty + 86;
  ui::text(land, SW / 2, ly, 20, Fade(ui::CREAM, 0.88f), 1);
  pui::rule(SW / 2, ly, lw);
  if (const int f = d ? stars[nd.number] : 0; f > 0)
    for (int k = 0; k < f; k++) pui::flame(SW / 2 + (k - (f - 1) / 2.0f) * 14.0f * p, ly + 46, uiT + k * 0.3f);
  const float gap = 56.0f * p;
  struct S { pui::Glyph g; const char* name; };
  const S sh[2] = { { pui::G_LEFT, "Back" }, { pui::G_PLAY, "Begin" } };
  const int n = d ? 2 : 1;
  for (int i = 0; i < n; i++) {
    const Vector2 c = { std::round(SW / 2 + (n == 2 ? (i - 0.5f) * gap : 0)), cy };
    const bool hot = Vector2Distance(GetMousePosition(), c) < 22.0f * p;
    ui::text(sh[i].name, c.x, cy + 30.0f * p, 20, hot ? ui::GILT : Fade(ui::CREAM, 0.82f), 1);
    if (pui::roundShield(c, sh[i].g)) { if (i == 0) modalLevel = 0; else { pendingLevel = nd.number; modalLevel = 0; } }
  }
  if (IsKeyPressed(KEY_ENTER)) { if (d) pendingLevel = nd.number; modalLevel = 0; }
}

void WorldScene::drawLoading() {
  // A quiet hearth while the level is painted: the map sinks into the dark, one flame burns in the
  // middle in a breathing glow with embers rising off it, the level's name beneath, and a row of
  // coals that catch one by one as the painting goes.
  const float SW = (float)GetScreenWidth(), SH = (float)GetScreenHeight();
  const int px = pui::P();
  overworld.render(false);
  DrawRectangle(0, 0, (int)SW, (int)SH, { 8, 6, 10, 225 });
  const auto& lv = overworld.levels();
  const LevelDesign* d = levelDesign(pendingLevel);
  if (pendingLevel >= 1 && pendingLevel <= (int)lv.size()) ui::setDark(Overworld::darknessAt(lv[pendingLevel - 1].pos.x));
  const float cx = SW / 2, cy = std::round(SH * 0.42f);
  const float breathe = 0.8f + 0.2f * std::sin(uiT * 1.7f) * std::sin(uiT * 0.9f + 1);
  BeginBlendMode(BLEND_ADDITIVE);
  const Color gl = ui::tone({ 110, 46, 12, 255 }, { 62, 44, 110, 255 });   // a hearth's glow, or moonfire in the dark world
  DrawCircleGradient((int)cx, (int)cy, SH * 0.32f, { (unsigned char)(gl.r * breathe), (unsigned char)(gl.g * breathe), (unsigned char)(gl.b * breathe), 255 }, { 0, 0, 0, 255 });
  EndBlendMode();
  for (int i = 0; i < 18; i++) {   // embers off the flame (each one's path a function of time)
    const float h1 = std::fmod(i * 0.6180339f, 1.0f), h2 = std::fmod(i * 0.4142135f + 0.3f, 1.0f);
    const float life = SH * (0.18f + 0.14f * h1), k = std::fmod(uiT * (22 + 30 * h2) + h1 * life, life), fade = 1 - k / life;
    const float x = cx + (h1 - 0.5f) * 50 + std::sin(uiT * (0.7f + h2) + i) * (10 + k * 0.12f);
    DrawRectangle((int)pui::snap(x), (int)pui::snap(cy - k), h2 > 0.7f ? 2 * px : px, h2 > 0.7f ? 2 * px : px,
                  h2 > 0.5f ? Color{ 255, 196, 120, (unsigned char)(220 * fade) } : Color{ 240, 110, 60, (unsigned char)(200 * fade) });
  }
  pui::heartflame(cx, cy, uiT, 1, 0, 2 * px);   // the HUD's living flame, larger
  const int oldFace = ui::face();
  ui::setFace(-1);
  const float ty = cy + 22.0f * px + 30;
  if (pendingLevel < 0) ui::text("SANDBOX", cx, ty, 30, ui::CREAM, 1, true);
  else {
    ui::text(TextFormat("LEVEL %d", pendingLevel), cx, ty, 20, Fade(ui::GILT, 0.92f), 1, true);
    if (d) ui::text(d->name, cx, ty + 30, 30, ui::CREAM, 1, true);
  }
  ui::setFace(oldFace);
  // the coals: twelve in a row, each catching as the painting passes it
  const float prog = std::getenv("EW_LOADING") ? 0.55f : levelBuilding ? std::clamp(paintProgress(), 0.0f, 1.0f) : 0.0f;   // (dev capture: half way)
  const int N = 12;
  const float cs = 3.0f * px, gap = 4.0f * px, rowW = N * cs + (N - 1) * gap, rx = std::round(cx - rowW / 2), ry = std::round(ty + 100);
  for (int i = 0; i < N; i++) {
    const float lit = std::clamp(prog * N - i, 0.0f, 1.0f);
    const float glow = lit * (0.8f + 0.2f * std::sin(uiT * 3 + i * 1.3f));
    const float x = rx + i * (cs + gap);
    if (lit > 0) {
      BeginBlendMode(BLEND_ADDITIVE);
      const Color cg = ui::tone({ 90, 36, 8, 255 }, { 50, 38, 96, 255 });
      DrawCircleGradient((int)(x + cs / 2), (int)(ry + cs / 2), cs * 1.8f, { (unsigned char)(cg.r * glow), (unsigned char)(cg.g * glow), (unsigned char)(cg.b * glow), 255 }, { 0, 0, 0, 255 });
      EndBlendMode();
    }
    const Color dark = ui::tone({ 46, 34, 30, 255 }, { 34, 32, 48, 255 }), hot = ui::tone({ 255, 168, 80, 255 }, { 196, 172, 255, 255 });   // coals, or moonstones
    const Color c = { (unsigned char)(dark.r + (hot.r - dark.r) * glow), (unsigned char)(dark.g + (hot.g - dark.g) * glow), (unsigned char)(dark.b + (hot.b - dark.b) * glow), 255 };
    DrawRectangle((int)x, (int)ry, (int)cs, (int)cs, c);
  }
  static const char* WHAT[] = { "Laying the road", "Growing the meadow", "Raising the farmsteads", "Lighting the Heartflame" };
  ui::text(WHAT[std::min(3, (int)(prog * 4))], cx, ry + cs + 22, 12, ui::DIM, 1);
  loadingShown = true;
}

// The staged reveal's dressing (see Analysis/LoadingReveal.md): seven stages, each LOAD_STAGE_T
// seconds — camera, plain, grass, path, terrain, environment, UI. Stages 2-3 draw onto the plain
// (grass speckles grow, the road draws itself); terrain lifts a veil off the real painted ground;
// environment and UI submit in their own stages. Screen-space, gone when pendingLevel clears.
void WorldScene::drawLoadReveal() {
  loadingShown = true;   // frame()'s build gate waits for a loading screen to have shown (drawLoading did this)
  const int SW = GetScreenWidth(), SH = GetScreenHeight();
  const int st = loadStageI;
  const float sf = std::clamp(loadStageT / LOAD_STAGE_T, 0.0f, 1.0f);   // fraction through this stage
  if (st < 4) {   // camera / plain / grass / path, over the painting ground
    static const Color PLAIN[5] = { { 122, 170, 94, 245 }, { 150, 162, 98, 245 }, { 96, 140, 86, 245 }, { 152, 160, 104, 245 }, { 128, 134, 108, 245 } };
    const Color plain = world == World::Dark ? Color{ 76, 68, 100, 245 } : PLAIN[(int)map.biome % 5];
    DrawRectangle(0, 0, SW, SH, plain);
    const float gn = st < 2 ? 0.0f : st == 2 ? sf : 1.0f;   // grass speckles (world-seeded), grown across their stage
    const int n = (int)(gn * 800);
    for (int i = 0; i < n; i++) {
      uint32_t h = (uint32_t)(i + 1) * 2654435761u; h ^= h >> 13; h *= 2246822519u; h ^= h >> 15;
      Vector2 w = { (h % 10000) / 10000.0f * map.W, ((h >> 10) % 10000) / 10000.0f * map.H };
      const Vector2 s = GetWorldToScreen2D(w, cam);
      if (s.x < -4 || s.y < -4 || s.x > SW + 4 || s.y > SH + 4) continue;
      const Color c = (h & 1) ? Color{ 88, 138, 70, 200 } : Color{ 168, 196, 116, 200 };
      DrawRectangle((int)s.x, (int)s.y, 3, 3, c);
    }
    const float rf = st < 3 ? 0.0f : sf;   // path: the road draws itself across its stage
    const auto& road = map.roadLine;
    if (rf > 0 && road.size() > 1) {
      const int upto = std::max(2, (int)(road.size() * rf));
      const float lw = std::max(4.0f, 13.0f * cam.zoom);
      for (int pass = 0; pass < 2; pass++) {
        const Color c = pass == 0 ? Color{ 150, 122, 84, 235 } : Color{ 202, 176, 128, 235 };
        const float wdt = pass == 0 ? lw + 4 : lw;
        for (int i = 1; i < upto; i++) {
          const Vector2 a = GetWorldToScreen2D(road[i - 1], cam), b = GetWorldToScreen2D(road[i], cam);
          DrawLineEx(a, b, wdt, c);
          DrawCircle((int)b.x, (int)b.y, wdt * 0.5f, c);
        }
      }
    }
  } else if (st == 4) {   // terrain: veil lifts off the painted ground across the stage
    DrawRectangle(0, 0, SW, SH, { 10, 8, 14, (unsigned char)(190 * (1.0f - sf)) });
  }
  // the card: rides the bottom, fading out through the UI stage (the last one)
  const float fade = st < 6 ? 1.0f : 1.0f - sf;
  if (fade <= 0) return;
  const float overall = (st + sf) / 7.0f;
  static const char* STAGE[] = { "Finding the camera", "Laying the plain", "Growing the grass", "Laying the path",
                                 "Raising the terrain", "Filling the woods", "Lighting the lamps" };
  const int si = st;
  const float cw = 460, ch = 86, cx = std::round(SW / 2.0f - cw / 2), cy = std::round(SH - ch - 22);
  const unsigned char A = (unsigned char)(235 * fade);
  DrawRectangleRounded({ cx + 2, cy + 3, cw, ch }, 0.25f, 8, { 0, 0, 0, (unsigned char)(110 * fade) });
  DrawRectangleRounded({ cx, cy, cw, ch }, 0.25f, 8, { 22, 17, 12, A });
  DrawRectangleRoundedLinesEx({ cx, cy, cw, ch }, 0.25f, 8, 1.5f, { 176, 132, 60, A });
  const int oldFace = ui::face(); ui::setFace(-1);
  const LevelDesign* d = pendingLevel >= 1 ? levelDesign(pendingLevel) : nullptr;
  const char* title = pendingLevel < 0 ? "SANDBOX" : d ? TextFormat("LEVEL %d — %s", pendingLevel, d->name) : TextFormat("LEVEL %d", pendingLevel);
  ui::text(title, SW / 2.0f, cy + 12, 20, Fade(ui::GILT, fade), 1, true);
  ui::text(STAGE[si], SW / 2.0f, cy + 38, 14, Fade(ui::CREAM, fade), 1, true);
  ui::setFace(oldFace);
  const int N = 12;   // coals, as on the hearth screen
  const float cs = 8, gap = 6, rowW = N * cs + (N - 1) * gap, rx = std::round(SW / 2.0f - rowW / 2), ry = cy + ch - 16;
  for (int i = 0; i < N; i++) {
    const float lit = std::clamp(overall * N - i, 0.0f, 1.0f) * fade;
    const Color c = { (unsigned char)(46 + 209 * lit), (unsigned char)(34 + 134 * lit), (unsigned char)(30 + 50 * lit), A };
    DrawRectangle((int)(rx + i * (cs + gap)), (int)ry, (int)cs, (int)cs, c);
  }
}

// The pause menu: the level stops, the scene behind blurs, and four shields stand under the word
// Paused: settings, resume, the world map (the level selector), home. Each is named under it.
// Esc resumes too.
void WorldScene::drawPause() {
  if (settingsOpen) { drawSettings(); return; }
  if (!paused || editMode || screen != Screen::Level) return;
  const float SW = (float)GetScreenWidth(), SH = (float)GetScreenHeight();
  const int p = pui::P();
  // Minimal: the blurred level under a quiet dark veil, one small word, three shields in a row.
  DrawRectangle(0, 0, (int)SW, (int)SH, { 10, 8, 14, 120 });
  const int oldFace = ui::face();
  ui::setFace(-1);
  const float cy = std::round(SH * 0.54f), gap = 56.0f * p;
  ui::text("PAUSED", SW / 2, cy - 22.0f * p - 120, 60, { 240, 226, 200, 240 }, 1, true);
  ui::setFace(oldFace);
  struct S { pui::Glyph g; const char* name; };
  static const S SH4[4] = { { pui::G_GEAR, "Settings" }, { pui::G_PLAY, "Resume" }, { pui::G_MAP, "World map" }, { pui::G_HOME, "Title" } };
  for (int i = 0; i < 4; i++) {
    const Vector2 c = { std::round(SW / 2 + (i - 1.5f) * gap), cy };
    const bool hot = Vector2Distance(GetMousePosition(), c) < 22.0f * p;
    ui::text(SH4[i].name, c.x, cy + 30.0f * p, 20, hot ? Color{ 255, 226, 150, 255 } : Color{ 220, 206, 186, 210 }, 1);
    if (!pui::roundShield(c, SH4[i].g)) continue;
    if (i == 0) settingsOpen = true;
    else if (i == 1) paused = false;
    else if (i == 2) { paused = false; screen = Screen::Map; }   // the level selector
    else { paused = false; screen = Screen::Home; }
  }
}

} // namespace ew
