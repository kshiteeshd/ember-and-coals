#include "game/meta/meta.h"
#include <cmath>
#include "game/economy/economy.h"
#include "game/towers/towers.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace ew {

EconConfig& econ() { static EconConfig c; return c; }

bool loadEcon(const char* path) {
  std::FILE* f = std::fopen(path, "r");
  if (!f) return true;
  EconConfig& c = econ();
  char key[48]; float v;
  bool ok = true;
  while (std::fscanf(f, "%47s %f", key, &v) == 2) {
    std::string k = key;
    if (k == "bountyPerThreat") c.bountyPerThreat = v;
    else if (k == "clearBase") c.clearBase = (int)v;
    else if (k == "clearPerWave") c.clearPerWave = (int)v;
    else if (k == "purseTowers") c.purseTowers = v;
    else if (k == "pursePerRealm") c.pursePerRealm = v;
    else if (k == "purseExtra") c.purseExtra = (int)v;
    else if (k == "refund") c.refund = v;
    else if (k == "budgetBase") c.budgetBase = v;
    else if (k == "growthShort") c.growthShort = v;
    else if (k == "growthLong") c.growthLong = v;
    else if (k == "breather") c.breather = v;
    else if (k == "finale") c.finale = v;
    else if (k == "earlyPerSecond") c.earlyPerSecond = v;
    else if (k == "levelRamp") c.levelRamp = v;
    else if (k == "crowd") c.crowd = v;
    else if (k == "pace") c.pace = v;
    else if (k == "lateBounty") c.lateBounty = v;
    else if (k.rfind("tierBounty", 0) == 0 && k.size() == 11 && k[10] >= '1' && k[10] <= '5') c.tierBounty[k[10] - '1'] = v;
    else ok = false;
  }
  std::fclose(f);
  return ok;
}

const ModeDef& modeDef(Mode m) { return econ().modes[std::clamp((int)m, 0, 2)]; }
Mode modeFromKey(const char* s) {
  if (!std::strcmp(s, "casual")) return Mode::Casual;
  if (!std::strcmp(s, "veteran")) return Mode::Veteran;
  return Mode::Normal;
}

float threatValue(EnemyKind k) {
  const EnemyDef& d = enemyDef(k);
  // the folk's gifts make them worth more than their health says: wards, dodges, rage, a second life, flight
  const float gift = d.trait == Trait::Ward ? 1.3f : d.trait == Trait::Dodge ? 1.25f : d.trait == Trait::Brute ? 1.15f
                   : d.trait == Trait::Levitate ? 1.2f : d.trait == Trait::Revive && folkKind(k) ? 1.4f : isIfrit(k) ? 1.1f : 1.0f;
  return d.hp * (1 + d.armor * 1.5f) / 42.0f * (0.6f + d.speed / 60.0f) * (d.flying ? 1.3f : 1.0f) * gift;   // 42: the table took the x1.4 health (2026-12-13); bounties unchanged
}

float tierThreat(int tier) {   // a typical family's (health 120, no armour) worth in the tier, over its base
  const EnemyDef ref = { "", 64, 8, 40, 120 };
  const TierDef& t = tierDef(tier);
  return tierHp(ref, tier) / 120 * (1 + tierArmor(ref, tier) * 1.5f) * t.speed;   // the same terms as threatValue's
}
float threatValue(EnemyKind k, int tier) {   // the family's own health and armour in the tier
  const EnemyDef& d = enemyDef(k);
  return threatValue(k) * tierHp(d, tier) / d.hp * (1 + tierArmor(d, tier) * 1.5f) / (1 + d.armor * 1.5f) * tierDef(tier).speed;
}
int bountyOf(EnemyKind k, int tier) { return std::max(1, (int)std::lround(threatValue(k, tier) * econ().bountyPerThreat)); }

int clearBonus(int w) { return (int)std::lround((econ().clearBase + econ().clearPerWave * w)); }

int startingPurse(int level, Mode m) {
  const EconConfig& c = econ();
  float towers = c.purseTowers + c.pursePerRealm * ((std::max(1, level) - 1) / 5);
  return (int)std::lround((towers * buildCost() + c.purseExtra) * modeDef(m).purse);
}

float waveBudget(float difficulty, int w, int waves) {
  const EconConfig& c = econ();
  float t = std::clamp((waves - 6) / 12.0f, 0.0f, 1.0f);
  float g = c.growthShort + (c.growthLong - c.growthShort) * t;
  float b = difficulty * c.budgetBase * std::pow(g, (float)w);
  if (w % 4 == 3) b *= c.breather;
  if (w == waves - 1) b *= c.finale;
  return b;
}

float bountyScale(int level, int w, int waves) {
  const EconConfig& c = econ();
  float k = level > 0 ? c.tierBounty[std::min(4, (std::max(1, level) - 1) / 10)] : 1.0f;
  if (waves >= 9 && w >= waves - waves / 3) k *= c.lateBounty;
  return k;
}

CurveSlot curveSlot(int level) {
  static const char* N[5] = { "Easy", "Not easy", "Medium", "Not medium", "Hard" };
  level = std::max(1, std::min(50, level));
  CurveSlot c;
  c.tier = (level - 1) / 10; c.pos = (level - 1) % 10 + 1; c.tierName = N[c.tier];
  c.target = 12 + 16 * c.tier + 20 * (c.pos - 1) / 9.0f;   // Easy 12..32, Not easy 28..48, Medium 44..64, Not medium 60..80, Hard 76..96
  return c;
}

} // namespace ew
