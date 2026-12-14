#include "game/world/biome.h"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace ew {

namespace {

BiomeProfile defaults(Biome b) {
  BiomeProfile p;
  switch (b) {
    case Biome::Meadow:      // gentle farmland plains: open, a few groves, lone shade trees, flowers
      p.key = "meadow"; p.name = "Hearthmeadow";
      p.wood = 0.03f; p.treeGap = 42; p.loneTrees = 5; p.conifer = 0.12f; p.fringe = 8; p.bankBushes = 3;
      p.rocks = 3; p.features = 1; p.pondsMin = 1; p.pondsMax = 2; p.longGrass = 0.15f; p.outer = 0.3f;
      { float m[6] = { 4, 3, 2, 1, 1, 0 }; std::copy(m, m + 6, p.mix); }
      break;
    case Biome::Grassland:   // open prairie: gold warm-season grasses, wildflowers, no trees
      p.key = "grassland"; p.name = "Goldensweep";
      p.wood = 0; p.treeGap = 46; p.loneTrees = 0; p.conifer = 0; p.fringe = 0; p.bankBushes = 2;
      p.rocks = 3; p.features = 1; p.pondsMin = 0; p.pondsMax = 1; p.longGrass = 0.95f; p.outer = 0;
      { float m[6] = { 0, 0, 0, 0, 2, 8 }; std::copy(m, m + 6, p.mix); }
      break;
    case Biome::Forest:      // old woodland: trees crowd the road, clearings are the only building ground
      p.key = "forest"; p.name = "Elderhollow";
      p.wood = 0.62f; p.treeGap = 25; p.loneTrees = 0; p.conifer = 0.45f; p.fringe = 260; p.bankBushes = 7;
      p.rocks = 5; p.features = 3; p.pondsMin = 1; p.pondsMax = 2; p.longGrass = 0.05f; p.outer = 1.0f;
      { float m[6] = { 1, 1, 3, 3, 1, 0 }; std::copy(m, m + 6, p.mix); }
      break;
    case Biome::Downs:       // cool rolling downs: short turf, stones, still ponds, wind-bent pines
      p.key = "downs"; p.name = "Stillmere Downs";
      p.wood = 0.04f; p.treeGap = 40; p.loneTrees = 5; p.conifer = 0.55f; p.fringe = 8; p.bankBushes = 4;
      p.rocks = 14; p.features = 4; p.pondsMin = 2; p.pondsMax = 3; p.longGrass = 0.2f; p.outer = 0.3f;
      { float m[6] = { 2, 4, 1, 3, 1, 0 }; std::copy(m, m + 6, p.mix); }
      break;
    default:                 // the high ground where the Sunforge fell: sparse, stony, scorched
      p.key = "heights"; p.name = "Sunfall Heights";
      p.wood = 0.05f; p.treeGap = 40; p.loneTrees = 3; p.conifer = 0.7f; p.fringe = 12; p.bankBushes = 3;
      p.rocks = 28; p.features = 9; p.pondsMin = 0; p.pondsMax = 1; p.longGrass = 0.1f; p.outer = 0.25f;
      { float m[6] = { 1, 3, 1, 4, 0, 0 }; std::copy(m, m + 6, p.mix); }
      break;
  }
  return p;
}

std::vector<BiomeProfile>& table() {
  static std::vector<BiomeProfile> t = [] { std::vector<BiomeProfile> v; for (int i = 0; i < BIOMES; i++) v.push_back(defaults((Biome)i)); return v; }();
  return t;
}

void write(const std::string& path) {
  std::FILE* f = std::fopen(path.c_str(), "w");
  if (!f) return;
  std::fprintf(f,
    "# Ember & Coals biome settings: the vegetation rules of each region. A level is grown from its\n"
    "# region's biome. Edit and restart. Rules and reasoning: docs/VEGETATION.md\n"
    "#   wood        share of the play area under groves / woodland (0..1)\n"
    "#   treegap     min distance between grove trees (world px; 25 dense .. 45 airy)\n"
    "#   lonetrees   solitary trees in the open\n"
    "#   conifer     share of conifers among trees (0..1)\n"
    "#   fringe      max bushes along grove edges;  bankbushes  per pond\n"
    "#   rocks, features   scattered stones / terrain features\n"
    "#   ponds       min max\n"
    "#   longgrass   share of open country in long grass / grassland (0..1)\n"
    "#   outer       how wooded the land round the play area is (0..1)\n"
    "#   grass       weights: lawn short medium patchy long grassland\n");
  for (auto& p : table())
    std::fprintf(f, "\n[%s]\nname %s\nwood %.2f\ntreegap %.0f\nlonetrees %d\nconifer %.2f\nfringe %d\nbankbushes %d\nrocks %d\nfeatures %d\nponds %d %d\nlonggrass %.2f\nouter %.2f\ngrass %g %g %g %g %g %g\n",
                 p.key.c_str(), p.name.c_str(), p.wood, p.treeGap, p.loneTrees, p.conifer, p.fringe, p.bankBushes, p.rocks, p.features,
                 p.pondsMin, p.pondsMax, p.longGrass, p.outer, p.mix[0], p.mix[1], p.mix[2], p.mix[3], p.mix[4], p.mix[5]);
  std::fclose(f);
}

} // namespace

