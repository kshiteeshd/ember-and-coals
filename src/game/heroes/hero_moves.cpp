// Each hero's way of fighting: its ranks, its attack style, its skills (and the brain's evaluator
// for each: how much it is worth now, and where or at whom), its reflexes and what lingers after a
// cast. The brain that weighs them is hero_brain.cpp; the body is heroes.cpp.
// Design: docs/archive/PLAN_HEROES_AND_HITS_2026-12-18.md §4, docs/HEROES.md.
#include "game/heroes/heroes.h"
#include "game/sound.h"
#include "game/fx/particles.h"
#include "game/world/map.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace ew {

namespace {
constexpr float K = TW / TH;   // ground distance: y counts more (the view is foreshortened)
constexpr float TAU_ = 6.2831853f;

/** Ground distance from p to the segment a–b. */
float segDist(Vector2 p, Vector2 a, Vector2 b) {
  const Vector2 P{ p.x, p.y * K }, A{ a.x, a.y * K }, B{ b.x, b.y * K };
  const Vector2 ab = Vector2Subtract(B, A);
  const float l2 = Vector2DotProduct(ab, ab);
  const float t = l2 > 0 ? std::clamp(Vector2DotProduct(Vector2Subtract(P, A), ab) / l2, 0.0f, 1.0f) : 0;
  return Vector2Distance(P, Vector2Add(A, Vector2Scale(ab, t)));
}
/** A ground direction (unit in ground space) turned back into world px per ground px. */
Vector2 groundDir(Vector2 from, Vector2 to) {
  const Vector2 g{ to.x - from.x, (to.y - from.y) * K };
  const float l = std::max(1e-3f, Vector2Length(g));
  return { g.x / l, g.y / l / K };
}
bool flying(const Enemy& e) { return enemyDef(e.kind).flying; }
bool boss(const Enemy& e) { return enemyDef(e.kind).size >= 128; }

// The base kit's numbers (HeroDef); upgrade I adds 20% health and damage, V a further 25% and 10% reach.
const HeroDef& def(int h) { return heroDef(std::clamp(h, 0, HEROES - 1)); }
}

float heroRankHp(int h, int up) { return def(h).hp * heroUpMul(up); }
float heroRankDamage(int h, int up) { return def(h).damage * heroUpMul(up); }
float heroRankReach(int h, int up) { return def(h).ranged ? def(h).range * (up >= 5 ? 1.1f : 1.0f) : 0; }
const char* heroPetName(int h) { static const char* N[HEROES] = { "Sunmane", "Ash", "Pepper", "Pebble" }; return N[std::clamp(h, 0, HEROES - 1)]; }
const char* heroAideName(int h) { static const char* N[HEROES] = { "Pell", "Linnet", "Tansy", "Bram" }; return N[std::clamp(h, 0, HEROES - 1)]; }

const char* heroSkillName(int h, int k) {
  static const char* N[HEROES][3] = { { "Lantern Flare", "Lamp Ward", "" }, { "Hail of Shafts", "Pinning Shot", "" },
                                      { "Ember Rain", "Firewall", "" }, { "Ground Slam", "Earthsplitter", "Mountain's Hold" } };
  return N[std::clamp(h, 0, HEROES - 1)][std::clamp(k, 0, 2)];
}

float Heroes::reach() const { return heroRankReach(id, up) * (aide ? 0.875f : 1.0f); }

// The base kit: the first skill. Upgrade III: the second; V: Gorran's third (the others' V moves are
// passive: Last Light, Rain of the Long Grass, Phoenix Cinder). The assistant knows the base kit only.
bool Heroes::knows(int k) const {
  if (k == 0) return true;
  if (k == 1) return rank >= 3;
  return id == HERO_GORRAN && rank >= 5;
}
float Heroes::cdMax(int k) const {
  if (k == 0) return skillMax();
  const float v = rank >= 5 ? 0.85f : 1.0f;   // V: skills come back 15% sooner
  if (k == 1) { static const float C[HEROES] = { 20, 12, 16, 16 }; return C[id] * v; }
  return 25 * v;
}

