// The world map's three gem screens, opened from its corners: Tower Upgrades (top left), the Hero
// Hall (top right) and the Enemy Encyclopedia (bottom right). Each stands on the map, blurred
// behind it, and is built from the pixel UI kit (game/ui/pixui.h).
#include "game/meta/meta.h"
#include "game/meta/bestiary.h"
#include "game/scene/world_scene.h"
#include "game/towers/roster.h"
#include "game/ui/pixui.h"
#include "game/ui/theme.h"
#include "rlgl.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace ew {

namespace {
const Color INK = { 62, 38, 24, 255 }, INK_FAINT = { 128, 98, 68, 255 };
const Color GEM_TXT = { 170, 226, 255, 255 };

/** Text wrapped to `w`; returns the y below the last line. */
float wrap(const char* s, float x, float y, float w, int size, Color c, bool shadow, float lh) {
  std::string line, word;
  auto flush = [&] { if (!line.empty()) { ui::text(line.c_str(), x, y, size, c, 0, shadow); y += lh; line.clear(); } };
  for (const char* q = s;; q++) {
    if (*q && *q != ' ') { word += *q; continue; }
    const std::string trial = line.empty() ? word : line + " " + word;
    if (!line.empty() && ui::measure(trial.c_str(), size).x > w) { flush(); line = word; }
    else line = trial;
    word.clear();
    if (!*q) break;
  }
  flush();
  return y;
}

void gemCount(float right, float cy) {   // centred on cy
  const char* g = TextFormat("%d", meta().gems);
  const float tw = ui::measure(g, 30).x;
  pui::gem(right - tw - 28, cy);
  pui::label(g, right, cy, 30, GEM_TXT, 2);
}

/** A tip on a walnut plate beside a point: a title, a line, and a status line. */
void tip(float ax, float ay, float minX, float maxX, const char* title, const char* body, const char* status, Color statusC, int cost) {
  const float w = 450, h = 156;
  float x = ax + 34;
  if (x + w > maxX) x = ax - 34 - w;
  x = std::max(minX, x);
  const float y = std::round(ay - h / 2);
  pui::plate({ x, y, w, h }, pui::WALNUT);
  ui::text(title, x + 22, y + 14, 20, ui::GILT);
  wrap(body, x + 22, y + 50, w - 44, 20, ui::CREAM, true, 28);
  float sx = x + 22;
  if (cost > 0) { pui::gem(sx + 12, y + h - 30); sx += 32; ui::text(TextFormat("%d", cost), sx, y + h - 44, 20, GEM_TXT); sx += ui::measure(TextFormat("%d", cost), 20).x + 16; }
  ui::text(status, sx, y + h - 44, 20, statusC);
}
}   // namespace

// ---------------------------------------------------------------- the blurred backdrop
void WorldScene::captureBlur() {
  rlDrawRenderBatchActive();
  const int w = GetRenderWidth(), h = GetRenderHeight();   // the real framebuffer (LoadImageFromScreen over-reads on scaled displays)
  Image im = { rlReadScreenPixels(w, h), w, h, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
  ImageResize(&im, std::max(1, im.width / 6), std::max(1, im.height / 6));
  ImageBlurGaussian(&im, 2);
  if (blurTex.id) UnloadTexture(blurTex);
  blurTex = LoadTextureFromImage(im);
  SetTextureFilter(blurTex, TEXTURE_FILTER_BILINEAR);
  UnloadImage(im);
}

void WorldScene::drawBlur(float darken) {
  if (!blurTex.id) return;
  DrawTexturePro(blurTex, { 0, 0, (float)blurTex.width, (float)blurTex.height }, { 0, 0, (float)GetScreenWidth(), (float)GetScreenHeight() }, { 0, 0 }, 0, WHITE);
  DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), { 10, 7, 12, (unsigned char)(255 * darken) });
}

void WorldScene::releaseBlur() { if (blurTex.id) { UnloadTexture(blurTex); blurTex = {}; } }

