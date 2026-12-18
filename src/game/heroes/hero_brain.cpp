// The hero's brain: what it does by itself within the leash round its post.
//   Senses (5 times a second): how much tower fire covers each stretch of road, and for every foe it
//     is aware of, its DANGER: how likely it is to get past the towers (its health against the tower
//     damage it will still walk through) times what a leak would cost.
//   Judgement: a few needs, 0..1: leak (something will get through), self (how soon it would fall),
//     duty (how far it is from its post).
//   Choice: every move it knows gets a score from those needs; the best wins, but the move in hand
//     keeps a 15% edge while it is committed, so it doesn't dither. Casts happen at once.
// The body (running, holding, blows) is in heroes.cpp. Design: docs/archive/PLAN_HEROES_AND_HITS_2026-12-18.md §3.
#include "game/heroes/heroes.h"
#include "game/fx/particles.h"
#include "game/world/map.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace ew {

namespace {
constexpr float STEP = 40;           // the cover samples along a route (world px)
constexpr float SENSE = 0.2f;        // seconds between looks
constexpr float BONUS = 1.15f;       // the move in hand, while committed

// What a tower deals per second, roughly (for the brain only).
float towerDps(const Tower& t) {
  if (t.build < 1 || t.sinking >= 0) return 0;
  if (t.type == TW_MORTAR) { const MortarStats s = mortarStats(t.level, t.spec); return s.damage * s.shells / std::max(0.2f, s.reload); }
  if (t.type == TW_STORM) { const StormStats s = stormStats(t.level, t.spec); return s.damage * (1 + 0.6f * s.jumps) / std::max(0.2f, s.reload); }
  const TowerStats s = arrowStats(t.level, t.spec); return s.damage * t.level / std::max(0.2f, s.reload);   // an archer per level
}
}


const char* moveName(Move m, int hero) {
  switch (m) {
    case Move::Hold: return heroDef(hero).ranged ? "Shoot" : "Hold the line";
    case Move::Intercept: return hero == HERO_GORRAN ? "Charge" : "Intercept";
    case Move::Return: return "Return";
    case Move::FallBack: return "Fall back";
    case Move::Skill1: return heroSkillName(hero, 0);
    case Move::Skill2: return heroSkillName(hero, 1);
    case Move::Skill3: return heroSkillName(hero, 2);
    default: return "";
  }
}

float Heroes::leash() const { return (85.0f + 6.0f * rank) * (rank >= 5 ? 1.1f : 1.0f); }   // V: +10%
int Heroes::holds() const { return 1; }   // one foe at a time (Mountain's Hold aside)

float Heroes::dangerOf(uint32_t idv) const {
  for (const Seen& s : brain.seen) if (s.id == idv) return s.danger;
  return 0;
}

void Heroes::sense(const Enemies& E) {
  const auto& L = E.all();
  // tower cover along each route
  const int routes = E.routeCount();
  brain.cover.resize(routes);
  for (int r = 0; r < routes; r++) {
    const int n = (int)(E.routeLen(r) / STEP) + 1;
    auto& c = brain.cover[r]; c.assign(n, 0);
    if (!towers) continue;
    for (int k = 0; k < n; k++) {
      Vector2 p; if (!E.routePoint(r, k * STEP, p)) continue;
      for (const Tower& t : towers->list) if (groundDist(t.pos, p) < towerRange(t)) c[k] += towerDps(t);
    }
  }
  // every foe it is aware of: how likely to get past the towers, and what a leak would cost
  brain.seen.clear();
  const float aware = leash() + 120;
  std::vector<uint32_t> nowInside;
  for (int i = 0; i < (int)L.size(); i++) {
    const Enemy& e = L[i];
    if (!e.targetable() || groundDist(e.pos, post) > aware) continue;
    const EnemyDef& d = enemyDef(e.kind);
    float expected = 0;
    if (e.route >= 0 && e.route < routes) {
      const auto& c = brain.cover[e.route];
      const float secsPerStep = STEP / std::max(8.0f, d.speed * (1 - e.slow));
      for (int k = std::max(0, (int)(e.s / STEP)); k < (int)c.size(); k++) expected += c[k] * secsPerStep;
    }
    const float leakP = std::clamp(e.hp / std::max(1.0f, expected) - 0.4f, 0.0f, 1.0f);
    const float cost = std::clamp(e.maxHp / 180.0f, 0.6f, 2.5f);
    brain.seen.push_back({ e.id, e.pos, leakP * cost });
    if (groundDist(e.pos, post) < leash()) nowInside.push_back(e.id);
  }
  // memory: a foe that was inside the leash, unheld, and is now beyond it slipped past; lean that way
  for (uint32_t idv : brain.inside) {
    if (std::find(nowInside.begin(), nowInside.end(), idv) != nowInside.end()) continue;
    const int i = E.find(idv);
    if (i < 0 || !L[i].targetable() || enemyDef(L[i].kind).flying) continue;
    const Vector2 dv = Vector2Subtract(L[i].pos, post);
    const float len = std::max(1.0f, Vector2Length(dv));
    brain.lean = Vector2Add(Vector2Scale(brain.lean, 0.7f), Vector2Scale(dv, 0.3f * 14.0f / len));
  }
  brain.inside = std::move(nowInside);
}

