// The companion (upgrade II): an animal at the hero's side. It follows the hero, fights near its
// post and has one move of its own on a timer. You don't command it.
//   Sunmane (Maren's lion): pounces on a foe slipping past and holds it; Roar: foes near flinch and slow.
//   Ash (Corvin's wolf): holds the foe that matters most, the one cornering Corvin first; bites bleed;
//     Howl: Corvin and Ash attack 25% faster for 4 s.
//   Pepper (Ottilie's parrot): circles over the knot she aims at, drops live coals, dives at flyers.
//     Nothing on the ground can reach her.
//   Pebble (Gorran's armadillo): holds one foe curled up like a little wall (70% less harm);
//     Millstone Roll: rolls down the road into a pack, the first three thrown back and stunned.
// When it falls it comes back beside the hero after 12 s. Design: docs/HERO_UPGRADES.md.
#include "game/heroes/heroes.h"
#include "game/sound.h"
#include "engine/render/renderer.h"
#include "game/fx/particles.h"
#include "game/world/world_view.h"
#include "game/world/map.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>

namespace ew {

namespace {
constexpr float TAU_ = 6.2831853f;
constexpr float K = TW / TH;
float yawOfV(Vector2 v) { return std::atan2(v.x, v.y * (64.0f / 44.0f)); }
int dirOf(float yaw) { return ((int)std::lround(yaw / (TAU_ / 16)) % 16 + 16) % 16; }
float wrapA(float a) { while (a > PI) a -= TAU_; while (a < -PI) a += TAU_; return a; }
struct PetDef { float hp, dmg, speed, rate, moveCd; };
const PetDef PD[HEROES] = {
  { 110, 9, 78, 0.8f, 12 },    // Sunmane
  { 70, 8, 92, 0.7f, 14 },     // Ash
  { 55, 6, 110, 0.9f, 2 },     // Pepper (her move: a coal every 2 s)
  { 190, 6, 58, 1.0f, 8 },     // Pebble
};
constexpr float BITE = 0.36f;  // an attack: the hit lands 40% through
bool flyer(const Enemy& e) { return enemyDef(e.kind).flying; }
}

float Heroes::petDamage() const { return PD[id].dmg * heroUpMul(up) * (1 + 0.08f * (level - 1)); }

void Heroes::petBegin() {
  pet = Pet{};
  pet.on = !aide && rank >= 2;
  if (!pet.on) return;
  pet.pos = { pos.x - 18, pos.y + 6 };
  pet.maxHp = pet.hp = PD[id].hp * heroUpMul(up);
  pet.moveCd = PD[id].moveCd * 0.4f;
  pet.z = id == HERO_OTTILIE ? 30 : 0;
}

void Heroes::petUpdate(float dt, Enemies& E, Particles& fx) {
  Pet& p = pet;
  if (!pet.on) return;
  const auto& L = E.all();
  const PetDef& d = PD[id];
  const bool parrot = id == HERO_OTTILIE, lion = id == HERO_MAREN, wolf = id == HERO_CORVIN, dillo = id == HERO_GORRAN;
  {   // it grows with the hero's level
    const float mh = d.hp * heroUpMul(up) * (1 + 0.09f * (level - 1));
    if (std::abs(mh - p.maxHp) > 0.01f) { p.hp *= mh / p.maxHp; p.maxHp = mh; }
  }
  p.atkCd -= dt; p.moveCd -= dt; p.dropCd -= dt;
  if (p.moveT >= 0 && (p.moveT += dt) > 0.7f) p.moveT = -1;
  const Vector2 hpos = down() ? post : pos;
  const Vector2 owner = p.posted ? p.post : hpos;   // what it guards: the spot you sent it to, else its hero
  const Vector2 home = p.posted ? p.post : Vector2{ hpos.x + (wolf ? 20.0f : -22.0f), hpos.y + 6 };
  if (p.markT > 0) p.markT -= dt;
  if (p.downT > 0) {
    if ((p.downT -= dt) <= 0) { p.downT = 0; p.hp = p.maxHp; p.posted = p.going = false; p.pos = { hpos.x + (wolf ? 20.0f : -22.0f), hpos.y + 6 }; fx.dustRing(p.pos, 14, true); }
    return;
  }
  p.moving = p.running = false;
  auto go = [&](Vector2 to, float speed) {
    const float dist = groundDist(p.pos, to);
    if (dist < 1.5f) return;
    const float step = std::min(dist, speed * dt);
    const Vector2 dv = Vector2Subtract(to, p.pos);
    p.pos = Vector2Add(p.pos, Vector2Scale(dv, step / dist));
    if (p.atkT < 0) p.yaw = wrapA(p.yaw + wrapA(yawOfV(dv) - p.yaw) * std::min(1.0f, dt * 12));
    p.anim += step / (speed > d.speed * 1.2f ? 30.0f : 20.0f);
    p.moving = true; p.running = speed > d.speed * 1.2f;
  };
  auto face = [&](Vector2 at) { p.yaw = wrapA(p.yaw + wrapA(yawOfV(Vector2Subtract(at, p.pos)) - p.yaw) * std::min(1.0f, dt * 12)); };
  // an attack in progress: the hit lands 40% through
  if (p.atkT >= 0) {
    const float was = p.atkT; p.atkT += dt;
    if (was < BITE * 0.4f && p.atkT >= BITE * 0.4f) {
      const int i = E.find(p.target);
      if (i >= 0 && L[i].targetable()) {
        strike(E, fx, i, petDamage() * (parrot && flyer(L[i]) ? 1.3f : 1.0f), parrot ? Hit::Pierce : dillo ? Hit::Blunt : Hit::Slash);
        if (parrot || dillo) petSfx("attack_2", 1, 0.6f); else petSfx("attack", 2, 0.6f);   // the parrot's dive, the armadillo's bump; bites and swipes
        if (wolf) E.bleed(i, 2.0f, 3.0f);
      }
    }
    if (p.atkT > BITE) p.atkT = -1;
  }
  auto bite = [&](int i) {
    if (p.atkCd > 0 || p.atkT >= 0) return;
    p.atkT = 0; p.target = L[i].id; p.atkCd = d.rate * (hasteT > 0 ? 0.8f : 1.0f);
  };
  auto freeFoe = [&](const Enemy& e) { return e.targetable() && !flyer(e) && e.arrive == ARRIVE_ROAD && e.heldT <= 0.05f; };

  if (parrot) {   // ---- Pepper: overhead, out of reach
    p.z = 30 + std::sin(p.anim * 0.7f) * 2.5f;
    int fly = -1; float fd = 1e9f;
    for (int i = 0; i < (int)L.size(); i++)
      if (L[i].targetable() && flyer(L[i]) && L[i].arrive != ARRIVE_SKY && groundDist(L[i].pos, owner) < reach()) { const float dd = groundDist(L[i].pos, p.pos); if (dd < fd) { fd = dd; fly = i; } }
    Vector2 c = owner; float r = 20;
    if (fly >= 0) { c = L[fly].pos; r = 10; }   // a dive at the flyer
    else if (const int t = pickTarget(E); t >= 0) { c = L[t].pos; r = 22; }
    p.circleA += dt * 2.4f;
    const Vector2 to = { c.x + std::cos(p.circleA) * r, c.y + std::sin(p.circleA) * r / K };
    const float dist = groundDist(p.pos, to);
    if (dist > 0.5f) {
      const float step = std::min(dist, d.speed * dt);
      const Vector2 dv = Vector2Subtract(to, p.pos);
      p.pos = Vector2Add(p.pos, Vector2Scale(dv, step / dist));
      p.yaw = wrapA(p.yaw + wrapA(yawOfV(dv) - p.yaw) * std::min(1.0f, dt * 8));
    }
    p.anim += dt * 6;
    if (fly >= 0 && groundDist(p.pos, L[fly].pos) < 18) { bite(fly); if (p.atkT >= 0) p.z = 26; }
    if (p.dropCd <= 0) {   // a live coal on whatever is below her
      int best = -1; float bd = 34;
      for (int i = 0; i < (int)L.size(); i++) if (L[i].targetable() && !flyer(L[i])) { const float dd = groundDist(L[i].pos, p.pos); if (dd < bd) { bd = dd; best = i; } }
      if (best >= 0) {
        shots.push_back({ p.pos, E.predict(best, 0.35f), p.z, 0, 0.35f, L[best].id, petDamage(), 1, false, 3, true });
        p.dropCd = d.moveCd; p.moveT = 0;
        petSfx("attack_1", 1, 0.6f);   // a live coal dropped
      }
    }
    return;
  }

  // ---- the walkers: sent somewhere, it runs there first and takes on nothing on the way
  if (p.going) {
    p.holdId = 0; p.rolling = false; p.curled = false;
    go(p.post, d.speed * 1.8f);
    if (groundDist(p.pos, p.post) < 2) p.going = false;
    return;
  }
  // the foe it holds hits back
  if (p.holdId) {
    const int i = E.find(p.holdId);
    const float lim = leash() + 60 + (wolf ? reach() * 0.5f : 0);
    if (i < 0 || !L[i].targetable() || flyer(L[i]) || groundDist(L[i].pos, owner) > lim || p.rolling) p.holdId = 0;
  }
  float incoming = 0;
  if (p.holdId) {
    const int i = E.find(p.holdId);
    E.hold(i, p.pos);
    if (L[i].stunT <= 0) incoming = enemyAttack(L[i].kind, L[i].tier);
    if (dillo) incoming *= 0.3f;   // curled: the shell takes it
    if (invulnT > 0) incoming = 0;
  }
  { const bool curl = dillo && p.holdId && !p.rolling; if (curl && !p.curled) petSfx("curl", 1, 0.7f); }   // it curls into its wall
  p.curled = dillo && (p.holdId || p.rolling);
  p.hp -= incoming * dt;
  if ((p.hurtCd -= dt) <= 0 && incoming > 0 && p.hp > 0) { petSfx("hurt", 1, 0.7f); p.hurtCd = 3.0f; }
  if (p.hp <= 0) { p.hp = 0; p.downT = 12; p.holdId = 0; p.rolling = false; p.atkT = -1; fx.dustRing(p.pos, 14, false); petSfx("down", 1, 0.85f); return; }
  if (!p.holdId && incoming <= 0) p.hp = std::min(p.maxHp, p.hp + p.maxHp * 0.05f * dt);

  if (dillo && p.rolling) {   // ---- Millstone Roll: down the road, the first three it meets thrown back
    const float dist = groundDist(p.pos, p.rollTo);
    const float step = std::min(dist, 230 * dt);
    if (dist > 1) p.pos = Vector2Add(p.pos, Vector2Scale(Vector2Subtract(p.rollTo, p.pos), step / dist));
    p.anim += step / 10;
    for (int i = 0; i < (int)L.size() && p.rolledN < 3; i++) {
      if (!L[i].targetable() || flyer(L[i]) || groundDist(L[i].pos, p.pos) > 15) continue;
      if (std::find(p.rolled.begin(), p.rolled.end(), L[i].id) != p.rolled.end()) continue;
      p.rolled.push_back(L[i].id); p.rolledN++;
      E.knockBack(i, 20); E.stun(i, 0.5f); strike(E, fx, i, petDamage() * 2.5f, Hit::Blunt);
      fx.dustRing(L[i].pos, 10, false);
    }
    if ((p.dustT -= dt) <= 0) { p.dustT = 0.06f; fx.footDust(p.pos); }
    if (dist <= 1.5f) p.rolling = false;
    return;
  }
  // its move
  if (p.moveCd <= 0 && p.atkT < 0) {
    if (lion) {   // Roar: foes near flinch and slow
      int n = 0;
      for (const Enemy& e : L) if (e.targetable() && !flyer(e) && groundDist(e.pos, p.pos) < 60) n++;
      if (n >= 2) {
        for (int i = 0; i < (int)L.size(); i++)
          if (L[i].targetable() && !flyer(L[i]) && groundDist(L[i].pos, p.pos) < 60) { E.stun(i, 0.35f); E.slowDown(i, 0.3f, 1.5f); }
        p.moveT = 0; p.moveCd = d.moveCd; fx.dustRing(p.pos, 44, true); fx.dustRing(p.pos, 26, false); petSfx("roar", 1, 0.85f);
      }
    } else if (wolf) {   // Howl: Corvin and Ash quicken
      bool fight = p.holdId != 0;
      if (!fight) for (const Enemy& e : L) if (e.targetable() && groundDist(e.pos, owner) < reach()) { fight = true; break; }
      if (fight) { hasteT = 4; p.moveT = 0; p.moveCd = d.moveCd; fx.dustRing(p.pos, 20, true); petSfx("howl", 1, 0.8f); }
    } else if (dillo) {   // Millstone Roll: toward the thickest knot coming down the road
      int most = 1; Vector2 at{};
      for (const Enemy& e : L) {
        if (!e.targetable() || flyer(e) || groundDist(e.pos, p.pos) > 140 || groundDist(e.pos, p.pos) < 16) continue;
        int n = 0; for (const Enemy& o : L) if (o.targetable() && !flyer(o) && groundDist(o.pos, e.pos) < 40) n++;
        if (n > most) { most = n; at = e.pos; }
      }
      if (most >= 2) {
        const float dist = groundDist(p.pos, at);
        Vector2 to = Vector2Add(p.pos, Vector2Scale(Vector2Subtract(at, p.pos), (dist + 24) / dist));
        if (!standable(to)) to = at;
        p.rollTo = to; p.rolling = true; p.rolled.clear(); p.rolledN = 0; p.holdId = 0;
        p.yaw = yawOfV(Vector2Subtract(at, p.pos)); p.moveT = 0; p.moveCd = d.moveCd;
        fx.dustRing(p.pos, 12, false);
        petSfx("attack_1", 1, 0.65f);   // the roll
        return;
      }
    }
  }
  // take on a foe
  if (!p.holdId) {
    int best = -1; float bs = -1e9f;
    for (int i = 0; i < (int)L.size(); i++) {
      const Enemy& e = L[i];
      if (!freeFoe(e)) continue;
      float s = -1e9f;
      if (lion) {   // the one slipping past her
        if (groundDist(e.pos, p.posted ? p.post : post) < leash() + 30 && groundDist(e.pos, p.pos) < 130) s = E.progress(i);
      } else if (wolf) {   // the one cornering Corvin, else the one that matters most near his post
        if (groundDist(e.pos, owner) < 50) s = 10 + E.progress(i);
        else if (groundDist(e.pos, p.posted ? p.post : post) < reach() * 0.75f) s = dangerOf(e.id) + E.progress(i) * 0.3f;
      } else if (groundDist(e.pos, p.pos) < 28) s = E.progress(i);   // Pebble: one walking past
      if (s > bs) { bs = s; best = i; }
    }
    if (best >= 0) {
      const float gd = groundDist(p.pos, L[best].pos);
      if (gd < 20) {
        p.holdId = L[best].id; E.hold(best, p.pos);
        if (lion) { p.atkCd = 0; bite(best); E.stun(best, 0.3f); }   // the pounce lands
      } else go(L[best].pos, d.speed * (lion ? 2.2f : 1.8f));
    }
  }
  if (p.holdId) {
    const int i = E.find(p.holdId);
    const Vector2 ep = L[i].pos;
    const float side = ep.x < p.pos.x ? 12.0f : -12.0f;
    const Vector2 spot = { ep.x + side, ep.y + 1 };
    if (!dillo && groundDist(p.pos, spot) > 4) go(spot, d.speed);
    face(ep);
    if (groundDist(p.pos, ep) < 22) bite(i);
  } else if (!p.moving && groundDist(p.pos, home) > 6) go(home, groundDist(p.pos, home) > 50 ? d.speed * 1.8f : d.speed);
  if (!p.moving && !p.holdId) p.anim += dt * 0.8f;
}

bool Heroes::petHit(Vector2 w) const {
  if (!petReady()) return false;
  const float lift = id == HERO_OTTILIE ? pet.z : 0;
  return std::abs(w.x - pet.pos.x) < 20 && w.y > pet.pos.y - lift - 34 && w.y < pet.pos.y - lift + 10;
}

void Heroes::petOrder(Vector2 to) {
  if (!petReady()) return;
  if (groundDist(to, pos) < 26 && !down()) { pet.posted = pet.going = false; pet.markAt = pos; pet.markT = 0.5f; return; }   // back to its hero
  if (id != HERO_OTTILIE && !standable(to)) {
    bool found = false;
    for (float r = 8; r < 240 && !found; r += 8)
      for (int k = 0; k < 24 && !found; k++) {
        const float a = k / 24.0f * TAU_;
        const Vector2 q = { to.x + std::cos(a) * r, to.y + std::sin(a) * r * (TH / TW) };
        if (standable(q)) { to = q; found = true; }
      }
    if (!found) return;
  }
  pet.post = to; pet.posted = true; pet.going = id != HERO_OTTILIE; pet.holdId = 0; pet.rolling = false;
  if (id == HERO_OTTILIE) petSfx("call", 1, 0.6f);   // the parrot answers
  pet.markAt = to; pet.markT = 0.5f;
}

void Heroes::petSubmit(Renderer& R, const HeroArt& art, float t) const {
  const Pet& p = pet;
  if (!p.on || p.downT > 0 || !art.ok) return;
  int frame;
  const bool parrot = id == HERO_OTTILIE;
  if (parrot) frame = p.atkT >= 0 ? PF_ATTACK + std::min(2, (int)(p.atkT / BITE * 3)) : ((int)(p.anim * 1.6f) % 6 + 6) % 6;
  else if (p.curled) frame = PF_MOVE;
  else if (p.moveT >= 0) frame = PF_MOVE;
  else if (p.atkT >= 0) frame = PF_ATTACK + std::min(2, (int)(p.atkT / BITE * 3));
  else if (p.moving) frame = PF_RUN + ((int)std::floor(p.anim * 4) % 4 + 4) % 4;
  else frame = (int)(t * 1.4f) % 2;
  DrawItem it;
  it.sprite = art.pet[id] + dirOf(p.yaw) * PET_FRAMES + frame;
  it.pos = p.pos; it.shadow = 1; it.contact = parrot ? 0 : 6;
  if (parrot) { it.lift = p.z; it.pos.y -= p.z; }
  if (p.rolling) it.pos.y -= std::abs(std::sin(p.anim * 2.0f)) * 1.5f;   // bouncing down the road
  it.depth = depthAt(p.pos.y) + (parrot ? 0.4f : 0.2f);
  R.draw(it);
  if (parrot) R.light({ p.pos, p.z, 34, { 1.0f, 0.55f, 0.3f, 1 }, 0.25f, false });   // the coal she carries
  if (id == HERO_MAREN && p.moveT >= 0) R.light({ p.pos, 14, 80, { 1.0f, 0.8f, 0.5f, 1 }, 0.8f * (1 - p.moveT / 0.7f), false });   // the roar
}

} // namespace ew
