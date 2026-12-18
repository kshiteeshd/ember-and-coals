#include "game/heroes/heroes.h"
#include "game/sound.h"
#include "engine/render/renderer.h"
#include "game/fx/particles.h"
#include "game/towers/tower_art.h"
#include "game/world/world_view.h"
#include "game/world/map.h"
#include "game/ui/theme.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <queue>
#include <cstdio>
#include <cstdlib>

namespace ew {

namespace {
constexpr float TAU_ = 6.2831853f;
float yawOfV(Vector2 v) { return std::atan2(v.x, v.y * (64.0f / 44.0f)); }   // 0 = toward the camera
int dirOf(float yaw) { return ((int)std::lround(yaw / (TAU_ / 16)) % 16 + 16) % 16; }
float wrap(float a) { while (a > PI) a -= TAU_; while (a < -PI) a += TAU_; return a; }
constexpr float HERO_H = 46;          // world px, foot to head (the bar sits above)
constexpr float SWING = 0.36f;        // a blow: wind-up, strike, recover
constexpr float RUN = 1.7f;           // running to an order: this much faster than its walk
constexpr float CELL = 16;            // the path grid (world px)
}

bool Heroes::standable(Vector2 p) const {
  if (!map) return true;
  if (p.x < 12 || p.y < 12 || p.x > map->W - 12 || p.y > map->H - 12) return false;
  if (map->roadDist(p) < 14) return true;   // roads (and their bridges) are always ground to stand on
  return map->wetDist(p) > 6 && map->pondDist(p) > 1.08f && !map->cliffAt(p);
}

// The way to `to`: straight if nothing is in the way, else A* over a coarse grid of standable
// cells, pulled tight (a point is dropped while the next one can be seen past it).
void Heroes::planPath(Vector2 to) {
  path.clear();
  auto clear = [&](Vector2 a, Vector2 b) {
    const float d = Vector2Distance(a, b); const int n = std::max(1, (int)(d / 6));
    for (int i = 1; i <= n; i++) if (!standable(Vector2Lerp(a, b, (float)i / n))) return false;
    return true;
  };
  if (!map || clear(pos, to)) { path.push_back(to); return; }
  if (walkGrid.empty()) {   // built once a level (the ground doesn't change in play)
    gw = (int)(map->W / CELL) + 1; gh = (int)(map->H / CELL) + 1;
    walkGrid.assign((size_t)gw * gh, 0);
    for (int y = 0; y < gh; y++) for (int x = 0; x < gw; x++) walkGrid[(size_t)y * gw + x] = standable({ (x + 0.5f) * CELL, (y + 0.5f) * CELL }) ? 1 : 0;
  }
  auto cellOf = [&](Vector2 p) { return std::clamp((int)(p.y / CELL), 0, gh - 1) * gw + std::clamp((int)(p.x / CELL), 0, gw - 1); };
  auto centre = [&](int c) { return Vector2{ (c % gw + 0.5f) * CELL, (c / gw + 0.5f) * CELL }; };
  const int s = cellOf(pos), g = cellOf(to);
  std::vector<float> cost(walkGrid.size(), 1e30f); std::vector<int> from(walkGrid.size(), -1);
  using Q = std::pair<float, int>;
  std::priority_queue<Q, std::vector<Q>, std::greater<Q>> open;
  cost[s] = 0; open.push({ 0, s });
  while (!open.empty()) {
    const auto [f, c] = open.top(); open.pop();
    if (c == g) break;
    const int cx = c % gw, cy = c / gw;
    for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
      if (!dx && !dy) continue;
      const int nx = cx + dx, ny = cy + dy;
      if (nx < 0 || ny < 0 || nx >= gw || ny >= gh) continue;
      const int n = ny * gw + nx;
      if (!walkGrid[n] && n != g) continue;
      const float nc = cost[c] + (dx && dy ? 1.414f : 1.0f);
      if (nc >= cost[n]) continue;
      cost[n] = nc; from[n] = c;
      const Vector2 a = centre(n), b = centre(g);
      open.push({ nc + std::hypot((a.x - b.x) / CELL, (a.y - b.y) / CELL), n });
    }
  }
  if (from[g] < 0) { path.push_back(to); return; }   // no way round: straight on
  std::vector<Vector2> raw = { to };
  for (int c = from[g]; c >= 0 && c != s; c = from[c]) raw.push_back(centre(c));
  std::reverse(raw.begin(), raw.end());
  Vector2 at = pos;   // pulled tight
  for (size_t i = 0; i < raw.size();) {
    size_t j = i;
    while (j + 1 < raw.size() && clear(at, raw[j + 1])) j++;
    path.push_back(raw[j]); at = raw[j]; i = j + 1;
  }
}

