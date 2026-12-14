#pragma once
// Pixel icons for the UI (drawn in code, one string row per line, '#' = filled), and the round
// wooden token: a sanded disc with a walnut rim (brass for main actions), an icon inlaid in its
// middle, that swells and warms on hover. Tokens sit in a ring round a selected tower.
#include "raylib.h"

namespace ew::ui {

enum Icon {
  I_UPGRADE, I_FIRE, I_POISON, I_BURST, I_SELL, I_FIRST, I_STRONG, I_NEAR, I_KEEP,   // 11x11
  I_DAMAGE, I_RANGE, I_SPEED, I_KILLS,                                               // 7x7
  I_ARCHER, I_COIN, I_LOCK,                                                          // 5x5 / 6x7
  ICONS
};

/** Draws an icon with its top-left at (x, y), each icon pixel `px` screen px; inlaid style (dark
 *  rim round a coloured fill) when `rim`. Returns its size in icon pixels. */
int drawIcon(Icon i, float x, float y, float px, Color c, bool rim = true);
int iconSize(Icon i);
/** A round token centred at c: a smooth disc in a metal rim (brass for main actions). Returns true
 *  when clicked: pressed AND released on it (a release left from another click never fires it).
 *  `armed`: waiting for a second click to confirm (a pulsing ring, a check badge, its label shown).
 *  `appear` 0..1: popping in (clicks wait until it is in place). */
bool token(Vector2 c, float r, Icon icon, Color iconCol, bool primary, bool enabled, bool* hovered = nullptr, const char* label = nullptr, bool armed = false, float appear = 1);
/** A small plank tag under a token (cost, label). */
void tag(Vector2 c, const char* s, Color col);

} // namespace ew::ui
