#pragma once
// The UI kit: everything is made of wood. Panels are plank boards in a dark frame with iron corner
// brackets and nails; buttons, switches and pickers are single planks; text on wood is carved in
// (pale text cuts deep, coloured text is an ember-bright inlay). Type is the game's own bold pixel
// font (game/ui/font.h) at whole multiples. Also the title logo. Immediate mode: call during render; buttons report a click on release.
#include "raylib.h"
#include <cstdint>
#include <vector>

namespace ew::ui {

constexpr int U = 2;   // one UI "pixel" in screen px: every edge and inset is a multiple
// The palette follows the world being looked at (setDark): warm oak and gold in the light world,
// charred ebony and moonlit lilac in the dark one, blended in between.
inline Color INK = { 20, 16, 26, 236 }, INK_HOT = { 40, 30, 46, 244 }, EMBER = { 78, 38, 26, 244 }, EMBER_HOT = { 112, 56, 32, 250 };
inline Color GILT = { 240, 194, 122, 255 }, GOLD_DIM = { 138, 108, 72, 255 }, CREAM = { 246, 236, 214, 255 }, DIM = { 158, 148, 136, 255 };

/** 0 = the light world's UI, 1 = the dark world's; anything between blends them. */
void setDark(float k);
float dark();
/** A colour for the world being looked at: `light` in the light world, `dark` in the dark one, blended between. */
Color tone(Color light, Color dark);
void beginFrame();                      // once per frame, before any widget
/** While on, text is plain type even over wood (for text on inset cards drawn on a panel). */
void plainText(bool on);
/** UI type: -1 the pixel font; 0..UI_FACES-1 one of the ten smooth faces (docs/fonts/index.html). */
constexpr int UI_FACES = 10;
void setFace(int face);
int face();
const char* faceName(int face);
Vector2 measure(const char* s, int size);
/** Text with the pixel font: size is 10, 20, 30... (crisp). align: 0 left, 1 centre, 2 right. */
void text(const char* s, float x, float y, int size, Color c, int align = 0, bool shadow = true);
void panel(Rectangle r, bool ember = false);
/** A plain wooden board: smooth grain, a soft darker edge, no frame or metal. */
void board(Rectangle r);
/** Legacy DrawText-style call (size snapped to 10 / 20 / 30). */
void drawText(const char* s, int x, int y, int size, Color c);
enum Kind { Normal, Primary, Quiet };
bool button(Rectangle r, const char* label, Kind k = Normal, bool enabled = true, int size = 20);
/** A label on the left, an on/off switch on the right. Returns true when flipped. */
bool toggle(Rectangle r, const char* label, bool& v);
/** A row of choices; returns the new selection. */
int segmented(Rectangle r, const char* const* opts, int n, int sel, const char* label = nullptr, float labelW = 0, int size = 20);
void divider(float x, float y, float w);
/** Darkens the screen behind a modal. */
void dim(float a = 0.55f);
/** A cut gem (the campaign's second currency), centred at (cx, cy), radius r. */
void gemIcon(float cx, float cy, float r, unsigned char alpha = 255);
/** The game's title, drawn from pixel type at `scale` screen px per texel, with rising embers. */
float logo(float cx, float y, int scale, float t);   // returns its height (screen px)
bool mouseConsumed();
void markConsumed();
void markConsumed();                    // a custom widget took the mouse
/** The current title logo as an image (and, if asked, which letter each pixel belongs to). */
Image buildLogo(std::vector<int16_t>* owner = nullptr);                   // a widget took the mouse this frame

} // namespace ew::ui
