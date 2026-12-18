#include "game/meta/meta.h"
#include "game/enemies/waves.h"
#include "game/enemies/enemies.h"
#include "engine/core/rng.h"
#include "game/economy/economy.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ew {

int threatOf(EnemyKind k) {
  return std::max(1, (int)std::lround(threatValue(k)));
}

// A written wave: its packs in order, spaced like generated ones.
static WavePlan writtenWave(const LevelPlan& plan, int w, int entries) {
  WavePlan wp;
  wp.index = w;
  wp.theme = "written";
  wp.name = plan.written[w].name;
  bool seenBefore[ENEMY_KINDS] = {}, tierSeen[ENEMY_TIERS][ENEMY_KINDS] = {};
  for (int i = 0; i < w && i < (int)plan.written.size(); i++) for (auto& pk : plan.written[i].packs) { seenBefore[(int)pk.kind] = true; tierSeen[pk.tier][(int)pk.kind] = true; }
  Rng r(subSeed(plan.seed, 300 + (uint64_t)w));
  float t = 0; int alt = 0, threat = 0;
  const WaveSpec& ws = plan.written[w];
  for (size_t k = 0; k < ws.packs.size(); k++) {
    const WavePack& pk = ws.packs[k];
    const EnemyDef& d = enemyDef(pk.kind);
    if (k > 0) t += pk.pause;
    const float spacing = pk.gap > 0 ? pk.gap : defaultSpacing(pk.kind) * (pk.tier == ENHANCED ? 1.2f / tierDef(ENHANCED).speed : 1.0f);   // enhanced: a little looser
    for (int i = 0; i < pk.count; i++) {
      int entry = pk.entry >= 0 ? pk.entry % std::max(1, entries) : (alt++) % std::max(1, entries);
      wp.events.push_back({ t, pk.kind, entry, pk.tier, pk.from });
      if (i + 1 < pk.count) t += spacing * r.range(0.9f, 1.1f);
    }
    wp.count[(int)pk.kind] += pk.count;
    wp.tierCount[pk.tier][(int)pk.kind] += pk.count;
    threat += (int)std::lround(threatValue(pk.kind, pk.tier) * pk.count);
    const std::pair<int, EnemyKind> tk{ pk.tier, pk.kind };
    if (seenBefore[(int)pk.kind] && !tierSeen[pk.tier][(int)pk.kind] && std::find(wp.newTiers.begin(), wp.newTiers.end(), tk) == wp.newTiers.end()) wp.newTiers.push_back(tk);
    if (d.size >= 128) wp.boss = true;
    if (!seenBefore[(int)pk.kind] && std::find(wp.newKinds.begin(), wp.newKinds.end(), pk.kind) == wp.newKinds.end() && w > 0) wp.newKinds.push_back(pk.kind);
  }
  wp.threat = threat;
  wp.duration = t;
  return wp;
}