// ---------------------------------------------------------------- attacks

int Heroes::pickTarget(const Enemies& E, int skip) const {
  const auto& L = E.all();
  int best = -1; float bs = -1e9f;
  for (int i = 0; i < (int)L.size(); i++) {
    const Enemy& e = L[i];
    if (i == skip || !e.targetable() || e.arrive == ARRIVE_SKY || groundDist(e.pos, pos) > reach()) continue;
    float s;
    if (id == HERO_OTTILIE) {   // the thickest knot (not one foe); with Kindling (V), not a knot already burning to death
      if (flying(e)) continue;
      s = dangerOf(e.id) * 0.5f + E.progress(i) * 0.1f;
      for (const Enemy& o : L) {
        if (!o.targetable() || flying(o) || groundDist(o.pos, e.pos) > 38) continue;
        float w = 1;
        if (rank >= 5) { if (o.burnT * o.burnDps >= o.hp) w = 0.2f; if (o.kind == EnemyKind::Husk) w += 0.5f; }   // sap burns well
        s += w;
      }
    } else   // Corvin: what matters most; flyers first (the towers may not reach them)
      s = dangerOf(e.id) + (flying(e) ? 0.6f : 0) + E.progress(i) * 0.3f;
    if (s > bs) { bs = s; best = i; }
  }
  return best;
}

void Heroes::loose(Enemies& E, Particles& fx, int i) {
  const auto& L = E.all();
  (void)fx;
  if (id == HERO_OTTILIE) {   // a lobbed ember, aimed where the knot will be when it lands
    const Vector2 at = E.predict(i, 0.5f);
    shots.push_back({ pos, at, 36, 0, 0.5f, L[i].id, damage(), 1, false, 0, true });
    return;
  }
  // Corvin: aimed shots; every 4th a piercing shaft through everything on its line
  shotN++;
  if (shotN % 4 == 0) {
    int aim = i;
    {   // lined up along the road, where it passes through the most foes
      int most = 0;
      for (int j = 0; j < (int)L.size(); j++) {
        if (!L[j].targetable() || groundDist(L[j].pos, pos) > reach()) continue;
        const Vector2 end = Vector2Add(pos, Vector2Scale(groundDir(pos, L[j].pos), reach()));
        int n = 0; for (const Enemy& o : L) if (o.targetable() && segDist(o.pos, pos, end) < 12) n++;
        if (n > most) { most = n; aim = j; }
      }
    }
    const Vector2 end = Vector2Add(pos, Vector2Scale(groundDir(pos, L[aim].pos), reach()));
    shots.push_back({ pos, end, 28, 0, reach() / 650.0f, 0, damage() * 1.2f, 2 });
    return;
  }
  const bool crit = rank >= 5 && rnd() < 0.15f;
  shots.push_back({ pos, L[i].pos, 30, 0, 0.3f, L[i].id, crit ? damage() * 2 : damage(), 0, false, crit ? 2 : 0 });
}

void Heroes::blow(Enemies& E, Particles& fx, int i) {
  const auto& L = E.all();
  if (id == HERO_MAREN) {   // two slashes that open wounds, then the shield: a stagger
    if (combo % 3 == 2) { strike(E, fx, i, damage() * 1.1f, Hit::Blunt); E.stun(i, 0.4f); }
    else { strike(E, fx, i, damage(), Hit::Slash); E.bleed(i, 2.0f, 3.0f); }
    combo++;
    return;
  }
  // Gorran: a wide swing that also catches foes walking past him (60%); every third an overhead that throws the target back
  combo++;
  const bool over = combo % 3 == 0;
  const Vector2 at = L[i].pos;
  strike(E, fx, i, over ? damage() * 1.4f : damage(), Hit::Blunt);
  const uint32_t target = L[i].id;
  for (int j = 0; j < (int)L.size(); j++)
    if (L[j].id != target && L[j].targetable() && !flying(L[j]) && groundDist(L[j].pos, pos) < 34) strike(E, fx, j, damage() * 0.6f, Hit::Blunt);
  if (over) { E.knockBack(i, 30); fx.dustRing(at, 12, false); }
}