float Heroes::damage() const { return heroRankDamage(id, up) * (aide ? AIDE_SHARE : 1.0f) * (1 + 0.08f * (level - 1)); }
float Heroes::skillMax() const { return heroDef(id).skillCd * (rank >= 5 ? 0.85f : 1.0f); }
float Heroes::respawnMax() const { return aide ? 20.0f : 16.0f; }
float Heroes::rateMul() const { return (rank >= 5 ? 0.9f : 1.0f) * (hasteT > 0 ? 0.8f : 1.0f); }

void Heroes::begin(int h, Vector2 at, bool asAide, int upgrades) {
  clear(); walkGrid.clear(); path.clear(); markT = 0;
  active = true; id = h; pos = post = at; yaw = 0; anim = 0; aide = asAide;
  up = std::clamp(upgrades >= 0 ? upgrades : meta().heroUp[h], 0, UP_STEPS);
  if (const char* r = std::getenv("EW_HERORANK"); r && upgrades < 0) up = std::clamp(std::atoi(r), 0, UP_STEPS);   // dev: 0..5 upgrades
  rank = aide ? 0 : up;
  level = 1; xp = 0; hasteT = 0;
  maxHp = hp = heroRankHp(h, up) * (aide ? AIDE_SHARE : 1.0f) * (1 + 0.09f * (level - 1));
  brain = Brain{}; combo = 0; incomingDps = blowAcc = invulnT = 0; lastLightUsed = false; wardT = 0;
  cd2 = 8; cd3 = 10; shotN = 0; markId = 0; leapCd = ringCd = chargeCd = barkCd = barkT = 0; leapT = -1; charging = false;
  volleyLeft = 0; wallT = crackT = 0;
  brainView = brainView || std::getenv("EW_BRAIN") != nullptr;
  respawnT = 0; skillCd = skillMax() * 0.5f; atkCd = 0; atkT = castT = -1; walking = false;
  petBegin();
}

void Heroes::order(Vector2 to) {
  if (!active || down()) return;
  if (!standable(to)) {   // water, a cliff face, the edge: the nearest ground it can stand on
    bool found = false;
    for (float r = 8; r < 240 && !found; r += 8)
      for (int k = 0; k < 24 && !found; k++) {
        const float a = k / 24.0f * TAU_;
        const Vector2 p = { to.x + std::cos(a) * r, to.y + std::sin(a) * r * (TH / TW) };
        if (standable(p)) { to = p; found = true; }
      }
    if (!found) return;
  }
  goal = to; walking = true; held.clear(); target = 0;
  markAt = to; markT = 0.5f;
  planPath(to);
  brain.move = Move::Hold; brain.commitT = 0; brain.lean = { 0, 0 };
}

bool Heroes::hit(Vector2 w) const {
  if (!active || down()) return false;
  return std::abs(w.x - pos.x) < 20 * scale() && w.y > pos.y - HERO_H * scale() - 8 && w.y < pos.y + 10;
}

void Heroes::sfx(const char* ev, int variants, float vol) const {
  static const char* N[] = { "maren", "corvin", "ottilie", "gorran" };
  char b[48]; std::snprintf(b, sizeof(b), "hero_%s_%s", N[std::clamp(id, 0, 3)], ev);
  sound::playVarEx(b, variants, vol * (aide ? 0.7f : 1.0f), sound::panOf(pos.x), aide ? 1.06f : 1.0f, 0.06f, nullptr);
}

void Heroes::petSfx(const char* ev, int variants, float vol) const {
  static const char* N[] = { "lion", "wolf", "parrot", "armadillo" };
  char b[48]; std::snprintf(b, sizeof(b), "pet_%s_%s", N[std::clamp(id, 0, 3)], ev);
  sound::playVarEx(b, variants, vol, sound::panOf(pet.pos.x), 1.0f, 0.06f, nullptr);
}