const std::vector<int>* biomeStyles(Biome b, Element e) {
  // style ids: styles.h (light world names)
  static const std::vector<int> NONE;
  switch (b) {
    case Biome::Grassland: {   // dry, golden, wind-worn: stone, straw and old wood; nothing green, nothing glowing
      static const std::vector<int> ROCK = { 0, 1, 3, 7, 8 };          // boulder, cairn, flat slab, pebbles, split rock
      static const std::vector<int> FEAT = { 1, 2, 3, 8 };             // rocky knoll, old stump, fallen log, ant hill
      static const std::vector<int> DECOR = { 3, 6, 7 };               // stepping stones, prayer flags, log pile
      if (e == Element::Tree || e == Element::Conifer || e == Element::Bush || e == Element::Plant) return &NONE;
      if (e == Element::Rock) return &ROCK;
      if (e == Element::Feature) return &FEAT;
      if (e == Element::Decor) return &DECOR;
      return nullptr;
    }
    case Biome::Forest: {      // deep and damp: ferns, berries, mushrooms, moss and fallen wood
      static const std::vector<int> BUSH = { 0, 2, 3, 7 };             // round shrub, berry, fern, mushroom ring
      static const std::vector<int> ROCK = { 0, 4, 8 };                // boulder, mossy cluster, split rock
      static const std::vector<int> FEAT = { 2, 3, 6, 9 };             // stump, fallen log, giant root, mossy log
      static const std::vector<int> TREE = { 0, 1, 2, 4, 6 };          // round puff, tall oval, tiered layers, weeping, cloud cluster
      static const std::vector<int> CONIFER = { 0, 1, 6, 7 };          // classic fir, tall spruce, blue spruce, drooping tiers
      static const std::vector<int> PLANT = { 8, 3, 5, 6 };            // giant redwood, giant oak, bamboo grove, elephant ears
      if (e == Element::Tree) return &TREE;
      if (e == Element::Conifer) return &CONIFER;
      if (e == Element::Plant) return &PLANT;
      if (e == Element::Bush) return &BUSH;
      if (e == Element::Rock) return &ROCK;
      if (e == Element::Feature) return &FEAT;
      return nullptr;
    }
    case Biome::Downs: {       // rolling, kept land: hedges, lavender, grassy hillocks, old stones
      static const std::vector<int> BUSH = { 0, 1, 4, 6, 8 };          // round, flowering, clipped hedge, grass clump, lavender
      static const std::vector<int> ROCK = { 0, 1, 3, 6, 9 };          // boulder, cairn, flat slab, rune stone, stone arch
      static const std::vector<int> FEAT = { 0, 1, 4 };                // grassy hillock, rocky knoll, flower mound
      static const std::vector<int> TREE = { 3, 4, 7, 9 };             // umbrella, weeping, columnar, blossom
      static const std::vector<int> CONIFER = { 3, 5, 8 };             // cypress spire, sparse pine, flat cedar
      static const std::vector<int> PLANT = { 9, 3 };                  // great willow (by the water), giant oak
      if (e == Element::Tree) return &TREE;
      if (e == Element::Conifer) return &CONIFER;
      if (e == Element::Plant) return &PLANT;
      if (e == Element::Bush) return &BUSH;
      if (e == Element::Rock) return &ROCK;
      if (e == Element::Feature) return &FEAT;
      return nullptr;
    }
    case Biome::Heights: {     // bare and high: rock, scree, tough low growth
      static const std::vector<int> BUSH = { 0, 6 };                   // round shrub, grass clump
      static const std::vector<int> ROCK = { 0, 1, 2, 3, 5, 7, 8 };    // boulder, cairn, arcane crystal (the Sunforge's shards), slab, jagged spire, pebbles, split
      static const std::vector<int> FEAT = { 1, 5 };                   // rocky knoll, mini cliff
      static const std::vector<int> TREE = { 8, 3 };                   // windswept, umbrella
      static const std::vector<int> CONIFER = { 4, 5, 9, 8 };          // stacked discs, sparse pine, bonsai pine, flat cedar
      static const std::vector<int> PLANT = { 4, 7 };                  // baobab, saguaro
      if (e == Element::Tree) return &TREE;
      if (e == Element::Conifer) return &CONIFER;
      if (e == Element::Plant) return &PLANT;
      if (e == Element::Bush) return &BUSH;
      if (e == Element::Rock) return &ROCK;
      if (e == Element::Feature) return &FEAT;
      return nullptr;
    }
    default: return nullptr;   // the meadow: the picks as they are (flowers and all)
  }
}

const BiomeProfile& biome(Biome b) { return table()[(int)b % BIOMES]; }

Biome biomeFromKey(const std::string& key) {
  for (int i = 0; i < BIOMES; i++) if (table()[i].key == key) return (Biome)i;
  return Biome::Meadow;
}

bool loadBiomes(const std::string& path) {
  std::ifstream in(path);
  if (!in) { write(path); return true; }
  BiomeProfile* cur = nullptr;
  std::string line;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    if (line[0] == '[') { auto e = line.find(']'); std::string k = line.substr(1, e == std::string::npos ? std::string::npos : e - 1); cur = nullptr; for (auto& p : table()) if (p.key == k) cur = &p; continue; }
    if (!cur) continue;
    std::istringstream s(line);
    std::string k; s >> k;
    if (k == "name") { std::getline(s >> std::ws, cur->name); }
    else if (k == "wood") s >> cur->wood;
    else if (k == "treegap") s >> cur->treeGap;
    else if (k == "lonetrees") s >> cur->loneTrees;
    else if (k == "conifer") s >> cur->conifer;
    else if (k == "fringe") s >> cur->fringe;
    else if (k == "bankbushes") s >> cur->bankBushes;
    else if (k == "rocks") s >> cur->rocks;
    else if (k == "features") s >> cur->features;
    else if (k == "ponds") s >> cur->pondsMin >> cur->pondsMax;
    else if (k == "longgrass") s >> cur->longGrass;
    else if (k == "outer") s >> cur->outer;
    else if (k == "grass") for (float& m : cur->mix) s >> m;
  }
  return true;
}

} // namespace ew
