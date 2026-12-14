#pragma once
// The game's typeface: a bold pixel font drawn in code. Two-texel stems (it reads at 1x and carves
// well into wood), caps 8 texels tall, lowercase with a 6-texel x-height and 2-texel descenders.
// A raylib Font with baseSize 12 (caps 10 texels): drawn at size 12 * n it stays pixel-exact at
// scale n. UI code asks for sizes 10 / 20 / 30, meaning scale 1 / 2 / 3.
#include "raylib.h"

namespace ew::ui {

const Font& gameFont();
/** A clean, smooth UI face (Segoe UI Semibold from the system; the pixel font if it is missing),
 *  for small readable labels. Loaded once at a few sizes. */
const Font& cleanFont(int px);
void cleanText(const char* s, float x, float y, int px, Color c, int align = 0);
Vector2 cleanMeasure(const char* s, int px);

} // namespace ew::ui
