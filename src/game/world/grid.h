#pragma once
// Grid geometry for the 3/4 view. A tile (x, y) at elevation z has its top face at
//   world x in [x*TW, x*TW + TW],  world y in [y*TH - z*ZH, y*TH - z*ZH + TH]
// and shows a painted cliff face below it for every level it stands above its south neighbour.
#include "raylib.h"

namespace ew {

constexpr float TW = 64.0f;   // tile width (world px)
constexpr float TH = 44.0f;   // tile depth on screen (foreshortened)
constexpr float ZH = 34.0f;   // screen height of one elevation level

// ---- The ellipse rule (every round thing on the ground) ----------------------------------------
// The camera squashes ground depth by GROUND_K, so a CIRCLE on the ground is drawn as an ellipse
// with ry = rx * GROUND_K. Plazas, mandalas, rings, contact shadows, ripples, territory, brushes:
// always exactly that. Shapes that are genuinely oval (ponds, clearings) may stretch only within
// OVAL_MIN..OVAL_MAX of a circle (ground aspect): wider-than-deep up to 1.4:1, never taller.
constexpr float GROUND_K = TH / TW;                      // 0.6875
constexpr float OVAL_MIN = 0.72f, OVAL_MAX = 1.0f;       // allowed ry / (rx * GROUND_K)
inline float groundRY(float rx) { return rx * GROUND_K; }
inline float ovalRY(float rx, float ry) { float a = ry / (rx * GROUND_K); a = a < OVAL_MIN ? OVAL_MIN : a > OVAL_MAX ? OVAL_MAX : a; return rx * GROUND_K * a; }

struct Int2 { int x = 0, y = 0; bool operator==(const Int2&) const = default; };

inline Vector2 tileTopLeft(int x, int y, int z) { return { x * TW, y * TH - z * ZH }; }
inline Vector2 tileCenter(int x, int y, int z) { return { x * TW + TW * 0.5f, y * TH - z * ZH + TH * 0.5f }; }
/** Painter's-order depth: rows back to front; within a row: top faces, cliffs, then objects. */
inline float rowDepth(float y, float layer) { return y * 10.0f + layer; }

} // namespace ew
