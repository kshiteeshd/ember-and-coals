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
/** A smooth button for the sheets: a filled rounded body with a lit top edge (lifts and brightens
 *  under the hand), its word in the pixel type, and a price after a thin divider (cost 0: none). */
bool pill(Rectangle r, const char* word, int cost, bool enabled, Color fill) {
  const Vector2 m = GetMousePosition();
  const bool hot = enabled && CheckCollisionPointRec(m, r);
  if (CheckCollisionPointRec(m, r)) ui::markConsumed();
  const float lift = hot ? 2.0f : 0.0f;
  const Rectangle b = { r.x, r.y - lift, r.width, r.height };
  const Color body = !enabled ? Color{ 60, 54, 56, 220 } : hot ? ColorBrightness(fill, 0.12f) : fill;
  DrawRectangleRounded({ b.x, b.y + 3, b.width, b.height }, 0.35f, 8, { 0, 0, 0, 90 });   // its shadow
  DrawRectangleRounded(b, 0.35f, 8, body);
  DrawRectangleRounded({ b.x + 3, b.y + 2, b.width - 6, b.height * 0.42f }, 0.5f, 8, Fade(WHITE, enabled ? 0.10f : 0.04f));   // the lit top
  DrawRectangleRoundedLinesEx(b, 0.35f, 8, 1.0f, Fade(WHITE, hot ? 0.35f : 0.18f));
  const Color tc = enabled ? Color{ 255, 246, 230, 255 } : Color{ 190, 180, 176, 220 };
  const int f = ui::face();
  ui::setFace(-1);
  const float ww = ui::measure(word, 20).x, cy = std::round(b.y + b.height / 2);
  if (cost <= 0) pui::label(word, b.x + b.width / 2, cy, 20, tc, 1);
  else {
    const char* n = TextFormat("%d", cost);
    const float nw = ui::measure(n, 20).x, gap = 14, gemW = 26, tw = ww + gap * 2 + 1 + gemW + 8 + nw;
    float x = std::round(b.x + b.width / 2 - tw / 2);
    pui::label(word, x, cy, 20, tc); x += ww + gap;
    DrawRectangle((int)x, (int)(cy - 11), 1, 22, Fade(tc, 0.35f)); x += 1 + gap;
    pui::gem(x + gemW / 2, cy); x += gemW + 8;
    pui::label(n, x, cy, 20, tc);
  }
  ui::setFace(f);
  return hot && IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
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
  const int oldFace = ui::face();
  ui::setFace(-1);   // the board's name in the pixel type
  const float tw = std::max(360.0f, ui::measure(title, 30).x + 120);
  const Rectangle tp = { pui::snap(SW / 2 - tw / 2), pui::snap(F.y - 33), pui::snap(tw), 66 };
  pui::plate(tp, pui::WALNUT);
  pui::label(title, tp.x + tp.width / 2, tp.y + 33 - pui::P() * 0.5f, 30, ui::GILT, 1);
  ui::setFace(oldFace);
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
  // A character sheet on the blurred map, no board. Left: the hero standing large in a glow of its
  // colour, and under it the four heroes as portraits to choose from. Right: its name in the pixel
  // type, its title and standing, four stats as plain bars (a 1-100 scale no one tops), one glass
  // box with its way of fighting, its skill and its story, and its five upgrades as a track, the
  // step in view described under it beside the button that buys it.
  const float SW = (float)GetScreenWidth(), SH = (float)GetScreenHeight();
  const int p = pui::P();
  const Vector2 m = GetMousePosition();
  Meta& g = meta();
  heroPage = (heroPage % HEROES + HEROES) % HEROES;
  const int h = heroPage;
  const HeroDef& d = heroDef(h);
  const bool owned = g.has(h), chosen = owned && g.hero == h, reached = d.unlockLevel == 0 || unlockedLevel > d.unlockLevel;
  const int up = g.heroUp[h];
  if (IsKeyPressed(KEY_LEFT)) heroPage = (h + HEROES - 1) % HEROES;
  if (IsKeyPressed(KEY_RIGHT)) heroPage = (h + 1) % HEROES;
  auto pixel = [](const char* t, float x, float cy, int size, Color c, int align) { const int f = ui::face(); ui::setFace(-1); pui::label(t, x, cy, size, c, align); ui::setFace(f); };
  DrawRectangle(0, 0, (int)SW, (int)SH, ui::tone({ 10, 8, 12, 150 }, { 8, 8, 16, 160 }));
  // ---- the top: back, the screen's name, gems
  const float topY = pui::snap(SH * 0.075f);
  if (pui::iconButton({ pui::snap(SW * 0.05f), topY }, pui::G_LEFT, false, uiT)) { heroesOpen = false; return; }
  pixel("HERO HALL", SW / 2, topY, 20, Fade(ui::GILT, 0.9f), 1);
  gemCount(SW * 0.95f, topY);
  // ---- left: the hero, and the four to choose from
  const float lx = std::round(SW * 0.28f), floorY = std::round(SH * 0.70f);
  {
    BeginBlendMode(BLEND_ADDITIVE);
    DrawCircleGradient((int)lx, (int)(floorY - SH * 0.2f), SH * 0.34f, { (unsigned char)(d.tint.r / 4), (unsigned char)(d.tint.g / 4), (unsigned char)(d.tint.b / 4), 255 }, { 0, 0, 0, 255 });
    EndBlendMode();
    DrawEllipse((int)lx, (int)floorY, SH * 0.15f, SH * 0.03f, { 0, 0, 0, 90 });   // where it stands
    const float ph = std::fmod(uiT, 4.0f);
    const int frame = !owned ? 0 : ph < 0.42f ? HF_ATTACK + std::min(2, (int)(ph / 0.14f)) : (int)(uiT * 1.6f) % 2;
    const Color tint = owned ? WHITE : reached ? Color{ 110, 106, 116, 255 } : Color{ 34, 30, 40, 255 };
    const float ps = std::round(SH * 0.46f);
    heroPicture(h, { lx - ps / 2, floorY + 6 - ps, ps, ps }, 1, frame, tint);
    // the four, as portraits
    const float r = 30.0f, gap = 84.0f, ty = std::round(SH * 0.83f);
    for (int k = 0; k < HEROES; k++) {
      const Vector2 c = { std::round(lx + (k - (HEROES - 1) / 2.0f) * gap), ty };
      const bool hot = CheckCollisionPointCircle(m, c, r + 6), on = k == h;
      if (hot) { ui::markConsumed(); if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) heroPage = k; }
      const HeroDef& e = heroDef(k);
      DrawCircleV(c, r, ui::tone({ 20, 15, 16, 220 }, { 16, 14, 26, 225 }));
      const bool has = g.has(k), can = e.unlockLevel == 0 || unlockedLevel > e.unlockLevel;
      BeginScissorMode((int)(c.x - r), (int)(c.y - r), (int)(2 * r), (int)(2 * r));
      heroPicture(k, { c.x - r * 1.6f, c.y - r * 0.5f - r * 2.2f + r * 1.9f, r * 3.2f, r * 3.2f }, 1, 0, has ? WHITE : can ? Color{ 110, 106, 116, 255 } : Color{ 34, 30, 40, 255 });
      EndScissorMode();
      DrawRing(c, r, r + (on ? 3.0f : 1.5f), 0, 360, 48, on ? e.tint : hot ? Fade(ui::CREAM, 0.6f) : Fade(ui::CREAM, 0.18f));
      if (!has) pui::glyph(pui::G_LOCK, c.x + r * 0.62f, c.y + r * 0.62f, Fade(ui::CREAM, 0.8f), std::max(1, p / 2));
      if (k == g.hero) DrawCircleV({ c.x, c.y + r + 10 }, 3, ui::GILT);   // the one you lead
    }
  }
  // ---- right: who it is
  const float rx = std::round(SW * 0.52f), rw = std::round(SW * 0.40f), rr = rx + rw;
  float y = std::round(SH * 0.19f);
  pixel(d.name, rx, y, 60, ui::CREAM, 0);
  y += 50;
  ui::text(d.title, rx, y, 20, d.tint);
  {   // its standing, at the right of the title line: chosen, choose, unlock, or what opens it
    const float by = y + 12;
    if (chosen) pixel("LEADING", rr, by, 20, ui::GILT, 2);
    else if (owned) { if (pill({ rr - 150, by - 22, 150, 44 }, "CHOOSE", 0, true, ui::tone({ 92, 66, 44, 255 }, { 60, 52, 92, 255 }))) { g.hero = h; saveProgress(); } }
    else if (reached) {
      if (pill({ rr - 210, by - 22, 210, 44 }, "UNLOCK", d.gems, true, ui::tone({ 168, 72, 36, 255 }, { 96, 66, 160, 255 }))) {
        if (g.gems >= d.gems) { g.gems -= d.gems; g.owned[h] = true; g.hero = h; saveProgress(); note(TextFormat("%s joins you", d.name)); }
        else note("Not enough gems: win levels and their flames");
      }
    } else pixel(TextFormat("WIN LEVEL %d TO UNLOCK", d.unlockLevel), rr, by, 20, ui::DIM, 2);
  }
  y += 62;
  // ---- its stats: plain thick bars on a 1-100 scale; the strongest hero fully upgraded sits a
  // little under the top, reach and pace (which never change) lower still; gilt is what upgrades add
  {
    float maxHp = 0, maxDps = 0, maxReach = 0, maxPace = 0;
    for (int k = 0; k < HEROES; k++) {
      const HeroDef& e = heroDef(k);
      maxHp = std::max(maxHp, e.hp * heroUpMul(UP_STEPS)); maxDps = std::max(maxDps, e.damage / e.rate * heroUpMul(UP_STEPS));
      maxReach = std::max(maxReach, e.range); maxPace = std::max(maxPace, e.speed);
    }
    const float mul = heroUpMul(up), dps = d.damage / d.rate;
    struct Stat { const char* n; float base, now; };
    const Stat st[] = {
      { "HEALTH", 92 * d.hp / maxHp, 92 * d.hp * mul / maxHp }, { "DAMAGE", 92 * dps / maxDps, 92 * dps * mul / maxDps },
      { "REACH", 84 * d.range / maxReach, 84 * d.range / maxReach }, { "PACE", 84 * d.speed / maxPace, 84 * d.speed / maxPace },
    };
    const float bx = rx + 130, bw = rw - 130 - 56, bh = 3.0f * p;
    for (const Stat& s : st) {
      pixel(s.n, rx, y, 20, Fade(ui::CREAM, 0.6f), 0);
      const float b0 = std::max(3.0f, s.base), b1 = std::max(b0, s.now), top = pui::snap(y - bh / 2);
      DrawRectangle((int)bx, (int)top, (int)bw, (int)bh, Fade(ui::CREAM, 0.08f));
      DrawRectangle((int)bx, (int)top, (int)pui::snap(bw * b0 / 100), (int)bh, d.tint);
      if (b1 > b0) DrawRectangle((int)(bx + pui::snap(bw * b0 / 100)), (int)top, (int)pui::snap(bw * (b1 - b0) / 100), (int)bh, ui::GILT);
      pixel(TextFormat("%d", (int)std::lround(b1)), rr, y, 20, Fade(ui::CREAM, 0.85f), 2);
      y += 38;
    }
  }
  y += 10;
  // ---- one glass box: how it fights, its skill, its story
  {
    const float tw = rw - 48;
    float ty = 0;
    auto lines = [&](const char* s, int size) { int n = 1; std::string line, word; for (const char* q = s;; q++) { if (*q && *q != ' ') { word += *q; continue; } const std::string t = line.empty() ? word : line + " " + word; if (!line.empty() && ui::measure(t.c_str(), size).x > tw) { n++; line = word; } else line = t; word.clear(); if (!*q) break; } return n; };
    const float bh = 22 + 34 + lines(d.skillBlurb, 16) * 22 + 16 + lines(d.blurb, 16) * 22 + 22;
    const Rectangle box = { rx, y, rw, std::round(bh) };
    DrawRectangleRounded(box, 0.06f, 8, ui::tone({ 16, 11, 14, 190 }, { 12, 10, 22, 200 }));
    DrawRectangleRoundedLinesEx(box, 0.06f, 8, 1.0f, Fade(ui::GILT, 0.22f));
    ty = box.y + 22;
    ui::text(d.skill, rx + 24, ty, 20, d.tint);
    ui::text(d.ranged ? "shoots, hits flyers" : "holds one foe", rr - 24, ty + 3, 16, ui::DIM, 2);
    ty += 34;
    ty = wrap(d.skillBlurb, rx + 24, ty, tw, 16, ui::CREAM, false, 22) + 16;
    wrap(d.blurb, rx + 24, ty, tw, 16, Fade(ui::CREAM, 0.7f), false, 22);
    y = box.y + box.height + 30;
  }
  // ---- the upgrades: five steps on a track; the one under the hand (else the next to buy) is
  // described below it, with the button that buys the next
  {
    static const char* ROMAN[UP_STEPS] = { "I", "II", "III", "IV", "V" };
    pixel("UPGRADES", rx, y, 20, Fade(ui::CREAM, 0.6f), 0);
    y += 42;
    const float x0 = rx + 7.0f * p, x1 = rr - 7.0f * p, step = (x1 - x0) / (UP_STEPS - 1);
    DrawRectangle((int)x0, (int)(y - p / 2), (int)(x1 - x0), std::max(1, p), Fade(ui::CREAM, 0.12f));
    if (up > 1) DrawRectangle((int)x0, (int)(y - p / 2), (int)(step * (up - 1)), std::max(1, p), d.tint);
    int show = std::min(up, UP_STEPS - 1);
    for (int s2 = 0; s2 < UP_STEPS; s2++) {
      const Vector2 c = { pui::snap(x0 + s2 * step), pui::snap(y) };
      const bool over = CheckCollisionPointCircle(m, c, 22);
      if (over) { show = s2; ui::markConsumed(); }
      pui::node(c, s2 < up ? 2 : s2 == up && owned ? 1 : 0, d.tint, over ? 1.0f : 0.0f, uiT);
      pixel(ROMAN[s2], c.x, c.y + 40, 20, s2 < up ? ui::GILT : Fade(ui::CREAM, 0.5f), 1);
    }
    y += 80;
    const UpStep& st = heroStep(h, show);
    ui::text(st.name, rx, y, 20, show < up ? ui::GILT : ui::CREAM);
    if (show < up) pixel("OWNED", rx + ui::measure(st.name, 20).x + 16, y + 12, 20, Fade(ui::GILT, 0.8f), 0);
    wrap(st.blurb, rx, y + 30, rw - 260, 16, Fade(ui::CREAM, 0.7f), false, 22);
    // the button: the next step
    const Rectangle b = { rr - 230, y - 4, 230, 52 };
    if (up >= UP_STEPS) pixel("ALL UPGRADES", rr, y + 26, 20, ui::GILT, 2);
    else {
      const UpStep& nx = heroStep(h, up);
      if (pill(b, "UPGRADE", nx.gems, owned, ui::tone({ 168, 72, 36, 255 }, { 96, 66, 160, 255 }))) {
        if (g.gems < nx.gems) note("Not enough gems: win levels and their flames");
        else { g.gems -= nx.gems; g.heroUp[h]++; saveProgress(); note(TextFormat("%s: %s", d.name, nx.name)); }
      }
    }
  }
  if (sheetMsgT > 0) {   // a short answer to a click (not enough gems...)
    sheetMsgT -= GetFrameTime();
    ui::text(sheetMsg.c_str(), SW / 2, SH - 44, 20, Fade({ 255, 170, 120, 255 }, std::clamp(sheetMsgT, 0.0f, 1.0f)), 1);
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
