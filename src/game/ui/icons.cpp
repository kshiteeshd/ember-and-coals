#include "game/ui/icons.h"
#include "game/ui/theme.h"
#include "game/ui/font.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>

namespace ew::ui {

namespace {
const char* const* rows(Icon i, int& n) {
  static const char* UP[] = { ".....#.....", "....###....", "...#####...", "..#######..", ".#########.", "....###....", "....###....", "....###....", "....###....", "...........", "..#######.." };
  static const char* FIRE[] = { ".....#.....", "....##.....", "....###....", "...####.#..", "..######...", "..#######..", ".########..", ".#########.", ".####.####.", "..##...##..", "...#####..." };
  static const char* POISON[] = { ".....#.....", ".....#.....", "....###....", "....###....", "...#####...", "..#######..", "..#######..", ".#########.", ".#########.", "..#######..", "...#####..." };
  static const char* BURST[] = { "#....#....#", ".#...#...#.", "..#.###.#..", "...#####...", "..#######..", "###########", "..#######..", "...#####...", "..#.###.#..", ".#...#...#.", "#....#....#" };
  static const char* SELL[] = { "..##...##..", "...#####...", "....###....", "...#####...", "..#######..", ".###.#.###.", ".##.....##.", ".###.#.###.", ".#########.", "..#######..", "...#####..." };   // a money pouch
  static const char* FIRST[] = { "..#........", "..#######..", "..########.", "..#######..", "..######...", "..#........", "..#........", "..#........", "..#........", ".###.......", "#####......" };
  static const char* STRONG[] = { "...........", ".###...###.", "#####.#####", "###########", "###########", ".#########.", "..#######..", "...#####...", "....###....", ".....#.....", "..........." };
  static const char* NEAR[] = { ".....#.....", "...#####...", "..#..#..#..", ".#...#...#.", ".#...#...#.", "###########", ".#...#...#.", ".#...#...#.", "..#..#..#..", "...#####...", ".....#....." };
  static const char* KEEP[] = { ".#.#.#.#.#.", ".#########.", "..#######..", "..##.#.##..", "..#######..", "..###.###..", "..#######..", "..##...##..", "..##...##..", ".#########.", "..........." };
  static const char* DAMAGE[] = { "......#", ".....##", "....##.", "#..##..", ".###...", ".##....", "#.#...." };
  static const char* RANGE[] = { "..###..", ".#...#.", "#..#..#", "#.###.#", "#..#..#", ".#...#.", "..###.." };
  static const char* SPEED[] = { "#######", ".#...#.", "..#.#..", "...#...", "..#.#..", ".#####.", "#######" };
  static const char* KILLS[] = { ".#####.", "#######", "##.#.##", "#######", ".#####.", ".#.#.#.", "......." };
  static const char* ARCHER[] = { "..#..", ".###.", "..#..", ".#.#.", "#...#" };
  static const char* COIN[] = { ".###.", "#####", "##.##", "#####", ".###." };
  static const char* LOCK[] = { ".###.", "#...#", "#...#", "#####", "##.##", "##.##", "#####" };
  switch (i) {
    case I_UPGRADE: n = 11; return UP; case I_FIRE: n = 11; return FIRE; case I_POISON: n = 11; return POISON; case I_BURST: n = 11; return BURST;
    case I_SELL: n = 11; return SELL; case I_FIRST: n = 11; return FIRST; case I_STRONG: n = 11; return STRONG; case I_NEAR: n = 11; return NEAR; case I_KEEP: n = 11; return KEEP;
    case I_DAMAGE: n = 7; return DAMAGE; case I_RANGE: n = 7; return RANGE; case I_SPEED: n = 7; return SPEED; case I_KILLS: n = 7; return KILLS;
    case I_ARCHER: n = 5; return ARCHER; case I_LOCK: n = 7; return LOCK; default: n = 5; return COIN;
  }
}
// ---- full-colour 16x16 token icons: 'o' outline, 'a'..'e' the icon's own palette
struct Art { const char* rows[16]; Color pal[5]; };
const Art* artOf(Icon i) {
  static const Color O = { 52, 26, 12, 255 };
  (void)O;
  static const Art UPGRADE = { {
    ".......oo.......", "......obbo......", ".....obccbo.....", "....obcddcbo....", "...obcddddcbo...", "..obbbccccbbbo..",
    "..ooooobbooooo..", ".......oo.......", "......obbo......", ".....obccbo.....", "....obcddcbo....", "...obcddddcbo...",
    "..obbbccccbbbo..", "..oooobbbboooo..", "......obbo......", "......oooo......" },
    { {}, { 190, 128, 36, 255 }, { 240, 186, 66, 255 }, { 255, 236, 150, 255 }, {} } };
  static const Art FIRE = { {
    ".......o........", "......oco.......", "......obco......", ".....obbco..o...", "....obbacoo.oco.", "...obbaacco.obo.",
    "...obaaabco.obo.", "..obaabdbccoboo.", "..obaabddbccbo..", ".obaabdddbbcbo..", ".obaabddddbbbo..", ".obaaabddbbaao..",
    "..obaaabbbaao...", "...obaaaaaao....", "....oobbbaoo....", "......oooo......" },
    { { 236, 104, 40, 255 }, { 176, 46, 28, 255 }, { 255, 196, 80, 255 }, { 255, 240, 170, 255 }, {} } };
  static const Art POISON = { {
    ".......oo.......", "......obbo......", "......obbo......", ".....obccbo.....", ".....obccbo.....", "....obcddbbo....",
    "....obcdbbbo....", "...obcdbbbbbo...", "...obcbbbbbbo...", "..obcbbbbbbabo..", "..obbbbbbbbabo..", "..obbbbbbbaabo..",
    "...obbbbbaabo...", "....obbaaabo....", ".....oooooo.....", "................" },
    { { 60, 120, 40, 255 }, { 120, 196, 70, 255 }, { 180, 232, 120, 255 }, { 236, 255, 210, 255 }, {} } };
  static const Art BOMB = { {
    "...........dd...", "..........dcd...", ".........oc.....", "........oo......", "......oooooo....", "....ooaaaaaoo...",
    "...oaabbbaaaao..", "..oaabccbaaaaao.", "..oabccbaaaaaao.", ".oaabcbaaaaaaaao", ".oaaabaaaaaaaaao", ".oaaaaaaaaaaaaao",
    "..oaaaaaaaaaaao.", "..oaaaaaaaaaaao.", "...ooaaaaaaaoo..", ".....oooooooo..." },
    { { 70, 64, 82, 255 }, { 112, 106, 124, 255 }, { 206, 200, 214, 255 }, { 255, 210, 90, 255 }, {} } };
  static const Art POUCH = { {
    ".....oo..oo.....", "......oaao......", ".......oo.......", ".....oaaaao.....", "....oabbbbao....", "...oabbccbbao...",
    "..oabbcddcbbao..", "..oabbcdbbbbao..", ".oabbbccdcbbbao.", ".oabbbbbdcbbbao.", ".oabbbcddcbbbao.", ".oabbbbccbbbbao.",
    "..oabbbbbbbbao..", "...oaabbbbaao...", "....oooooooo....", "................" },
    { { 118, 72, 40, 255 }, { 176, 120, 66, 255 }, { 190, 140, 40, 255 }, { 255, 214, 90, 255 }, {} } };
  static const Art FLAG = { {
    "...oo...........", "...oco..........", "...oboooooo.....", "...obaaaaaaoo...", "...obaaccaaaaoo.", "...obaacccaaaao.",
    "...obaaccaaaoo..", "...obaaaaaaoo...", "...oboooooo.....", "...obo..........", "...obo..........", "...obo..........",
    "...obo..........", "..oobboo........", "..obbbbbo.......", "..ooooooo......." },
    { { 200, 62, 48, 255 }, { 150, 102, 60, 255 }, { 250, 206, 100, 255 }, {}, {} } };
  static const Art HEART = { {
    "................", "..oooo...oooo...", ".obbbbo.obbbbo..", "obddbbbobbbbbbo.", "obdbbbbbbbbbbbo.", "obbbbbbbbbbbbbo.",
    "obbbbbbbbbbbbao.", ".obbbbbbbbbbao..", "..obbbbbbbbao...", "...obbbbbbao....", "....obbbbao.....", ".....obbao......",
    "......obo.......", ".......o........", "................", "................" },
    { { 140, 30, 34, 255 }, { 214, 60, 60, 255 }, {}, { 255, 180, 170, 255 }, {} } };
  static const Art CROSS = { {
    ".......oo.......", "....oooccooo....", "...obb.cc.bbo...", "..ob...cc...bo..", ".ob....cc....bo.", ".ob..........bo.",
    ".ob....oo....bo.", "occcc.oddo.cccco", "occcc.oddo.cccco", ".ob....oo....bo.", ".ob..........bo.", ".ob....cc....bo.",
    "..ob...cc...bo..", "...obb.cc.bbo...", "....oooccooo....", ".......oo......." },
    { {}, { 150, 150, 164, 255 }, { 224, 224, 232, 255 }, { 220, 60, 50, 255 }, {} } };
  static const Art KEEP = { {
    "ooo.ooo.ooo.ooo.", "oco.oco.oco.oco.", "occccccccccccco.", "obbbbbbbbbbbbbo.", ".obbbbbbbbbbbo..", ".obcbbbbbbbcbo..",
    ".obbbbbbbbbbbo..", ".obbbbeeebbbbo..", ".obbbbeeebbbbo..", ".obbbbbbbbbbbo..", ".obcbbbbbbbcbo..", ".obbbbdddbbbbo..",
    ".obbbbdddbbbbo..", "occcccdddccccco.", "ooooooooooooooo.", "................" },
    { {}, { 150, 144, 136, 255 }, { 206, 198, 186, 255 }, { 70, 46, 34, 255 }, { 255, 200, 100, 255 } } };
  switch (i) {
    case I_UPGRADE: return &UPGRADE; case I_FIRE: return &FIRE; case I_POISON: return &POISON; case I_BURST: return &BOMB;
    case I_SELL: return &POUCH; case I_FIRST: return &FLAG; case I_STRONG: return &HEART; case I_NEAR: return &CROSS; case I_KEEP: return &KEEP;
    default: return nullptr;
  }
}
void drawArt(const Art& a, float x, float y, float px, bool enabled) {
  const Color O = { 52, 26, 12, 255 };
  int minC = 16, maxC = 0;   // centre on the drawn columns
  for (int j = 0; j < 16; j++) for (int k = 0; a.rows[j][k]; k++) if (a.rows[j][k] != '.') { minC = std::min(minC, k); maxC = std::max(maxC, k); }
  const float ox = std::round(((16 - (maxC - minC + 1)) / 2.0f - minC) * px);
  for (int j = 0; j < 16; j++)
    for (int k = 0; a.rows[j][k]; k++) {
      char ch = a.rows[j][k];
      if (ch == '.') continue;
      Color c = ch == 'o' ? O : a.pal[std::clamp(ch - 'a', 0, 4)];
      if (!enabled) { unsigned char l = (unsigned char)((c.r + c.g + c.b) / 3 * 0.8f); c = { l, l, (unsigned char)(l * 0.95f), 255 }; }
      DrawRectangle((int)(x + ox + k * px), (int)(y + j * px), (int)px, (int)px, c);
    }
}
std::unordered_map<unsigned, float> hot;
unsigned pressKey = 0;   // the token the left press began on
float lastT = 0;
Color lerpc(Color a, Color b, float t) { return { (unsigned char)(a.r + (b.r - a.r) * t), (unsigned char)(a.g + (b.g - a.g) * t), (unsigned char)(a.b + (b.b - a.b) * t), (unsigned char)(a.a + (b.a - a.a) * t) }; }
} // namespace

int iconSize(Icon i) { int n; rows(i, n); return n; }

int drawIcon(Icon i, float x, float y, float px, Color c, bool rim) {
  int n; const char* const* r = rows(i, n);
  x = std::round(x); y = std::round(y);
  auto plot = [&](float ox, float oy, Color col) {
    for (int j = 0; j < n; j++) for (int k = 0; r[j][k]; k++) if (r[j][k] == '#') DrawRectangle((int)(x + k * px + ox), (int)(y + j * px + oy), (int)px, (int)px, col);
  };
  if (rim) {   // carved in: a dark rim round the inlay, a lit lip below
    Color dk = { 56, 26, 10, c.a };
    plot(0, px, { 222, 176, 124, (unsigned char)(c.a * 0.7f) });
    plot(-px, 0, dk); plot(px, 0, dk); plot(0, -px, dk);
  }
  plot(0, 0, c);
  return n;
}

bool token(Vector2 c, float r, Icon icon, Color iconCol, bool primary, bool enabled, bool* hovered, const char* label, bool armed, float appear) {
  const float now = (float)GetTime(), dt = std::min(0.1f, now - lastT);
  if (dt > 0) lastT = now;
  // who it is: by its icon (the ring never shows one twice), not where it stands or what it says,
  // so it keeps its state while it pops in and while its label changes
  const unsigned key = 1u + (unsigned)icon;
  const Vector2 m = GetMousePosition();
  const bool inside = (m.x - c.x) * (m.x - c.x) + (m.y - c.y) * (m.y - c.y) <= r * r && appear > 0.9f;
  const bool over = enabled && inside;
  if (hovered) *hovered = inside;
  float& a = hot[key];
  a = std::clamp(a + (over ? 1 : -1) * dt * 8, 0.0f, 1.0f);
  if (over) markConsumed();
  // a click is a press AND a release on the same token: a release left over from another click
  // (the one that built the tower under it) never fires it
  if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { if (over) pressKey = key; else if (pressKey == key) pressKey = 0; }
  const bool down = over && IsMouseButtonDown(MOUSE_BUTTON_LEFT) && pressKey == key;
  const bool fired = over && IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && pressKey == key;
  if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && pressKey == key) pressKey = 0;
  // the disc: smooth (not on the pixel grid), popping in with `appear`, swelling on hover
  const float pop = appear < 1 ? 1 + 0.25f * std::sin(appear * PI) * (1 - appear) : 1;   // a small overshoot
  const float R = (r + 2.5f * a) * std::min(1.0f, appear) * pop;
  if (R < 1) return false;
  const float cx = c.x, cy = c.y + (down ? 1.5f : 0);
  const unsigned char fade = (unsigned char)(255 * std::clamp(appear * 1.6f, 0.0f, 1.0f));
  auto F = [&](Color col) { col.a = (unsigned char)(col.a * fade / 255); return col; };
  const int seg = std::max(36, (int)(R * 2.2f));
  DrawCircleSector({ cx + 1.5f, cy + 3.5f }, R + 1, 0, 360, seg, F({ 0, 0, 0, 70 }));               // soft drop shadow
  DrawCircleSector({ cx + 1, cy + 2.5f }, R + 2.5f, 0, 360, seg, F({ 0, 0, 0, 30 }));
  const Color rimHi = primary ? Color{ 240, 206, 128, 255 } : Color{ 196, 194, 204, 255 };
  const Color rim = primary ? Color{ 176, 132, 60, 255 } : Color{ 120, 118, 130, 255 };
  const Color rimLo = primary ? Color{ 104, 70, 28, 255 } : Color{ 60, 58, 68, 255 };
  Color face = { 232, 216, 186, 255 }, faceLo = { 196, 174, 140, 255 };
  if (!enabled) { face = { 176, 170, 164, 255 }; faceLo = { 140, 134, 128, 255 }; }
  if (a > 0) { face = lerpc(face, { 255, 236, 200, 255 }, 0.35f * a); faceLo = lerpc(faceLo, { 236, 206, 160, 255 }, 0.35f * a); }
  DrawCircleSector({ cx, cy }, R, 0, 360, seg, F({ 34, 30, 38, 255 }));                              // outer edge
  DrawCircleSector({ cx, cy }, R - 1, 0, 360, seg, F(rimLo));                                        // the metal rim, lit from the upper left
  const float fr = R - std::max(3.0f, R * 0.17f);
  DrawRing({ cx, cy }, fr, R - 1, 150, 300, seg, F(rimHi));
  DrawRing({ cx, cy }, fr, R - 1, 110, 150, seg / 2, F(rim));
  DrawRing({ cx, cy }, fr, R - 1, 300, 340, seg / 2, F(rim));
  DrawCircleSector({ cx, cy }, fr + 0.8f, 0, 360, seg, F({ 70, 54, 40, 255 }));                       // the face's inner shadow line
  const int N = 10;   // the face: nested discs drifting toward the light, darker at the rim, bright upper left
  for (int k = 0; k <= N; k++) {
    const float t = k / (float)N, rad = fr * (1 - 0.8f * t), off = (fr - rad) * 0.42f;
    DrawCircleSector({ cx - off * 0.62f, cy - off * 0.78f }, rad, 0, 360, seg, F(lerpc(faceLo, face, std::sqrt(t))));
  }
  if (armed) {   // waiting for the second click: a pulsing gold ring and a check badge
    const float pulse = 0.5f + 0.5f * std::sin(now * 9);
    DrawRing({ cx, cy }, R + 2, R + 4.5f + pulse * 1.5f, 0, 360, seg, F({ 255, 214, 110, (unsigned char)(170 + 85 * pulse) }));
  }
  // the icon: its pixel art in the middle (crisp: on whole screen pixels)
  (void)iconCol;
  if (const Art* art = artOf(icon)) {
    const float px = appear < 0.95f ? 1 : 2;
    const float x = std::round(cx - 8 * px), y = std::round(cy - 8 * px);
    drawArt(*art, x, y, px, enabled);
  }
  if (armed) {
    const float bx = cx + R * 0.68f, by = cy - R * 0.68f;
    DrawCircleSector({ bx, by + 1 }, 9, 0, 360, 24, F({ 0, 0, 0, 90 }));
    DrawCircleSector({ bx, by }, 9, 0, 360, 24, F({ 76, 150, 60, 255 }));
    DrawRing({ bx, by }, 8, 9, 0, 360, 24, F({ 30, 60, 24, 255 }));
    DrawLineEx({ bx - 4, by }, { bx - 1, by + 3 }, 2.5f, F({ 246, 240, 220, 255 }));
    DrawLineEx({ bx - 1, by + 3 }, { bx + 4.5f, by - 3.5f }, 2.5f, F({ 246, 240, 220, 255 }));
  }
  if ((inside || armed) && label && *label) {   // what it is, on a small dark tag over the token
    const Font& f = cleanFont(16);
    Vector2 m2 = MeasureTextEx(f, label, 16, 0.5f);
    float w = std::round(m2.x + 18), h = 24, lx = std::round(cx - w / 2), ly = std::round(cy - R - h - 8);
    DrawRectangleRounded({ lx + 1, ly + 3, w, h }, 0.5f, 8, { 0, 0, 0, 70 });
    DrawRectangleRounded({ lx, ly, w, h }, 0.5f, 8, armed ? Color{ 58, 40, 20, 240 } : Color{ 36, 26, 20, 235 });
    if (armed) DrawRectangleRoundedLinesEx({ lx, ly, w, h }, 0.5f, 8, 1.5f, { 255, 214, 110, 220 });
    cleanText(label, cx, ly + 4, 16, enabled ? Color{ 246, 232, 206, 255 } : Color{ 170, 150, 140, 255 }, 1);
  }
  return fired;
}

void tag(Vector2 c, const char* s, Color col) {   // a rounded plank under a token: its cost (large: prices must read at a glance)
  const Font& f = cleanFont(20);
  Vector2 m = MeasureTextEx(f, s, 20, 0.5f);
  const float w = std::round(m.x + 24), h = 28;
  Rectangle r = { std::round(c.x - w / 2), std::round(c.y), w, h };
  DrawRectangleRounded({ r.x + 1, r.y + 2, w, h }, 0.5f, 8, { 0, 0, 0, 80 });
  DrawRectangleRounded(r, 0.5f, 8, { 70, 42, 24, 245 });
  DrawRectangleRoundedLinesEx(r, 0.5f, 8, 1.5f, { 40, 20, 10, 255 });
  cleanText(s, c.x, r.y + 4, 20, col, 1);
}

} // namespace ew::ui
