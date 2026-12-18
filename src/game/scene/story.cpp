// The story in a level: the story card before it starts (chapter, name, Wren's line, who is
// coming), and the spoken lines during it (Maren teaching, Wren remarking), shown one at a time at
// the bottom of the screen, bare on the world like the HUD.
#include "game/scene/world_scene.h"
#include "game/ui/theme.h"
#include "game/ui/pixui.h"
#include <algorithm>
#include <cmath>
#include <cstring>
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
  if (when == StoryBeat::Start) {   // the weather's one rule, first (docs/BALANCE.md section D4)
    static const char* RULE[] = { nullptr,
      "Rain: every foe on the ground is wet. Lightning bites deeper; fire steams out sooner.",
      "Snow: foes on the ground walk slower, and burns die down sooner.",
      "Ash: fire runs hot. Burns and fire arrows bite a quarter harder.",
      "Wind: flyers ride it, a fifth faster." };
    if (const int w = (int)design->weather; w > 0 && w < 5) say("Weather", RULE[w]);
  }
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

// Before the first wave, a title over the still level (no panel): a dark band across the middle,
// and in it, one after another, the chapter, the level's name large in the pixel type, its land
// between gilt rules and Wren's line; then a quiet "click to begin" between two small flames. A
// click (or Enter, Space) lets it fade and the level starts.
void WorldScene::drawStoryCard() {
  if (!storyCard || !design) return;
  const float SW = (float)GetScreenWidth(), SH = (float)GetScreenHeight();
  const float dt = GetFrameTime();
  storyT += dt;
  if (storyOut >= 0 && (storyOut += dt) > 0.45f) { storyCard = false; storyOut = -1; beat(StoryBeat::Start); return; }
  const float out = storyOut >= 0 ? 1 - storyOut / 0.45f : 1;
  auto in = [&](float from) { const float k = std::clamp((storyT - from) / 0.7f, 0.0f, 1.0f); return k * k * (3 - 2 * k) * out; };
  auto A = [](Color c, float a) { c.a = (unsigned char)(c.a * a); return c; };
  const float cx = SW / 2, cy = std::round(SH * 0.46f);
  const float veil = in(0);
  DrawRectangle(0, 0, (int)SW, (int)SH, { 10, 8, 16, (unsigned char)(90 * veil) });
  DrawRectangleGradientV(0, (int)(cy - 300), (int)SW, 200, { 10, 8, 14, 0 }, { 10, 8, 14, (unsigned char)(185 * veil) });
  DrawRectangle(0, (int)(cy - 100), (int)SW, 260, { 10, 8, 14, (unsigned char)(185 * veil) });
  DrawRectangleGradientV(0, (int)(cy + 160), (int)SW, 200, { 10, 8, 14, (unsigned char)(185 * veil) }, { 10, 8, 14, 0 });
  const int oldFace = ui::face();
  ui::setFace(-1);
  float a = in(0.2f);
  ui::text(design->chapter, cx, cy - 150 - 8 * (1 - a), 20, A(ui::GILT, a), 1, true);
  a = in(0.6f);
  ui::text(design->name, cx, cy - 116 - 10 * (1 - a), 60, A(ui::CREAM, a), 1, true);
  ui::setFace(oldFace);
  a = in(1.0f);
  const float lw = ui::measure(design->realm, 20).x;
  ui::text(design->realm, cx, cy - 22, 20, A(Fade(ui::CREAM, 0.88f), a), 1);
  pui::rule(cx, cy - 22, lw, a);
  a = in(1.5f);
  float y = cy + 40;
  for (auto& r : wrap(std::string("\"") + design->line + "\"", 20, std::min(760.0f, SW - 200))) {
    ui::text(r.c_str(), cx, y, 20, A(Fade(ui::CREAM, 0.92f), a), 1); y += 28;
  }
  ui::text("Wren", cx, y + 6, 12, A(Fade(ui::GILT, 0.85f), a), 1);
  // the prompt, once all is read in
  a = in(2.2f) * (0.65f + 0.35f * std::sin(storyT * 2.4f));
  const char* go = "Click to begin";
  const float gw = ui::measure(go, 20).x, gy = std::round(SH * 0.82f);
  ui::text(go, cx, gy, 20, A(ui::GILT, a), 1);
  if (a > 0.05f && out >= 1) { pui::flame(cx - gw / 2 - 26, gy + 12, storyT); pui::flame(cx + gw / 2 + 26, gy + 12, storyT + 0.25f); }
  if (storyOut < 0 && storyT > 0.5f && (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) || IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE))) storyOut = 0;
}

} // namespace ew