void Heroes::gainXp(float x, Particles& fx) {
  if (level >= HERO_MAX_LEVEL) return;
  xp += x;
  while (level < HERO_MAX_LEVEL && xp >= heroXpFor(level)) {
    xp -= heroXpFor(level); level++;
    const float k = (1 + 0.09f * (level - 1)) / (1 + 0.09f * (level - 2));
    maxHp *= k; hp = std::min(maxHp, hp * k + maxHp * 0.3f);
    levelFlash = 1.2f;
    fx.dustRing(pos, 22, true);
  }
}

void Heroes::strike(Enemies& E, Particles& fx, int i, float dmg, Hit hit) {
  if (i < 0) return;
  const Enemy& e = E.all()[i];
  const float hpBefore = e.hp;
  E.heroBlow = true; E.damage(i, dmg, pos, 0, hit); E.heroBlow = false;
  gainXp(std::min(dmg, std::max(0.0f, hpBefore)) * 0.45f, fx);
}

void Heroes::update(float dt, Enemies& E, Particles& fx) {
  if (!active) return;
  const HeroDef& d = heroDef(id);
  const auto& L = E.all();
  levelFlash = std::max(0.0f, levelFlash - dt); castFlash = std::max(0.0f, castFlash - dt * 1.5f);
  markT = std::max(0.0f, markT - dt);
  for (float* c : { &cd2, &cd3, &invulnT, &leapCd, &ringCd, &chargeCd, &barkCd, &barkT, &hasteT }) *c = std::max(0.0f, *c - dt);
  effects(dt, E, fx);
  petUpdate(dt, E, fx);
  // shots in flight
  for (auto& s : shots) {
    s.t += dt;
    if (s.t < 0) continue;
    const int i = E.find(s.target);
    if (i >= 0 && !s.rain && !s.fixed) s.to = L[i].pos;
    const float u = std::clamp(s.t / s.T, 0.0f, 1.0f);
    if (s.kind == 1) {   // an ember: a trail of sparks
      const Vector2 g = Vector2Lerp(s.from, s.to, u);
      const float z = s.z0 * (1 - u) + (s.rain ? 0 : 20 * 4 * u * (1 - u));
      fx.flare(g, z, 1, 3);
    } else if (s.kind == 2) {   // the piercing shaft: through everything on its line, each once
      const Vector2 g = Vector2Lerp(s.from, s.to, u);
      for (int j = 0; j < (int)L.size(); j++)
        if (L[j].targetable() && groundDist(L[j].pos, g) < 14 && std::find(s.pierced.begin(), s.pierced.end(), L[j].id) == s.pierced.end()) {
          s.pierced.push_back(L[j].id); strike(E, fx, j, s.dmg, Hit::Pierce);
        }
    }
  }
  for (size_t k = 0; k < shots.size();) {
    Shot& s = shots[k];
    if (s.t < s.T) { k++; continue; }
    if (s.kind == 1) {   // ember burst: an area, setting them burning (it stacks); mod 3: the parrot's coal, smaller
      const float r = s.mod == 3 ? 24.0f : 38.0f;
      for (int i = 0; i < (int)L.size(); i++)
        if (L[i].targetable() && !enemyDef(L[i].kind).flying && groundDist(L[i].pos, s.to) < r) { strike(E, fx, i, s.dmg, Hit::Fire); E.burnStack(i, s.mod == 3 ? 4 + level * 0.5f : 6 + level, 2.5f); }
      fx.coalBurst(s.to, r * 0.8f, s.mod == 3 ? 0.3f : 0.45f);
    } else if (s.kind == 0 && s.rain) {   // a falling arrow: whatever is under it
      for (int i = 0; i < (int)L.size(); i++) if (L[i].targetable() && groundDist(L[i].pos, s.to) < 18) strike(E, fx, i, s.dmg, Hit::Pierce);
    } else if (s.kind == 0) {
      const int i = E.find(s.target);
      if (i >= 0 && L[i].targetable()) {
        strike(E, fx, i, s.dmg, Hit::Pierce);
        if (s.mod == 1) { E.stun(i, 2.0f); E.bleed(i, 4, 4); fx.dustRing(L[i].pos, 10, false); }   // pinned, and bleeding
        else if (s.mod == 2) E.bleed(i, 3, 3);                                                    // a crit opens a wound
      }
    }
    shots.erase(shots.begin() + k);
  }
  if (rainLeft > 0 && (rainT -= dt) <= 0) {   // Ember Rain: embers falling one after another
    rainT = 0.14f; rainLeft--;
    const float a = rainLeft * 2.4f, r = 10 + 30 * std::fmod(rainLeft * 0.37f, 1.0f);
    const Vector2 to = { rainAt.x + std::cos(a) * r, rainAt.y + std::sin(a) * r * 0.7f };
    shots.push_back({ { to.x - 40, to.y }, to, 220, 0, 0.5f, 0, damage() * 1.1f, 1, true });
  }
  // fallen: waits, then rises at its post
  if (down()) {
    respawnT -= dt;
    if (respawnT <= 0) { respawnT = 0; hp = maxHp; pos = post; fx.dustRing(pos, 24, true); sfx("respawn"); }
    return;
  }
  skillCd = std::max(0.0f, skillCd - dt);
  if (castT >= 0) { castT += dt; if (castT > 0.55f) castT = -1; }
  atkCd = std::max(0.0f, atkCd - dt);
  if (leapT >= 0) {   // Corvin in the air, leaping back
    leapT += dt;
    const float u = std::min(1.0f, leapT / 0.3f);
    pos = Vector2Lerp(leapFrom, leapTo, u);
    if (u >= 1) { leapT = -1; fx.footDust(pos); }
  }
  // held foes: drop the gone, the far and the flying; they hit back
  held.erase(std::remove_if(held.begin(), held.end(), [&](uint32_t idv) {
    const int i = E.find(idv);
    return i < 0 || !L[i].targetable() || enemyDef(L[i].kind).flying || groundDist(L[i].pos, post) > (d.ranged ? reach() : leash()) + 70;
  }), held.end());
  float incoming = 0; int fighting = 0;
  for (uint32_t idv : held) {
    const int i = E.find(idv);
    E.hold(i, pos);
    if (L[i].stunT <= 0) { incoming += enemyAttack(L[i].kind, L[i].tier); fighting++; }   // its Attack, on the health scale
  }
  const bool maren = id == HERO_MAREN, gorran = id == HERO_GORRAN;
  (void)fighting;
  if (gorran && rank >= 1 && !held.empty()) hp = std::min(maxHp, hp + maxHp * 0.015f * dt);   // Oak-hearted (I): mends while he holds
  if (invulnT > 0) incoming = 0;                                   // Last Light, Phoenix Cinder
  incomingDps = incoming;
  hp -= incoming * dt;
  if (incoming > 0) outOfFight = 0; else outOfFight += dt;
  if ((hurtCd -= dt) <= 0 && incoming > 0 && hp > 0) { sfx("hurt", 2, 0.75f); hurtCd = 2.4f + std::fmod(anim * 7.3f, 1.5f); }   // a grunt now and then, not every blow
  if (hp <= 0 && !survive(E, fx)) {   // it falls
    hp = 0; respawnT = respawnMax(); held.clear(); walking = false; atkT = -1; charging = false; leapT = -1;
    fx.dustRing(pos, 20, false);
    sfx("down", 1, 0.9f);
    return;
  }
  if (outOfFight > 3) hp = std::min(maxHp, hp + maxHp * 0.06f * dt);   // rests and mends
  if (brain.move == Move::FallBack && incoming <= 0) hp = std::min(maxHp, hp + maxHp * 0.08f * dt);   // fallen back: mends faster
  Vector2 moveTo = pos;
  bool moving = false;
  float pace = 1;
  if (walking) {   // under orders: runs there along its path, ignoring foes
    while (path.size() > 1 && groundDist(pos, path.front()) < 5) path.erase(path.begin());
    moveTo = path.empty() ? goal : path.front();
    pace = RUN;
    if (groundDist(pos, goal) < 4) { walking = false; post = goal; path.clear(); }
  } else if (leapT < 0) {
    think(dt, E, fx);    // the brain: what to do now
    reflexes(E, fx);     // what it does without thinking
    const Move mv = brain.move;
    // take on foes: melee heroes go out to meet them (up to `holds`); ranged heroes hold one that reaches them
    const int cap = mv == Move::FallBack ? 0 : holds();
    const float meet = d.ranged ? 34.0f : mv == Move::Return ? 0.0f : leash();
    bool chasing = false;
    if (mv == Move::Intercept) {   // cut off the foe that would get through: meet it where it will be
      const int i = E.find(brain.focus);
      if (i >= 0 && L[i].targetable() && L[i].heldT <= 0.05f && (int)held.size() < cap) {
        const float gd = groundDist(pos, L[i].pos);
        if (gorran && chargeCd <= 0 && gd < 120) charging = true;   // Charge: he rushes it
        const float t = gd / std::max(1.0f, d.speed * (charging ? 3.2f : 1.0f));
        Vector2 at = E.predict(i, std::min(t, 1.5f));
        const Vector2 off = Vector2Subtract(at, post);
        const float len = groundDist(at, post), lim = leash() + (charging ? 80 : 40);
        if (len > lim) at = Vector2Add(post, Vector2Scale(off, lim / len));
        if (gd < 26) {
          if (charging) { E.knockBack(i, 40); E.stun(i, 0.6f); strike(E, fx, i, damage() * 1.2f, Hit::Blunt); fx.dustRing(L[i].pos, 18, false); chargeCd = 10; charging = false; }
          held.push_back(L[i].id); E.hold(i, pos); brain.commitT = 0;
        } else { moveTo = at; chasing = true; if (charging) pace = 3.2f; }
      } else { brain.commitT = 0; charging = false; }
    }
    while ((int)held.size() < cap) {
      int best = -1; float bp = -1;
      for (int i = 0; i < (int)L.size(); i++) {
        const Enemy& e = L[i];
        if (!e.targetable() || enemyDef(e.kind).flying || e.arrive != ARRIVE_ROAD || e.heldT > 0.05f) continue;
        if (std::find(held.begin(), held.end(), e.id) != held.end()) continue;
        if (groundDist(e.pos, d.ranged ? pos : post) > meet) continue;
        const float pr = E.progress(i);
        if (pr > bp) { bp = pr; best = i; }
      }
      if (best < 0) break;
      held.push_back(L[best].id); E.hold(best, pos);
    }
    if (!held.empty()) {
      const int i = E.find(held[0]);
      const Vector2 ep = L[i].pos;
      const float side = ep.x < pos.x ? 14.0f : -14.0f;   // stand beside it, not in it
      const Vector2 spot = { ep.x + side, ep.y + 1 };
      if (!d.ranged && groundDist(pos, spot) > 5) moveTo = spot;
      yaw = wrap(yaw + wrap(yawOfV(Vector2Subtract(ep, pos)) - yaw) * std::min(1.0f, dt * 10));
    } else if (mv == Move::FallBack) moveTo = brain.retreat;
    else if (!chasing) {   // at its post (Maren leans toward where foes slipped past; Gorran stands where it is busiest)
      bool threat = false;   // ranged: not back into a foe's reach
      if (d.ranged) for (const Enemy& e : L) if (e.targetable() && !enemyDef(e.kind).flying && groundDist(e.pos, post) < 40) { threat = true; break; }
      const Vector2 stand = Vector2Add(post, brain.lean);
      if (!threat) {
        if (standable(stand)) { if (groundDist(pos, stand) > 4) moveTo = stand; }
        else if (groundDist(pos, post) > 4) moveTo = post;
      }
    }
    if (barkT > 0) moveTo = pos;   // Barkskin: rooted
    // attack
    int tgt = -1;
    if (!held.empty()) tgt = E.find(held[0]);
    else if (d.ranged) tgt = pickTarget(E);
    const bool close = tgt >= 0 && (d.ranged || groundDist(pos, L[tgt].pos) < 26);
    if (tgt >= 0 && d.ranged && held.empty()) yaw = wrap(yaw + wrap(yawOfV(Vector2Subtract(L[tgt].pos, pos)) - yaw) * std::min(1.0f, dt * 10));
    if (maren && tgt >= 0 && combo % 3 == 2 && held.size() > 1) {   // the shield goes to whichever held foe is about to break off
      float bp = -1;
      for (uint32_t idv : held) { const int i = E.find(idv); if (i >= 0 && E.progress(i) > bp) { bp = E.progress(i); tgt = i; } }
    }
    if (atkT < 0 && atkCd <= 0 && close && castT < 0 && mv != Move::FallBack) { atkT = 0; struck = false; target = L[tgt].id; atkCd = d.rate * rateMul(); }
  }
  if (atkT >= 0) {   // the blow lands a third of the way through the swing
    atkT += dt;
    if (!struck && atkT >= SWING * 0.4f) {
      struck = true;
      const int i = E.find(target);
      if (i >= 0) { if (d.ranged) loose(E, fx, i); else blow(E, fx, i); sfx("attack", 3, 0.6f); }
    }
    if (atkT > SWING) atkT = -1;
  }
  // walk (or run)
  const float dist = groundDist(pos, moveTo);
  const bool run = pace > 1;
  if (dist > 1.5f && castT < 0 && leapT < 0) {
    const float step = std::min(dist, d.speed * pace * dt);
    const Vector2 dv = Vector2Subtract(moveTo, pos);
    pos = Vector2Add(pos, Vector2Scale(dv, step / dist));
    if (atkT < 0 && held.empty()) yaw = wrap(yaw + wrap(yawOfV(dv) - yaw) * std::min(1.0f, dt * (run ? 16 : 12)));
    anim += step / (run ? 40.0f : 26.0f);   // a longer stride
    moving = true;
    if (run && (dustT -= dt) <= 0) { dustT = charging ? 0.08f : 0.16f; fx.footDust(pos); }   // dust kicked up
  } else if (!moving) anim += dt * 0.8f;
  walkingNow = moving; runningNow = moving && run;
}

