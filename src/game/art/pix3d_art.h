#pragma once
// 3D pixel-art designs for every world element (see pix3d.h): each returns a Sheet of 16
// directions × animation frames, with baked shadows, for one style of one world.
#include "game/art/pix3d.h"
#include "game/art/pix_art.h"
#include "game/art/styles.h"

namespace ew::pix3 {

Color mixC_(Color a, Color b);

/** Trees, conifers, bushes: 5 wind-lean frames per direction. */
Sheet flora(Element e, World w, int style, const Palette& p, uint64_t seed, Vector3 sun, int dirs = DIRS);
/** Rocks and terrain features: 1 frame per direction. */
Sheet stone(Element e, World w, int style, const Palette& p, uint64_t seed, Vector3 sun, int dirs = DIRS);
/** Light props: 8-frame loops per direction; light anchors per direction in the sheet. */
Sheet heart(World w, int style, const Palette& p, uint64_t seed, Vector3 sun, int dirs = DIRS);
Sheet lantern(World w, int style, const Palette& p, uint64_t seed, Vector3 sun, int dirs = DIRS);
Sheet rift(World w, int style, const Palette& p, uint64_t seed, Vector3 sun, bool& flat, int dirs = DIRS);
/** Plants of other lands and giant trees (banana, palms, oak, baobab, bamboo, cactus, redwood,
 *  willow; dark mirrors), 5 wind frames. */
Sheet plant(World w, int style, const Palette& p, uint64_t seed, Vector3 sun, int dirs = DIRS);
/** Relics: Greek (0-3), Egyptian (4-6), Hindu (7-9); dark-world cursed versions. Fire and glowing
 *  glyphs loop over 4 frames (relicLoops), the rest are still. */
Sheet relic(World w, int style, const Palette& p, uint64_t seed, Vector3 sun, int dirs = DIRS);
bool relicLoops(World w, int style);
/** Buildings of the countryside (Element::Structure): windmill, farmhouse, barn, haystack, well,
 *  scarecrow, wayside shrine, fence, hay cart, signpost; burnt and abandoned in the dark world.
 *  The windmill turns (4 frames). */
Sheet structure(World w, int style, const Palette& p, uint64_t seed, Vector3 sun, int dirs = DIRS);
bool structureLoops(World w, int style);
/** Decor (Element::Decor): small quiet things (beehives, birdbath, bench, stepping stones,
 *  birdhouse, flower barrow, prayer flags, log pile, picnic, sundial); weathered in the dark world. */
Sheet decor(World w, int style, const Palette& p, uint64_t seed, Vector3 sun, int dirs = DIRS);
/** Wild plants (Element::Wild): ivy snag, creeper boulder, prickly pear, barrel cacti, tree fern,
 *  foxgloves, bulrushes, thistles, pampas, bramble; blackened with glowing buds in the dark world. */
Sheet wild(World w, int style, const Palette& p, uint64_t seed, Vector3 sun, int dirs = DIRS);

} // namespace ew::pix3
