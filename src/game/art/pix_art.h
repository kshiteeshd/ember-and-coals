#pragma once
// 2D pixel-art pieces (see pix.h for the kit): the grass tufts. Everything else is a 3D model (pix3d).
#include "game/art/pix.h"
#include "game/art/styles.h"

namespace ew::pix {

constexpr int WIND_FRAMES = 5;     // flora: lean -1 .. +1, picked by the wind each frame
constexpr int FX_FRAMES = 8;       // flames, swirls: looped by time

/** Grass tuft (TUFT_W x TUFT_H texels): wind strip for one grass style of a world. */
constexpr int TUFT_W = 20, TUFT_H = 16, TUFT_VARIANTS = 4;   // in standard texels
constexpr float TUFT_Q = 1;   // tufts at the standard pixel size
Strip tuft(World w, int style, const Palette& p, uint64_t seed);
} // namespace ew::pix