// A gem screen's board: the frame, its title on a walnut plate across the top edge, the gems at the
// top right, a back button at the top left (or Esc). Returns the board; `back` is set on a click.
Rectangle WorldScene::sheet(const char* title, bool& back) {
  const float SW = (float)GetScreenWidth(), SH = (float)GetScreenHeight();
  const Rectangle F = { pui::snap(SW * 0.05f), pui::snap(SH * 0.08f), pui::snap(SW * 0.9f), pui::snap(SH * 0.86f) };
  pui::frame(F);
  const float tw = std::max(360.0f, ui::measure(title, 30).x + 120);
  const Rectangle tp = { pui::snap(SW / 2 - tw / 2), pui::snap(F.y - 33), pui::snap(tw), 66 };
  pui::plate(tp, pui::WALNUT);
  pui::label(title, tp.x + tp.width / 2, tp.y + 33 - pui::P() * 0.5f, 30, ui::GILT, 1);
  const Rectangle bb = { pui::snap(F.x + 36), pui::snap(F.y + 36), 66, 57 };   // the top row: back (left), gems (right), on one centre line
  back = pui::plateButton(bb, nullptr, pui::OAK, true, 20, pui::G_BACK);
  gemCount(F.x + F.width - 44, bb.y + 28);
  if (sheetMsgT > 0) {   // a short answer to a click (not enough gems...)
    sheetMsgT -= GetFrameTime();
    const unsigned char a = (unsigned char)(255 * std::clamp(sheetMsgT, 0.0f, 1.0f));
    ui::text(sheetMsg.c_str(), SW / 2, F.y + F.height - 52, 20, { 255, 170, 120, a }, 1);
  }
  return F;
}

void WorldScene::note(const std::string& s) { sheetMsg = s; sheetMsgT = 2.6f; }

