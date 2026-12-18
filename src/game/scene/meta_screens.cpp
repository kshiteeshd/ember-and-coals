// The world map's three gem screens, opened from its corners: Tower Upgrades (top left), the Hero
// Hall (top right) and the Enemy Encyclopedia (bottom right). Each stands on the map, blurred
// behind it, and is built from the pixel UI kit (game/ui/pixui.h).
#include "game/meta/meta.h"
#include "game/sound.h"
#include "game/meta/bestiary.h"
#include "game/scene/world_scene.h"
#include "game/towers/roster.h"
#include "game/towers/towers.h"
#include "game/enemies/enemy_art.h"
#include "game/ui/pixui.h"
#include "game/ui/theme.h"
#include "rlgl.h"
#include "raymath.h"
#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <string>

namespace ew {

namespace {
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

void gemCount(float right, float cy) {   // centred on cy: the gems, and before them the Heartflames to spend
  const char* g = TextFormat("%d", meta().gems);
  const float tw = ui::measure(g, 30).x;
  pui::gem(right - tw - 28, cy);
  pui::label(g, right, cy, 30, GEM_TXT, 2);
  const float fr = right - tw - 64;
  const char* fl = TextFormat("%d", meta().flames());
  const float fw = ui::measure(fl, 30).x;
  pui::flame(fr - fw - 24, cy, (float)GetTime());
  pui::label(fl, fr, cy, 30, { 255, 196, 120, 255 }, 2);
}

/** A smooth button for the sheets: a filled rounded body with a lit top edge (lifts and brightens
 *  under the hand), its word in the pixel type, and a price after a thin divider (cost 0: none). */
bool pill(Rectangle r, const char* word, int cost, bool enabled, Color fill, bool flamePrice = false) {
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
    if (flamePrice) pui::flame(x + gemW / 2, cy, (float)GetTime()); else pui::gem(x + gemW / 2, cy);
    x += gemW + 8;
    pui::label(n, x, cy, 20, tc);
  }
  ui::setFace(f);
  return hot && IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
}

/** A row of choices as one rounded track, the chosen one filled. Returns the one clicked (or cur). */
int segmented(Rectangle r, const char* const* opt, int n, int cur) {
  const Vector2 m = GetMousePosition();
  DrawRectangleRounded(r, 0.5f, 8, Fade(ui::CREAM, 0.06f));
  DrawRectangleRoundedLinesEx(r, 0.5f, 8, 1.0f, Fade(ui::CREAM, 0.12f));
  const float w = r.width / n;
  int out = cur;
  for (int k = 0; k < n; k++) {
    const Rectangle c = { r.x + k * w, r.y, w, r.height };
    const bool hot = CheckCollisionPointRec(m, c), on = k == cur;
    if (hot) ui::markConsumed();
    if (on) DrawRectangleRounded({ c.x + 3, c.y + 3, c.width - 6, c.height - 6 }, 0.5f, 8, ui::tone({ 168, 72, 36, 255 }, { 96, 66, 160, 255 }));
    else if (hot) DrawRectangleRounded({ c.x + 3, c.y + 3, c.width - 6, c.height - 6 }, 0.5f, 8, Fade(ui::CREAM, 0.08f));
    ui::text(opt[k], c.x + c.width / 2, c.y + c.height / 2 - 9, 16, on ? Color{ 255, 246, 230, 255 } : Fade(ui::CREAM, hot ? 0.9f : 0.6f), 1);
    if (hot && IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && !on) { out = k; sound::playVar("ui_click", 3, 0.9f); }
  }
  return out;
}

// ---- the sheets' shared parts (the Hero Hall, Tower Upgrades, the Enemy Encyclopedia)
void pixelText(const char* t, float x, float cy, int size, Color c, int align) { const int f = ui::face(); ui::setFace(-1); pui::label(t, x, cy, size, c, align); ui::setFace(f); }

/** The veil and the top line: back (left), the sheet's name (centre), the gems or `right` (right).
 *  Returns true when back is clicked. */
bool sheetTop(const char* title, float t, const char* right = nullptr) {
  const float SW = (float)GetScreenWidth(), SH = (float)GetScreenHeight();
  DrawRectangle(0, 0, (int)SW, (int)SH, ui::tone({ 10, 8, 12, 150 }, { 8, 8, 16, 160 }));
  const float topY = pui::snap(SH * 0.075f);
  const bool back = pui::iconButton({ pui::snap(SW * 0.05f), topY }, pui::G_LEFT, false, t);
  pixelText(title, SW / 2, topY, 20, Fade(ui::GILT, 0.9f), 1);
  if (right) pixelText(right, SW * 0.95f, topY, 20, Fade(ui::CREAM, 0.8f), 2);
  else gemCount(SW * 0.95f, topY);
  return back;
}

/** A stat: its name, a plain thick bar on a 1-100 scale (base in `c`, then gilt up to `now`), the number. */
void statBar(const char* name, float x, float right, float y, float base, float now, Color c, int shown = -1) {   // shown: the number printed (the 1-500 scale), else the bar's own
  const int p = pui::P();
  const float bx = x + 130, bw = right - x - 130 - 56, bh = 3.0f * p;
  pixelText(name, x, y, 20, Fade(ui::CREAM, 0.6f), 0);
  if (base < 0) { DrawRectangle((int)bx, (int)pui::snap(y - bh / 2), (int)bw, (int)bh, Fade(ui::CREAM, 0.08f)); pixelText("-", right, y, 20, ui::DIM, 2); return; }   // unknown
  const float b0 = std::clamp(base, 0.0f, 100.0f), b1 = std::clamp(std::max(b0, now), 0.0f, 100.0f), top = pui::snap(y - bh / 2);
  DrawRectangle((int)bx, (int)top, (int)bw, (int)bh, Fade(ui::CREAM, 0.08f));
  DrawRectangle((int)bx, (int)top, (int)pui::snap(bw * b0 / 100), (int)bh, c);
  if (b1 > b0) DrawRectangle((int)(bx + pui::snap(bw * b0 / 100)), (int)top, (int)pui::snap(bw * (b1 - b0) / 100), (int)bh, ui::GILT);
  pixelText(TextFormat("%d", shown >= 0 ? shown : (int)std::lround(b1)), right, y, 20, Fade(ui::CREAM, 0.85f), 2);
}

/** Lines `s` takes wrapped to `w` at `size`. */
int lineCount(const char* s, float w, int size) {
  int n = 1; std::string line, word;
  for (const char* q = s;; q++) {
    if (*q && *q != ' ') { word += *q; continue; }
    const std::string t = line.empty() ? word : line + " " + word;
    if (!line.empty() && ui::measure(t.c_str(), size).x > w) { n++; line = word; } else line = t;
    word.clear();
    if (!*q) break;
  }
  return n;
}

/** The glass box the sheets put their words in. */
void glass(Rectangle r) {
  DrawRectangleRounded(r, 0.06f, 8, ui::tone({ 16, 11, 14, 190 }, { 12, 10, 22, 200 }));
  DrawRectangleRoundedLinesEx(r, 0.06f, 8, 1.0f, Fade(ui::GILT, 0.22f));
}

/** Choosing among several: small round portraits in rows of `perRow` centred on `cx`; `draw(k, c, r)`
 *  paints one inside its circle. Returns the one clicked (-1 none). */
template <class F> int portraits(int n, int cur, float cx, float y, int perRow, float r, float gap, F draw, const bool* lit = nullptr) {
  const Vector2 m = GetMousePosition();
  int out = -1;
  for (int k = 0; k < n; k++) {
    const int row = k / perRow, inRow = std::min(perRow, n - row * perRow);
    const Vector2 c = { std::round(cx + (k % perRow - (inRow - 1) / 2.0f) * gap), std::round(y + row * gap) };
    const bool hot = CheckCollisionPointCircle(m, c, r + 4), on = k == cur;
    if (hot) { ui::markConsumed(); if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) out = k; }
    DrawCircleV(c, r, ui::tone({ 20, 15, 16, 220 }, { 16, 14, 26, 225 }));
    BeginScissorMode((int)(c.x - r), (int)(c.y - r), (int)(2 * r), (int)(2 * r));
    draw(k, c, r);
    EndScissorMode();
    DrawRing(c, r, r + (on ? 3.0f : 1.5f), 0, 360, 48, on ? ui::GILT : hot ? Fade(ui::CREAM, 0.6f) : Fade(ui::CREAM, lit && !lit[k] ? 0.08f : 0.18f));
  }
  return out;
}

