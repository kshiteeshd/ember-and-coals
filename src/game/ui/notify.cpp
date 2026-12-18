#include "game/ui/notify.h"
#include "game/sound.h"
#include "game/ui/theme.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ew::notify {

namespace {

struct Style { Color accent; float life; bool urgent; };
const Style STYLE[KINDS] = {
  { { 240, 150, 80, 255 }, 5.0f, false },    // WaveIncoming
  { { 230, 110, 70, 255 }, 3.0f, false },    // WaveStarted
  { { 130, 200, 110, 255 }, 3.5f, false },   // WaveCleared
  { { 184, 140, 255, 255 }, 6.0f, false },   // NewEnemy
  { { 230, 60, 60, 255 }, 7.0f, true },      // Boss
  { { 255, 140, 70, 255 }, 3.0f, false },    // HeartHurt
  { { 255, 120, 60, 255 }, 5.0f, true },     // HeartLow
  { { 255, 70, 60, 255 }, 7.0f, true },      // HeartCritical
  { { 255, 214, 120, 255 }, 9.0f, false },   // Victory
  { { 200, 60, 70, 255 }, 9.0f, true },      // Defeat
  { { 255, 206, 100, 255 }, 2.6f, false },   // Embers
  { { 214, 190, 150, 255 }, 3.0f, false },   // TowerBuilt
  { { 200, 120, 100, 255 }, 2.2f, false },   // NoEmbers
  { { 150, 190, 220, 255 }, 7.0f, false },   // Tip
};

struct Card { Kind kind; std::string title, body, key, fmt; int count = 0; float t = 0, life = 1, y = -1; };
std::vector<Card> cards;
constexpr float ENTER = 0.35f, EXIT = 0.3f;

float ease(float x) { x = std::clamp(x, 0.0f, 1.0f); return 1 - (1 - x) * (1 - x) * (1 - x); }

/** The sound a fresh card earns. HeartHurt stays silent here (the breach thump
 *  plays where the damage drains); TowerBuilt is silent (the build sound plays). */
void playFor(Kind k) {
  switch (k) {
    case WaveIncoming: sound::play("notify_info", 0.8f); break;
    case WaveStarted: sound::play("wave_started", 0.95f); break;
    case WaveCleared: sound::play("wave_cleared", 0.9f); break;
    case NewEnemy: break;   // enemy sound set removed (card still shows)
    case Boss: break;   // enemy sound set removed
    case HeartLow: sound::play("heart_warn_low", 0.9f); break;
    case HeartCritical: sound::play("heart_warn_critical", 1.0f); break;
    case Victory:
      sound::play("victory_stinger", 1.0f);
      sound::playDelayed("brazier_1", 0.5f, 0.9f);
      sound::playDelayed("brazier_2", 0.95f, 0.9f);
      sound::playDelayed("brazier_3", 1.4f, 0.9f);
      break;
    case Defeat:
      sound::play("defeat_stinger", 1.0f);
      sound::playDelayed("heart_extinguished", 0.35f, 0.9f);
      break;
    case Embers: sound::playVar("coin", 3, 0.6f, 0, 0.12f); break;
    case NoEmbers: sound::play("notify_noembers", 0.9f); break;
    default: break;   // HeartHurt, TowerBuilt, Tip: silent here by design
  }
}

} // namespace

void push(Kind k, const std::string& title, const std::string& body, const std::string& key) {
  if (!key.empty())
    for (auto& c : cards) if (c.key == key && c.t < c.life) { c.title = title; c.body = body; c.t = std::min(c.t, ENTER); return; }
  Card c; c.kind = k; c.title = title; c.body = body; c.key = key; c.life = STYLE[k].life;
  cards.push_back(c);
  playFor(k);
}

void pushCount(Kind k, const std::string& key, int amount, const char* fmt, const std::string& body) {
  for (auto& c : cards)
    if (c.key == key && c.t < c.life - EXIT) {
      c.count += amount; char buf[160]; std::snprintf(buf, sizeof buf, fmt, c.count);
      c.title = buf; c.body = body; c.t = std::min(c.t, ENTER); return;
    }
  Card c; c.kind = k; c.key = key; c.count = amount; c.body = body; c.life = STYLE[k].life;
  char buf[160]; std::snprintf(buf, sizeof buf, fmt, amount); c.title = buf;
  cards.push_back(c);
  playFor(k);
}

void clear() { cards.clear(); }

void update(float dt) {
  dt = std::min(dt, 0.05f);   // a loading hitch must not eat a card's time on screen
  int visible = 0;
  for (auto& c : cards) { if (visible < 3) c.t += dt; visible++; }   // queued cards wait their turn
  cards.erase(std::remove_if(cards.begin(), cards.end(), [](const Card& c) { return c.t >= c.life; }), cards.end());
}

void draw(float topY) {
  // Flying notes: each rises out of the middle of the screen, a little bigger as it settles, and
  // drifts up as it fades. No box and no edge strip: a gilt diamond, the line, a soft shadow.
  (void)topY;
  const float SW = (float)GetScreenWidth(), SH = (float)GetScreenHeight();
  const float now = (float)GetTime();
  int shown = 0;
  for (auto& c : cards) {
    if (shown >= 3) break;
    const Style& st = STYLE[c.kind];
    const float in = ease(std::min(1.0f, c.t / 0.45f)), out = c.t > c.life - 0.7f ? ease((c.t - (c.life - 0.7f)) / 0.7f) : 0;
    const float fade = in * (1 - out);
    const float base = SH * 0.36f + shown * 58;
    if (c.y < 0) c.y = base;
    c.y += (base - c.y) * std::min(1.0f, GetFrameTime() * 8);
    const float lift = (1 - in) * 26 + c.t * 7 + out * 34;   // it flies up out of the scene, keeps drifting, then flies off
    const float y = std::round(c.y - lift);
    const float pulse = st.urgent ? 0.75f + 0.25f * std::sin(now * 5) : 1;
    const Color acc = { st.accent.r, st.accent.g, st.accent.b, (unsigned char)(230 * fade * pulse) };
    const float tw = ui::measure(c.title.c_str(), 20).x;
    const float x = SW / 2 - tw / 2;
    // a soft round shadow behind the words (no box)
    for (int k = 3; k >= 1; k--) DrawEllipse((int)(SW / 2), (int)(y + 14), tw * 0.45f + 40 + k * 18, 18 + k * 6, { 8, 6, 12, (unsigned char)(26 * fade) });
    // a small diamond in the accent colour, left of the line
    const Vector2 d = { x - 18, y + 13 };
    DrawPoly(d, 4, 5.5f, 0, acc);
    DrawPoly(d, 4, 2.5f, 0, { 255, 250, 235, (unsigned char)(200 * fade) });
    ui::text(c.title.c_str(), SW / 2, y, 20, st.urgent ? Color{ acc.r, acc.g, acc.b, (unsigned char)(255 * fade) } : Color{ 248, 240, 222, (unsigned char)(255 * fade) }, 1);
    if (!c.body.empty()) ui::text(c.body.c_str(), SW / 2, y + 28, 10, { 214, 204, 186, (unsigned char)(230 * fade) }, 1);
    shown++;
  }
}

} // namespace ew::notify
