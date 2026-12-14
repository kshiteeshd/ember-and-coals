#pragma once
// The pixel UI kit (design rules: docs/UI.md). Every control is pixel art: painted once at one
// texel per art pixel and drawn at P() screen px per texel (3 at 900 to 1199 px tall), on one
// screen-wide grid, so the whole interface shares a single, even pixel size.
//   - wood: oak plates (buttons), ember-stained oak (the main action), dark walnut (frames, boards);
//   - iron: rims, corner brackets, rivets, lit from the upper left;
//   - icons: 16 x 16 glyphs carved into the wood (a dark recess with a lit lower lip); on hover the
//     carving fills with embers;
//   - colour pictures (gem, coin, flame) are small pixel sprites at the same scale.
// Immediate mode, like game/ui/theme.h: call during render. Buttons report a click on release.
#include "raylib.h"

namespace ew::pui {

/** Screen px per texel: one pixel size for the whole UI. */
int P();
/** Snaps a screen coordinate to the UI's pixel grid. */
float snap(float v);

enum Glyph { G_GEAR, G_PLAY, G_HOME, G_TOWER, G_HELM, G_BEAST, G_FFWD, G_PAUSE, G_LEFT, G_RIGHT, G_LOCK, G_ASK, G_BACK, G_MAP, GLYPHS };
enum Wood { OAK, EMBER, WALNUT };

/** A glyph carved into wood, centred at (cx, cy); `glow` 0..1 fills the carving with embers. */
void carve(Glyph g, float cx, float cy, float glow = 0, int p = 0, int scale = 1);   // scale 2: the glyph doubled with EPX (smooth diagonals), at the same pixel size
/** A glyph in one flat colour, centred at (cx, cy). */
void glyph(Glyph g, float cx, float cy, Color c, int p = 0);

/** Text centred vertically on `cy` (measured from the font), aligned 0 left, 1 centre, 2 right on x. */
void label(const char* s, float x, float cy, int size, Color c, int align = 0, bool shadow = true);

/** The dotted gilt rules either side of a centred line of text `tw` wide (the title's subtitle). */
void rule(float cx, float y, float tw, float alpha = 1);

/** Hover easing for a control at `r` (0..1). */
float hotAnim(Rectangle r, bool hot);

/** A wooden plate: one plank, dark outline, lit top edge, shaded underside, a nail at each end. */
void plate(Rectangle r, Wood w = OAK, float hot = 0, bool enabled = true);
/** A plate button with a label, or a carved glyph (label null). Returns true when clicked. */
bool plateButton(Rectangle r, const char* label, Wood w = OAK, bool enabled = true, int size = 20, Glyph g = GLYPHS);
/** The heater shield of the pause menu: an iron rim, three boards, a glyph carved in it. */
bool shield(Vector2 c, Glyph g);
/** A round shield (pause menu): an iron rim with rivets, oak boards, a painted roundel in the middle
 *  with a raised brass emblem (gear, play, home). Under the hand it grows, lifts and glows. Returns true when clicked. */
bool roundShield(Vector2 c, Glyph g);
/** A flat oval pedestal (map corners) whose top's centre is `base`; something stands on it, drawn by
 *  the caller in `pic` (a box whose bottom edge is the pedestal's top). Under the hand the pedestal's
 *  edge lights gold, a glow rises and the box lifts a little. Returns true when clicked. */
bool pedestal(Vector2 base, int id, Rectangle* pic, bool enabled = true);
/** A round wooden medallion in an iron ring, `rTex` texels in radius, a glyph carved in it
 *  (GLYPHS: none, the caller draws in it). */
bool medallion(Vector2 c, int rTex, Glyph g, bool* hovered = nullptr, bool enabled = true, int glyphScale = 1);
/** A bare icon button (no board): the glyph flat in cream with a dark outline, gold under the hand;
 *  `on` lights it in embers. Returns true when clicked. */
bool iconButton(Vector2 c, Glyph g, bool on, float t);
/** A dark glass disc of radius `rTex` texels, rimmed with light (minimal HUD frames). */
void disc(Vector2 c, int rTex, unsigned char alpha = 150);
/** A big board for full screens: a bevelled walnut frame, iron corner brackets, a dark stained face. */
void frame(Rectangle r);
/** A recess cut into the board (boxes and tiles); `fill` shows through. */
void inset(Rectangle r, Color fill = { 18, 12, 12, 210 });
/** A page of the bestiary: aged parchment. */
void parchment(Rectangle r, bool left);
/** n square pips from (x, y): `base` lit in `c`, then `extra` in bright gold, the rest dark. */
float pips(float x, float y, int n, int base, int extra, Color c);
/** A stat on a 1-100 scale in `cells` slim cells (the empty cells show the whole scale): filled texel
 *  by texel to `base` in `c`, then on to `now` in gilt (what upgrades add). Returns its width. */
float meter(float x, float cy, float base, float now, Color c, int cells = 10);
/** A step on an upgrade ladder: state 0 out of reach, 1 the next to buy, 2 bought. */
void node(Vector2 c, int state, Color tint, float hot, float t, int p = 0);
/** Colour pictures, centred. */
void gem(float cx, float cy, unsigned char a = 255, int p = 0);
void coin(float cx, float cy, int p = 0);
void flame(float cx, float cy, float t, int p = 0);
/** The Heartflame in the HUD: a living pixel flame, drawn fresh each frame (it sways, licks and
 *  sheds sparks). hp 0..1 shrinks and reddens it; flash 0..1 flares it when it is struck. */
void heartflame(float cx, float cy, float t, float hp, float flash, int p = 0);

} // namespace ew::pui