// ---------------------------------------------------------------- reflexes

void Heroes::reflexes(Enemies& E, Particles& fx) {
  const auto& L = E.all();
  if (id != HERO_CORVIN && id != HERO_OTTILIE) return;
  if (id == HERO_CORVIN ? leapCd > 0 || leapT >= 0 : ringCd > 0) return;
  int foe = -1;
  for (int i = 0; i < (int)L.size(); i++)
    if (L[i].targetable() && !flying(L[i]) && L[i].arrive == ARRIVE_ROAD && groundDist(L[i].pos, pos) < 40) { foe = i; break; }   // (before it would be held, at 34)
  if (foe < 0) return;
  const Vector2 fp = L[foe].pos;
  if (id == HERO_CORVIN) {   // Fall Back Leap: 40 px away from it, still shooting
    const Vector2 away = groundDir(fp, pos);
    for (float turn : { 0.0f, 0.6f, -0.6f, 1.2f, -1.2f }) {
      const float c = std::cos(turn), s = std::sin(turn);
      const Vector2 g{ away.x * c - away.y * K * s, (away.x * s + away.y * K * c) / K };
      const Vector2 to = Vector2Add(pos, Vector2Scale(g, 40));
      if (!standable(to)) continue;
      leapFrom = pos; leapTo = to; leapT = 0; leapCd = 5; held.clear();
      if (std::getenv("EW_BRAINLOG")) std::printf("reflex %s: leap back\n", heroDef(id).name);
      fx.footDust(pos);
      return;
    }
    return;
  }
  // Ottilie: Hearth Ring: fire bursts at her feet, and she blinks back to her post
  for (int i = 0; i < (int)L.size(); i++)
    if (L[i].targetable() && !flying(L[i]) && groundDist(L[i].pos, pos) < 50) { strike(E, fx, i, damage() * 1.2f, Hit::Fire); E.burnStack(i, 6 + level, 2.5f); }
  fx.coalBurst(pos, 50, 0.8f); fx.dustRing(pos, 40, true);
  Vector2 to = post;
  if (groundDist(post, fp) < 60) { to = Vector2Add(post, Vector2Scale(groundDir(fp, post), 50)); if (!standable(to)) to = post; }
  fx.flare(pos, 20, 1, 10);
  pos = to; held.clear(); ringCd = 8; castFlash = 0.7f;
  if (std::getenv("EW_BRAINLOG")) std::printf("reflex %s: hearth ring\n", heroDef(id).name);
  fx.flare(pos, 20, 1, 10);
}

// ---------------------------------------------------------------- skills: evaluators