WavePlan generateWave(const LevelPlan& plan, int w, int entries) {
  if (w < (int)plan.written.size()) return writtenWave(plan, w, entries);
  WavePlan wp;
  wp.index = w;
  Rng r(subSeed(plan.seed, 100 + (uint64_t)w));
  // the roster, cheapest first; kinds arrive one by one across the level
  std::vector<EnemyKind> roster = plan.roster;
  roster.erase(std::remove(roster.begin(), roster.end(), EnemyKind::Inklet), roster.end());   // Inklets are only born of a split
  std::sort(roster.begin(), roster.end(), [](EnemyKind a, EnemyKind b) { return threatOf(a) < threatOf(b); });
  roster.erase(std::unique(roster.begin(), roster.end()), roster.end());
  const bool last = w == plan.waves - 1;
  std::vector<EnemyKind> bosses, avail;
  for (size_t i = 0; i < roster.size(); i++) {
    if (enemyDef(roster[i]).size >= 128) { bosses.push_back(roster[i]); continue; }   // large kinds lead the last wave
    int intro = i == 0 ? 0 : (int)std::lround((float)i * (plan.waves - 1) / (roster.size() + 0.5f));
    if (w >= intro) avail.push_back(roster[i]);
    if (w == intro && i > 0) wp.newKinds.push_back(roster[i]);
  }
  if (avail.empty() && !roster.empty()) avail.push_back(roster[0]);

  // budget
  float budget = waveBudget(plan.difficulty, w, plan.waves);   // geometric, breathers, a push on the last (economy.h)
  wp.threat = (int)budget;

  // theme
  bool hasAir = false, hasHeavy = false;
  for (EnemyKind k : avail) { if (enemyDef(k).flying) hasAir = true; if (threatOf(k) >= 6) hasHeavy = true; }
  struct Th { const char* name; float wt; };
  std::vector<Th> themes = { { "swarm", 1.0f }, { "mixed", 1.4f } };
  if (hasHeavy && w > 0) themes.push_back({ "heavy", 0.8f });
  if (hasAir && w > 0) themes.push_back({ "air", 0.6f });
  float tw = 0; for (auto& t : themes) tw += t.wt;
  float pick = r.range(0, tw);
  wp.theme = themes.back().name;
  for (auto& t : themes) { if (pick < t.wt) { wp.theme = t.name; break; } pick -= t.wt; }
  const std::string theme = wp.theme;
  auto weight = [&](EnemyKind k) {
    float c = (float)threatOf(k);
    if (theme == "swarm") return 3.0f / std::sqrt(c);
    if (theme == "heavy") return std::pow(c, 0.6f);
    if (theme == "air") return enemyDef(k).flying ? 4.0f : 1.0f;
    return 1.0f;
  };

  // buy
  std::vector<EnemyKind> bought;
  if (last && !bosses.empty()) { wp.boss = true; EnemyKind b = bosses[r.rangei(0, (int)bosses.size() - 1)]; bought.push_back(b); budget = std::max(budget - threatOf(b) * 0.5f, budget * 0.5f); }
  for (EnemyKind k : wp.newKinds) {   // a newcomer shows up properly the first time
    int n = threatOf(k) * 3 <= budget ? r.rangei(2, 3) : 1;
    for (int i = 0; i < n && budget >= threatOf(k) * 0.5f; i++) { bought.push_back(k); budget -= threatOf(k); }
  }
  int minCost = 1 << 30; for (EnemyKind k : avail) minCost = std::min(minCost, threatOf(k));
  while (budget >= minCost && bought.size() < 70) {
    float sum = 0; for (EnemyKind k : avail) if (threatOf(k) <= budget) sum += weight(k);
    if (sum <= 0) break;
    float q = r.range(0, sum);
    EnemyKind choice = avail[0];
    for (EnemyKind k : avail) { if (threatOf(k) > budget) continue; if (q < weight(k)) { choice = k; break; } q -= weight(k); }
    bought.push_back(choice); budget -= threatOf(choice);
  }
  for (EnemyKind k : bought) { wp.count[(int)k]++; wp.tierCount[plan.tier][(int)k]++; }

  // packs: cheap kinds in groups, medium in ones and twos, heavy alone; weakest first, boss last
  struct Pack { EnemyKind k; int n; float cost; bool boss; };
  std::vector<Pack> packs;
  int left[ENEMY_KINDS]; for (int i = 0; i < ENEMY_KINDS; i++) left[i] = wp.count[i];
  if (wp.boss) for (int i = 0; i < ENEMY_KINDS; i++) if (enemyDef((EnemyKind)i).size >= 128 && left[i]) { left[i]--; packs.push_back({ (EnemyKind)i, 1, 1e6f, true }); break; }
  for (int i = 0; i < ENEMY_KINDS; i++)
    while (left[i] > 0) {
      int c = threatOf((EnemyKind)i);
      int n = c <= 2 ? r.rangei(3, 6) : c <= 12 ? r.rangei(1, 2) : 1;
      switch ((EnemyKind)i) {   // category spawning rules (docs/BALANCE.md, the ten categories)
        case EnemyKind::HollowHound: n = r.rangei(3, 5); break;   // hounds hunt in packs: alone they are slow
        case EnemyKind::Bonewalker: n = r.rangei(2, 4); break;    // a shambling file
        case EnemyKind::BogHopper: n = r.rangei(2, 3); break;     // a few at a time, leaping out of step
        case EnemyKind::Voidray: case EnemyKind::Shade: n = 1; break;   // they come alone
        case EnemyKind::Wolf: n = r.rangei(3, 5); break;          // wolves run in packs
        case EnemyKind::Bat: n = r.rangei(4, 7); break;           // a swarm
        case EnemyKind::Goblin: n = r.rangei(4, 7); break;        // a mob
        default: break;
      }
      n = std::min(n, left[i]); left[i] -= n;
      packs.push_back({ (EnemyKind)i, n, (float)(c * n) * r.range(0.7f, 1.3f), false });
    }
  std::sort(packs.begin(), packs.end(), [](const Pack& a, const Pack& b) { return a.cost < b.cost; });
  // interleave a little: swap neighbours now and then so heavy packs don't all come at the end
  for (size_t i = 1; i + 1 < packs.size(); i++) if (!packs[i + 1].boss && r.chance(0.3f)) std::swap(packs[i], packs[i + 1]);

  float t = 0;
  const float late = plan.waves > 1 ? (float)w / (plan.waves - 1) : 1;
  int entry = r.rangei(0, std::max(0, entries - 1));
  for (auto& pk : packs) {
    float spacing = defaultSpacing(pk.k);
    if (entries > 1 && r.chance(0.6f)) entry = r.rangei(0, entries - 1);   // packs come from different rifts
    if (pk.boss) t += 2.5f;   // a beat before the boss
    for (int i = 0; i < pk.n; i++) { wp.events.push_back({ t, pk.k, entry, plan.tier }); t += spacing * r.range(0.85f, 1.15f); }
    t += (6.0f + (3.5f - 6.0f) * late) * r.range(0.8f, 1.25f);   // gaps shrink in later waves
  }
  wp.duration = t;
  return wp;
}

