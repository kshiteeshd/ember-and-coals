// Wave indication: the banner that crosses the screen when a wave starts, is cleared, or the boss
// comes; and the markers standing at each entrance while the next wave gathers (who is coming that
// way, how many, a ring draining toward the start; click one to call the wave early).
// Bare text on the world (the HUD has no boards): a soft dark band behind it, gilt hairlines.
#include "game/meta/meta.h"
#include "game/scene/world_scene.h"
#include "game/ui/theme.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>

namespace ew {

void WorldScene::enemyPortrait(EnemyKind k, int tier, Vector2 c, float h, unsigned char a) {
  if (!art.enemies.ok) return;
  const EnemyDef& d = enemyDef(k);
  const int id = art.enemies.of(k, tier);   // direction 0 faces the camera, frame 0
  if (id <= 0 || id >= R.atlas.count()) return;
  const Sprite& sp = R.atlas[id];
  // the body is about `height` world px tall inside a frame of `size` texels: fit the body, not the frame
  const float body = std::max(8.0f, d.height) / std::max(1e-3f, sp.texel);
  const float k2 = std::min(h / body, h * 1.6f / sp.src.width);
  const float w = sp.src.width * k2, hh = sp.src.height * k2;
  const float footY = c.y + h * 0.5f, px = c.x - sp.pivot.x * k2, py = footY - sp.pivot.y * k2;
  DrawEllipse((int)c.x, (int)footY, w * 0.22f, 3, { 0, 0, 0, (unsigned char)(a * 0.35f) });
  DrawTexturePro(R.atlas.albedoOf(sp.page), sp.src, { px, py, w, hh }, { 0, 0 }, 0, { 255, 255, 255, a });
}

void WorldScene::drawWaveBanner() {
  // A title that rises into place over the scene with gilt hairlines drawing out from it and a soft
  // shade behind (no band); the wave's name under it. Who is coming stays a surprise.
  if (waveBannerT < 0) return;
  waveBannerT += std::min(GetFrameTime(), 1 / 30.0f);   // never skips ahead through a slow frame (the loading screen)
  const float T = waveBannerKind == 1 ? 2.4f : 3.4f;
  if (waveBannerT > T) { waveBannerT = -1; return; }
  const float in = std::clamp(waveBannerT / 0.5f, 0.0f, 1.0f), out = std::clamp((T - waveBannerT) / 0.7f, 0.0f, 1.0f);
  const float a = std::min(in, out), ease = 1 - (1 - in) * (1 - in) * (1 - in);
  const float SW = (float)GetScreenWidth(), SH = (float)GetScreenHeight();
  const float cy = std::round(SH * 0.28f + (1 - ease) * 22 - (1 - out) * 14);
  const bool big = waveBannerKind != 1;
  const char* title = waveBannerKind == 1 ? "Wave held" : waveBannerKind == 2 ? "The final wave" : waveBannerKind == 3 ? "The boss comes"
                    : waveBannerKind == 4 ? "Build your defence" : TextFormat("Wave %d", waveBannerWave + 1);
  const Color gold = waveBannerKind == 3 ? Color{ 255, 134, 100, 255 } : ui::GILT;
  const int size = big ? 50 : 30;
  const float tw = ui::measure(title, size).x;
  const float ty = cy - (big ? 46.0f : 24.0f);
  for (int k = 4; k >= 1; k--)   // a soft shade behind the words, round, no band
    DrawEllipse((int)(SW / 2), (int)(cy - 4), tw * 0.5f + 40 + k * 30, (big ? 40 : 28) + k * 10, { 30, 18, 10, (unsigned char)(9 * a) });   // barely there: warm, never grey
  ui::text(title, SW / 2, ty, size, { gold.r, gold.g, gold.b, (unsigned char)(255 * a) }, 1);
  // gilt hairlines drawing outward from the title, a diamond at each end
  const float lw = std::min(220.0f, SW * 0.16f) * ease, ly = std::round(ty + size * 0.62f);
  const Color hl = { gold.r, gold.g, gold.b, (unsigned char)(190 * a) };
  const float l0 = SW / 2 - tw / 2 - 26, r0 = SW / 2 + tw / 2 + 26;
  DrawRectangle((int)(l0 - lw), (int)ly, (int)lw, 1, hl); DrawRectangle((int)r0, (int)ly, (int)lw, 1, hl);
  DrawPoly({ l0 - lw - 6, ly + 0.5f }, 4, 4, 0, hl); DrawPoly({ r0 + lw + 6, ly + 0.5f }, 4, 4, 0, hl);
  DrawPoly({ l0 + 8, ly + 0.5f }, 4, 2.5f, 0, hl); DrawPoly({ r0 - 8, ly + 0.5f }, 4, 2.5f, 0, hl);
  if (!waveBannerSub.empty()) ui::text(waveBannerSub.c_str(), SW / 2, ty + size + 14, 20, { 238, 226, 204, (unsigned char)(230 * a) }, 1);
}

void WorldScene::drawEntranceMarkers() {
  // At each entrance the next wave will use: a beacon. Ripples spread from it (quicker as the time
  // runs out), a ring drains round it, the seconds left in its middle and "Wave N" above. Hover:
  // it opens up and offers the early call. What is coming is not shown: a surprise.
  if (!campaignLevel || editMode) return;
  if (waves.state != WaveDirector::State::Countdown) return;
  const WavePlan& nx = waves.next();
  const auto rifts = map.rifts();
  const float t = (float)GetTime();
  const float left = std::clamp(waves.countdown / std::max(1.0f, waves.countdownTotal), 0.0f, 1.0f);
  const Vector2 m = GetMousePosition();
  const float SW = (float)GetScreenWidth(), SH = (float)GetScreenHeight();
  for (size_t e = 0; e < rifts.size(); e++) {
    bool used = false;
    for (auto& ev : nx.events) if (ev.entry == (int)e) { used = true; break; }
    if (!used) continue;
    Vector2 dir{ 1, 0 }; map.nearestRoad(rifts[e], &dir);
    const Vector2 along = Vector2Normalize(dir);
    Vector2 wpos = map.nearestRoad(Vector2Add(rifts[e], Vector2Scale(along, 130)));
    Vector2 c = GetWorldToScreen2D(wpos, cam);
    c.y -= 54;
    c.x = std::clamp(c.x, 60.0f, SW - 60); c.y = std::clamp(c.y, hudTop() + 120, SH - 120);
    const bool hot = Vector2Distance(m, c) < 34;
    if (hot) ui::markConsumed();
    hoverT[e % 4] = damp(hoverT[e % 4], hot ? 1.0f : 0.0f, 12, GetFrameTime());
    const float hv = hoverT[e % 4];
    const float urgent = left < 0.25f ? 1.0f : 0.0f;
    const float r = 22 + 5 * hv;
    // ripples on the ground below it, spreading and fading
    const Vector2 g = GetWorldToScreen2D(wpos, cam);
    for (int k = 0; k < 3; k++) {
      const float ph = std::fmod(t * (urgent ? 0.9f : 0.45f) + k / 3.0f, 1.0f);
      DrawEllipseLines((int)g.x, (int)g.y, 10 + ph * 46, (10 + ph * 46) * 0.45f, { 255, 206, 130, (unsigned char)(110 * (1 - ph)) });
    }
    // a thread of light from the ground up to the beacon
    for (float yy = g.y - 4; yy > c.y + r; yy -= 3) DrawPixelV({ std::round(g.x + (c.x - g.x) * (g.y - yy) / std::max(1.0f, g.y - c.y - r)), yy }, { 255, 214, 150, (unsigned char)(60 + 40 * std::sin(yy * 0.3f + t * 6)) });
    // the beacon: a warm glow, a dark glass disc, the draining ring, a fine outer ring
    for (int k = 3; k >= 1; k--) DrawCircleV(c, r + 6 + k * 5, { 255, 170, 90, (unsigned char)((10 + 8 * urgent * (0.5f + 0.5f * std::sin(t * 8))) * (1 + hv)) });
    DrawCircleV(c, r, { 20, 14, 18, 215 });
    DrawRing(c, r - 3, r - 1, -90, -90 + 360 * left, 64, { 255, 200, 120, 255 });
    DrawRing(c, r + 3, r + 4, 0, 360, 64, { 240, 194, 122, (unsigned char)(90 + 80 * hv) });
    ui::text(TextFormat("%d", (int)std::ceil(waves.countdown)), c.x, c.y - 11, 20, ui::CREAM, 1);
    ui::text(TextFormat("Wave %d", waves.wave + 1), c.x, c.y - r - 30, 20, { 246, 236, 214, 235 }, 1);
    if (hv > 0.02f) {   // the early call
      const int bonus = std::max(1, (int)std::ceil(waves.countdown * econ().earlyPerSecond));
      const unsigned char a = (unsigned char)(255 * hv);
      ui::text("Call it now", c.x, c.y + r + 10, 20, { 255, 214, 150, a }, 1);
      ui::text(TextFormat("+%d embers", bonus), c.x, c.y + r + 36, 10, { 240, 194, 122, a }, 1);
      if (hot && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) sendWave();
    }
  }
}

} // namespace ew
