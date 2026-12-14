#include "game/ui/logo_intro.h"
#include "game/ui/theme.h"
#include "game/ui/pixui.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>

namespace ew {

namespace {
float clamp01(float x) { return std::clamp(x, 0.0f, 1.0f); }
float ease(float x) { x = clamp01(x); return x * x * (3 - 2 * x); }
float easeOut(float x) { x = clamp01(x); return 1 - (1 - x) * (1 - x) * (1 - x); }
float easeOutBack(float x) { x = clamp01(x); const float c1 = 1.9f, c3 = c1 + 1; return 1 + c3 * (x - 1) * (x - 1) * (x - 1) + c1 * (x - 1) * (x - 1); }
Color hex(uint32_t h, unsigned char a = 255) { return { (unsigned char)(h >> 16), (unsigned char)(h >> 8), (unsigned char)h, a }; }
Color withA(Color c, float a) { c.a = (unsigned char)std::clamp(c.a * a, 0.0f, 255.0f); return c; }

const char* SUBTITLE = "KEEPERS OF THE HEARTFLAME";
constexpr float GLINT_AT = 6.3f, GLINT_LEN = 0.7f, TYPE_AT = 6.6f, TYPE_LEN = 1.1f;
constexpr int SIZES[] = { 5, 6, 7, 10, 12, 14, 9, 16, 11, 18, 13, 20 };   // the small ones are far off (dimmer)
constexpr int COAL_KINDS = 12;
constexpr float GLIDE_AT = 7.9f, GLIDE_LEN = 0.9f;
} // namespace

float LogoIntro::rnd() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed & 0xFFFFFF) / 16777216.0f; }

// The logo assembles mid-screen, then glides up to where the title screen draws it.
float LogoIntro::logoY() const { return lyMid + (ly - lyMid) * ease((t - GLIDE_AT) / GLIDE_LEN); }
float LogoIntro::logoX() const { return lxMid + (lx - lxMid) * ease((t - GLIDE_AT) / GLIDE_LEN); }

float LogoIntro::handoff() const { return t < HANDOFF ? 0.0f : ease((t - HANDOFF) / (LENGTH - HANDOFF)); }