// ---------------------------------------------------------------- tower upgrades
// A table: five towers a page, their upgrades L1 (bottom) to L5 (top) on an iron stem above each
// tower's tile. Point at a step to read it; click the next one to buy it.
void WorldScene::drawUpgrades() {
  bool back = false;
  const Rectangle F = sheet("TOWER UPGRADES", back);
  if (back) { upgradesOpen = false; return; }
  Meta& g = meta();
  const int p = pui::P();
  const Vector2 m = GetMousePosition();
  const bool click = IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
  const int pages = (TOWER_TYPES + 4) / 5;
  upPage = std::clamp(upPage, 0, pages - 1);
  const float left = F.x + 230, right = F.x + F.width - 150, colW = (right - left) / 5;   // the table centred: labels and arrows on the left, the same margin on the right
  const float tileS = 102, nodeTop = F.y + 160, nodeBot = F.y + F.height - tileS - 170, stepY = (nodeBot - nodeTop) / (UP_STEPS - 1);
  for (int s = 0; s < UP_STEPS; s++) {   // the rows: L1..L5 and a dotted line across
    const float y = pui::snap(nodeBot - s * stepY);
    pui::label(TextFormat("L%d", s + 1), left - 30, y, 30, { 214, 196, 166, 255 }, 2);
    for (float x = left; x < right; x += 4 * p) DrawRectangle((int)pui::snap(x), (int)y, p, p, { 255, 236, 200, 26 });
  }
  int hovT = -1, hovS = -1;
  for (int c = 0; c < 5; c++) {
    const int t = upPage * 5 + c;
    if (t >= TOWER_TYPES) break;
    const TowerInfo& ti = towerInfo(t);
    const float x = pui::snap(left + colW * (c + 0.5f));
    const int up = g.towerUp[t];
    // the stem: iron, lit in the tower's colour as far as bought
    DrawRectangle((int)x - p, (int)nodeTop, 2 * p, (int)(nodeBot - nodeTop), { 30, 28, 34, 255 });
    if (up > 1) DrawRectangle((int)x - p, (int)(nodeBot - (up - 1) * stepY), 2 * p, (int)((up - 1) * stepY), ti.tint);
    for (int s = 0; s < UP_STEPS; s++) {
      const Vector2 c0 = { x, nodeBot - s * stepY };
      const bool over = Vector2Distance(m, c0) < 8 * p;
      if (over) { hovT = t; hovS = s; ui::markConsumed(); }
      const int state = s < up ? 2 : s == up && ti.built ? 1 : 0;
      pui::node(c0, state, ti.tint, over ? 1.0f : 0.0f, uiT);
      if (state == 1) {   // the next step shows its price beside it
        const char* pc = TextFormat("%d", towerStep(t, s).gems);
        pui::gem(c0.x + 9 * p + 10, c0.y);
        ui::text(pc, c0.x + 9 * p + 24, c0.y - 13, 20, g.gems >= towerStep(t, s).gems ? GEM_TXT : Color{ 220, 160, 150, 255 });
      }
      if (over && click) {
        const UpStep& st = towerStep(t, s);
        if (!ti.built) note(TextFormat("The %s arrives at level %d", ti.name, ti.unlock));
        else if (s < up) note("Already yours");
        else if (s > up) note(TextFormat("Buy L%d first", up + 1));
        else if (g.gems < st.gems) note("Not enough gems: win levels and their flames");
        else { g.gems -= st.gems; g.towerUp[t]++; saveProgress(); }
      }
    }
    // the tower's tile
    const Rectangle tile = { pui::snap(x - tileS / 2), pui::snap(nodeBot + 44), tileS, tileS };
    DrawEllipse((int)x, (int)(tile.y + tileS - 10), tileS * 0.34f, 7, { 0, 0, 0, 70 });   // just a soft shadow under the tower, no box
    towerPicture(t, { tile.x, tile.y - 4, tileS, tileS }, ti.built);
    if (!ti.built) pui::glyph(pui::G_LOCK, tile.x + tileS - 14, tile.y + 16, { 210, 196, 176, 220 }, 2);
    ui::text(ti.name, x, tile.y + tileS + 10, 20, ti.built ? ui::CREAM : Color{ 176, 164, 150, 255 }, 1);
    if (!ti.built) ui::text(TextFormat("Level %d", ti.unlock), x, tile.y + tileS + 38, 20, { 156, 142, 128, 255 }, 1);
    if (!ti.built) DrawRectangle((int)(x - colW / 2 + 6), (int)nodeTop - 12 * p, (int)colW - 12, (int)(nodeBot - nodeTop) + 24 * p, { 12, 8, 8, 90 });   // closed: shaded
  }
  // pages
  if (pages > 1) {
    const float my = pui::snap((nodeTop + nodeBot) / 2 - 30);
    if (pui::plateButton({ F.x + 30, my, 60, 60 }, nullptr, pui::OAK, upPage > 0, 20, pui::G_LEFT) || (IsKeyPressed(KEY_LEFT) && upPage > 0)) upPage--;
    if (pui::plateButton({ F.x + F.width - 90, my, 60, 60 }, nullptr, pui::OAK, upPage < pages - 1, 20, pui::G_RIGHT) || (IsKeyPressed(KEY_RIGHT) && upPage < pages - 1)) upPage++;
    for (int i = 0; i < pages; i++) DrawRectangle((int)pui::snap(F.x + F.width / 2 - (pages * 9 - 5) * p / 2.0f + i * 9 * p), (int)pui::snap(F.y + 62), 4 * p, 4 * p, i == upPage ? ui::GILT : Color{ 90, 76, 66, 255 });
  }
  if (hovT >= 0) {   // what the step gives
    const TowerInfo& ti = towerInfo(hovT);
    const UpStep& st = towerStep(hovT, hovS);
    const int up = g.towerUp[hovT];
    const char* status = !ti.built ? TextFormat("Arrives at level %d", ti.unlock) : hovS < up ? "Bought" : hovS > up ? TextFormat("Buy L%d first", up + 1) : g.gems >= st.gems ? "Click to buy" : "Not enough gems";
    const Color sc = hovS < up ? Color{ 150, 220, 120, 255 } : hovS == up && ti.built && g.gems >= st.gems ? ui::GILT : Color{ 200, 160, 140, 255 };
    tip(pui::snap(left + colW * (hovT % 5 + 0.5f)), nodeBot - hovS * stepY, F.x + 20, F.x + F.width - 20, TextFormat("L%d  %s", hovS + 1, st.name), st.blurb, status, sc, hovS >= up ? st.gems : 0);
  }
}