void Heroes::evalSkills(const Enemies& E) {
  const auto& L = E.all();
  for (int k = 0; k < 3; k++) { brain.skillValue[k] = 0; brain.skillTarget[k] = 0; }
  auto ready = [&](int k) { return knows(k) && (k == 0 ? skillCd : k == 1 ? cd2 : cd3) <= 0; };
  auto mortarCovers = [&](Vector2 p) {
    if (towers) for (const Tower& t : towers->list) if (t.type == TW_MORTAR && t.sinking < 0 && groundDist(t.pos, p) < towerRange(t)) return true;
    return false;
  };
  if (id == HERO_MAREN) {
    if (ready(0)) {   // Lantern Flare
      const float r = 95.0f * (rank >= 5 ? 1.3f : aide ? 0.75f : 1.0f);
      int n = 0; bool big = false; float leakIn = 0;
      for (const Seen& s : brain.seen) {
        const int i = E.find(s.id);
        if (i < 0 || groundDist(L[i].pos, pos) > r) continue;
        const bool fly = flying(L[i]);
        if (fly) continue;
        n++; if (boss(L[i])) big = true;
        if (!fly && L[i].heldT <= 0.05f) leakIn = std::max(leakIn, s.danger);
      }
      float v = std::min(1.0f, n / (rank >= 5 ? 5.0f : 3.5f)) * 0.7f;
      if (!held.empty() && brain.self > 0.6f) v += 0.6f;   // a held foe is about to fell her
      v += std::min(1.0f, leakIn) * 0.5f;                   // a stun saves a leak
      if (big) v += 0.5f;
      if (rank >= 5 && !big && n < 4 && brain.self < 0.6f) v *= 0.6f;   // saved for the boss or the biggest pack
      brain.skillValue[0] = n > 0 ? v : 0;
    }
    if (ready(1) && wardT <= 0) {   // Lamp Ward: where the most foes will walk through the most fire
      float best = 0; Vector2 at{};
      for (int r = 0; r < (int)brain.cover.size(); r++)
        for (int k = 0; k < (int)brain.cover[r].size(); k++) {
          Vector2 p; if (!E.routePoint(r, k * 40.0f, p) || groundDist(p, post) > leash() + 80) continue;
          float footfall = 0;
          for (const Seen& s : brain.seen) {
            const int i = E.find(s.id);
            if (i < 0 || flying(L[i])) continue;
            for (float t = 0.5f; t <= 6; t += 0.5f) if (groundDist(E.predict(i, t), p) < 62) footfall += 0.5f;
          }
          const float value = footfall * (brain.cover[r][k] + 15);
          if (value > best) { best = value; at = p; }
        }
      brain.skillSpot[1] = at;
      brain.skillValue[1] = 1 - std::exp(-best / 320.0f);   // ~8 foe-seconds in 25 dps of fire: worth it
    }
  } else if (id == HERO_CORVIN) {
    if (ready(0)) {
      if (rank < 5) {   // Hail of Shafts: worth it with a few in reach (flyers count double)
        float n = 0;
        for (const Enemy& e : L) if (e.targetable() && groundDist(e.pos, pos) < reach() * 1.1f) n += flying(e) ? 2 : 1;
        brain.skillValue[0] = n >= 2 ? std::min(1.0f, n / 4) * 0.7f : 0;
      } else {   // Rain of the Long Grass: a stretch of road where a pack is entering the towers' fire
        float best = 0; Vector2 at{};
        for (int r = 0; r < (int)brain.cover.size(); r++)
          for (int k = 0; k < (int)brain.cover[r].size(); k++) {
            Vector2 p; if (!E.routePoint(r, k * 40.0f, p) || groundDist(p, pos) > reach()) continue;
            float n = 0; for (const Enemy& e : L) if (e.targetable() && groundDist(e.pos, p) < 60) n++;
            n *= brain.cover[r][k] > 0 ? 1.3f : 0.8f;
            if (n > best) { best = n; at = p; }
          }
        brain.skillSpot[0] = at;
        brain.skillValue[0] = best >= 2.0f ? std::min(1.0f, best / 4) * 0.85f : 0;
      }
    }
    if (ready(1)) {   // Pinning Shot: a Charger before it charges, a Shade as it fades in, else the worst leaker
      float best = 0; uint32_t who = 0;
      for (const Seen& s : brain.seen) {
        const int i = E.find(s.id);
        if (i < 0 || flying(L[i]) || !L[i].targetable() || L[i].stunT > 0 || groundDist(L[i].pos, pos) > reach()) continue;
        const Trait tr = enemyDef(L[i].kind).trait;
        float v = tr == Trait::Charge ? 0.8f : tr == Trait::Phase ? 0.7f : 0;
        v = std::max(v, std::min(1.0f, s.danger) * 0.8f * std::clamp(enemyDef(L[i].kind).speed / 40.0f, 0.7f, 1.4f));
        if (v > best) { best = v; who = s.id; }
      }
      brain.skillTarget[1] = who;
      brain.skillValue[1] = best > 0.4f ? best : 0;
    }
  } else if (id == HERO_OTTILIE) {
    if (ready(0)) {   // Ember Rain on the thickest knot (rank 5: on the knot her Firewall holds)
      int most = 0; Vector2 at{}; bool big = false;
      for (const Enemy& e : L) {
        if (!e.targetable() || flying(e) || groundDist(e.pos, pos) > reach() * 1.3f) continue;
        int n = 0; for (const Enemy& o : L) if (o.targetable() && !flying(o) && groundDist(o.pos, e.pos) < 60) n++;
        if (n > most) { most = n; at = e.pos; big = boss(e); }
      }
      float v = most >= 3 ? std::min(1.0f, most / 5.0f) * 0.85f + (big ? 0.2f : 0) : 0;
      if (rank >= 5 && wallT > 0) {
        const Vector2 c = Vector2Lerp(wallA, wallB, 0.5f);
        int n = 0; for (const Enemy& o : L) if (o.targetable() && !flying(o) && groundDist(o.pos, c) < 70) n++;
        if (n >= 2) { at = c; v = std::min(1.0f, n / 5.0f) * 0.85f + 0.4f; }
      }
      brain.skillSpot[0] = at; brain.skillValue[0] = v;
    }
    if (ready(1)) {   // Firewall: across the road just ahead of the leading pack, best inside the mortar's reach
      float best = 0; Vector2 at{}, dir{};
      for (int i = 0; i < (int)L.size(); i++) {
        if (!L[i].targetable() || flying(L[i]) || L[i].arrive != ARRIVE_ROAD || groundDist(L[i].pos, pos) > reach() * 1.2f) continue;
        const Vector2 spot = E.predict(i, 2.0f);
        if (groundDist(spot, pos) > reach() * 1.2f) continue;
        int n = 0;
        for (int j = 0; j < (int)L.size(); j++) {
          if (!L[j].targetable() || flying(L[j])) continue;
          for (float t = 2; t <= 4; t += 0.5f) if (groundDist(E.predict(j, t), spot) < 40) { n++; break; }
        }
        const float value = n * (mortarCovers(spot) ? 1.5f : 1.0f);
        if (value > best) {
          best = value; at = spot;
          const Vector2 a = E.predict(i, 1.8f), b = E.predict(i, 2.2f);
          const Vector2 g = groundDir(a, b);   // across the road: the walking direction turned a quarter
          dir = { -g.y * K, g.x / K };
        }
      }
      brain.skillSpot[1] = at; brain.skillDir[1] = dir;
      brain.skillValue[1] = best >= 3 ? std::min(1.0f, best / 6) * 0.85f : 0;
    }
  } else {   // Gorran
    if (ready(0)) {   // Ground Slam
      int n = 0; float leakIn = 0;
      for (const Seen& s : brain.seen) {
        const int i = E.find(s.id);
        if (i < 0 || flying(L[i]) || groundDist(L[i].pos, pos) > (aide ? 60 : 85)) continue;
        n++; if (L[i].heldT <= 0.05f) leakIn = std::max(leakIn, s.danger);
      }
      float v = std::min(1.0f, n / 3.5f) * 0.7f + std::min(1.0f, leakIn) * 0.4f;
      if (held.size() >= 2 && brain.self > 0.5f) v += 0.5f;
      brain.skillValue[0] = n > 0 ? v : 0;
    }
    if (ready(1)) {   // Earthsplitter: down the road's length, through the most foes in a line
      int most = 0; Vector2 dir{};
      for (const Enemy& e : L) {
        if (!e.targetable() || flying(e) || groundDist(e.pos, pos) > 150 || groundDist(e.pos, pos) < 8) continue;
        const Vector2 g = groundDir(pos, e.pos), end = Vector2Add(pos, Vector2Scale(g, 150));
        int n = 0; for (const Enemy& o : L) if (o.targetable() && !flying(o) && segDist(o.pos, pos, end) < 18) n++;
        if (n > most) { most = n; dir = g; }
      }
      brain.skillDir[1] = dir;
      brain.skillValue[1] = most >= 2 ? 0.7f + std::min(1.0f, most / 5.0f) * 0.3f : 0;   // two in a line is worth it (it beats holding)
    }
    if (ready(2)) {   // Mountain's Hold: a pack made to stand and face him, best under the mortar
      int n = 0;
      for (const Enemy& e : L) if (e.targetable() && !flying(e) && e.heldT <= 0.05f && groundDist(e.pos, pos) < 90) n++;
      brain.skillValue[2] = n >= 3 ? 0.5f + std::min(1.0f, n / 6.0f) * 0.4f + (mortarCovers(pos) ? 0.3f : 0) : 0;
    }
  }
}

