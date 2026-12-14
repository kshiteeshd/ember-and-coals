#pragma once
// The title logo, "EMBER & COALS". Five base bodies: each is a different letterform, construction
// and layout built from the same letter skeletons (centre-line strokes) drawn with a different pen:
//   Block   square pen, heavy slab letters, the sketch's layout (EMBER above, COALS below, small &)
//   Bubble  round fat pen, letters overlap, centred stack, & in a coin
//   Serif   broad-nib calligraphy (thick-thin) with serifs, EMBER arched over COALS
//   Rune    narrow angular strokes, curves cut into facets, italic, staggered lines
//   Hand    wobbly hand-lettering with varying weight, like the sketch
// Every body is extruded backwards in 3D (depth steps up and to the right: lit top faces, shaded
// sides, bevelled front). The colouring is one theme for now (ember over coal); each campaign level
// will later dress the chosen body for that level (level 1 = moss and meadow grass).
#include "raylib.h"
#include <cstdint>
#include <vector>

namespace ew::logo {

enum Body { Block, Bubble, Serif, Rune, Hand, BODIES };
const char* bodyName(int body);
/** Builds the logo (texels, transparent background). level 0 = the plain base design. `owner`, if
 *  given, receives which letter each pixel belongs to (0.. in drawing order, -1 none). */
Image build(int body, int level = 0, std::vector<int16_t>* owner = nullptr);

} // namespace ew::logo