// ---------------------------------------------------------------- the hero hall
// Three columns on one grid: the hero (its case, and a row of < action >), its numbers (pips, the
// skill, its story), its five ranks (and the Upgrade button). The headers share a line; every column
// starts on the same line and ends on the same line.
void WorldScene::drawHeroes() {
  bool back = false;
  const Rectangle F = sheet("HERO HALL", back);
  if (back) { heroesOpen = false; return; }
  Meta& g = meta();
  const int p = pui::P();
  const Vector2 m = GetMousePosition();
  heroPage = (heroPage % HEROES + HEROES) % HEROES;
  const int h = heroPage;
  const HeroDef& d = heroDef(h);
  const bool owned = g.owned[h], chosen = owned && g.hero == h, reached = d.unlockLevel == 0 || unlockedLevel > d.unlockLevel;
  // the grid
  const float gut = 48, ix = F.x + 70, iw = F.width - 140;
  const float c0 = ix, w0 = std::round((iw - 2 * gut) * 0.31f);
  const float c1 = c0 + w0 + gut, w1 = std::round((iw - 2 * gut) * 0.39f);
  const float c2 = c1 + w1 + gut, w2 = iw - 2 * gut - w0 - w1;
  const float headY = F.y + 128, bodyTop = F.y + 196, bodyBot = F.y + F.height - 56;
  // ---- the hero
  {
    const float cx = c0 + w0 / 2;
    pui::label(d.name, cx, headY, 30, chosen ? ui::GILT : ui::CREAM, 1);
    pui::label(d.title, cx, headY + 36, 20, d.tint, 1);
    const float rowH = 60, rowY = bodyBot - rowH;
    const Rectangle card = { pui::snap(c0), pui::snap(bodyTop), pui::snap(w0), pui::snap(rowY - 20 - bodyTop) };
    pui::inset(card, { 22, 16, 15, 230 });
    for (int i = 0; i < 6; i++) DrawRectangle((int)(card.x + p), (int)(card.y + card.height - (i + 1) * 4 * p), (int)(card.width - 2 * p), 4 * p, { d.tint.r, d.tint.g, d.tint.b, (unsigned char)(6 + i * 4) });   // its colour rising from the floor
    const float ph = std::fmod(uiT, 4.0f);
    const int frame = !owned ? 0 : ph < 0.42f ? HF_ATTACK + std::min(2, (int)(ph / 0.14f)) : (int)(uiT * 1.6f) % 2;
    const Color tint = owned ? WHITE : reached ? Color{ 120, 116, 124, 255 } : Color{ 40, 36, 44, 255 };
    const float ps = std::min(card.width - 40, card.height - 24);
    heroPicture(h, { cx - ps / 2, card.y + card.height - 12 - ps, ps, ps }, 1, frame, tint);
    if (!owned) pui::glyph(reached ? pui::G_LOCK : pui::G_ASK, card.x + card.width - 30, card.y + 30, { 220, 206, 186, 220 }, 2);
    // < action >
    const float aw = 64;
    if (pui::plateButton({ c0, rowY, aw, rowH }, nullptr, pui::OAK, true, 20, pui::G_LEFT) || IsKeyPressed(KEY_LEFT)) heroPage = (h + HEROES - 1) % HEROES;
    if (pui::plateButton({ c0 + w0 - aw, rowY, aw, rowH }, nullptr, pui::OAK, true, 20, pui::G_RIGHT) || IsKeyPressed(KEY_RIGHT)) heroPage = (h + 1) % HEROES;
    const Rectangle b = { c0 + aw + 12, rowY, w0 - 2 * aw - 24, rowH };
    const float bcx = pui::snap(b.x) + pui::snap(b.width) / 2, bcy = pui::snap(b.y) + pui::snap(b.height) / 2 - p * 0.5f;
    if (chosen) { pui::plate(b, pui::WALNUT); pui::label("In your party", bcx, bcy, 20, ui::GILT, 1); }
    else if (owned) { if (pui::plateButton(b, "Take", pui::OAK, true, 20)) { g.hero = h; saveProgress(); } }
    else if (reached) {
      const bool hot = CheckCollisionPointRec(m, b);
      if (pui::plateButton(b, nullptr, pui::EMBER, true, 20)) {
        if (g.gems >= d.gems) { g.gems -= d.gems; g.owned[h] = true; g.hero = h; saveProgress(); note(TextFormat("%s joins you", d.name)); }
        else note("Not enough gems: win levels and their flames");
      }
      const char* t = TextFormat("Unlock  %d", d.gems);
      const float tw = ui::measure(t, 20).x + 30, lift = hot ? (float)p : 0;
      pui::label(t, bcx - tw / 2, bcy - lift, 20, { 255, 240, 220, 255 });
      pui::gem(bcx + tw / 2 - 12, bcy - lift);
    } else { pui::plate(b, pui::WALNUT, 0, false); pui::label(TextFormat("Win level %d", d.unlockLevel), bcx, bcy, 20, { 200, 186, 166, 255 }, 1); }
  }
  // ---- its numbers, skill and story
  {
    pui::label("STATS", c1, headY, 30, ui::GILT);
    struct Stat { const char* n; int base, extra; };
    const int hp0 = std::clamp((int)std::lround(d.hp / 50), 1, 10), hp1 = std::clamp((int)std::lround(d.hp * heroUpMul(g.heroUp[h]) / 50), 1, 10);
    const float dps = d.damage / d.rate;
    const int dm0 = std::clamp((int)std::lround(dps / 2), 1, 10), dm1 = std::clamp((int)std::lround(dps * heroUpMul(g.heroUp[h]) / 2), 1, 10);
    const Stat st[] = {
      { "Health", hp0, hp1 - hp0 }, { "Damage", dm0, dm1 - dm0 },
      { "Reach", std::clamp((int)std::lround(d.ranged ? d.range / 20 : d.range / 24), 1, 10), 0 },
      { "Pace", std::clamp((int)std::lround(d.speed / 8), 1, 10), 0 },
    };
    const float pipX = c1 + w1 - 10 * 6 * p + p;   // the pips end flush with the column
    float y = bodyTop + 14;
    for (const Stat& s : st) {
      pui::label(s.n, c1, y, 20, ui::CREAM);
      pui::pips(pipX, y - 2.5f * p, 10, s.base, s.extra, d.tint);
      y += 44;
    }
    pui::label(d.ranged ? "Shoots, and hits flyers" : "Holds one foe at a time", c1, y, 20, { 214, 200, 176, 255 });
    // the story box, on the bottom line; the skill between
    float sy = y + 40;
    pui::label(TextFormat("Skill: %s", d.skill), c1, sy, 20, d.tint);
    sy = wrap(d.skillBlurb, c1, sy + 18, w1, 20, ui::CREAM, true, 28) + 18;
    const Rectangle desc = { pui::snap(c1), pui::snap(sy), pui::snap(w1), pui::snap(bodyBot - sy) };   // the story fills the column to the bottom line
    pui::inset(desc, { 20, 14, 13, 200 });
    wrap(d.blurb, desc.x + 20, desc.y + 18, desc.width - 40, 20, { 236, 224, 202, 255 }, true, 28);
  }
  // ---- its upgrades
  static const char* ROMAN[UP_STEPS] = { "I", "II", "III", "IV", "V" };
  const float rcx = c2 + w2 / 2;
  pui::label("UPGRADES", rcx, headY, 30, ui::GILT, 1);
  const int up = g.heroUp[h];
  const float btnH = 60, btnY = bodyBot - 40 - btnH;
  float lw = 0;
  for (int s = 0; s < UP_STEPS; s++) lw = std::max(lw, ui::measure(TextFormat("%s  %s", ROMAN[s], heroStep(h, s).name), 20).x);
  const float nodeX = pui::snap(rcx - (14 * p + 20 + lw) / 2 + 7 * p);   // the ladder and its labels, centred as one block
  const float r0 = bodyTop + 22, r1 = btnY - 52, rstep = (r1 - r0) / (UP_STEPS - 1);
  DrawRectangle((int)(nodeX - p), (int)r0, 2 * p, (int)(r1 - r0), { 30, 28, 34, 255 });
  if (up > 1) DrawRectangle((int)(nodeX - p), (int)(r1 - (up - 1) * rstep), 2 * p, (int)((up - 1) * rstep), d.tint);
  int hovS = -1;
  for (int s = 0; s < UP_STEPS; s++) {
    const Vector2 cn = { nodeX, pui::snap(r1 - s * rstep) };
    const bool over = CheckCollisionPointRec(m, { cn.x - 24, cn.y - 24, 7.0f * p + 20 + lw + 24, 48 });
    if (over) { hovS = s; ui::markConsumed(); }
    pui::node(cn, s < up ? 2 : s == up && owned ? 1 : 0, d.tint, over ? 1.0f : 0.0f, uiT);
    pui::label(TextFormat("%s  %s", ROMAN[s], heroStep(h, s).name), cn.x + 7 * p + 20, cn.y, 20, s < up ? ui::GILT : s == up && owned ? ui::CREAM : Color{ 170, 158, 144, 255 });
  }
  {
    const Rectangle b = { rcx - 120, btnY, 240, btnH };
    if (up >= UP_STEPS) { pui::plate(b, pui::WALNUT); pui::label("All upgrades", pui::snap(b.x) + pui::snap(b.width) / 2, pui::snap(b.y) + pui::snap(b.height) / 2, 20, ui::GILT, 1); }
    else {
      const UpStep& nx = heroStep(h, up);
      if (pui::plateButton(b, "Upgrade", pui::EMBER, owned, 20)) {
        if (g.gems < nx.gems) note("Not enough gems: win levels and their flames");
        else { g.gems -= nx.gems; g.heroUp[h]++; saveProgress(); note(TextFormat("%s: %s", d.name, nx.name)); }
      }
      const char* c = owned ? TextFormat("%d", nx.gems) : "Unlock the hero first";
      const float tw = ui::measure(c, 20).x + (owned ? 30 : 0);
      if (owned) pui::gem(rcx - tw / 2 + 12, bodyBot - 14);
      pui::label(c, rcx + tw / 2, bodyBot - 14, 20, !owned ? Color{ 200, 186, 166, 255 } : g.gems >= nx.gems ? GEM_TXT : Color{ 220, 160, 150, 255 }, 2);
    }
  }
  if (hovS >= 0) {
    const UpStep& s = heroStep(h, hovS);
    const char* status = hovS < up ? "Yours" : !owned ? "Unlock the hero first" : hovS > up ? TextFormat("Upgrade %s first", ROMAN[std::min(up, UP_STEPS - 1)]) : g.gems >= s.gems ? "The Upgrade button buys it" : "Not enough gems";
    tip(nodeX, r1 - hovS * rstep, F.x + 20, nodeX - 34, TextFormat("%s  %s", ROMAN[hovS], s.name), s.blurb, status, hovS < up ? Color{ 150, 220, 120, 255 } : ui::DIM, hovS >= up ? s.gems : 0);
  }
}