// ---------------------------------------------------------------- skills: casting

void Heroes::flare(Enemies& E, Particles& fx) {   // Lantern Flare: stuns all round her
  const auto& L = E.all();
  const float r = 95.0f * (rank >= 5 ? 1.3f : aide ? 0.75f : 1.0f);   // the assistant's lantern is smaller
  for (int i = 0; i < (int)L.size(); i++) {
    if (!L[i].targetable() || flying(L[i]) || groundDist(L[i].pos, pos) > r) continue;
    E.stun(i, aide ? 1.5f : 2.0f); strike(E, fx, i, (8 + 2.0f * level) * (aide ? AIDE_SHARE : 1.0f), Hit::Blunt);
  }
  fx.dustRing(pos, r * 0.63f, true);
  castT = 0; castFlash = 1;
}

void Heroes::cast(int k, Enemies& E, Particles& fx) {
  const auto& L = E.all();
  const HeroDef& d = heroDef(id);
  if (k == 0) skillCd = skillMax(); else if (k == 1) cd2 = cdMax(1); else cd3 = cdMax(2);
  castT = 0; castFlash = k == 0 ? 1.0f : 0.6f;
  {   // each skill's own sound
    static const char* S[4][3] = { { "flare", "ward", "lastlight" }, { "hail", "pin", "longgrass" }, { "emberrain", "firewall", "phoenix" }, { "slam", "earth", "mountain" } };
    const char* s = id == HERO_CORVIN && k == 0 && rank >= 5 ? "longgrass" : S[std::clamp(id, 0, 3)][std::clamp(k, 0, 2)];
    sfx(s, 1, 0.9f);
  }
  if (id == HERO_MAREN) {
    if (k == 0) flare(E, fx);
    else {   // Lamp Ward: no shake, a soft golden bloom where the lantern stands
      wardAt = brain.skillSpot[1]; wardT = 6; fx.dustRing(wardAt, 24, true);
      for (int n = 0; n < 3; n++) fx.flare(wardAt, 10 + n * 14, 1, 10 - n * 2);
      impact(0, 0);
    }
  } else if (id == HERO_CORVIN) {
    if (k == 0 && rank < 5) {   // Hail of Shafts: five arrows among the foes in reach
      std::vector<int> in;
      for (int i = 0; i < (int)L.size(); i++) if (L[i].targetable() && groundDist(L[i].pos, pos) < reach() * 1.1f) in.push_back(i);
      for (int n = 0; n < (aide ? 3 : 5) && !in.empty(); n++) {
        const int i = in[(n * 7 + (int)(anim * 13)) % in.size()];
        shots.push_back({ pos, L[i].pos, 30, -0.06f * n, 0.38f, L[i].id, damage() * 0.9f, 0 });
      }
    } else if (k == 0) {   // a 3 s volley on that stretch: no shake, a quiet green call
      volleyAt = brain.skillSpot[0]; volleyLeft = 15; volleyT = 0;
      impact(0, 0);
    }
    else {   // Pinning Shot: a heavy arrow that roots and opens a wound
      const int i = E.find(brain.skillTarget[1]);
      if (i >= 0) shots.push_back({ pos, L[i].pos, 30, 0, 0.34f, L[i].id, damage() * 1.6f, 0, false, 1 });
      impact(2.0f, 110);   // a sharp little jolt, like a bowstring
    }
  } else if (id == HERO_OTTILIE) {
    if (k == 0) { rainAt = brain.skillSpot[0]; rainLeft = rank >= 5 ? 18 : aide ? 5 : 9; rainT = 0; }   // rank 5: it falls twice
    else {
      const Vector2 c = brain.skillSpot[1], dir = brain.skillDir[1];
      wallA = Vector2Add(c, Vector2Scale(dir, 36)); wallB = Vector2Subtract(c, Vector2Scale(dir, 36));
      wallT = 5; wallTick = 0;
      fx.coalBurst(c, 36, 0.6f); fx.coalBurst(wallA, 20, 0.4f); fx.coalBurst(wallB, 20, 0.4f);
      impact(3.0f, 85);   // a hot, quick shake
      flashCol = { 255, 140, 60, 255 };
    }
  } else {   // Gorran
    if (k == 0) {   // Ground Slam (rank 5: it shakes flyers out of their glide too)
      const float r = aide ? 60.0f : 85.0f;   // the assistant's slam is smaller
      for (int i = 0; i < (int)L.size(); i++) {
        if (!L[i].targetable() || groundDist(L[i].pos, pos) > r) continue;
        if (flying(L[i])) { if (rank >= 5) { E.slowDown(i, 0.9f, 1.5f); strike(E, fx, i, damage(), Hit::Blunt); } continue; }
        E.stun(i, aide ? 0.8f : 1.2f); strike(E, fx, i, damage() * 1.8f, Hit::Blunt);
      }
      fx.dustRing(pos, r * 0.82f, false); fx.dustRing(pos, r * 0.47f, true);
    } else if (k == 1) {   // Earthsplitter: a fissure down the road; the cracked ground slows for 4 s
      crackA = pos; crackB = Vector2Add(pos, Vector2Scale(brain.skillDir[1], 150)); crackT = 4;
      for (int i = 0; i < (int)L.size(); i++)
        if (L[i].targetable() && !flying(L[i]) && segDist(L[i].pos, crackA, crackB) < 18) { E.stun(i, 1.0f); strike(E, fx, i, damage() * 1.5f, Hit::Blunt); }
      for (int n = 1; n <= 6; n++) fx.dustRing(Vector2Lerp(crackA, crackB, n / 6.0f), 10 + n, n % 2 == 0);
      for (int n = 1; n <= 8; n++) fx.footDust(Vector2Lerp(crackA, crackB, n / 8.0f));
      impact(7.0f, 26);   // the ground heaves: a heavy, slow rumble
      flashCol = { 200, 170, 120, 255 };
    } else {   // Mountain's Hold: every ground foe near stands and turns on him
      for (int i = 0; i < (int)L.size(); i++)
        if (L[i].targetable() && !flying(L[i]) && groundDist(L[i].pos, pos) < 90) E.taunt(i, pos, 3);
      fx.dustRing(pos, 60, true); fx.dustRing(pos, 30, false); fx.dustRing(pos, 90, false);
      impact(9.0f, 18);   // the deepest rumble: the hill itself stands
      flashCol = { 220, 210, 190, 255 };
    }
  }
  (void)d;
}