/** Five upgrades on a track from `rx` to `rr` at `y`: bought ones lit in `tint`, the one under the
 *  hand (else the next) described below with the button that buys the next. Returns true when the
 *  button is clicked. `y` is moved below it. */
template <class Step> bool upgradeTrack(float rx, float rr, float& y, int up, bool open, Color tint, Step step, float t) {
  static const char* ROMAN[UP_STEPS] = { "I", "II", "III", "IV", "V" };
  const int p = pui::P();
  const Vector2 m = GetMousePosition();
  pixelText("UPGRADES", rx, y, 20, Fade(ui::CREAM, 0.6f), 0);
  y += 42;
  const float x0 = rx + 7.0f * p, x1 = rr - 7.0f * p, st = (x1 - x0) / (UP_STEPS - 1);
  DrawRectangle((int)x0, (int)(y - p / 2), (int)(x1 - x0), std::max(1, p), Fade(ui::CREAM, 0.12f));
  if (up > 1) DrawRectangle((int)x0, (int)(y - p / 2), (int)(st * (up - 1)), std::max(1, p), tint);
  int show = std::min(up, UP_STEPS - 1);
  for (int s = 0; s < UP_STEPS; s++) {
    const Vector2 c = { pui::snap(x0 + s * st), pui::snap(y) };
    const bool over = CheckCollisionPointCircle(m, c, 22);
    if (over) { show = s; ui::markConsumed(); }
    pui::node(c, s < up ? 2 : s == up && open ? 1 : 0, tint, over ? 1.0f : 0.0f, t);
    pixelText(ROMAN[s], c.x, c.y + 40, 20, s < up ? ui::GILT : Fade(ui::CREAM, 0.5f), 1);
  }
  y += 80;
  const UpStep& sh = step(show);
  ui::text(sh.name, rx, y, 20, show < up ? ui::GILT : ui::CREAM);
  if (show < up) pixelText("OWNED", rx + ui::measure(sh.name, 20).x + 16, y + 12, 20, Fade(ui::GILT, 0.8f), 0);
  wrap(sh.blurb, rx, y + 30, rr - rx - 260, 16, Fade(ui::CREAM, 0.7f), false, 22);
  const Rectangle b = { rr - 230, y - 4, 230, 52 };
  bool buy = false;
  if (up >= UP_STEPS) pixelText("ALL UPGRADES", rr, y + 22, 20, ui::GILT, 2);
  else buy = pill(b, "UPGRADE", step(up).gems, open, ui::tone({ 168, 72, 36, 255 }, { 96, 66, 160, 255 }), flameStep(up));
  y += 60;
  pixelText("I-III COST GEMS   IV-V COST HEARTFLAMES, THE THREE FLAMES OF EACH LEVEL", rx, y + 6, 16, Fade(ui::CREAM, 0.4f), 0);
  y += 26;
  return buy;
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

// ---------------------------------------------------------------- settings
// The same sheet: back, the word, and two columns of glass boxes (picture and comfort on the left,
// sound and loading on the right); each row its name and its choices as one rounded track.
void WorldScene::drawSettings() {
  const float SW = (float)GetScreenWidth(), SH = (float)GetScreenHeight();
  // an opaque backdrop (nothing of the scene shows through): a deep hearth-dark wash, a warm glow low down
  DrawRectangleGradientV(0, 0, (int)SW, (int)SH, ui::tone({ 24, 18, 16, 255 }, { 16, 14, 26, 255 }), ui::tone({ 12, 9, 8, 255 }, { 8, 7, 14, 255 }));
  BeginBlendMode(BLEND_ADDITIVE);
  DrawCircleGradient((int)(SW / 2), (int)(SH * 1.05f), SH * 0.75f, ui::tone({ 46, 22, 8, 255 }, { 26, 16, 44, 255 }), { 0, 0, 0, 255 });
  EndBlendMode();
  if (sheetTop("SETTINGS", uiT, "")) { settingsOpen = false; return; }
  const float rowH = std::round(std::clamp(SH * 0.05f, 38.0f, 52.0f)), segH = std::round(rowH * 0.7f);
  // one box: its title over it, rows inside; each row returns the choice clicked
  struct Box { float x, w, y; };
  auto boxAt = [&](float x, float w, float& y, const char* title, int rows) {
    pixelText(title, x, y, 20, Fade(ui::CREAM, 0.6f), 0);
    y += 24;
    const Rectangle b = { x, y, w, 12 + rows * rowH };
    glass(b);
    Box bx = { x, w, y + 6 };
    y = b.y + b.height + 26;
    return bx;
  };
  auto row = [&](Box& b, const char* name, const char* const* opt, int n, int cur) {
    const float cy = b.y + rowH / 2;
    ui::text(name, b.x + 24, cy - 11, 20, ui::CREAM);
    float ow = 64;   // every choice as wide as the longest, with room
    for (int k = 0; k < n; k++) ow = std::max(ow, ui::measure(opt[k], 16).x + 30);
    const float sw = ow * n;
    const int out = segmented({ b.x + b.w - 20 - sw, std::round(cy - segH / 2), sw, segH }, opt, n, cur);
    b.y += rowH;
    return out;
  };
  auto toggle = [&](Box& b, const char* name, bool& v) {   // On / Off; returns true when changed
    static const char* ONOFF[] = { "Off", "On" };
    const int cur = v ? 1 : 0, n = row(b, name, ONOFF, 2, cur);
    if (n == cur) return false;
    v = n == 1; return true;
  };
  const float lx = std::round(SW * 0.07f), rx = std::round(SW * 0.52f), cw = std::round(SW * 0.41f);
  float ly = std::round(SH * 0.16f), ry = ly;
  {
    Box b = boxAt(lx, cw, ly, "DISPLAY", 4);
    static const char* DM[] = { "Window", "Fullscreen" };
    const int cur = gfx.fullscreen ? 1 : 0, n = row(b, "Screen", DM, 2, cur);
    if (n != cur) { gfx.fullscreen = n == 1; app.setFullscreen(gfx.fullscreen); gfx.save("settings.cfg"); }
    static const char* PRE[] = { "Low", "Medium", "High" };
    const int sel = gfx.preset <= 2 ? gfx.preset : -1, ns = row(b, "Quality", PRE, 3, sel);
    if (ns != sel) { const int og = gfx.grass, os = gfx.surroundings; gfx.applyPreset(ns); applyGfx(og != gfx.grass || os != gfx.surroundings); }
    static const char* FPS[] = { "30", "60", "Screen", "No cap" };
    const int nf = row(b, "Frame rate", FPS, 4, gfx.fps);
    if (nf != gfx.fps) { gfx.fps = nf; applyGfx(false); }
    if (toggle(b, "V-sync", gfx.vsync)) applyGfx(false);
  }
  {
    Box b = boxAt(lx, cw, ly, "COMFORT", 5);
    static const char* PART[] = { "Off", "Reduced", "Full" };
    const int np = row(b, "Particles", PART, 3, gfx.particles);
    if (np != gfx.particles) { gfx.particles = np; gfx.preset = GfxSettings::Custom; applyGfx(false); }
    struct T { const char* n; bool* v; };
    const T ts[] = { { "Weather", &gfx.weather }, { "Day and night", &gfx.timeOfDay }, { "Soft focus at the edges", &gfx.tilt } };
    for (const T& t : ts) if (toggle(b, t.n, *t.v)) { gfx.preset = GfxSettings::Custom; applyGfx(false); }
    if (toggle(b, "Screen shake", gfx.shake)) gfx.save("settings.cfg");
  }
  {
    Box b = boxAt(rx, cw, ry, "PLAY", 5);
    static const char* BARS[] = { "Off", "Hurt", "Always" };
    const int nb = row(b, "Health bars", BARS, 3, gfx.bars);
    if (nb != gfx.bars) { gfx.bars = nb; applyGfx(false); }
    static const char* FF[] = { "2x", "3x", "4x" };
    const int nf = row(b, "Fast forward", FF, 3, gfx.fastMax);
    if (nf != gfx.fastMax) { gfx.fastMax = nf; gfx.save("settings.cfg"); }
    if (toggle(b, "Pause when away", gfx.awayPause)) gfx.save("settings.cfg");
    static const char* LM[] = { "Classic", "Live build" };
    const int cl = gfx.stagedLoad ? 1 : 0, nl = row(b, "Level loading", LM, 2, cl);
    if (nl != cl) { gfx.stagedLoad = nl == 1; gfx.save("settings.cfg"); }
    if (toggle(b, "Ember cursor", gfx.emberCursor)) gfx.save("settings.cfg");
  }
  {
    Box b = boxAt(rx, cw, ry, "SOUND", 4);
    static const char* VOL[] = { "Off", "Soft", "Medium", "Full" };
    const int nm = row(b, "Music", VOL, 4, gfx.musicVol);
    const int ne = row(b, "Nature", VOL, 4, gfx.fxVol);
    const int nf = row(b, "Effects", VOL, 4, gfx.sfxVol);
    if (nm != gfx.musicVol || ne != gfx.fxVol || nf != gfx.sfxVol) {
      const bool sfxChanged = nf != gfx.sfxVol;
      gfx.musicVol = nm; gfx.fxVol = ne; gfx.sfxVol = nf; gfx.save("settings.cfg");
      sound::setVolumes(GfxSettings::level(nm), GfxSettings::level(ne), GfxSettings::level(nf));
      if (sfxChanged) sound::play("test_sfx", 0.9f, 0, 1.0f, 0.0f);
    }
    if (toggle(b, "Quiet when away", gfx.awayQuiet)) gfx.save("settings.cfg");
  }
  ui::text("Quality sets the shadows, reflections, glow, grass and the land around.", lx, std::min(ly - 12, SH - 34), 16, ui::DIM);
}

// ---------------------------------------------------------------- tower upgrades
// The Hero Hall's sheet for the towers: the tower large on the left with the five to choose from
// beneath; on the right its name, what it does, and its five upgrades on a track with the button.
void WorldScene::drawUpgrades() {
  const float SW = (float)GetScreenWidth(), SH = (float)GetScreenHeight();
  if (sheetTop("TOWER UPGRADES", uiT)) { upgradesOpen = false; return; }
  Meta& g = meta();
  upPage = (upPage % TOWER_TYPES + TOWER_TYPES) % TOWER_TYPES;
  if (IsKeyPressed(KEY_LEFT)) upPage = (upPage + TOWER_TYPES - 1) % TOWER_TYPES;
  if (IsKeyPressed(KEY_RIGHT)) upPage = (upPage + 1) % TOWER_TYPES;
  const int t = upPage;
  const TowerInfo& ti = towerInfo(t);
  const bool open = ti.built && (UNLOCK_ALL || unlockedLevel >= ti.unlock);
  const int up = g.towerUp[t];
  // ---- left: the tower, and the five
  const float lx = std::round(SW * 0.28f), floorY = std::round(SH * 0.66f);
  BeginBlendMode(BLEND_ADDITIVE);
  DrawCircleGradient((int)lx, (int)(floorY - SH * 0.18f), SH * 0.32f, { (unsigned char)(ti.tint.r / 4), (unsigned char)(ti.tint.g / 4), (unsigned char)(ti.tint.b / 4), 255 }, { 0, 0, 0, 255 });
  EndBlendMode();
  DrawEllipse((int)lx, (int)floorY, SH * 0.13f, SH * 0.028f, { 0, 0, 0, 90 });
  const float ps = std::round(SH * 0.40f);
  towerPicture(t, { lx - ps / 2, floorY + 8 - ps, ps, ps }, open);
  const int pick = portraits(TOWER_TYPES, t, lx, std::round(SH * 0.83f), TOWER_TYPES, 30, 84, [&](int k, Vector2 c, float r) {
    towerPicture(k, { c.x - r * 0.9f, c.y - r * 0.95f, r * 1.8f, r * 1.8f }, towerInfo(k).built);
  });
  if (pick >= 0) upPage = pick;
  // ---- right: what it is
  const float rx = std::round(SW * 0.52f), rw = std::round(SW * 0.40f), rr = rx + rw;
  float y = std::round(SH * 0.19f);
  pixelText(ti.name, rx, y, 60, ui::CREAM, 0);
  y += 50;
  ui::text(ti.role, rx, y, 20, ti.tint);
  if (!open) pixelText(TextFormat("ARRIVES AT LEVEL %d", ti.unlock), rr, y + 12, 20, ui::DIM, 2);
  y += 62;
  {   // one box: what only it does, then what it is
    const float tw = rw - 48;
    std::string blurb = ti.blurb;
    for (char& ch : blurb) if (ch == '|') ch = ' ';   // the cards' line break
    const Rectangle box = { rx, y, rw, std::round(22 + 34 + lineCount(blurb.c_str(), tw, 16) * 22.0f + 22) };
    glass(box);
    ui::text(ti.verb, rx + 24, box.y + 22, 20, ti.tint);
    {   // the cost, and the damage per blow at levels I-III on the 1-500 scale
      int d1 = 0, d3 = 0;
      if (t == TW_KEEP) { d1 = (int)arrowStats(1, 0).damage; d3 = (int)arrowStats(3, 0).damage; }
      else if (t == TW_MORTAR) { d1 = (int)mortarStats(1, 0).damage; d3 = (int)mortarStats(3, 0).damage; }
      else if (t == TW_STORM) { d1 = (int)stormStats(1, 0).damage; d3 = (int)stormStats(3, 0).damage; }
      else if (t == TW_BIGTOP) { d1 = (int)bigTopStats(1).damage; d3 = (int)bigTopStats(3).damage; }
      ui::text(d1 ? TextFormat("%d embers   %d-%d a blow", towerBuildCost(t), d1, d3) : TextFormat("%d embers", towerBuildCost(t)), rr - 24, box.y + 25, 16, ui::DIM, 2);
    }
    wrap(blurb.c_str(), rx + 24, box.y + 56, tw, 16, Fade(ui::CREAM, 0.8f), false, 22);
    y = box.y + box.height + 30;
  }
  if (upgradeTrack(rx, rr, y, up, open, ti.tint, [&](int s2) -> const UpStep& { return towerStep(t, s2); }, uiT)) {
    const UpStep& st = towerStep(t, up);
    if (!g.pay(up, st.gems)) note(flameStep(up) ? "Not enough Heartflames: win levels with flames to spare" : "Not enough gems: win levels and their flames");
    else { g.towerUp[t]++; saveProgress(); note(TextFormat("%s: %s", ti.name, st.name)); }
  }
  if (sheetMsgT > 0) {
    sheetMsgT -= GetFrameTime();
    ui::text(sheetMsg.c_str(), SW / 2, SH - 44, 20, Fade({ 255, 170, 120, 255 }, std::clamp(sheetMsgT, 0.0f, 1.0f)), 1);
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
  Meta& g = meta();
  heroPage = (heroPage % HEROES + HEROES) % HEROES;
  const int h = heroPage;
  const HeroDef& d = heroDef(h);
  const bool owned = g.has(h), chosen = owned && g.hero == h, reached = d.unlockLevel == 0 || unlockedLevel > d.unlockLevel;
  const int up = g.heroUp[h];
  if (IsKeyPressed(KEY_LEFT)) heroPage = (h + HEROES - 1) % HEROES;
  if (IsKeyPressed(KEY_RIGHT)) heroPage = (h + 1) % HEROES;
  auto pixel = pixelText;
  if (sheetTop("HERO HALL", uiT)) { heroesOpen = false; return; }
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
    // the four, as portraits (a dot under the one you lead)
    const float pty = std::round(SH * 0.83f);
    const int pick = portraits(HEROES, h, lx, pty, HEROES, 30, 84, [&](int k, Vector2 c, float r) {
      const HeroDef& e = heroDef(k);
      const bool has = g.has(k), can = e.unlockLevel == 0 || unlockedLevel > e.unlockLevel;
      heroPicture(k, { c.x - r * 1.6f, c.y - r * 0.8f, r * 3.2f, r * 3.2f }, 1, 0, has ? WHITE : can ? Color{ 110, 106, 116, 255 } : Color{ 34, 30, 40, 255 });
    });
    if (pick >= 0) heroPage = pick;
    DrawCircleV({ std::round(lx + (g.hero - (HEROES - 1) / 2.0f) * 84), pty + 30 + 10 }, 3, ui::GILT);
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
    struct Stat { const char* n; float base, now; int shown; };
    const Stat st[] = {   // health and damage per blow as numbers on the 1-500 scale; reach and pace as bars
      { "HEALTH", d.hp / 5, d.hp * mul / 5, (int)std::lround(d.hp * mul) }, { "DAMAGE", 92 * dps / maxDps, 92 * dps * mul / maxDps, (int)std::lround(d.damage * mul) },
      { "REACH", 84 * d.range / maxReach, 84 * d.range / maxReach, -1 }, { "PACE", 84 * d.speed / maxPace, 84 * d.speed / maxPace, -1 },
    };
    for (const Stat& s : st) { statBar(s.n, rx, rr, y, s.base, s.now, d.tint, s.shown); y += 38; }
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
  // ---- the upgrades
  if (upgradeTrack(rx, rr, y, up, owned, d.tint, [&](int s2) -> const UpStep& { return heroStep(h, s2); }, uiT)) {
    const UpStep& nx = heroStep(h, up);
    if (!g.pay(up, nx.gems)) note(flameStep(up) ? "Not enough Heartflames: win levels with flames to spare" : "Not enough gems: win levels and their flames");
    else { g.heroUp[h]++; saveProgress(); note(TextFormat("%s: %s", d.name, nx.name)); }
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
  // The same sheet for the foes: the one in view large on the left with every foe beneath as small
  // portraits (unmet ones dark, a question mark); on the right its name, how it comes, three bars,
  // and its strength and weakness in the box. A foe's page fills in once it has been met.
  const float SW = (float)GetScreenWidth(), SH = (float)GetScreenHeight();
  int met = 0;
  bool seenK[LORE_PAGES] = {};
  for (int i = 0; i < LORE_PAGES; i++) { seenK[i] = (meta().seen & (1u << (int)lore(i).kind)) || (std::getenv("EW_SEENSOME") && i % 3 != 2); met += seenK[i]; }   // (dev: EW_SEENSOME for a capture)   // only foes seen on screen (not opened by UNLOCK_ALL)
  if (sheetTop("ENEMY ENCYCLOPEDIA", uiT, TextFormat("%d / %d MET", met, LORE_PAGES))) { bestiaryOpen = false; return; }
  {   // the art of the foes met
    bool changed = false;
    for (int i = 0; i < LORE_PAGES; i++) if (seenK[i]) changed |= art.ensureEnemy(lore(i).kind, 0);
    if (changed) R.atlas.upload();
  }
  bookPage = (bookPage % LORE_PAGES + LORE_PAGES) % LORE_PAGES;
  if (IsKeyPressed(KEY_LEFT)) bookPage = (bookPage + LORE_PAGES - 1) % LORE_PAGES;
  if (IsKeyPressed(KEY_RIGHT)) bookPage = (bookPage + 1) % LORE_PAGES;
  const Lore& L = lore(bookPage);
  const EnemyDef& ed = enemyDef(L.kind);
  const bool seen = seenK[bookPage];
  const Color tint = { 196, 92, 70, 255 };
  // ---- left: every foe as a tile in one grid; a met foe stands in its tile, an unmet one keeps a
  // dark place with a question mark
  {
    constexpr int COLS = 6, ROWS = (LORE_PAGES + COLS - 1) / COLS;
    const float gx0 = std::round(SW * 0.06f), gw = std::round(SW * 0.40f), gy0 = std::round(SH * 0.17f), gh = std::round(SH * 0.76f);
    const float gap = 10, tile = std::floor(std::min((gw - gap * (COLS - 1)) / COLS, (gh - gap * (ROWS - 1)) / ROWS));
    const float ox = std::round(gx0 + (gw - (tile * COLS + gap * (COLS - 1))) / 2);
    const Vector2 m = GetMousePosition();
    for (int i = 0; i < LORE_PAGES; i++) {
      const Rectangle r = { ox + (i % COLS) * (tile + gap), gy0 + (i / COLS) * (tile + gap), tile, tile };
      const bool hot = CheckCollisionPointRec(m, r), cur = i == bookPage;
      DrawRectangleRec(r, seenK[i] ? Color{ 30, 22, 22, 235 } : Color{ 16, 13, 14, 220 });
      if (seenK[i]) {
        BeginBlendMode(BLEND_ADDITIVE);
        DrawCircleGradient((int)(r.x + tile / 2), (int)(r.y + tile * 0.6f), tile * 0.5f, cur || hot ? Color{ 60, 30, 20, 255 } : Color{ 30, 16, 12, 255 }, { 0, 0, 0, 255 });
        EndBlendMode();
        BeginScissorMode((int)r.x, (int)r.y, (int)tile, (int)tile);   // a wide foe stays in its tile
        enemyPortrait(lore(i).kind, 0, { r.x + tile / 2, r.y + tile * 0.52f }, tile * (lore(i).kind == EnemyKind::ElderBramble ? 0.9f : 0.74f));
        EndScissorMode();
      } else pixelText("?", r.x + tile / 2, r.y + tile / 2, 20, Fade(ui::CREAM, 0.22f), 1);
      DrawRectangleLinesEx(r, cur ? 2.0f : 1.0f, cur ? ui::GILT : hot ? Fade(ui::GILT, 0.55f) : Fade(ui::GILT, 0.14f));
      if (hot && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && i != bookPage) { bookPage = i; sound::play("ui_click_1", 0.6f); }
    }
  }
  // ---- right: who it is
  const float rx = std::round(SW * 0.52f), rw = std::round(SW * 0.42f), rr = rx + rw;
  float y = std::round(SH * 0.17f);
  {   // the foe in view, large, in a pool of light
    const float ph = std::round(SH * 0.22f), pcx = std::round(rx + rw / 2), floorY = y + ph - 8;
    BeginBlendMode(BLEND_ADDITIVE);
    DrawCircleGradient((int)pcx, (int)(floorY - ph * 0.4f), ph * 0.62f, seen ? Color{ 52, 24, 22, 255 } : Color{ 18, 12, 14, 255 }, { 0, 0, 0, 255 });
    EndBlendMode();
    DrawEllipse((int)pcx, (int)floorY, ph * 0.36f, ph * 0.08f, { 0, 0, 0, 100 });
    if (seen) enemyPortrait(L.kind, 0, { pcx, floorY - ph * 0.44f }, ph * (L.kind == EnemyKind::ElderBramble ? 1.1f : 0.86f));
    else pixelText("?", pcx, floorY - ph * 0.45f, 60, Fade(ui::CREAM, 0.25f), 1);
    y += ph + 44;
  }
  pixelText(seen ? ed.name : "Unknown", rx, y, 60, seen ? ui::CREAM : Fade(ui::CREAM, 0.4f), 0);
  y += 50;
  ui::text(seen ? L.kindLine : "Not yet met", rx, y, 20, seen ? tint : ui::DIM);
  pixelText(TextFormat("%d / %d", bookPage + 1, LORE_PAGES), rr, y + 12, 20, ui::DIM, 2);
  y += 62;
  // the scales: the toughest, fastest and best-armoured foes sit a little under the top
  float maxHp = 0, maxSp = 0, maxAr = 0;
  for (int k = 0; k < ENEMY_KINDS; k++) { const EnemyDef& e = enemyDef((EnemyKind)k); maxHp = std::max(maxHp, std::sqrt(e.hp)); maxSp = std::max(maxSp, e.speed); maxAr = std::max(maxAr, e.armor); }
  (void)maxHp; (void)maxAr;
  const float hpV = seen ? ed.hp / 5 : -1, spV = seen ? 92 * ed.speed / maxSp : -1, arV = seen ? ed.rating / 5 : -1;   // health and armour on the 1-500 scale
  statBar("HEALTH", rx, rr, y, hpV, hpV, tint, (int)ed.hp); y += 38;
  statBar("SPEED", rx, rr, y, spV, spV, tint); y += 38;
  statBar("ARMOUR", rx, rr, y, arV, arV, tint, (int)ed.rating); y += 38;
  if (seen) {   // its stronger grades, on the same scale
    pixelText("STRONGER", rx, y, 20, Fade(ui::CREAM, 0.6f), 0);
    pixelText(TextFormat("ENHANCED %d    CROWNED %d", (int)tierHp(ed, ENHANCED), (int)tierHp(ed, SPECIAL)), rr, y, 20, Fade(ui::CREAM, 0.85f), 2);
  }
  y += 48;
  {   // the box: its strength and its weakness (or a note that it fills in)
    const float tw = rw - 48;
    const float h = seen ? 22 + 30 + lineCount(L.strength, tw, 16) * 22 + 18 + 30 + lineCount(L.weakness, tw, 16) * 22 + 22 : 22 + 22 + 22;
    const Rectangle box = { rx, y, rw, std::round(h) };
    glass(box);
    float ty = box.y + 22;
    if (seen) {
      pixelText("STRENGTH", rx + 24, ty + 10, 20, { 226, 120, 92, 255 }, 0); ty += 30;
      ty = wrap(L.strength, rx + 24, ty, tw, 16, Fade(ui::CREAM, 0.85f), false, 22) + 18;
      pixelText("WEAKNESS", rx + 24, ty + 10, 20, { 140, 200, 120, 255 }, 0); ty += 30;
      wrap(L.weakness, rx + 24, ty, tw, 16, Fade(ui::CREAM, 0.85f), false, 22);
    } else ui::text("Its page fills in when it first walks the road.", rx + 24, ty, 16, ui::DIM);
  }
}

} // namespace ew
