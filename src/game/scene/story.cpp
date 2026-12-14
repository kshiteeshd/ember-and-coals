// The story in a level: the story card before it starts (chapter, name, Wren's line, who is
// coming), and the spoken lines during it (Maren teaching, Wren remarking), shown one at a time at
// the bottom of the screen, bare on the world like the HUD.
#include "game/scene/world_scene.h"
#include "game/ui/theme.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace ew {

namespace {
// Breaks `s` into lines no wider than `maxW` at `size`.
std::vector<std::string> wrap(const std::string& s, int size, float maxW) {
  std::vector<std::string> out;
  std::string line, word;
  auto flush = [&]() {
    if (word.empty()) return;
    std::string t = line.empty() ? word : line + " " + word;
    if (!line.empty() && ui::measure(t.c_str(), size).x > maxW) { out.push_back(line); line = word; }
    else line = t;
    word.clear();
  };
  for (char c : s) { if (c == ' ') flush(); else word += c; }
  flush();
  if (!line.empty()) out.push_back(line);
  return out;
}
} // namespace

void WorldScene::say(const char* who, const char* text) { lines.push_back({ who, text, 0 }); }

void WorldScene::beat(int when, int wave) {
  if (!design) return;
  for (auto& b : design->beats)
    if (b.when == when && (when != StoryBeat::WaveStart || b.wave == wave)) say(b.who, b.text);
}

// Story beats that come from what the player has done (polled each step).
void WorldScene::storyUpdate(float dt) {
  if (!design) return;
  bool any = false, three = false;
  for (auto& t : towers.list) if (t.sinking < 0) { any = true; if (t.level >= 3) three = true; }
  if (any && !saidBuild) { saidBuild = true; beat(StoryBeat::FirstBuild); }
  if (three && !saidThree) { saidThree = true; beat(StoryBeat::LevelThree); }
  if (!lines.empty()) {
    Line& l = lines.front();
    const float life = 3.5f + std::strlen(l.text) * 0.045f;   // time to read it
    if ((l.t += dt) > life) lines.erase(lines.begin());
  }
}

void WorldScene::drawLines() {
  if (lines.empty()) return;
  const Line& l = lines.front();
  const float SW = (float)GetScreenWidth(), SH = (float)GetScreenHeight();
  const float life = 3.5f + std::strlen(l.text) * 0.045f;
  const float a = std::clamp(std::min(l.t / 0.35f, (life - l.t) / 0.5f), 0.0f, 1.0f);
  auto rows = wrap(l.text, 20, std::min(980.0f, SW - 200));
  const float h = 34 + rows.size() * 26.0f, y0 = SH - h - 26;
  DrawRectangleGradientV(0, (int)(y0 - 40), (int)SW, (int)(SH - y0 + 40), { 12, 9, 16, 0 }, { 12, 9, 16, (unsigned char)(150 * a) });
  ui::text(l.who, SW / 2, y0, 20, { ui::GILT.r, ui::GILT.g, ui::GILT.b, (unsigned char)(255 * a) }, 1);
  float y = y0 + 30;
  for (auto& r : rows) { ui::text(r.c_str(), SW / 2, y, 20, { 246, 236, 214, (unsigned char)(255 * a) }, 1); y += 26; }
}

// Before the first wave: the chapter, the level's name, Wren's line, who is coming. The world is
// still behind it until Begin.
void WorldScene::drawStoryCard() {
  if (!storyCard || !design) return;
  const float SW = (float)GetScreenWidth(), SH = (float)GetScreenHeight();
  ui::dim(0.5f);
  const float w = 760, cx = SW / 2;
  auto rows = wrap(std::string("\"") + design->line + "\"", 20, w - 120);
  auto les = wrap(design->lesson, 20, w - 120);
  const float h = 310 + rows.size() * 28.0f + les.size() * 26.0f;
  const float x = std::round(cx - w / 2), y = std::round(SH / 2 - h / 2);
  ui::panel({ x, y, w, h });
  ui::text(TextFormat("%s  -  %s", design->chapter, design->realm), cx, y + 22, 20, ui::DIM, 1);
  ui::text(TextFormat("%d.  %s", design->number, design->name), cx, y + 52, 30, ui::GILT, 1);
  ui::divider(x + 60, y + 100, w - 120);
  float yy = y + 122;
  for (auto& r : rows) { ui::text(r.c_str(), cx, yy, 20, ui::CREAM, 1); yy += 28; }
  ui::text("- Wren", cx, yy + 2, 10, ui::DIM, 1);
  yy += 34;
  // who is coming (new ones marked)
  std::string foes;
  const LevelPlan pl = planFor(*design);
  for (EnemyKind k : pl.roster) {
    bool fresh = std::find(introduced.begin(), introduced.end(), k) == introduced.end();
    if (!foes.empty()) foes += ",  ";
    foes += enemyDef(k).name; if (fresh) foes += " (new)";
  }
  ui::text(TextFormat("Foes:  %s", foes.c_str()), cx, yy, 20, { 240, 206, 150, 255 }, 1);
  yy += 34;
  for (auto& r : les) { ui::text(r.c_str(), cx, yy, 20, { 214, 200, 180, 255 }, 1); yy += 26; }
  const float bw = 240, bh = 52;
  if (ui::button({ cx - bw / 2, y + h - bh - 24, bw, bh }, "Begin", ui::Primary) || IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE)) {
    storyCard = false;
    beat(StoryBeat::Start);
  }
}

} // namespace ew
