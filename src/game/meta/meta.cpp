#include "game/meta/meta.h"
#include <algorithm>
#include <cstring>

namespace ew {

Meta& meta() { static Meta m; return m; }

const HeroDef& heroDef(int h) {
  static const HeroDef H[HEROES] = {
    { "Maren", "the Lampwarden", "Holds the road", "A shield and a storm-lantern. She plants herself in the road and holds whatever comes.",
      "Lantern Flare", "A burst of lantern light stuns every foe round her for 2 s.",
      false, 260, 12, 1.0f, 70, 2, 66, 14, 0, 0, { 255, 196, 110, 255 } },
    { "Corvin", "of the Long Grass", "Shoots far, hits flyers", "A grassland ranger with a longbow. Keeps his distance and picks off what the towers miss.",
      "Hail of Shafts", "Looses five arrows at once among the foes in reach.",
      true, 170, 16, 0.9f, 190, 1, 78, 12, 3, 20, { 150, 200, 110, 255 } },
    { "Ottilie", "Cinderhand", "Fire in an area", "A hearth-witch. Her thrown embers burst and set foes burning.",
      "Ember Rain", "Calls a rain of embers on the thickest knot of foes.",
      true, 150, 20, 1.6f, 160, 1, 62, 18, 6, 35, { 255, 130, 80, 255 } },
    { "Gorran", "Oakheart", "Holds the road, shakes the ground", "A miller built like an oak, with a great maul. Slow, very tough; his swing catches all who pass.",
      "Ground Slam", "Strikes the earth: damage and a short stun all round him.",
      false, 480, 22, 1.5f, 60, 3, 54, 16, 10, 50, { 196, 160, 110, 255 } },
  };
  return H[std::clamp(h, 0, HEROES - 1)];
}

const UpStep& towerStep(int t, int s) {
  static const UpStep T[TOWER_TYPES][UP_STEPS] = {
    { { "Longbows", "+10% reach", 6 }, { "Bodkin heads", "+15% damage", 10 }, { "Quick hands", "12% faster loosing", 16 },
      { "Village masons", "Keeps cost 10% less to build and raise", 8 }, { "Master fletchers", "Fire, venom and blast arrows 25% stronger", 12 } },
    { { "Bigger charge", "+12% burst radius", 6 }, { "Hotter coals", "+15% damage", 10 }, { "Long reach", "+12% range", 16 },
      { "Drilled crew", "12% faster volleys", 8 }, { "Twin barrels", "Two coals a volley from level II", 12 } },
    { { "Copper coil", "Bolts leap to one more foe", 6 }, { "Charged air", "+15% damage", 10 }, { "Quick spark", "12% faster strikes", 16 },
      { "Thunderhead", "The idle charge builds 30% faster", 8 }, { "Static", "Struck foes are slowed by a fifth for 1 s", 12 } },
    { { "Bigger balloons", "+15% splash", 6 }, { "Sticky slime", "Slows last 25% longer", 10 }, { "Strong arm", "+12% range", 16 },
      { "Quick hands", "12% faster throws", 8 }, { "Grand illusion", "The wand recharges 30% faster", 12 } },
    // the Firefly Jar: placeholder steps until the upgrades are planned
    { { "Bright glass", "+12% reach", 6 }, { "Lingering glow", "Fireflies stay on a foe 25% longer", 10 }, { "A bigger swarm", "One more firefly out at once", 16 },
      { "Quick wings", "Fireflies fly 25% faster", 8 }, { "Ember flies", "Lit foes take 30% more, not 20%", 12 } },
  };
  return T[std::clamp(t, 0, TOWER_TYPES - 1)][std::clamp(s, 0, UP_STEPS - 1)];
}

const UpStep& heroStep(int h, int s) {
  static const UpStep H[HEROES][UP_STEPS] = {
    { { "Tempered", "+20% health and damage", 8 },
      { "Sunmane", "A lion at her side: he pounces on a foe slipping past and roars", 12 },
      { "Lamp Ward", "Plants her lantern in the road: foes in its light slow, towers hit harder", 18 },
      { "Pell", "Her lamp-boy: his own Lantern Flare, sent anywhere (J)", 10 },
      { "Last Light", "+25% health and damage, faster; once a wave she will not fall", 14 } },
    { { "Seasoned", "+20% health and damage", 8 },
      { "Ash", "A grey wolf: holds foes for him, howls to quicken them both", 12 },
      { "Pinning Shot", "A heavy arrow that roots a foe and opens a wound", 18 },
      { "Linnet", "A young ranger: her own Hail of Shafts, sent anywhere (J)", 10 },
      { "Long Grass", "+25% health and damage, faster; Rain of the Long Grass, crits", 14 } },
    { { "Banked fire", "+20% health and damage", 8 },
      { "Pepper", "A scarlet parrot: drops live coals, dives at flyers", 12 },
      { "Firewall", "A wall of fire across the road that burns all who cross", 18 },
      { "Tansy", "An apprentice witch: her own Ember Rain, sent anywhere (J)", 10 },
      { "Phoenix", "+25% health and damage, faster; Phoenix Cinder and Kindling", 14 } },
    { { "Oak-hearted", "+20% health and damage; mends while he holds a foe", 8 },
      { "Pebble", "An armadillo: curls into a wall and rolls down the road", 12 },
      { "Earthsplitter", "A fissure down the road: a stun, and cracked ground slows", 18 },
      { "Bram", "The miller's lad: his own Ground Slam, sent anywhere (J)", 10 },
      { "Mountain", "+25% health and damage, faster; Mountain's Hold", 14 } },
  };
  return H[std::clamp(h, 0, HEROES - 1)][std::clamp(s, 0, UP_STEPS - 1)];
}

void Meta::save(std::FILE* f) const {
  std::fprintf(f, "gems %d\nhero %d\n", gems, hero);
  for (int h = 0; h < HEROES; h++) if (owned[h]) std::fprintf(f, "owned %d\n", h);
  for (int t = 0; t < TOWER_TYPES; t++) if (towerUp[t]) std::fprintf(f, "tup %d %d\n", t, towerUp[t]);
  for (int h = 0; h < HEROES; h++) if (heroUp[h]) std::fprintf(f, "hup %d %d\n", h, heroUp[h]);
  std::fprintf(f, "seen %u\n", seen);
  if (flamesSpent) std::fprintf(f, "flamesspent %d\n", flamesSpent);
}

bool Meta::parse(const char* line) {
  int a, b;
  if (std::sscanf(line, "gems %d", &a) == 1) { gems = std::max(0, a); return true; }
  if (std::sscanf(line, "flamesspent %d", &a) == 1) { flamesSpent = std::max(0, a); return true; }
  if (std::sscanf(line, "hero %d", &a) == 1) { hero = std::clamp(a, 0, HEROES - 1); return true; }
  if (std::sscanf(line, "owned %d", &a) == 1) { if (a >= 0 && a < HEROES) owned[a] = true; return true; }
  if (std::sscanf(line, "tup %d %d", &a, &b) == 2) { if (a >= 0 && a < TOWER_TYPES) towerUp[a] = std::clamp(b, 0, UP_STEPS); return true; }
  if (std::sscanf(line, "hup %d %d", &a, &b) == 2) { if (a >= 0 && a < HEROES) heroUp[a] = std::clamp(b, 0, UP_STEPS); return true; }
  unsigned u;
  if (std::sscanf(line, "seen %u", &u) == 1) { seen = u; seenSaved = true; return true; }
  if (std::sscanf(line, "tree %d %d", &a, &b) == 2) {   // the old trees: the Keep and the Mortar carry over, the others are refunded
    b = std::clamp(b, 0, UP_STEPS);
    if (a == 0) towerUp[TW_KEEP] = b; else if (a == 1) towerUp[TW_MORTAR] = b;
    else { static const int OLD[UP_STEPS] = { 3, 5, 7, 9, 12 }; for (int i = 0; i < b; i++) gems += OLD[i]; }
    return true;
  }
  return false;
}

} // namespace ew