// ---------------------------------------------------------------- the enemy encyclopedia
// An open book, two foes to a spread. A foe's page fills in once it has been met; before that its
// place is kept, blank.
void WorldScene::drawBestiary() {
  const float SW = (float)GetScreenWidth(), SH = (float)GetScreenHeight();
  const int p = pui::P();
  const int spreads = (LORE_PAGES + 1) / 2;
  bookPage = std::clamp(bookPage, 0, spreads - 1);
  {   // the art of the foes met
    bool changed = false;
    for (int i = 0; i < ENEMY_KINDS; i++) if (meta().seen & (1u << i)) changed |= art.ensureEnemy((EnemyKind)i, 0);
    if (changed) R.atlas.upload();
  }
  const float bw = pui::snap(std::min(SW * 0.84f, 1320.0f)), bh = pui::snap(std::min(SH * 0.72f, 660.0f));
  const float bx = pui::snap(SW / 2 - bw / 2), by = pui::snap(SH / 2 - bh / 2 + 14);
  ui::text("ENEMY ENCYCLOPEDIA", SW / 2, by - 76, 30, ui::GILT, 1);
  if (pui::plateButton({ 34, 30, 66, 54 }, nullptr, pui::OAK, true, 20, pui::G_BACK)) { bestiaryOpen = false; return; }
  // the cover: dark leather, a stitched border, brass corners
  DrawRectangle((int)bx + 2 * p, (int)by + 3 * p, (int)bw, (int)bh, { 0, 0, 0, 120 });
  DrawRectangle((int)bx, (int)by, (int)bw, (int)bh, { 34, 12, 10, 255 });
  DrawRectangle((int)bx + p, (int)by + p, (int)bw - 2 * p, (int)bh - 2 * p, { 96, 38, 28, 255 });
  DrawRectangle((int)bx + p, (int)by + p, (int)bw - 2 * p, p, { 140, 66, 46, 255 });
  for (float x = bx + 3 * p; x < bx + bw - 3 * p; x += 3 * p) { DrawRectangle((int)x, (int)by + 2 * p, p * 2, p, { 168, 110, 70, 200 }); DrawRectangle((int)x, (int)(by + bh - 3 * p), p * 2, p, { 168, 110, 70, 200 }); }
  for (int cxs = 0; cxs < 2; cxs++) for (int cys = 0; cys < 2; cys++) {
    const float x = cxs ? bx + bw - 7 * p : bx, y = cys ? by + bh - 7 * p : by;
    DrawRectangle((int)x, (int)y, 7 * p, 7 * p, { 60, 40, 16, 255 });
    DrawRectangle((int)x + p, (int)y + p, 5 * p, 5 * p, { 196, 150, 70, 255 });
    DrawRectangle((int)x + p, (int)y + p, 5 * p, p, { 240, 206, 120, 255 });
    DrawRectangle((int)x + 3 * p, (int)y + 3 * p, p, p, { 90, 60, 20, 255 });
  }
  // the pages
  const float pw = pui::snap((bw - 14 * p) / 2), ph = bh - 12 * p, py = by + 5 * p;
  const Rectangle pages[2] = { { bx + 6 * p, py, pw, ph }, { bx + bw - 6 * p - pw, py, pw, ph } };
  pui::parchment(pages[0], true);
  pui::parchment(pages[1], false);
  DrawRectangle((int)(pages[0].x + pw), (int)py, (int)(pages[1].x - pages[0].x - pw), (int)ph, { 40, 16, 12, 255 });   // the spine
  {   // a ribbon marks the place
    const float rx = pages[1].x + 3 * p;
    DrawRectangle((int)rx, (int)by, 3 * p, (int)(bh + 9 * p), { 150, 38, 36, 255 });
    DrawRectangle((int)rx, (int)by, p, (int)(bh + 9 * p), { 196, 70, 60, 255 });
    DrawRectangle((int)rx + p, (int)(by + bh + 8 * p), p, p, { 40, 16, 12, 255 });   // its notched end
  }
  for (int side = 0; side < 2; side++) {
    const int i = bookPage * 2 + side;
    const Rectangle r = pages[side];
    const float x0 = pui::snap(r.x + 14 * p), w = pui::snap(r.width - 28 * p);   // the same margins on both pages
    if (i >= LORE_PAGES) { ui::text("The rest is yet to be written.", r.x + r.width / 2, r.y + r.height / 2, 20, INK_FAINT, 1, false); continue; }
    const Lore& L = lore(i);
    const EnemyDef& ed = enemyDef(L.kind);
    const bool seen = meta().seen & (1u << (int)L.kind);
    ui::text(TextFormat("%d", i + 1), side ? r.x + r.width - 10 * p : r.x + 10 * p, r.y + r.height - 16 * p, 20, INK_FAINT, side ? 2 : 0, false);
    ui::text(seen ? ed.name : "Unknown", x0 + w / 2, r.y + 8 * p, 30, seen ? INK : INK_FAINT, 1, false);
    for (float x = x0; x < x0 + w; x += 3 * p) DrawRectangle((int)pui::snap(x), (int)pui::snap(r.y + 22 * p), p, p, { 120, 88, 56, 150 });
    // the picture, and the numbers beside it
    const Rectangle pic = { pui::snap(x0), pui::snap(r.y + 27 * p), pui::snap(w * 0.44f), pui::snap(r.height * 0.36f) };
    DrawRectangle((int)pic.x, (int)pic.y, (int)pic.width, (int)pic.height, { 104, 72, 46, 255 });
    DrawRectangle((int)pic.x + p, (int)pic.y + p, (int)pic.width - 2 * p, (int)pic.height - 2 * p, { 200, 176, 132, 255 });
    DrawRectangle((int)pic.x + p, (int)pic.y + p, (int)pic.width - 2 * p, p, { 160, 132, 92, 255 });
    if (seen) enemyPortrait(L.kind, 0, { pic.x + pic.width / 2, pic.y + pic.height * 0.5f }, pic.height * (L.kind == EnemyKind::ElderBramble ? 0.78f : 0.62f));
    else pui::glyph(pui::G_ASK, pic.x + pic.width / 2, pic.y + pic.height / 2, { 150, 118, 82, 255 }, p * 2);
    const float sx = pic.x + pic.width + 8 * p;
    float sy = pic.y + p;
    ui::text(seen ? L.kindLine : "Not yet met", sx, sy, 20, seen ? INK : INK_FAINT, 0, false);
    sy += 44;
    const int hpP = std::clamp((int)std::ceil(8 * std::sqrt(ed.hp / 900.0f)), 1, 8), spP = std::clamp((int)std::lround(8 * ed.speed / 58), 1, 8), arP = std::clamp((int)std::lround(ed.armor * 8 / 0.35f), 0, 8);
    const char* names[] = { "Health", "Speed", "Armour" };
    const int vals[] = { hpP, spP, arP };
    for (int k = 0; k < 3; k++) {
      ui::text(names[k], sx, sy, 20, seen ? INK : INK_FAINT, 0, false);
      pui::pips(sx + 104, sy + 4, 8, seen ? vals[k] : 0, 0, { 170, 70, 46, 255 });
      sy += 40;
    }
    float ty = pic.y + pic.height + 8 * p;
    if (seen) {
      ui::text("STRENGTH", x0, ty, 20, { 156, 52, 32, 255 }, 0, false);
      ty = wrap(L.strength, x0, ty + 28, w, 20, INK, false, 27) + 8;
      ui::text("WEAKNESS", x0, ty, 20, { 58, 108, 46, 255 }, 0, false);
      wrap(L.weakness, x0, ty + 28, w, 20, INK, false, 27);
    } else wrap("Its page fills in when it first walks the road.", x0, ty, w, 20, INK_FAINT, false, 27);
  }
  // turning the pages
  const float ay = pui::snap(by + bh + 22);
  if (pui::plateButton({ bx, ay, 70, 58 }, nullptr, pui::OAK, bookPage > 0, 20, pui::G_LEFT) || (IsKeyPressed(KEY_LEFT) && bookPage > 0)) bookPage--;
  if (pui::plateButton({ bx + bw - 70, ay, 70, 58 }, nullptr, pui::OAK, bookPage < spreads - 1, 20, pui::G_RIGHT) || (IsKeyPressed(KEY_RIGHT) && bookPage < spreads - 1)) bookPage++;
  int met = 0;
  for (int i = 0; i < ENEMY_KINDS; i++) met += (meta().seen >> i) & 1;
  ui::text(TextFormat("%d of %d foes met", met, ENEMY_KINDS), SW / 2, ay + 14, 20, { 214, 200, 176, 255 }, 1);
}

} // namespace ew
