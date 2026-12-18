#include "game/towers/roster.h"
#include <algorithm>

namespace ew {

namespace {
const TowerInfo INFO[TOWER_TYPES] = {
  { "keep", "Stone Keep", "Shoot", "Archers, one target at a time",
    "Archers pick their own targets and loose arcing arrows.|Reliable against anything, ground or air.", 1, 70, true, { 240, 194, 122, 255 } },
  { "mortar", "Cinder Mortar", "Lob", "Shells that burst where they land",
    "Lobs a shell that bursts on impact, scorching all|around it. Cannot hit close in, or the sky.", 4, 120, true, { 255, 130, 60, 255 } },
  { "storm", "Crystal Spire", "Chain", "Lightning that leaps foe to foe",
    "Zaps a bolt that leaps from foe to foe, ground or sky.|It charges while idle: the first strike hits hardest.", 6, 120, true, { 150, 200, 255, 255 } },
  { "bigtop", "Big Top", "Slow", "Pip slows foes, then sends them back",
    "Pip throws water balloons that slow what they splash.|Slime from level II; at III his wand sends foes back.", 9, 90, true, { 226, 150, 140, 255 } },
  { "firefly", "Firefly Jar", "Reveal", "Fireflies mark foes: all towers hit harder",
    "Fireflies fly out and settle on foes: a lit foe takes|20% more from everything, and cannot sidestep.", 18, 100, true, { 200, 240, 140, 255 } },
};

// 12 x 12 emblems: a = outline, b = body, c = light, d = accent (glow).
const char* GLYPH[TOWER_TYPES][12] = {
  { "............", ".a.a.aa.a.a.", ".abbbbbbbba.", ".abbbbbbbba.", "..abbbbbba..", "..abbddbba..",
    "..abbddbba..", "..abbbbbba..", "..abbaabba..", "..abbaabba..", ".abbbaabbba.", ".aaaaaaaaaa." },
  { "........d...", ".......dcd..", "......aada..", ".....abba...", "....abca....", "...abca.....",
    "..aabcaa....", ".abbbbbba...", ".abcbbbba...", ".abbbbbba...", ".aaaaaaaa...", "............" },
  { ".....dd.....", "....dddd....", ".....dd.....", "....aaaa....", "....abca....", "....abca....",
    "....abca....", "....abca....", "...abbcba...", "...abbcba...", "..aaaaaaaa..", ".aaaaaaaaaa." },
  { ".....d......", ".....a......", "....aba.....", "...abcba....", "..abcbcba...", ".abcbcbcba..", "aaaaaaaaaaa.",
    ".abcb.bcba..", ".abcb.bcba..", ".abc...cba..", ".abc...cba..", "aaaaaaaaaaa." },
  { "..d.....d...", "....aaaa....", "...accca....", "....abba....", "...abbbba...", "..abdbbdba..",
    "..abbbdbba..", "..abdbbbba..", "..abbbdbba..", "...abbbba...", "..aaaaaaaa..", ".aaaaaaaaaa." },
};
// palette per tower: outline, body, light, accent
const Color PAL[TOWER_TYPES][4] = {
  { { 40, 30, 30, 255 }, { 150, 140, 128, 255 }, { 200, 190, 170, 255 }, { 255, 190, 90, 255 } },
  { { 34, 26, 26, 255 }, { 84, 74, 70, 255 }, { 140, 126, 116, 255 }, { 255, 140, 60, 255 } },
  { { 34, 46, 78, 255 }, { 104, 156, 214, 255 }, { 206, 236, 255, 255 }, { 255, 212, 96, 255 } },
  { { 70, 34, 38, 255 }, { 182, 106, 102, 255 }, { 240, 226, 204, 255 }, { 230, 196, 108, 255 } },
  { { 40, 52, 44, 255 }, { 86, 128, 110, 255 }, { 236, 228, 204, 255 }, { 226, 255, 150, 255 } },
};
} // namespace

const TowerInfo& towerInfo(int t) { return INFO[std::clamp(t, 0, TOWER_TYPES - 1)]; }

void drawTowerEmblem(int t, float x, float y, float px, bool enabled) {
  t = std::clamp(t, 0, TOWER_TYPES - 1);
  for (int pass = 0; pass < 2; pass++)
    for (int gy = 0; gy < 12; gy++)
      for (int gx = 0; gx < 12; gx++) {
        char ch = GLYPH[t][gy][gx];
        if (ch == '.') continue;
        Color c = PAL[t][ch - 'a'];
        if (pass == 0) { DrawRectangle((int)(x + (gx + 1) * px), (int)(y + (gy + 1) * px), (int)px, (int)px, { 0, 0, 0, 90 }); continue; }   // drop shadow
        if (!enabled) { int L = (c.r + c.g + c.b) / 3; c = { (unsigned char)(L * 0.6f + 20), (unsigned char)(L * 0.6f + 18), (unsigned char)(L * 0.6f + 24), 255 }; }
        DrawRectangle((int)(x + gx * px), (int)(y + gy * px), (int)px, (int)px, c);
      }
}

} // namespace ew