// The canvas sits on the screen so its art pixels fall exactly where the title screen draws the
// logo's (same scale, same position): the hand-off is seamless.
void LogoIntro::start() {
  t = 0; spawnAcc = 0; shake = 0;
  const int SW = GetScreenWidth(), SH = GetScreenHeight();
  // ---- the logo, split into its letters
  std::vector<int16_t> own;
  Image logo = ui::buildLogo(&own);
  const int LW = logo.width, LH = logo.height;
  S = std::max(1, (int)(SW * 0.5f / LW));                     // as the title screen sizes it
  const int sx = (int)std::lround((SW * TITLE_CX - LW * S / 2.0f) / S) * S, sy = (int)std::lround(SH * TITLE_Y);   // as ui::logo places it
  oy = sy % S;
  CW = SW / S + 2; CH = SH / S + 3;
  lx = sx / S; ly = (sy - oy) / S + 1;
  int maxId = -1;
  for (int16_t o : own) maxId = std::max<int>(maxId, o);
  const Color* src = (const Color*)logo.data;
  letters.clear();
  for (int id = 0; id <= maxId; id++) {
    int x0 = LW, y0 = LH, x1 = -1, y1 = -1;
    for (int y = 0; y < LH; y++) for (int x = 0; x < LW; x++) if (own[(size_t)y * LW + x] == id && src[(size_t)y * LW + x].a) { x0 = std::min(x0, x); y0 = std::min(y0, y); x1 = std::max(x1, x); y1 = std::max(y1, y); }
    if (x1 < 0) continue;
    Image im = GenImageColor(x1 - x0 + 1, y1 - y0 + 1, BLANK);
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++)
      if (own[(size_t)y * LW + x] == id) ((Color*)im.data)[(size_t)(y - y0) * im.width + (x - x0)] = src[(size_t)y * LW + x];
    Letter L;
    L.tex = LoadTextureFromImage(im); SetTextureFilter(L.tex, TEXTURE_FILTER_POINT);
    L.x0 = x0; L.y0 = y0; L.w = im.width; L.h = im.height;
    UnloadImage(im);
    letters.push_back(L);
  }
  // EMBER, COALS, & in drawing order
  for (size_t i = 0; i < letters.size(); i++) {
    Letter& L = letters[i];
    // EMBER rises, then the & flips in, then COALS drops
    if (i < 5) { L.kind = 0; L.land = 1.4f + i * 0.32f; }
    else if (i < 10) { L.kind = 1; L.land = 4.0f + (i - 5) * 0.3f; }
    else { L.kind = 2; L.land = 3.3f; }
  }
  UnloadImage(logo);
  logoH = LH;
  lyMid = (CH - LH) / 2 - 8;
  logoW = LW;
  lxMid = (CW - LW) / 2;
  // ---- coal sprites: lumps lit from above-left, a warm rim below, some cracked with fire, some alive
  coalImg.clear(); coalTex.clear();
  for (int v = 0; v < COAL_KINDS; v++) {
    const int s = SIZES[v];
    Image im = GenImageColor(s, s, BLANK);
    Color* p = (Color*)im.data;
    const float r = s / 2.0f;
    auto inside = [&](int x, int y) {
      if (x < 0 || y < 0 || x >= s || y >= s) return false;
      float dx = x + 0.5f - r, dy = y + 0.5f - r, a = std::atan2(dy, dx);
      return std::sqrt(dx * dx + dy * dy) < r * (0.78f + 0.16f * std::sin(a * 3 + v) + 0.08f * std::sin(a * 5 + v * 2));
    };
    for (int y = 0; y < s; y++)
      for (int x = 0; x < s; x++) {
        if (!inside(x, y)) continue;
        float dx = x + 0.5f - r, dy = y + 0.5f - r, l = -(dx + dy) / (2 * r);
        Color c = l > 0.4f ? hex(0x5e5260) : l > 0.0f ? hex(0x3e3540) : l > -0.4f ? hex(0x2c252e) : hex(0x1e181f);
        if (!inside(x, y + 1)) c = hex(0x8a3a22);                                    // the heap's glow catches the underside
        if (v % 3 == 0 && s >= 6 && std::fabs(std::sin(dx * 1.3f + dy * 0.8f + v)) < 0.2f && inside(x - 1, y) && inside(x + 1, y)) c = hex(0xff7a30);   // a crack of fire
        if (v % 4 == 1 && std::sqrt(dx * dx + dy * dy) < r * 0.45f) c = ((x + y) % 3 == 0) ? hex(0xffd070) : hex(0xd9542c);   // a live coal
        p[y * s + x] = c;
      }
    Texture2D tx = LoadTextureFromImage(im);
    SetTextureFilter(tx, TEXTURE_FILTER_POINT);
    coalImg.push_back(im); coalTex.push_back(tx);
  }
  coals.clear(); sparks.clear();
  heap.assign(CW, 0);
  if (heapImg.data) UnloadImage(heapImg);
  heapImg = GenImageColor(CW, CH, BLANK);
  if (heapTex.id) UnloadTexture(heapTex);
  heapTex = LoadTextureFromImage(heapImg); SetTextureFilter(heapTex, TEXTURE_FILTER_POINT);
  if (canvas.id) UnloadRenderTexture(canvas);
  canvas = LoadRenderTexture(CW, CH);
  SetTextureFilter(canvas.texture, TEXTURE_FILTER_POINT);
}

void LogoIntro::unload() {
  for (auto& L : letters) UnloadTexture(L.tex);
  letters.clear();
  for (auto& tx : coalTex) UnloadTexture(tx);
  for (auto& im : coalImg) UnloadImage(im);
  coalTex.clear(); coalImg.clear();
  if (heapTex.id) UnloadTexture(heapTex);
  if (heapImg.data) UnloadImage(heapImg);
  heapTex = {}; heapImg = {};
  if (canvas.id) UnloadRenderTexture(canvas);
  canvas = {};
}

// A coal comes to rest: painted into the heap, which grows (up to a low mound).
void LogoIntro::landCoal(const Coal& c) {
  const Image& im = coalImg[c.sprite];
  const int s = im.width, x0 = (int)std::lround(c.x - s / 2.0f), y0 = (int)std::lround(c.y - s / 2.0f);
  const Color* p = (const Color*)im.data;
  Color* dst = (Color*)heapImg.data;
  for (int y = 0; y < s; y++)
    for (int x = 0; x < s; x++) {
      int sx = x, sy = y;   // the sprite turned by rot quarter-turns
      for (int k = 0; k < c.rot; k++) { int tx = s - 1 - sy; sy = sx; sx = tx; }
      Color col = p[sy * s + sx];
      if (!col.a) continue;
      int X = x0 + x, Y = y0 + y;
      if (X < 0 || Y < 0 || X >= CW || Y >= CH) continue;
      dst[Y * CW + X] = col;
      heap[X] = std::max(heap[X], CH - Y);
    }
  heapDirty = true;
}

