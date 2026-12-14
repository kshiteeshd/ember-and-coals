#pragma once
// Style catalogue: every world element has 10 distinct painted styles in the light world and 10
// in the dark world. The gallery renders them; the player's picks (several per element allowed)
// become the realm look, zoned across each map.
#include <vector>

namespace ew {

enum class Element : int { Tree, Conifer, Bush, Rock, Feature, Grass, Road, Pond, Heart, Rift, Lantern, Edge, Cloud, Plant, Relic, Structure, Decor, Wild, COUNT };
enum class World : int { Light, Dark };
constexpr int ELEMENTS = (int)Element::COUNT;
constexpr int VARIANTS = 10;
/** Grass has 10 realm styles plus 13 everyday types (10..22) shared by both worlds. */
constexpr int GRASS_STYLES = 32;   // (the ground field stores a style in 5 bits: 32 at most)
enum GrassType { G_CUT = 10, G_SHORT, G_MEDIUM, G_PATCHY, G_MUDDY, G_LONG, G_GRASSLAND,
                 G_TULIPS, G_SUNFLOWERS, G_LAVENDER, G_POPPIES, G_PRAIRIE, G_PRAIRIE_CUT,
                 G_WHEAT, G_MAIZE, G_SUGARCANE, G_RICE,     // farm crops: planted in rows (docs/VEGETATION.md, "Farms")
                 G_BLUEBELLS, G_HEATHER, G_ALPINE, G_MOSS, G_TUSSOCK };   // the realms' own: forest floor, downs, heights

inline const char* elementName(Element e) {
  static const char* N[] = { "Broadleaf tree", "Conifer", "Bush", "Rock", "Terrain feature", "Grass", "Road", "Pond",
                             "Heartflame", "Rift", "Lantern", "Island edge", "Cloud", "Plant", "Relic", "Building", "Decor", "Wild plant" };
  return N[(int)e];
}

inline const char* styleName(Element e, int i, World w = World::Light) {
  static const char* L[ELEMENTS][VARIANTS] = {
    { "Round puff", "Tall oval", "Tiered layers", "Umbrella", "Weeping", "Lollipop", "Cloud cluster", "Columnar", "Windswept", "Blossom" },
    { "Classic fir", "Tall spruce", "Round-bottom", "Cypress spire", "Stacked discs", "Sparse pine", "Blue spruce", "Drooping tiers", "Flat cedar", "Bonsai pine" },
    { "Round shrub", "Flowering", "Berry bush", "Fern", "Clipped hedge", "Spiky agave", "Grass clump", "Mushroom ring", "Lavender", "Topiary ball" },
    { "Boulder", "Cairn stack", "Arcane crystal", "Flat slab", "Mossy cluster", "Jagged spire", "Rune stone", "Pebble pile", "Split rock", "Stone arch" },
    { "Grassy hillock", "Rocky knoll", "Old stump", "Fallen log", "Flower mound", "Mini cliff", "Giant root", "Ruin pillar", "Ant hill", "Mossy log" },
    { "Short lawn", "Tall meadow", "Wild mix", "Lush dense", "Dry sparse", "Flowery", "Two-tone curl", "Fine silk", "Broad blades", "Windswept" },
    { "Packed dirt", "Cobblestone", "Flagstones", "Sand trail", "Mossy stones", "Wooden planks", "Glowing runes", "Gravel", "Brick", "Grass track" },
    { "Clear blue", "Lily pond", "Deep dark", "Reed marsh", "Arcane glow", "Stone rim", "Muddy", "Frozen", "Lotus pink", "Spring" },
    { "Brazier", "Lantern shrine", "Crystal obelisk", "Tree of light", "Orb rings", "Stone circle", "Gate of dawn", "Winged brazier", "Candle cluster", "Sigil monolith" },
    { "Swirl portal", "Ground crack", "Ink geyser", "Broken arch", "The eye", "Thorn maw", "Vortex pool", "Shard spire", "Root hollow", "Dark mirror" },
    { "Hanging lantern", "Stone lantern", "Crystal staff", "Candle post", "Firefly jar", "Paper lantern", "Iron lamp", "Orb staff", "Totem", "Brazier bowl" },
    { "Earth & grass lip", "Rock face", "Hanging roots", "Strata bands", "Mossy stone", "Sandstone", "Crystal studs", "Overhang", "Clay terraces", "Ivy curtain" },
    { "Cumulus", "Flat stratus", "Swirl", "Layered", "Wispy", "Ball puffs", "Long bands", "Cotton tufts", "Sunset tint", "Ink-lined" },
    { "Banana", "Coconut palm", "Date palm", "Giant oak", "Baobab", "Bamboo grove", "Elephant ears", "Saguaro cactus", "Giant redwood", "Great willow" },
    { "Doric columns", "Greek temple", "Greek statue", "Amphorae", "Obelisk", "Sphinx", "Step pyramid", "Shikhara temple", "Deepa stambha", "Nandi shrine" },
    { "Windmill", "Farmhouse", "Barn", "Haystack", "Well", "Scarecrow", "Wayside shrine", "Fence", "Hay cart", "Signpost" },
    { "Beehives", "Birdbath", "Garden bench", "Stepping stones", "Birdhouse", "Flower barrow", "Prayer flags", "Log pile", "Picnic", "Sundial" },
    { "Ivy snag", "Creeper boulder", "Prickly pear", "Barrel cacti", "Tree fern", "Foxgloves", "Bulrushes", "Thistles", "Pampas plumes", "Bramble" },
  };
  static const char* D[ELEMENTS][VARIANTS] = {
    { "Dead hollow", "Thorn tree", "Ink weeping", "Crystal tree", "Bone tree", "Giant fungus", "Ghost-pod tree", "Spiral twist", "Ember veins", "Shadow blossom" },
    { "Charred fir", "Spike spire", "Black glass pine", "Frost-dead fir", "Thorn spruce", "Ink-drip pine", "Skeleton pine", "Violet ember fir", "Shard tiers", "Withered bonsai" },
    { "Thorn bramble", "Ghost flowers", "Night berries", "Ink fern", "Crystal shrub", "Bone grass", "Glowcaps", "Void lavender", "Withered tangle", "Eye pods" },
    { "Obsidian boulder", "Void crystal", "Bone pile", "Ember-cracked rock", "Black cairn", "Floating shards", "Sigil stone", "Ink-weeping stone", "Skull rock", "Fractured monolith" },
    { "Ink-pool mound", "Thorn root arch", "Fallen statue", "Fissure", "Ribcage", "Hollow stump", "Rotting log", "Glow-fungus log", "Broken obelisk", "Shadow hillock" },
    { "Ash stubble", "Ink reeds", "Violet glowgrass", "Dead straw", "Black thorns", "Glowing tips", "Frost-black", "Silver ghost", "Ember-tipped", "Shadow tall" },
    { "Cracked obsidian", "Bone cobbles", "Ink-stained flags", "Ash path", "Glowing veins", "Rusted plates", "Root-choked", "Black sand", "Sunken stones", "Void runes" },
    { "Ink pool", "Void mirror", "Toxic glow", "Ember lake", "Black ice", "Tar pit", "Ghost lights", "Crystal geode", "Boiling ink", "Starry void" },
    { "Silver ward brazier", "Caged star", "Moonstone obelisk", "Phoenix perch", "Pale lantern tree", "Ring of wards", "Shattered sun", "Chained flame", "Prism heart", "Candle sanctum" },
    { "Maw portal", "Ink falls", "Thorn gate", "Eye cluster", "Void sinkhole", "Bone arch", "Shattered mirror", "Black sun", "Tendril pit", "Spiral abyss" },
    { "Witch-light jar", "Bone lantern", "Silver ward lamp", "Moth lantern", "Shard lamp", "Ghost candle", "Chain lantern", "Rune pillar", "Skull lamp", "Star post" },
    { "Obsidian cliff", "Ink drips", "Dark root tangle", "Crystal veins", "Bone strata", "Ash layers", "Frozen black", "Ember cracks", "Void erosion", "Hanging chains" },
    { "Ink clouds", "Storm front", "Void wisps", "Ash plumes", "Blood dusk", "Ghost puffs", "Shadow bands", "Starry cloudlets", "Vortex swirl", "Ink-lined dark" },
    { "Dead palm", "Ink banana", "Gnarled giant", "Void baobab", "Thorn bamboo", "Pitcher plant", "Ghost willow", "Obsidian cactus", "Skull-fruit palm", "Tentacle tree" },
    { "Shattered columns", "Chained temple", "Weeping statue", "Cursed urns", "Black obelisk", "Jackal guardian", "Eye pyramid", "Forsaken temple", "Ghost-lamp pillar", "Bone altar" },
    { "Broken mill", "Burnt farmhouse", "Burnt barn", "Rotten stack", "Dry well", "Hollow scarecrow", "Dark shrine", "Broken fence", "Abandoned cart", "Fallen signpost" },
    { "Empty hives", "Ink basin", "Broken bench", "Sunken stones", "Empty birdhouse", "Thorn barrow", "Torn flags", "Rotten logs", "Ash blanket", "Black sundial" },
    { "Strangler snag", "Thorn creeper", "Obsidian pear", "Ghost barrels", "Ink tree fern", "Witch bells", "Ember rushes", "Iron thistles", "Ghost plumes", "Black briar" },
  };
  if (e == Element::Grass && i >= VARIANTS) { static const char* G[] = { "Cut grass", "Short grass", "Medium grass", "Patchy grass", "Muddy grass", "Long grass", "Grassland", "Tulip field", "Sunflower field", "Lavender field", "Poppy field", "Prairie grass", "Prairie stubble", "Wheat field", "Maize field", "Sugarcane field", "Rice paddy", "Bluebell carpet", "Heather", "Alpine flowers", "Moss floor", "Tussock" }; return G[(i - VARIANTS) % 22]; }
  return (w == World::Dark ? D : L)[(int)e][i % VARIANTS];
}

/** The chosen styles per element (0-based). First = main style; others are mixed in by zone. */
struct Selection {
  std::vector<int> picks[ELEMENTS];
  World world = World::Light;
  const std::vector<int>& list(Element e) const {
    static const std::vector<int> zero = { 0 };
    return picks[(int)e].empty() ? zero : picks[(int)e];
  }
  int main(Element e) const { return list(e)[0]; }
  bool has(Element e, int style) const { for (int s : list(e)) if (s == style) return true; return false; }
};

/** The player's light-world picks (from the gallery form, 2026-11-30). */
inline Selection lightPicks() {
  Selection s;
  auto set = [&](Element e, std::vector<int> oneBased) { for (int v : oneBased) s.picks[(int)e].push_back(v - 1); };
  set(Element::Tree, { 1, 6, 7, 10, 8 });
  set(Element::Conifer, { 3, 8, 7 });
  set(Element::Bush, { 2, 4, 6, 9, 8, 10 });
  set(Element::Rock, { 7 });
  set(Element::Feature, { 3, 8, 5 });
  set(Element::Grass, { 5, 6, 10, 1 });
  set(Element::Road, { 2, 3, 8 });
  set(Element::Pond, { 4, 7, 8, 3, 1, 5 });
  set(Element::Heart, { 7, 6, 10 });
  set(Element::Rift, { 7, 9 });
  set(Element::Lantern, { 10, 5, 6, 8 });
  set(Element::Edge, { 1 });                // no pick yet: default
  set(Element::Cloud, { 7, 2, 8, 5 });
  set(Element::Decor, { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 });
  return s;
}

/** The player's dark-world picks (from the dark gallery form, 2026-11-30). */
inline Selection darkPicks() {
  Selection s;
  s.world = World::Dark;
  auto set = [&](Element e, std::vector<int> oneBased) { for (int v : oneBased) s.picks[(int)e].push_back(v - 1); };
  set(Element::Tree, { 8, 10, 6, 2 });
  set(Element::Conifer, { 6, 7, 9, 2, 3, 4 });
  set(Element::Bush, { 9, 4, 7, 8 });
  set(Element::Rock, { 3, 7, 10, 9, 8, 6 });
  set(Element::Feature, { 1 });             // no pick yet: default
  set(Element::Grass, { 10, 9, 2, 3, 4, 6, 7, 8, 1 });
  set(Element::Road, { 2, 7, 8 });
  set(Element::Pond, { 9, 6, 7 });
  set(Element::Heart, { 2, 7 });
  set(Element::Rift, { 5, 8 });
  set(Element::Lantern, { 1, 10, 4, 7, 5 });
  set(Element::Edge, { 1 });                // no pick yet: default
  set(Element::Cloud, { 9, 8, 7, 3 });
  set(Element::Decor, { 1, 2, 3, 4, 5, 7, 8, 10 });
  return s;
}

} // namespace ew

namespace ew {
/** Road surfaces: the ten shared styles, plus (light world) the natural paths the biomes wear. */
constexpr int ROAD_STYLES_LIGHT = 17;
inline const char* roadStyleName(int i, World w = World::Light) {
  static const char* EXTRA[] = { "Mud track", "Trodden earth", "Leaf litter", "Root path", "Chalk path", "Cracked earth", "Scree" };
  if (i >= VARIANTS && w == World::Light && i < ROAD_STYLES_LIGHT) return EXTRA[i - VARIANTS];
  return styleName(Element::Road, i % VARIANTS, w);
}
}
