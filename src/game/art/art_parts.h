#pragma once
// Art handles for the light-bearing props (Heartflame, spawn, lanterns): their 3D sheets and light anchors.
#include "engine/core/rng.h"
#include "engine/render/atlas.h"
#include "game/art/palette.h"

namespace ew {

// dirs > 0: a 3D pixel sheet (16 directions x frames; sprite = first + dir * frames + frame), with
// the light anchor per direction (world px from the foot: x across, y = height).
struct HeartArt { int base = 0, flame = 0, ring = 0; float flameY = 46; float flameScale = 1; int frames = 0; int dirs = 0; Vector2 light[16]{}; };
struct RiftArt { int stain = 0, glow = 0; float glowY = 0; int frames = 0; bool flat = true; int dirs = 0; Vector2 light[16]{};
                 int mandala = -1, mandalaFrames = 0; bool warm = false; };   // warm: the light world's (a golden mandala, no structure)
struct LanternArt { int post = 0, glow = 0; Vector2 glowAt{ 14, -47 }; float lightZ = 47; int frames = 0; int dirs = 0; Vector2 light[16]{}; };

} // namespace ew