void LogoIntro::update(float dt, bool allowSkip) {
  if (allowSkip && t > 0.6f && t < HANDOFF && (GetKeyPressed() != 0 || IsMouseButtonPressed(MOUSE_BUTTON_LEFT))) {
    t = HANDOFF;
    for (auto& L : letters) L.landed = true;
  }
  const float prev = t;
  t += dt;
  const float fade = 1 - handoff();
  // ---- coals falling
  const float rate = t < HANDOFF ? (t < 6 ? 11.0f : 7.0f) : 0.0f;
  spawnAcc += rate * dt;
  while (spawnAcc >= 1) {
    spawnAcc -= 1;
    coals.push_back({ rnd() * CW, -12.0f, (rnd() - 0.5f) * 16, 20 + rnd() * 40, (int)(rnd() * COAL_KINDS) % COAL_KINDS, (int)(rnd() * 4) % 4, rnd() * 0.12f, false });
  }
  const int maxHeap = CH / 6;
  for (auto& c : coals) {
    c.vy = std::min(160.0f, c.vy + 140 * dt);
    c.x += c.vx * dt; c.y += c.vy * dt;
    if ((c.spin += dt) > 0.12f) { c.spin = 0; c.rot = (c.rot + 1) % 4; }   // tumbling, a quarter-turn at a time
    const int col = std::clamp((int)c.x, 0, CW - 1), s = coalImg[c.sprite].width;
    const float ground = (float)(CH - std::min(heap[col], maxHeap) - 1);
    if (c.y + s / 2.0f >= ground) {
      if (!c.bounced) { c.bounced = true; c.vy = -c.vy * 0.28f; c.vx *= 0.5f; c.y = ground - s / 2.0f;
        if (rnd() < 0.35f) sparks.push_back({ c.x, ground, (rnd() - 0.5f) * 30, -20 - rnd() * 30, 0.5f, 0.5f, hex(0xffb040), true }); }
      else { c.y = ground - s / 2.0f; landCoal(c); c.vy = -1e9f; }
    }
  }
  coals.erase(std::remove_if(coals.begin(), coals.end(), [&](const Coal& c) { return c.vy < -1e8f || c.x < -20 || c.x > CW + 20; }), coals.end());
  // ---- embers: rising off the heap, and drifting down from above
  if (t < LENGTH - 0.3f)
    for (int k = 0; k < 3; k++) {
      if (rnd() < 0.5f) { float x = rnd() * CW; sparks.push_back({ x, (float)(CH - std::min(heap[(int)x % CW], maxHeap) - 1), (rnd() - 0.5f) * 8, -18 - rnd() * 30, 1.2f + rnd(), 2.2f, rnd() < 0.5f ? hex(0xffd070) : hex(0xff7a30), false }); }
      if (rnd() < 0.25f) sparks.push_back({ rnd() * CW, -2, (rnd() - 0.5f) * 6, 10 + rnd() * 14, 3.0f, 3.0f, rnd() < 0.5f ? hex(0xff9440) : hex(0xd9542c), false });
    }
  // ---- the letters' moments
  for (size_t i = 0; i < letters.size(); i++) {
    Letter& L = letters[i];
    const float cx = std::round(logoX()) + L.x0 + L.w / 2.0f, by = logoY() + L.y0 + L.h;
    if (L.kind == 0 && t > L.land - 0.7f && t < L.land) {   // a trail of fire under the rising letter
      const float u = clamp01((t - (L.land - 0.7f)) / 0.7f);
      const float dy = (CH - (logoY() + L.y0) + 8) * (1 - easeOutBack(u));
      for (int k = 0; k < 2; k++) sparks.push_back({ cx + (rnd() - 0.5f) * L.w * 0.6f, by + dy, (rnd() - 0.5f) * 10, 10 + rnd() * 20, 0.4f, 0.4f, rnd() < 0.5f ? hex(0xffd070) : hex(0xff7a30), false });
    }
    if (!L.landed && t >= L.land) {
      L.landed = true;
      if (L.kind == 0) for (int k = 0; k < 18; k++) { float a = rnd() * 6.283f, sp = 20 + rnd() * 40; sparks.push_back({ cx, by - L.h * 0.5f, std::cos(a) * sp, std::sin(a) * sp - 10, 0.5f + rnd() * 0.4f, 0.9f, rnd() < 0.5f ? hex(0xfff2c4) : hex(0xffb040), true }); }
      if (L.kind == 1) {
        shake = 0.18f;
        for (int k = 0; k < 16; k++) sparks.push_back({ cx + (rnd() - 0.5f) * L.w, by, (rnd() - 0.5f) * 70, -rnd() * 25, 0.5f + rnd() * 0.3f, 0.8f, hex(0x6a5e66, 200), true });   // soot
        for (int k = 0; k < 10; k++) sparks.push_back({ cx + (rnd() - 0.5f) * L.w, by, (rnd() - 0.5f) * 50, -20 - rnd() * 40, 0.4f + rnd() * 0.3f, 0.7f, hex(0xffb040), true });
      }
      if (L.kind == 2) for (int k = 0; k < 24; k++) { float a = rnd() * 6.283f, sp = 15 + rnd() * 35; sparks.push_back({ cx, by - L.h * 0.5f, std::cos(a) * sp, std::sin(a) * sp, 0.6f + rnd() * 0.4f, 1.0f, rnd() < 0.5f ? hex(0xffe08a) : hex(0xfff6d8), false }); }
    }
  }
  for (auto& s : sparks) {
    s.life -= dt;
    if (s.grav) s.vy += 90 * dt;
    else s.vx += std::sin(s.y * 0.2f + s.life * 4) * 10 * dt;
    s.x += s.vx * dt; s.y += s.vy * dt;
  }
  sparks.erase(std::remove_if(sparks.begin(), sparks.end(), [&](const Spark& s) { return s.life <= 0 || s.y > CH + 4 || s.y < -6; }), sparks.end());
  if (shake > 0) shake -= dt;
  if (heapDirty) { UpdateTexture(heapTex, heapImg.data); heapDirty = false; }
  (void)prev; (void)fade;
}