// ---------------------------------------------------------------- director
float defaultSpacing(EnemyKind k) {
  // about two body lengths of road between two foes at their own pace, never a conga line
  // the family's class spacing (docs/CAMPAIGN.md section 2), as seconds at its own pace
  return std::clamp(spacingPx(k) / enemyDef(k).speed, 0.4f, 8.0f);
}

void WaveDirector::start(const LevelPlan& p, int ent, float firstDelay) {
  plan = p; entries = std::max(1, ent); wave = 0;
  for (bool& s : seen) s = false;
  events.clear();
  prepare();
  state = State::Countdown; countdown = countdownTotal = firstDelay >= 0 ? firstDelay : plan.build;
  events.push_back({ Event::Incoming, 0, "" });
}

void WaveDirector::prepare() { upcoming = generateWave(plan, wave, entries); }

void WaveDirector::send(Enemies& e) {
  cur = upcoming;
  const float now = e.now() + Enemies::FORM_T + 0.2f;   // the spawn circle draws itself first
  for (auto& ev : cur.events) e.enqueue(now + ev.t, ev.kind, ev.entry, ev.tier, ev.from);
  events.push_back({ Event::Started, wave, "" });
  for (EnemyKind k : cur.newKinds) if (!seen[(int)k]) events.push_back({ Event::NewEnemy, wave, enemyDef(k).name, k });
  for (auto [t, k] : cur.newTiers) { Event ev{ Event::NewTier, wave, std::string(enhancedName(k)), k }; ev.tier = t; events.push_back(ev); }
  for (int i = 0; i < ENEMY_KINDS; i++) if (cur.count[i]) seen[i] = true;
  if (cur.boss) for (int i = 0; i < ENEMY_KINDS; i++) if (cur.count[i] && enemyDef((EnemyKind)i).size >= 128) events.push_back({ Event::Boss, wave, enemyDef((EnemyKind)i).name, (EnemyKind)i });
  wave++;
  waveT = 0;
  state = State::Spawning;
  if (wave < plan.waves) prepare();
}

int WaveDirector::callEarly() {
  if (wave >= plan.waves || (state != State::Countdown && state != State::Clearing)) return 0;
  int bonus = state == State::Countdown ? std::max(1, (int)std::ceil(countdown * econ().earlyPerSecond)) : 2;
  countdown = 0;
  pendingSend = true;
  return bonus;
}

void WaveDirector::update(float dt, Enemies& e) {
  if (pendingSend) { pendingSend = false; send(e); return; }
  waveT += dt;
  switch (state) {
    case State::Countdown:
      countdown -= dt;
      if (countdown <= 0) send(e);
      break;
    case State::Spawning:
      if (e.pending() == 0) state = State::Clearing;
      break;
    case State::Clearing:
      if (e.count() == 0 && e.pending() == 0) {
        events.push_back({ Event::Cleared, wave - 1, "" });
        if (wave >= plan.waves) { state = State::Won; events.push_back({ Event::AllCleared, wave - 1, "" }); }
        else {
          const float br = wave - 1 < (int)plan.written.size() && plan.written[wave - 1].breather >= 0 ? plan.written[wave - 1].breather : plan.breather;
          state = State::Countdown; countdown = countdownTotal = std::max(3.0f, br); events.push_back({ Event::Incoming, wave, "" });
        }
      }
      break;
    default: break;
  }
}

} // namespace ew