void Heroes::submit(Renderer& R, const HeroArt& art, const TowerArt& ta, float t) const {
  if (!active || !art.ok) return;
  for (const Shot& s : shots) {   // arrows in flight (embers are particles): aimed, falling (nose down), the shaft (flat, low)
    if (s.kind == 1 || s.t < 0) continue;
    const float u = std::clamp(s.t / s.T, 0.0f, 1.0f);
    const Vector2 g = Vector2Lerp(s.from, s.to, u);
    const float z = s.kind == 2 ? s.z0 * (1 - u) + 16 * u : s.rain ? s.z0 * (1 - u) : s.z0 * (1 - u) + 12 * u + 24 * 4 * u * (1 - u);
    DrawItem p;
    p.sprite = ta.arrow + dirOf(yawOfV(Vector2Subtract(s.to, s.from))) * ARROW_PITCHES + (s.rain ? 0 : ARROW_PITCHES / 2);
    p.pos = { g.x, g.y - z + ARROW_MID * 2 }; p.lift = z; p.shadow = 0.4f;
    p.depth = depthAt(g.y) + 0.3f;
    R.draw(p);
  }
  petSubmit(R, art, t);
  if (down()) return;
  int frame;
  if (castT >= 0) frame = HF_CAST;
  else if (atkT >= 0) frame = HF_ATTACK + std::min(2, (int)(atkT / SWING * 3));
  else if (runningNow) frame = HF_RUN + ((int)std::floor(anim * 4) % 4 + 4) % 4;
  else if (walkingNow) frame = HF_WALK + ((int)std::floor(anim * 4) % 4 + 4) % 4;
  else frame = ((int)(t * 1.6f) % 2);
  DrawItem it;
  it.sprite = (aide ? art.aide[id] : art.first[id]) + dirOf(yaw) * HERO_FRAMES + frame;
  it.pos = pos; it.shadow = 1; it.contact = 9;
  if (leapT >= 0) { const float u = std::min(1.0f, leapT / 0.3f); it.lift = std::sin(u * PI) * 12; it.pos.y -= it.lift; }   // Corvin's leap
  if (runningNow) it.sway = -std::sin(yaw) * 2.5f;   // leans into the run (the top ahead of the feet)
  it.depth = depthAt(pos.y) + 0.2f;
  if (levelFlash > 0) it.tint = { 255, 246, (unsigned char)(200 + 55 * (1 - levelFlash / 1.2f)), 255 };
  R.draw(it);
  if (id == HERO_MAREN && wardT <= 0) R.light({ pos, aide ? 24.0f : 16.0f, aide ? 70.0f : 90.0f, { 1.0f, 0.78f, 0.45f, 1 }, 0.5f, false });   // her lantern (Pell's, on its pole)
  if (wardT > 0) {   // planted in the road: it glows, and gutters out at the end
    const float k = std::min(1.0f, wardT / 0.8f) * std::min(1.0f, (6 - wardT) / 0.3f + 0.2f);
    R.light({ wardAt, 14, 120, { 1.0f, 0.8f, 0.5f, 1 }, 0.9f * k, false });
  }
  if (id == HERO_OTTILIE) R.light({ pos, 40, 70, { 1.0f, 0.55f, 0.25f, 1 }, 0.45f, false });
  if (wallT > 0)   // the Firewall glows along its length
    for (int n = 0; n < 3; n++) R.light({ Vector2Lerp(wallA, wallB, 0.17f + n * 0.33f), 10, 70, { 1.0f, 0.5f, 0.2f, 1 }, 0.7f * std::min(1.0f, wallT / 0.6f), false });
  if (castFlash > 0) R.light({ pos, 30, 160 + 60 * (1 - std::min(1.0f, castFlash)), { flashCol.r / 255.0f, flashCol.g / 255.0f, flashCol.b / 255.0f, 1 }, 1.4f * castFlash, false });
}