// ---------------------------------------------------------------- what lingers

void Heroes::effects(float dt, Enemies& E, Particles& fx) {
  const auto& L = E.all();
  if (wardT > 0) {   // Lamp Ward: foes in its light slow, and towers strike them harder
    wardT -= dt;
    for (int i = 0; i < (int)L.size(); i++)
      if (L[i].targetable() && !flying(L[i]) && groundDist(L[i].pos, wardAt) < 62) { E.slowDown(i, 0.3f, 0.25f); E.expose(i, 0.25f); }
    if (rnd() < dt * 6) fx.flare({ wardAt.x + (rnd() - 0.5f) * 60, wardAt.y + (rnd() - 0.5f) * 40 }, 6 + rnd() * 20, 1, 2);
  }
  if (wallT > 0) {   // Firewall: what walks through it burns
    wallT -= dt;
    if ((wallTick -= dt) <= 0) {
      wallTick = 0.25f;
      for (int i = 0; i < (int)L.size(); i++)
        if (L[i].targetable() && !flying(L[i]) && segDist(L[i].pos, wallA, wallB) < 14) { strike(E, fx, i, damage() * 0.2f, Hit::Fire); E.burnStack(i, 6 + level, 2); }
    }
    for (int n = 0; n < 3; n++) if (rnd() < dt * 14) fx.flare(Vector2Lerp(wallA, wallB, rnd()), rnd() * 8, 1, 3 + rnd() * 3);
  }
  if (crackT > 0) {   // the cracked ground slows
    crackT -= dt;
    for (int i = 0; i < (int)L.size(); i++)
      if (L[i].targetable() && !flying(L[i]) && segDist(L[i].pos, crackA, crackB) < 16) E.slowDown(i, 0.4f, 0.3f);
    if (rnd() < dt * 5) fx.footDust(Vector2Lerp(crackA, crackB, rnd()));
  }
  if (aide) return;   // (the hero alone handles Kindling)
  E.kindling = id == HERO_OTTILIE && rank >= 5 && active;   // Kindling (V): a burning foe that dies sets its neighbours burning
  for (const Vector2 p : E.kindled) {
    for (int i = 0; i < (int)L.size(); i++)
      if (L[i].targetable() && !flying(L[i]) && groundDist(L[i].pos, p) < 40) { E.burnStack(i, 6 + level, 2.5f); strike(E, fx, i, damage() * 0.4f, Hit::Fire); }
    fx.coalBurst(p, 26, 0.35f);
  }
  E.kindled.clear();
  if (volleyLeft > 0 && (volleyT -= dt) <= 0) {   // Rain of the Long Grass: arrows falling along the road
    volleyT = 0.2f; volleyLeft--;
    const float a = rnd() * TAU_, r = std::sqrt(rnd()) * 55;
    const Vector2 to = { volleyAt.x + std::cos(a) * r, volleyAt.y + std::sin(a) * r / K };
    shots.push_back({ { to.x + 30, to.y }, to, 200, 0, 0.45f, 0, damage() * 0.9f, 0, true });
  }
}