void LogoIntro::draw() const {
  const int SW = GetScreenWidth(), SH = GetScreenHeight();
  const float h = handoff(), fade = 1 - h;
  // ---- the canvas: heap, coals, embers, letters (art pixels)
  BeginTextureMode(canvas);
  ClearBackground(BLANK);
  const float pulse = 0.75f + 0.25f * std::sin(t * 2.3f) * std::sin(t * 1.3f + 1);
  const int heapTop = CH - CH / 6 - 6;
  BeginBlendMode(BLEND_ADDITIVE);   // the heap's glow
  DrawRectangleGradientV(0, heapTop - 30, CW, CH - heapTop + 30, { 0, 0, 0, 0 }, withA(hex(0x8a2a0c), 0.85f * pulse * fade * clamp01(t / 2)));
  EndBlendMode();
  DrawTexture(heapTex, 0, 0, withA(WHITE, fade));
  for (const Coal& c : coals) {
    const int s = coalImg[c.sprite].width;
    const Color tint = s < 8 ? Color{ 150, 140, 150, 255 } : WHITE;   // far coals are dimmer
    DrawTexturePro(coalTex[c.sprite], { 0, 0, (float)s, (float)s }, { std::round(c.x), std::round(c.y), (float)s, (float)s }, { s / 2.0f, s / 2.0f }, c.rot * 90.0f, withA(tint, fade));
  }
  for (const Spark& s : sparks) {
    const float k = s.life / s.max;
    Color c = s.c;
    if (!s.grav && k < 0.35f) c = hex(0xd9542c);
    DrawPixel((int)s.x, (int)s.y, withA(c, std::min(1.0f, k * 2) * fade));
  }
  // the letters
  const float LY = std::round(logoY()), LX = std::round(logoX());
  for (size_t i = 0; i < letters.size(); i++) {
    const Letter& L = letters[i];
    float dx = 0, dy = 0, sx = 1, sy = 1, rot = 0, flash = 0;
    const float e = t - L.land;
    if (L.kind == 0) {          // up out of the heap on a fiery arc, overshoot, settle
      if (e < -0.7f) continue;
      const float u = clamp01((e + 0.7f) / 0.7f);
      dy = (CH - (LY + L.y0) + 8) * (1 - easeOutBack(u));
      dx = (i % 2 ? -26.0f : 26.0f) * (1 - easeOut(u));
      rot = (i % 2 ? -22.0f : 22.0f) * (1 - easeOut(u));
      if (e >= 0) { const float d = std::exp(-e * 7) * std::sin(e * 26); sx = 1 - 0.12f * d; sy = 1 + 0.16f * d; flash = clamp01(1 - e / 0.3f); }
    } else if (L.kind == 1) {   // dropped like a block of coal
      if (e < -0.45f) continue;
      const float u = clamp01((e + 0.45f) / 0.45f);
      dy = -(LY + L.y0 + L.h + 8) * (1 - u * u);
      if (e >= 0) {
        const float k = std::exp(-e * 9);
        dy = -std::fabs(std::sin(e * 16)) * 5 * std::exp(-e * 7);
        sy = 1 - 0.3f * k * std::cos(e * 22); sx = 1 + 0.24f * k * std::cos(e * 22);
        flash = 0.5f * clamp01(1 - e / 0.2f);
      }
    } else {                    // the &, flipped in like a coin
      if (e < -0.6f) continue;
      const float u = clamp01((e + 0.6f) / 0.6f);
      dx = 70 * (1 - easeOut(u));
      dy = -(LY + L.y0 + L.h + 12) * (1 - u) * (1 - u);
      sx = std::cos((1 - u) * 4 * PI);
      if (e >= 0) { dy = -std::fabs(std::sin(e * 14)) * 4 * std::exp(-e * 6); sx = 1; flash = clamp01(1 - e / 0.45f); }
    }
    const float w = L.w * std::fabs(sx), hh = L.h * sy;
    const float bx = LX + L.x0 + L.w / 2.0f + dx, by = LY + L.y0 + L.h + dy;
    const Rectangle src = { 0, 0, (float)(sx < 0 ? -L.w : L.w), (float)L.h };
    const Rectangle dst = { std::round(bx), std::round(by), std::max(1.0f, std::round(w)), std::max(1.0f, std::round(hh)) };
    DrawTexturePro(L.tex, src, dst, { dst.width / 2, dst.height }, rot, WHITE);
    if (flash > 0) {   // catching light
      BeginBlendMode(BLEND_ADDITIVE);
      DrawTexturePro(L.tex, src, dst, { dst.width / 2, dst.height }, rot, withA(L.kind == 1 ? hex(0xff9440) : hex(0xfff0c0), flash * 0.85f));
      EndBlendMode();
    }
  }
  // the glint: a bright band crossing the settled logo
  if (t >= GLINT_AT && t <= GLINT_AT + GLINT_LEN) {
    int minX = 1 << 30, maxX = 0;
    for (const Letter& L : letters) { minX = std::min(minX, (int)LX + L.x0); maxX = std::max(maxX, (int)LX + L.x0 + L.w); }
    const float gx = minX - 8 + (t - GLINT_AT) / GLINT_LEN * (maxX - minX + 16);
    BeginBlendMode(BLEND_ADDITIVE);
    for (const Letter& L : letters) {
      const float x0 = LX + L.x0, a = std::max(x0, gx), b = std::min(x0 + L.w, gx + 4);
      if (b <= a) continue;
      DrawTexturePro(L.tex, { a - x0, 0, b - a, (float)L.h }, { a, LY + L.y0, b - a, (float)L.h }, { 0, 0 }, 0, withA(hex(0xfff6dc), 0.7f));
    }
    EndBlendMode();
  }
  EndTextureMode();

  // ---- onto the screen: the night (fading at the hand-off), then the canvas
  if (fade > 0) DrawRectangleGradientV(0, 0, SW, SH, withA(hex(0x120c16), fade), withA(hex(0x2a1410), fade));
  float ox = 0, oys = 0;
  if (shake > 0) { ox = (float)(((int)(t * 60) % 3) - 1) * S; oys = (float)(((int)(t * 47) % 3) - 1) * S; }
  DrawTexturePro(canvas.texture, { 0, 0, (float)CW, -(float)CH }, { ox, (float)(oy - S) + oys, (float)(CW * S), (float)(CH * S) }, { 0, 0 }, 0, WHITE);
  // ---- the subtitle, typed in where the title screen has it
  if (t >= TYPE_AT) {
    const int oldFace = ui::face();
    ui::setFace(-1);   // the pixel type, as the title screen has it
    const int n = (int)std::strlen(SUBTITLE), k = std::min(n, (int)((t - TYPE_AT) / TYPE_LEN * n) + 1);
    const std::string part(SUBTITLE, k);
    const float tw = ui::measure(SUBTITLE, 20).x, y = (std::round(logoY()) - 1) * S + oy + logoH * S + 8;
    // centred under the logo as the title screen has it (it glides with the logo); typed in from its left end
    const float cx = (LX + logoW / 2.0f) * S + ox;
    ui::text(part.c_str(), cx - tw / 2, y, 20, { 232, 214, 182, (unsigned char)(230 * fade) }, 0);   // the title screen's own takes over
    if (k == n) pui::rule(cx, y, tw, fade);
    ui::setFace(oldFace);
  }
}

} // namespace ew
