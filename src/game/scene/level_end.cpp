// The end of a level (victory with stars by the Heartflame's health, or defeat) and the campaign's
// saved progress (progress.txt: the highest open level, stars per level).
#include "game/meta/meta.h"
#include "game/towers/roster.h"
#include "game/scene/world_scene.h"
#include "game/ui/theme.h"
#include "game/ui/pixui.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>

namespace ew {

namespace { int forcedResult() { static const char* r = std::getenv("EW_RESULT"); return !r ? 0 : std::strcmp(r, "lost") ? 1 : 2; } }   // dev: shows the card (screenshots)

bool WorldScene::levelOver() const {
  const bool won = (campaignLevel && waves.state == WaveDirector::State::Won && enemies.count() == 0) || forcedResult() == 1;
  const bool lost = (lives <= 0 && heartOutT > 3.5f) || forcedResult() == 2;   // watch it go out first
  return screen == Screen::Level && (won || lost);
}

// A stone brazier on the result card, its bowl's rim at (cx, cy). Lit: a flame that catches
// `litT` seconds after the card opens, with a bloom as it takes; unlit: cold coals and a thread of
// smoke. Drawn in UI texels like the rest of the pixel kit.
void WorldScene::brazier(float cx, float cy, bool lit, float litT, float t, Color tint) {
  const int p = pui::P();
  const float k = 1.35f;   // the stand, a little larger than the kit's texel
  auto px = [&](float x, float y, float w, float h, Color c) { DrawRectangle((int)pui::snap(cx + x * k * p), (int)pui::snap(cy + y * k * p), (int)std::ceil(w * k * p), (int)std::ceil(h * k * p), c); };
  const Color S0 = { 34, 30, 38, 255 }, S1 = { 74, 70, 80, 255 }, S2 = { 112, 108, 118, 255 }, S3 = { 156, 150, 158, 255 };
  // the stand: a foot, a stem, the bowl (wide at the rim), its lip lit from the upper left
  px(-6, 12, 12, 2, S0); px(-5, 11, 10, 2, S1);
  px(-2, 6, 4, 6, S0); px(-1, 6, 2, 5, S1);
  for (int r = 0; r < 6; r++) { const float hw = 9 - r * 0.9f; px(-hw - 1, r, 2 * hw + 2, 1, S0); px(-hw, r, 2 * hw, 1, r < 2 ? S2 : S1); }
  px(-10, -1, 20, 2, S0); px(-9, -1, 18, 1, S3); px(-9, 0, 18, 1, S2);
  const float u = std::clamp((resultT - litT) / 0.35f, 0.0f, 1.0f);   // how far the flame has caught
  if (lit && u > 0) {
    const float pop = 1 + 0.6f * std::sin(u * PI) * (1 - u);                // it flares as it takes, then settles
    BeginBlendMode(BLEND_ADDITIVE);
    const float gr = (34 + 26 * std::sin(u * PI)) * p * 0.5f;
    DrawCircleGradient((int)cx, (int)(cy - 8 * p), gr * pop * 1.6f, { (unsigned char)(110 * u), (unsigned char)(54 * u), (unsigned char)(16 * u), 255 }, { 0, 0, 0, 255 });
    EndBlendMode();
    px(-7, -2, 14, 1, { 255, 170, 70, (unsigned char)(255 * u) });           // the coals glowing in the bowl
    const int fp = std::max(1, (int)std::round(p * 2 * (0.6f + 0.4f * u) * pop));
    pui::flame(cx, cy - 6.0f * fp, t + litT, fp);
  } else {   // cold: dark coals, a thread of smoke rising and fading
    px(-7, -2, 14, 1, { 58, 42, 44, 255 });
    for (int k = 0; k < 7; k++) {
      const float ph = std::fmod(t * 0.35f + k / 7.0f + tint.r * 0.001f, 1.0f);
      const float y = -4 - ph * 26, x = std::sin(ph * 6 + k) * (1 + ph * 3);
      px(x, y, 1, 1, { 190, 184, 196, (unsigned char)(90 * (1 - ph) * std::min(1.0f, ph * 5)) });
    }
  }
}

// End of a level. The scene behind blurs under a veil (warm when the flame holds, cold dusk when it
// is out). The level's number and name between gilt rules; the verdict in the pixel face; three
// braziers whose flames (by the Heartflame left, of 20: 18+ three, 13+ two, 9+ one) catch one after
// another; a quiet line of what was kept and earned; round shields to go on. Enter takes the first
// choice. Everything comes in over the first second.
void WorldScene::drawResult() {
  const bool won = (campaignLevel && waves.state == WaveDirector::State::Won && enemies.count() == 0) || forcedResult() == 1;
  const float SW = (float)GetScreenWidth(), SH = (float)GetScreenHeight();
  const int p = pui::P();
  const int got = flamesFor(std::min(lives, maxLives - bonusLives), maxLives - bonusLives);
  if (won && !resultShown) {
    resultShown = true;
    prevStars = campaignLevel >= 1 && campaignLevel < 64 ? stars[campaignLevel] : 0;
    if (campaignLevel >= 1 && campaignLevel < 64) {
      gemsWon = Meta::reward(campaignLevel >= unlockedLevel, stars[campaignLevel], got);   // gems: the first win, and flames above the old best
      meta().gems += gemsWon;
      if (gemsWon > 0) sound::play("gem_earned", 0.9f);
      stars[campaignLevel] = std::max(stars[campaignLevel], got);
      meta().flamesEarned = 0; for (int i = 1; i < 64; i++) meta().flamesEarned += stars[i];   // flames above the old best join the purse for upgrades IV-V
    }
    unlockedLevel = std::max(unlockedLevel, campaignLevel + 1);
    overworld.setUnlocked(UNLOCK_ALL ? (int)overworld.levels().size() : unlockedLevel);
    overworld.setFlawless(stars, 64);
    saveProgress();
  }
  resultT += GetFrameTime();
  const float in = std::clamp(resultT / 0.8f, 0.0f, 1.0f), ease = in * in * (3 - 2 * in);
  // the veil: warm light rising from below (won), or a cold dusk settling (lost)
  {
    const Color top = won ? Color{ 24, 14, 8, (unsigned char)(120 * ease) } : Color{ 8, 10, 22, (unsigned char)(150 * ease) };
    const Color bot = won ? Color{ 120, 60, 18, (unsigned char)(110 * ease) } : Color{ 20, 26, 48, (unsigned char)(170 * ease) };
    DrawRectangleGradientV(0, 0, (int)SW, (int)SH, top, bot);
    DrawRectangle(0, 0, (int)SW, (int)SH, { 10, 8, 14, (unsigned char)(70 * ease) });
  }
  const float rise = (1 - ease) * 24;   // it settles into place
  const float cy = std::round(SH / 2 - 31.0f * p + rise);   // the whole card (heading to the shields' names) centred on the screen
  const unsigned char A = (unsigned char)(255 * ease);
  // the level, between gilt rules
  const LevelDesign* ld = campaignLevel ? levelDesign(campaignLevel) : nullptr;
  const char* head = ld ? TextFormat("LEVEL %d   %s", campaignLevel, ld->name) : "SANDBOX";
  const float hy = cy - 64.0f * p;
  pui::label(head, SW / 2, hy, 20, { 226, 210, 186, A }, 1);
  pui::rule(SW / 2, hy, ui::measure(head, 20).x, ease);
  // the verdict
  {
    const int oldFace = ui::face();
    ui::setFace(-1);
    ui::text(won ? "THE FLAME HOLDS" : "THE FLAME IS OUT", SW / 2, hy + 14.0f * p, 60,
             won ? Color{ 255, 222, 150, A } : Color{ 200, 196, 214, A }, 1, true);
    ui::setFace(oldFace);
  }
  // three braziers
  const float by = cy + 16.0f * p, gap = 46.0f * p;
  for (int i = 0; i < 3; i++) brazier(std::round(SW / 2 + (i - 1) * gap), by, won && i < got, 0.7f + i * 0.45f, uiT, { (unsigned char)(i * 60), 0, 0, 255 });
  // what was kept and earned
  {
    const float ly = by + 34.0f * p;
    const Color dim = { 214, 200, 176, A }, gold = { 255, 226, 150, A };
    if (won) {
      const float after = 0.7f + std::max(0, got) * 0.45f + 0.2f;
      const int shownGems = (int)std::round(gemsWon * std::clamp((resultT - after) / 0.6f, 0.0f, 1.0f));
      const char* a = TextFormat("Heartflame  %d / %d", lives, maxLives);
      const char* b = TextFormat("Waves  %d / %d", waves.total(), waves.total());
      const char* c = gemsWon > 0 ? TextFormat("+%d", shownGems) : nullptr;
      const float wa = ui::measure(a, 20).x, wb = ui::measure(b, 20).x, wc = c ? ui::measure(c, 20).x + 34 : 0, sep = 44;
      float x = SW / 2 - (wa + wb + wc + (c ? 2 : 1) * sep) / 2;
      pui::label(a, x, ly, 20, dim); x += wa + sep / 2;
      DrawRectangle((int)pui::snap(x - p), (int)pui::snap(ly - p), 2 * p, 2 * p, { 200, 160, 90, A }); x += sep / 2;
      pui::label(b, x, ly, 20, dim); x += wb + sep / 2;
      if (c) {
        DrawRectangle((int)pui::snap(x - p), (int)pui::snap(ly - p), 2 * p, 2 * p, { 200, 160, 90, A }); x += sep / 2;
        pui::gem(x + 10, ly, A); pui::label(c, x + 30, ly, 20, { 150, 220, 255, A });
      }
      if (got > prevStars && prevStars > 0 && resultT > after) pui::label("A new best", SW / 2, ly + 34, 20, gold, 1);
    } else {
      const int reached = std::clamp(waves.wave, 1, std::max(1, waves.total()));
      pui::label(TextFormat("The road fell on wave %d of %d", reached, waves.total()), SW / 2, ly, 20, dim, 1);
    }
  }
  // round shields, named underneath: the main choice in the middle
  if (resultT < 0.5f) return;
  struct Opt { pui::Glyph g; const char* name; int act; };   // act 0 replay, 1 next, 2 map
  const bool next = won && levelDesign(campaignLevel + 1);
  Opt o[3]; int n = 0;
  o[n++] = { pui::G_BACK, won ? "Replay" : "Retry", 0 };
  if (next) o[n++] = { pui::G_PLAY, "Next level", 1 };
  o[n++] = { pui::G_MAP, "World map", 2 };
  const float sy = std::round(SH / 2 - 31.0f * p + 96.0f * p), sg = 64.0f * p;
  int act = -1;
  for (int i = 0; i < n; i++) {
    const Vector2 c = { std::round(SW / 2 + (i - (n - 1) / 2.0f) * sg), sy };
    const bool hot = Vector2Distance(GetMousePosition(), c) < 22.0f * p;
    ui::text(o[i].name, c.x, sy + 30.0f * p, 20, hot ? Color{ 255, 226, 150, 255 } : Color{ 220, 206, 186, 210 }, 1);
    if (pui::roundShield(c, o[i].g)) act = o[i].act;
  }
  if (IsKeyPressed(KEY_ENTER)) act = next ? 1 : won ? 2 : 0;
  if (act == 0) { if (campaignLevel) pendingLevel = campaignLevel; else newLevel(seed); }
  else if (act == 1) pendingLevel = campaignLevel + 1;
  else if (act == 2) screen = Screen::Map;
}

const char* WorldScene::slotPath(int s) { return TextFormat("save%d.txt", s); }

void WorldScene::openSlot(int s, bool fresh) {
  slot = s;
  unlockedLevel = 1;
  for (int& v : stars) v = 0;
  meta() = Meta{};
  if (fresh) saveProgress(); else loadProgress();
  overworld.setUnlocked(UNLOCK_ALL || std::getenv("EW_ALLOPEN") ? (int)overworld.levels().size() : unlockedLevel);
  overworld.setFlawless(stars, 64);
  slotsOpen = false; slotAsk = 0;
  screen = Screen::Map;
}

void WorldScene::loadProgress() {
  if (!slot) return;
  std::FILE* f = std::fopen(slotPath(slot), "r");
  if (!f) return;
  char line[128];
  int version = 1;
  bool hadGems = false;
  while (std::fgets(line, sizeof line, f)) {
    int a, b;
    if (std::sscanf(line, "version %d", &a) == 1) { version = a; continue; }
    if (version < 2) break;   // progress from the old generated campaign: start the designed one fresh
    if (version < 3 && std::sscanf(line, "tup %d %d", &a, &b) == 2) {   // a save from the ten-tower roster: the spire was 3, the rest are gone
      if (a == 0 || a == 1 || a == 3) meta().towerUp[a == 3 ? TW_STORM : a] = std::clamp(b, 0, UP_STEPS);
      continue;
    }
    if (meta().parse(line)) { hadGems |= std::strncmp(line, "gems", 4) == 0; continue; }
    if (std::sscanf(line, "unlocked %d", &a) == 1) unlockedLevel = std::max(1, a);
    else if (std::sscanf(line, "stars %d %d", &a, &b) == 2 && a >= 0 && a < 64) stars[a] = b;
  }
  std::fclose(f);
  if (!hadGems) meta().gems = Meta::earnedBy(stars, unlockedLevel);
  meta().flamesEarned = 0; for (int i = 1; i < 64; i++) meta().flamesEarned += stars[i];
  if (!meta().seenSaved)   // a save from before the bestiary: the foes of the levels won
    for (int i = 1; i < unlockedLevel; i++) if (const LevelDesign* d = levelDesign(i)) for (EnemyKind k : planFor(*d).roster) meta().seen |= 1u << (int)k;   // a save from before gems: what its wins would have paid
}

void WorldScene::saveProgress() {
  if (!slot) return;
  std::FILE* f = std::fopen(slotPath(slot), "w");
  if (!f) return;
  std::fprintf(f, "version 3\nunlocked %d\n", unlockedLevel);
  for (int i = 1; i < 64; i++) if (stars[i]) std::fprintf(f, "stars %d %d\n", i, stars[i]);
  meta().save(f);
  std::fclose(f);
}

} // namespace ew