void Heroes::impact(float kick, float hz) {
  if (kick > shake) { shake = kick; shakeHz = hz; }
  castFlash = 1.4f; flashCol = { 255, 217, 140, 255 };
}

bool Heroes::survive(Enemies& E, Particles& fx) {
  if (rank < 5 || lastLightUsed) return false;
  if (id == HERO_MAREN) {   // Last Light: she stays standing, flares and mends
    lastLightUsed = true; hp = maxHp * 0.4f; invulnT = 3;
    sfx("lastlight", 1, 0.95f);
    flare(E, fx); levelFlash = 1.2f;
    fx.flare(pos, 40, 1, 16); fx.flare(pos, 70, 1, 12);
    impact(3.0f, 40);   // a bright white-gold flash, a soft lift
    flashCol = { 255, 244, 210, 255 }; castFlash = 2.2f;
    return true;
  }
  if (id == HERO_OTTILIE) {   // Phoenix Cinder: she bursts into a firebird and rises at once, scorching all round
    const auto& L = E.all();
    lastLightUsed = true; hp = maxHp * 0.5f; invulnT = 2; held.clear();
    sfx("phoenix", 1, 0.95f);
    if (std::getenv("EW_BRAINLOG")) std::printf("reflex %s: phoenix cinder\n", heroDef(id).name);
    for (int i = 0; i < (int)L.size(); i++)
      if (L[i].targetable() && !flying(L[i]) && groundDist(L[i].pos, pos) < 80) { strike(E, fx, i, damage() * 2, Hit::Fire); E.burnStack(i, 6 + level, 3); }
    fx.coalBurst(pos, 80, 1.0f); fx.flare(pos, 30, 1, 18); fx.flare(pos, 55, 1, 14);
    castT = 0;
    impact(7.0f, 70);   // a fiery burst
    flashCol = { 255, 110, 50, 255 }; castFlash = 2.4f;
    return true;
  }
  return false;
}

} // namespace ew