void Heroes::think(float dt, Enemies& E, Particles& fx) {
  const auto& L = E.all();
  brain.commitT -= dt;
  if (brain.lastWave != wave) { brain.lastWave = wave; lastLightUsed = false; }
  if ((brain.senseT -= dt) > 0) return;
  brain.senseT = SENSE;
  sense(E);
  const bool ranged = heroDef(id).ranged;
  // ---- judgement
  brain.leak = 0; brain.focus = 0; brain.engaged = 0;
  float focusScore = 0;
  for (const Seen& s : brain.seen) {
    const int i = E.find(s.id);
    if (i < 0 || enemyDef(L[i].kind).flying) continue;
    const float dp = groundDist(L[i].pos, post);
    if (dp < (ranged ? reach() : leash())) brain.engaged++;
    if (dp > leash() + 40 || L[i].heldT > 0.05f) continue;
    brain.leak = std::max(brain.leak, s.danger);
    // Gorran charges Chargers head-on: they count for more as his target
    const float fs = s.danger + (id == HERO_GORRAN && enemyDef(L[i].kind).trait == Trait::Charge ? 0.4f : 0);
    if (fs > focusScore) { focusScore = fs; brain.focus = s.id; }
  }
  brain.leak = std::min(1.0f, brain.leak);
  const float ttf = hp / std::max(0.01f, incomingDps);
  brain.self = std::clamp(1 - ttf / 8.0f, 0.0f, 1.0f);

  if (id == HERO_GORRAN) {   // he stands where the road will be busiest within his leash
    float best = 0; Vector2 at = post;
    for (int r = 0; r < (int)brain.cover.size(); r++)
      for (int k = 0; k < (int)brain.cover[r].size(); k++) {
        Vector2 p; if (!E.routePoint(r, k * STEP, p) || groundDist(p, post) > leash() * 0.8f) continue;
        float n = 0;
        for (const Seen& s : brain.seen) {
          const int i = E.find(s.id);
          if (i < 0 || enemyDef(L[i].kind).flying) continue;
          for (float t = 1; t <= 4; t += 1) if (groundDist(E.predict(i, t), p) < 30) n += 1;
        }
        if (n > best + 0.5f) { best = n; at = p; }
      }
    brain.lean = best > 0 ? Vector2Subtract(at, post) : Vector2{ 0, 0 };
  }
  brain.duty = std::clamp(groundDist(pos, Vector2Add(post, brain.lean)) / leash(), 0.0f, 1.0f);   // from where it means to stand
  evalSkills(E);
  if (static const char* fc = std::getenv("EW_CAST"); fc && !aide) {   // dev: cast ability k as soon as it can (screenshots)
    const int k = std::atoi(fc);
    if (k >= 0 && k < 3 && brain.skillValue[k] <= 0 && knows(k)) {
      for (const Enemy& e : L) if (e.targetable() && groundDist(e.pos, pos) < 110) { brain.skillValue[k] = 2; brain.skillSpot[k] = e.pos; brain.skillTarget[k] = e.id; if (brain.skillDir[k].x == 0 && brain.skillDir[k].y == 0) brain.skillDir[k] = Vector2Normalize(Vector2Subtract(e.pos, pos)); break; }
    } else if (k >= 0 && k < 3 && brain.skillValue[k] > 0) brain.skillValue[k] = 2;
  }
  // ---- choice
  float* S = brain.score;
  for (int m = 0; m < (int)Move::COUNT; m++) S[m] = 0;
  S[(int)Move::Hold] = brain.engaged > 0 || !held.empty() ? 0.55f : 0.3f;
  if (held.empty() && brain.engaged == 0 && brain.duty > 0.25f) S[(int)Move::Return] = 0.35f + 0.4f * brain.duty;
  if (!ranged && brain.focus && (int)held.size() < holds() && brain.leak > 0.35f) {
    const int i = E.find(brain.focus);
    // Maren is steady (weighs it a little lower); Intercept is Gorran's favourite
    if (i >= 0 && groundDist(L[i].pos, pos) > 26) S[(int)Move::Intercept] = 0.25f + 0.75f * std::min(1.0f, focusScore) * (id == HERO_GORRAN ? 1.0f : 0.9f);
  }
  if (id == HERO_MAREN) {   // Gorran never leaves a held foe
    if (hp < maxHp * 0.3f && brain.leak < 0.4f) S[(int)Move::FallBack] = 0.5f + 0.5f * brain.self;
    else if (brain.move == Move::FallBack && hp < maxHp * 0.7f && brain.leak < 0.5f) S[(int)Move::FallBack] = 0.6f;
  }
  S[(int)Move::Skill1] = brain.skillValue[0];
  S[(int)Move::Skill2] = brain.skillValue[1] * 0.85f;
  S[(int)Move::Skill3] = brain.skillValue[2] * 0.85f;
  Move best = brain.move; float bs = -1;
  for (int m = 0; m < (int)Move::COUNT; m++) {
    const float sc = S[m] * (m == (int)brain.move && brain.commitT > 0 ? BONUS : 1.0f);
    if (sc > bs) { bs = sc; best = (Move)m; }
  }
  const bool skill = best >= Move::Skill1;
  if (skill && (castT >= 0 || atkT >= 0 || leapT >= 0)) return;   // casts wait for the hands to be free
  static const bool log = std::getenv("EW_BRAINLOG") != nullptr;   // dev: every choice, with its reasons
  if (log && (best != brain.move || skill)) {
    std::printf("brain %s r%d t%.1f w%d %s (%.2f)  leak %.2f self %.2f duty %.2f engaged %d held %d hp %.0f/%.0f\n", heroDef(id).name, rank, E.now(), wave, moveName(best, id), bs, brain.leak, brain.self, brain.duty, brain.engaged, (int)held.size(), hp, maxHp);
    std::fflush(stdout);
  }
  if (skill) { cast((int)best - (int)Move::Skill1, E, fx); return; }
  if (best != brain.move) {
    brain.move = best;
    brain.commitT = best == Move::Intercept ? 1.5f : best == Move::FallBack ? 2.0f : 0.6f;
    if (best != Move::Intercept) charging = false;
    if (best == Move::FallBack) {   // back from the road, behind its post
      held.clear();
      Vector2 away{ 0, 0 };
      if (map) {
        const float e = 8, gx = map->roadDist({ post.x + e, post.y }) - map->roadDist({ post.x - e, post.y });
        const float gy = map->roadDist({ post.x, post.y + e }) - map->roadDist({ post.x, post.y - e });
        const float len = std::sqrt(gx * gx + gy * gy);
        if (len > 1e-3f) away = { gx / len, gy / len };
      }
      brain.retreat = Vector2Add(post, Vector2Scale(away, 26));
      if (!standable(brain.retreat)) brain.retreat = post;
    }
  }
}

} // namespace ew