void Heroes::drawOverlay(const Camera2D& cam, Vector2 mouse) const {
  if (!active) return;
  const float px = std::max(2.0f, std::round(cam.zoom * 2));
  const Vector2 foot = GetWorldToScreen2D(pos, cam);
  if (petReady() && pet.selected) {   // the companion's selection ring (the parrot's on the ground under her)
    const Vector2 f = GetWorldToScreen2D(pet.pos, cam);
    DrawEllipseLines((int)f.x, (int)f.y, 12 * cam.zoom, 5 * cam.zoom, { 255, 230, 170, 230 });
    DrawEllipseLines((int)f.x, (int)f.y, 13 * cam.zoom, 5.5f * cam.zoom, { 255, 230, 170, 120 });
  }
  if (pet.on && pet.markT > 0) {   // where you sent it
    const float u = 1 - pet.markT / 0.5f;
    const Vector2 g = GetWorldToScreen2D(pet.markAt, cam);
    DrawEllipseLines((int)g.x, (int)g.y, (6 + 10 * u) * cam.zoom, (2.5f + 4 * u) * cam.zoom, { 255, 230, 170, (unsigned char)(220 * (1 - u)) });
  }
  if (crackT > 0) {   // Earthsplitter's crack: a jagged dark seam down the road, lit along one lip; it closes as it fades
    const float a = std::min(1.0f, crackT / 1.2f), grow = std::min(1.0f, (4 - crackT) / 0.25f);
    const int N = 22;
    Vector2 prev = GetWorldToScreen2D(crackA, cam);
    for (int n = 1; n <= N; n++) {
      const float t = n / (float)N * grow;
      Vector2 w = Vector2Lerp(crackA, crackB, t);
      const Vector2 side = { -(crackB.y - crackA.y), crackB.x - crackA.x };
      const float jag = (n % 2 ? 1.0f : -1.0f) * (3 + 2 * std::sin(n * 2.3f)) * (n < N ? 1 : 0) / std::max(1.0f, Vector2Length(side));
      w = Vector2Add(w, Vector2Scale(side, jag));
      const Vector2 sp = GetWorldToScreen2D(w, cam);
      const float wd = (1.0f + 2.2f * std::sin(t * PI)) * cam.zoom;
      DrawLineEx({ prev.x, prev.y - cam.zoom }, { sp.x, sp.y - cam.zoom }, wd * 0.6f, { 236, 206, 160, (unsigned char)(150 * a) });   // the lit lip
      DrawLineEx(prev, sp, wd, { 46, 30, 24, (unsigned char)(230 * a) });
      prev = sp;
    }
  }
  if (down()) {   // a soft ring where it will rise, counting down
    const Vector2 p = GetWorldToScreen2D(post, cam);
    const float f = 1 - respawnT / respawnMax();
    DrawRing(p, 12 * cam.zoom, 14 * cam.zoom, -90, -90 + 360 * f, 40, { 255, 226, 170, 170 });
    ui::text(TextFormat("%d", (int)std::ceil(respawnT)), p.x, p.y - 8 * cam.zoom, 10, { 255, 236, 200, 220 }, 1);
    return;
  }
  (void)mouse;
  if (selected) {   // the selection ring at its feet (nothing follows the mouse)
    const float k = scale();
    DrawEllipseLines((int)foot.x, (int)foot.y, 15 * k * cam.zoom, 6 * k * cam.zoom, { 255, 230, 170, 230 });
    DrawEllipseLines((int)foot.x, (int)foot.y, 16 * k * cam.zoom, 6.6f * k * cam.zoom, { 255, 230, 170, 120 });
  }
  if (markT > 0) {   // where you sent it: a ring that blooms and fades
    const float u = 1 - markT / 0.5f;
    const Vector2 g = GetWorldToScreen2D(markAt, cam);
    const float rx = (6 + 10 * u) * cam.zoom;
    DrawEllipseLines((int)g.x, (int)g.y, rx, rx * 0.4f, { 255, 236, 200, (unsigned char)(220 * (1 - u)) });
    DrawEllipseLines((int)g.x, (int)g.y, rx * 0.55f, rx * 0.22f, { 255, 236, 200, (unsigned char)(150 * (1 - u)) });
  }
  if (wardT > 0) {   // the Lamp Ward's reach: a faint warm ring on the ground
    const Vector2 w = GetWorldToScreen2D(wardAt, cam);
    const float a = std::min(1.0f, wardT / 0.8f);
    DrawEllipseLines((int)w.x, (int)w.y, 62 * cam.zoom, 62 * (TH / TW) * cam.zoom, { 255, 220, 150, (unsigned char)(70 * a) });
  }
  if (brainView) {   // dev: the leash, the choice and its scores, the focus, each foe's danger
    const Vector2 p = GetWorldToScreen2D(post, cam);
    DrawEllipseLines((int)p.x, (int)p.y, leash() * cam.zoom, leash() * (TH / TW) * cam.zoom, { 160, 220, 255, 110 });
    const Vector2 hd = GetWorldToScreen2D({ pos.x, pos.y - HERO_H - 18 }, cam);
    int order[(int)Move::COUNT]; for (int m = 0; m < (int)Move::COUNT; m++) order[m] = m;
    std::sort(order, order + (int)Move::COUNT, [&](int a, int b) { return brain.score[a] > brain.score[b]; });
    ui::text(TextFormat("R%d  %s", rank, moveName(brain.move, id)), hd.x, hd.y - 44, 15, { 200, 236, 255, 240 }, 1);
    ui::text(TextFormat("%s %.2f  %s %.2f  %s %.2f", moveName((Move)order[0], id), brain.score[order[0]], moveName((Move)order[1], id), brain.score[order[1]], moveName((Move)order[2], id), brain.score[order[2]]), hd.x, hd.y - 26, 12, { 200, 236, 255, 200 }, 1);
    ui::text(TextFormat("leak %.2f  self %.2f  duty %.2f", brain.leak, brain.self, brain.duty), hd.x, hd.y - 10, 12, { 200, 236, 255, 170 }, 1);
    for (const Seen& s : brain.seen) {
      const Vector2 q = GetWorldToScreen2D({ s.at.x, s.at.y + 6 }, cam);
      const Color c = s.id == brain.focus ? Color{ 255, 120, 100, 240 } : Color{ 255, 230, 180, 170 };
      ui::text(TextFormat("%.2f", s.danger), q.x, q.y, 12, c, 1);
    }
  }
  if (pet.on && pet.downT <= 0 && id != HERO_OTTILIE && pet.hp < pet.maxHp - 0.5f) {   // the companion's, when hurt
    const Vector2 t = GetWorldToScreen2D({ pet.pos.x, pet.pos.y - 26 }, cam);
    const float x = std::round((t.x - 4 * px) / px) * px, y = std::round(t.y / px) * px, f = std::clamp(pet.hp / pet.maxHp, 0.0f, 1.0f);
    DrawRectangle((int)x, (int)y, (int)(8 * px), (int)std::max(2.0f, px * 0.75f), { 20, 14, 18, 120 });
    DrawRectangle((int)x, (int)y, (int)std::round(8 * px * f), (int)std::max(2.0f, px * 0.75f), { 236, 200, 120, 255 });
  }
  // health: a short line above its head, always shown, in the hero's colour
  const Vector2 top = GetWorldToScreen2D({ pos.x, pos.y - HERO_H * scale() - 8 }, cam);
  const int cells = aide ? 11 : 14;
  const float x0 = std::round((top.x - cells * px / 2) / px) * px, y0 = std::round(top.y / px) * px, h = std::max(3.0f, px);
  const float f = std::clamp(hp / maxHp, 0.0f, 1.0f);
  DrawRectangle((int)x0, (int)y0, (int)(cells * px), (int)h, { 20, 14, 18, 120 });
  DrawRectangle((int)x0, (int)y0, (int)std::round(cells * px * f), (int)h, f > 0.3f ? Color{ 150, 220, 120, 255 } : Color{ 230, 100, 80, 255 });
}

} // namespace ew
