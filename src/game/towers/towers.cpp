#include "game/meta/meta.h"
#include "game/sound.h"
#include "game/towers/towers.h"
#include "game/economy/economy.h"
#include "engine/render/renderer.h"
#include "game/fx/particles.h"
#include "game/world/world_view.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

namespace ew {

namespace {
constexpr float WK = 44.0f / 64.0f;   // ground depth squash (TH / TW)
float wrapPi(float a) { while (a > PIF) a -= TAU; while (a < -PIF) a += TAU; return a; }
float yawOf(Vector2 v) { return std::atan2(v.x, v.y * (64.0f / 44.0f)); }   // 0 = toward the camera (sheet direction 0)
int dirOfYaw(float yaw) { return ((int)std::lround(yaw / (TAU / 16)) % 16 + 16) % 16; }
using sound::panOf;
} // namespace

// ---------------------------------------------------------------- numbers
TowerStats arrowStats(int level, int spec) {
  TowerStats s;
  s.range = 170 + 15.0f * (level - 1);
  s.damage = 13 + 4.0f * (level - 1);
  s.reload = 1.15f - 0.08f * (level - 1);
  s.arrowSpeed = 460;
  s.splash = 0; s.pierce = 0;
  if (spec == 1) { s.damage *= 1.0f; }                                         // fire: + burning
  if (spec == 2) { s.damage *= 0.85f; }                                        // poison: + venom, slow
  if (spec == 3) { s.damage *= 1.25f; s.splash = 46; s.arrowSpeed = 360; s.reload *= 1.25f; }   // blast: heavy, area
  if (spec) s.pierce = 0.25f;
  const Meta& g = meta();   // gem upgrades (the Stone Keep tree)
  s.range *= g.keepRange(); s.damage *= g.keepDamage() * (spec ? 1 + (g.keepSpec() - 1) * 0.4f : 1); s.reload *= g.keepReload();
  if (spec == 3) s.splash *= 1 + (g.keepSpec() - 1) * 0.6f;
  return s;
}
int buildCost() { return (int)std::lround(70 * meta().keepCost()); }
int upgradeCost(int toLevel) { return (int)std::lround((toLevel <= 2 ? 150 : 230) * meta().keepCost()); }
int specCost(int) { return 320; }
const char* specName(int s) { static const char* N[] = { "", "Fire Arrows", "Poison Arrows", "Exploding Arrows" }; return N[s % 4]; }
const char* specBlurb(int s) {
  static const char* N[] = { "", "Sets foes burning: damage over 3 s.", "Venom stacks and slows by a third.", "Bursts on impact: hurts all nearby." };
  return N[s % 4];
}


// ================================================================ the Cinder Mortar
MortarStats mortarStats(int level, int spec) {
  level = std::clamp(level, 1, 3); if (spec) level = 3;
  MortarStats s;
  s.range = 260 + 15.0f * (level - 1);
  s.minRange = 110;
  s.damage = level == 1 ? 24 : level == 2 ? 32 : 38;
  s.splash = 44 + 6.0f * (level - 1);
  s.reload = 3.4f - 0.2f * (level - 1);
  s.shells = level >= 3 ? 2 : 1;
  s.cluster = 0; s.slag = false;
  if (spec == 1) { s.cluster = 4; s.damage *= 0.85f; }
  if (spec == 2) { s.slag = true; }
  const Meta& g = meta();   // gem upgrades (the Cinder Mortar tree)
  s.splash *= g.mortarSplash(); s.damage *= g.mortarDamage(); s.range *= g.mortarRange(); s.reload *= g.mortarReload();
  if (g.mortarTwin() && level >= 2) s.shells = 2;
  return s;
}
// ================================================================ the Crystal Spire
StormStats stormStats(int level, int spec) {
  level = std::clamp(level, 1, 3);
  StormStats s;
  s.range = 165 + 10.0f * (level - 1);
  s.damage = level == 1 ? 16 : level == 2 ? 27 : 34;   // I was 20: the sweep found it twice any other tower's damage per ember
  s.reload = 1.5f - 0.1f * (level - 1);
  s.jumps = level;                      // I: two foes, II: three, III: four
  s.jumpRange = 95; s.falloff = 0.75f;
  s.pierce = 0.3f;
  s.chargeTime = 4; s.chargeBonus = 0.6f;
  s.staticSlow = false;
  (void)spec;
  const Meta& g = meta();   // gem upgrades (the Crystal Spire tree)
  s.jumps += g.stormJumps(); s.damage *= g.stormDamage(); s.reload *= g.stormReload(); s.chargeTime /= g.stormCharge(); s.staticSlow = g.stormStatic();
  return s;
}
BigTopStats bigTopStats(int level) {
  level = std::clamp(level, 1, 3);
  BigTopStats s;
  s.range = 150 + 10.0f * (level - 1);
  s.reload = 1.3f - 0.1f * (level - 1);
  s.splash = level == 1 ? 32 : 36;
  s.slow = level == 1 ? 0.30f : 0.45f;
  s.slowT = level == 1 ? 2.0f : 4.0f;
  s.damage = level == 1 ? 2 : 3;
  s.slime = level >= 2; s.puddleT = 3; s.puddleSlow = 0.25f;
  s.wand = level >= 3; s.wandCd = 9; s.backMin = 0.25f; s.backMax = 0.45f;
  const Meta& g = meta();   // gem upgrades (the Big Top tree)
  if (g.tw(TW_BIGTOP, 0)) s.splash *= 1.15f;
  if (g.tw(TW_BIGTOP, 1)) { s.slowT *= 1.25f; s.puddleT *= 1.25f; }
  if (g.tw(TW_BIGTOP, 2)) s.range *= 1.12f;
  if (g.tw(TW_BIGTOP, 3)) s.reload *= 0.88f;
  if (g.tw(TW_BIGTOP, 4)) s.wandCd *= 0.7f;
  return s;
}
FireflyStats fireflyStats(int level) {
  level = std::clamp(level, 1, 3);
  FireflyStats s;
  s.range = 160 + 10.0f * (level - 1);
  s.flies = 2 + level;                 // 3 / 4 / 5
  s.markT = 3.5f + 0.5f * level;       // 4 / 4.5 / 5 s
  s.bonus = 0.2f;
  s.speed = 150; s.rest = 1.0f;
  const Meta& g = meta();   // gem upgrades (placeholders until the upgrades are planned)
  if (g.tw(TW_FIREFLY, 0)) s.range *= 1.12f;
  if (g.tw(TW_FIREFLY, 1)) s.markT *= 1.25f;
  if (g.tw(TW_FIREFLY, 2)) s.flies += 1;
  if (g.tw(TW_FIREFLY, 3)) s.speed *= 1.25f;
  if (g.tw(TW_FIREFLY, 4)) s.bonus = 0.3f;
  return s;
}
float perchTopZ(int level) { static const float Z[3] = { 81, 95, 107 }; return Z[std::clamp(level, 1, 3) - 1]; }

float spireTipZ(int level) { static const float Z[3] = { 102, 117, 105 }; return Z[std::clamp(level, 1, 3) - 1]; }

int towerBuildCost(int type) { return type == TW_MORTAR ? 170 : type == TW_STORM || type == TW_BIGTOP || type == TW_FIREFLY ? towerInfo(type).cost : buildCost(); }
int towerUpgradeCost(int type, int toLevel) {
  if (type == TW_BIGTOP) return toLevel <= 2 ? 160 : 260;   // III brings the wand
  if (type == TW_FIREFLY) return toLevel <= 2 ? 170 : 240;
  return type == TW_MORTAR ? (toLevel <= 2 ? 180 : 260) : type == TW_STORM ? (toLevel <= 2 ? 190 : 270) : upgradeCost(toLevel);
}
int towerSpecCost(int type, int s) { return type == TW_MORTAR ? 350 : specCost(s); }
int towerSpecCount(int type) { return type == TW_MORTAR ? 2 : type == TW_STORM || type == TW_BIGTOP || type == TW_FIREFLY ? 0 : 3; }   // the Spire's specialisations: not designed yet
const char* towerSpecName(int type, int s) {
  if (type == TW_STORM || type == TW_BIGTOP || type == TW_FIREFLY) return "";
  if (type != TW_MORTAR) return specName(s);
  static const char* N[] = { "", "Cluster Shell", "Slag Pit" };
  return N[std::clamp(s, 0, 2)];
}
const char* towerSpecBlurb(int type, int s) {
  if (type == TW_STORM || type == TW_BIGTOP || type == TW_FIREFLY) return "";
  if (type != TW_MORTAR) return specBlurb(s);
  static const char* N[] = { "", "Each shell bursts and scatters four bomblets that burst around it.", "The shell melts into a pool of slag: it burns and slows for 6 s." };
  return N[std::clamp(s, 0, 2)];
}
float towerRange(const Tower& t) { return t.type == TW_FIREFLY ? fireflyStats(t.level).range : t.type == TW_BIGTOP ? bigTopStats(t.level).range : t.type == TW_MORTAR ? mortarStats(t.level, t.spec).range : t.type == TW_STORM ? stormStats(t.level, t.spec).range : arrowStats(t.level, t.spec).range; }

// ---------------------------------------------------------------- the Big Top
namespace {
Fluid waterFluid() { return { { 176, 214, 240, 255 }, { 120, 150, 170, 120 }, 0.05f, 1.0f, false, 1.2f }; }
Fluid slimeFluid() { return { { 128, 182, 84, 255 }, { 84, 124, 56, 255 }, 0.9f, 1.0f, false, 4.0f }; }
float pipHash(float k, int ti) { float v = std::sin(k * 12.9898f + ti * 78.233f) * 43758.5453f; return v - std::floor(v); }
constexpr float PIP_FT[3] = { 0.07f, 0.08f, 0.08f }, PIP_IDLE_FT = 0.11f;
bool isBoss(const Enemy& e) { return enemyDef(e.kind).size >= 128; }
} // namespace

void Towers::updateBigTop(int ti, float dt, Enemies& E, Particles& fx) {
  Tower& t = list[ti];
  const BigTopStats S = bigTopStats(t.level);
  const auto& foes = E.all();
  t.gunCd -= dt; t.wandCd -= dt;
  // who to splash: a foe in reach that isn't slowed yet, furthest along (or by the tower's targeting)
  auto pickThrow = [&]() {
    int best = -1; float bs = -1e9f;
    for (int i = 0; i < (int)foes.size(); i++) {
      const Enemy& e = foes[i];
      if (!e.targetable() || groundDist(e.pos, t.pos) > S.range) continue;
      float sc = t.targeting == Targeting::First ? E.progress(i) : t.targeting == Targeting::Strong ? e.hp : -groundDist(e.pos, t.pos);
      if (e.slowT > 0.4f) sc -= 1e6f;   // spread the slow: the unslowed first
      if (sc > bs) { bs = sc; best = i; }
    }
    return best;
  };
  auto pickWand = [&]() {   // the strongest foe it may send back
    int best = -1; float bs = -1;
    for (int i = 0; i < (int)foes.size(); i++) {
      const Enemy& e = foes[i];
      if (!e.targetable() || enemyDef(e.kind).flying || isBoss(e) || e.sentBack || e.heldT > 0 || e.atkT >= 0 || enemyDef(e.kind).trait == Trait::Ward) continue;
      if (groundDist(e.pos, t.pos) > S.range || e.s < 60) continue;
      if (e.hp > bs) { bs = e.hp; best = i; }
    }
    return best;
  };
  auto turnTo = [&](uint32_t id) {
    for (int i = 0; i < (int)foes.size(); i++) if (foes[i].id == id) {
      const float want = yawOf(Vector2Subtract(foes[i].pos, t.pos));
      t.pipYaw = wrapPi(t.pipYaw + wrapPi(want - t.pipYaw) * (1 - std::exp(-dt * 10)));   // he steps round, he doesn't snap
      return true;
    }
    return false;
  };
  const bool attacking = t.pipAct >= PIP_BALLOON && t.pipAct <= PIP_WAND;
  if (attacking) {
    const int a = t.pipAct - PIP_BALLOON;
    turnTo(t.pipTarget);
    t.pipT += dt;
    const int f = (int)(t.pipT / PIP_FT[a]);
    if (!t.released && f >= PIP_RELEASE[a]) {
      t.released = true;
      int i = -1; for (int k = 0; k < (int)foes.size(); k++) if (foes[k].id == t.pipTarget && foes[k].targetable()) i = k;
      if (t.pipAct == PIP_WAND) {
        if (i >= 0 && !foes[i].sentBack) {
          const Vector2 was = foes[i].pos;
          const float back = foes[i].s * (S.backMin + (S.backMax - S.backMin) * pipHash(E.now(), ti));
          E.sendBack(i, back);
          sound::play("pip_wand", 0.85f, panOf(t.pos.x), 1, 0.15f, "pip");
          sound::playDelayed("tw_bigtop_wand_land", 0.3f, 0.7f);   // and it lands, back down the road
          fx.flare(was, E.bodyZ(i), 4, 12); fx.dustRing(was, 16, true);                  // gone in a twist of sparkles
          fx.flare(foes[i].pos, E.bodyZ(i), 4, 10); fx.dustRing(foes[i].pos, 20, true);   // and out of a puff behind
          t.fired = true;
        }
      } else if (i >= 0) {
        Lob l; l.slime = t.pipAct == PIP_SLIME; l.tower = ti; l.S = S;
        const float yawC = std::sin(t.pipYaw), yawS = std::cos(t.pipYaw);
        l.from = { t.pos.x + yawC * 6, t.pos.y + yawS * 4 }; l.z0 = perchTopZ(t.level) + 22;
        const float d = groundDist(l.from, foes[i].pos);
        l.T = 0.45f + d / 260.0f;
        l.to = E.predict(i, l.T);
        l.arc = 26 + d * 0.12f;
        sound::play("pip_lob", 0.8f, panOf(t.pos.x), 1, 0.08f, "pip");
        lobs.push_back(l);
        t.fired = true;
      }
    }
    if (f >= PIP_ACT_FRAMES[a]) { t.pipAct = PIP_REST; t.pipT = 0; t.restT = 0.3f; }
    return;
  }
  // ready to throw (or cast)?
  const int target = pickThrow();
  if (target >= 0 && t.gunCd <= 0) {
    int w = S.wand && t.wandCd <= 0 ? pickWand() : -1;
    t.pipAct = w >= 0 ? PIP_WAND : S.slime ? PIP_SLIME : PIP_BALLOON;
    t.pipTarget = foes[w >= 0 ? w : target].id;
    t.pipT = 0; t.released = false;
    if (w >= 0) t.wandCd = S.wandCd; else t.gunCd = S.reload;
    return;
  }
  if (target >= 0) { turnTo(foes[target].id); if (t.pipAct >= PIP_IDLE0) { t.pipAct = PIP_REST; t.pipT = 0; } return; }   // foes near: no stunts
  // nothing in reach: he stands ready, and now and then does a stunt
  t.pipYaw = wrapPi(t.pipYaw * (1 - std::min(1.0f, dt * 3)));   // back toward the camera
  t.pipT += dt;
  if (t.pipAct >= PIP_IDLE0) {
    if (t.pipT >= PIP_IDLE_FRAMES[t.pipAct - PIP_IDLE0] * PIP_IDLE_FT * (t.pipAct == PIP_IDLE0 ? 2 : 1)) { t.pipAct = PIP_REST; t.pipT = 0; t.restT = 3 + 4 * pipHash(E.now(), ti); }
    return;
  }
  t.restT -= dt;
  if (t.restT <= 0) {
    int k = (int)(pipHash(E.now() + 0.5f, ti) * PIP_IDLES) % PIP_IDLES;
    if (k == t.lastIdle) k = (k + 1) % PIP_IDLES;
    t.lastIdle = (uint8_t)k; t.pipAct = (uint8_t)(PIP_IDLE0 + k); t.pipT = 0;
  }
}

// ---------------------------------------------------------------- the Firefly Jar
namespace {
struct JarAt { float x, y, z0, s; };   // a jar in firefly.py's design units: where it stands, its foot, its size
const JarAt JARS[4] = { { 0, 0, 10.4f, 1 }, { 13.5f, -1.5f, 0.4f, 0.45f }, { 15, 3.5f, 31.5f, 0.42f }, { -18, 4.5f, 22.5f, 0.42f } };
int jarCount(int level) { return level >= 3 ? 4 : level >= 2 ? 2 : 1; }
// a point inside jar j: round its axis (a, r 0..1) and up it (u 0..1), in the world
Vector3 inJar(const Tower& t, int j, float a, float r, float u) {
  const JarAt& J = JARS[j];
  const float x = J.x + std::cos(a) * r * 5.2f * J.s, y = J.y + std::sin(a) * r * 3.6f * J.s, z = J.z0 + (4 + u * 18) * J.s;
  return { t.pos.x + x * FIREFLY_UNIT, t.pos.y - y * FIREFLY_UNIT * WK, z * FIREFLY_UNIT };
}
constexpr float JAR_MOUTH = 78;   // world px: where the fireflies come out (under the muslin)
} // namespace

void Towers::updateFireflies(float dt, Enemies& E) {
  const auto& foes = E.all();
  for (const Tower& t : list) {   // each jar keeps as many fireflies as its level lets out
    if (t.type != TW_FIREFLY || t.sinking >= 0 || t.build < 1) continue;
    int n = 0; for (const Firefly& f : flies) if (f.site == t.site) n++;
    for (; n < fireflyStats(t.level).flies; n++) {
      Firefly f; f.site = t.site; f.p = inJar(t, 0, n * 2.4f, 0.5f, 0.5f); f.t = 0.4f + 0.35f * n; f.seed = (float)(flies.size() * 2.39 + t.site);
      flies.push_back(f);
    }
  }
  const float now = E.now();
  for (Firefly& f : flies) {
    const int ti = onSite(f.site);
    if (ti < 0 || list[ti].type != TW_FIREFLY) { f.state = -1; continue; }   // its jar is gone: so is it
    Tower& t = list[ti];
    const FireflyStats S = fireflyStats(t.level);
    const Vector3 mouth = { t.pos.x, t.pos.y, JAR_MOUTH };
    auto flyTo = [&](Vector3 goal) {   // steer toward goal with a little wander; returns the distance left
      const Vector3 d = Vector3Subtract(goal, f.p); const float L = Vector3Length(d);
      Vector3 want = L > 0.01f ? Vector3Scale(d, S.speed / L) : Vector3{};
      const float w = std::min(1.0f, L / 40);   // calmer as it arrives
      want.x += std::sin(now * 5.0f + f.seed) * 30 * w; want.y += std::cos(now * 4.3f + f.seed) * 20 * w; want.z += std::sin(now * 6.1f + f.seed * 1.7f) * 14 * w;
      f.v = Vector3Lerp(f.v, want, std::min(1.0f, dt * 6));
      f.p = Vector3Add(f.p, Vector3Scale(f.v, dt));
      return L;
    };
    const int i = f.target ? E.find(f.target) : -1;
    switch (f.state) {
    case 0: {   // in the jar, drifting; then off to a foe no other firefly has
      f.p = inJar(t, 0, now * 0.9f + f.seed, 0.6f, 0.5f + 0.4f * std::sin(now * 0.7f + f.seed));
      if ((f.t -= dt) > 0) break;
      int best = -1; float bestScore = -1e9f;
      for (int k = 0; k < (int)foes.size(); k++) {
        const Enemy& e = foes[k];
        if (!e.targetable() || e.litT > 0) continue;
        const float d = groundDist(e.pos, t.pos);
        if (d > S.range) continue;
        bool taken = false; for (const Firefly& o : flies) if (&o != &f && o.target == e.id && (o.state == 1 || o.state == 2)) taken = true;
        if (taken) continue;
        const float score = t.targeting == Targeting::First ? E.progress(k) : t.targeting == Targeting::Strong ? e.hp : -d;
        if (score > bestScore) { bestScore = score; best = k; }
      }
      if (best < 0) { f.t = 0.25f; break; }
      f.target = foes[best].id; f.state = 1; f.p = mouth; f.v = { 0, 0, 60 }; t.fired = true;
      sound::play("firefly_release", 0.8f, panOf(t.pos.x), 1, 0.12f, "firefly");
      break;
    }
    case 1: {   // flying to its foe
      if (i < 0 || !foes[i].targetable() || groundDist(foes[i].pos, t.pos) > S.range * 1.5f) { f.state = 3; f.target = 0; break; }
      if (flyTo({ foes[i].pos.x, foes[i].pos.y, E.bodyZ(i) + 6 }) < 8) { f.state = 2; f.t = S.markT; E.light(i, S.markT, S.bonus);
        sound::playVarEx("tw_firefly_mark", 2, 0.55f, panOf(foes[i].pos.x), 1, 0.1f, "firefly_mark"); }
      break;
    }
    case 2: {   // sitting on it, glowing: it is lit
      if (i < 0 || !foes[i].targetable() || (f.t -= dt) <= 0) { f.state = 3; f.target = 0;
        if (f.t <= 0) sound::play("tw_firefly_expire", 0.45f, panOf(f.p.x), 1, 0.2f);   // the mark ran its course (not when its foe fell)
        break; }
      f.p = { foes[i].pos.x + std::sin(now * 3 + f.seed) * 3, foes[i].pos.y, E.bodyZ(i) + 6 + std::sin(now * 4.7f + f.seed) * 2 };
      f.v = {};
      break;
    }
    default:   // home again
      if (flyTo(mouth) < 8) { f.state = 0; f.t = S.rest; f.target = 0; }
    }
  }
  flies.erase(std::remove_if(flies.begin(), flies.end(), [](const Firefly& f) { return f.state < 0; }), flies.end());
  static const bool dbg = std::getenv("EW_FLYDBG") != nullptr;
  static float dbgT = 0;
  if (dbg && (dbgT += dt) > 1) { dbgT = 0; int n[4] = {}; for (const Firefly& f : flies) n[std::clamp(f.state, 0, 3)]++; std::fprintf(stderr, "flies %d: jar %d out %d on %d home %d\n", (int)flies.size(), n[0], n[1], n[2], n[3]); }
}

void Towers::updateLobs(float dt, Enemies& E, Particles& fx) {
  const auto& foes = E.all();
  for (auto& l : lobs) {
    l.t += dt;
    if (l.t < l.T) continue;
    // splash: everything in the splash is slowed (the strongest slow holds, its timer refreshed) and coated
    for (int i = 0; i < (int)foes.size(); i++) {
      const Enemy& e = foes[i];
      if (!e.targetable() || groundDist(e.pos, l.to) > l.S.splash) continue;
      E.slowDown(i, l.S.slow, l.S.slowT);
      E.coat(i, l.slime ? 2 : 1, l.S.slowT);
      const float scald = isIfrit(e.kind) ? e.maxHp * (l.slime ? 0.05f : 0.07f) : 0;   // water on living fire: it hisses and shrinks
      if (scald > 0) fx.smoke(e.pos, E.bodyZ(i), 3, 10);
      if (l.tower >= 0 && l.tower < (int)list.size()) E.sink = &list[l.tower].dealt;
      E.src = TW_BIGTOP; const bool killed = E.damage(i, l.S.damage + scald, l.to, 0, Hit::Blunt);
      if (killed && l.tower >= 0 && l.tower < (int)list.size()) list[l.tower].kills++;
    }
    sound::playVarEx("tw_bigtop_splash", 2, 0.65f, panOf(l.to.x), 1, 0.08f, "bigtop_splash");
    const Fluid f = l.slime ? slimeFluid() : waterFluid();
    fx.gush(l.to, 2, f, l.slime ? 1.7f : 2.0f);
    fx.dustRing(l.to, l.S.splash * 0.7f, false);
    if (l.slime) puddles.push_back({ l.to, 0, l.S.puddleT, l.S.puddleSlow });
    l.t = 1e9f;
  }
  lobs.erase(std::remove_if(lobs.begin(), lobs.end(), [](const Lob& l) { return l.t > 1e8f; }), lobs.end());
  for (auto& p : puddles) {
    p.life += dt;
    for (int i = 0; i < (int)foes.size(); i++) {
      const Enemy& e = foes[i];
      if (!e.targetable() || enemyDef(e.kind).flying || e.airborne() || groundDist(e.pos, p.pos) > 15) continue;
      E.slowDown(i, p.slow, 0.4f); E.coat(i, 2, 0.6f);
    }
  }
  puddles.erase(std::remove_if(puddles.begin(), puddles.end(), [](const Puddle& p) { return p.life >= p.max; }), puddles.end());
}

void Towers::updateStorm(int ti, float dt, Enemies& E, Particles& fx) {
  Tower& t = list[ti];
  const StormStats S = stormStats(t.level, t.spec);
  const auto& foes = E.all();
  t.gunCd -= dt;
  int best = -1; float bestScore = -1e9f;
  for (int i = 0; i < (int)foes.size(); i++) {   // anything in reach, on the ground or in the air
    const Enemy& e = foes[i];
    if (!e.targetable()) continue;
    const float d = groundDist(e.pos, t.pos);
    if (d > S.range) continue;
    const float score = t.targeting == Targeting::First ? E.progress(i) : t.targeting == Targeting::Strong ? e.hp : -d;
    if (score > bestScore) { bestScore = score; best = i; }
  }
  if (best < 0) { t.idle += dt; return; }
  if (t.gunCd > 0) return;
  const float charge = std::min(1.0f, t.idle / S.chargeTime);
  float dmg = S.damage * (1 + S.chargeBonus * charge);
  t.idle = 0;
  Bolt b; b.seed = (uint32_t)(ti * 7919 + (int)(E.now() * 61)); b.charged = charge > 0.95f;
  b.pts.push_back({ t.pos.x, t.pos.y, spireTipZ(t.level) });
  std::vector<uint32_t> struck;
  Vector2 from = t.pos;
  for (int cur = best, j = 0; cur >= 0 && j <= S.jumps; j++) {
    const Enemy& e = foes[cur];
    b.pts.push_back({ e.pos.x, e.pos.y, E.bodyZ(cur) });
    struck.push_back(e.id);
    E.sink = &t.dealt;
    E.src = TW_STORM; const bool killed = E.damage(cur, dmg, from, S.pierce, Hit::Shock);
    { static const char* CH[] = { "tw_spire_chain_1", "tw_spire_chain_2", "tw_spire_chain_3", "tw_spire_chain_4", "tw_spire_chain_5" };   // rising, one note a foe
      if (j == 0) sound::play(CH[0], 0.7f, panOf(e.pos.x), 1, 0.06f, "spire_chain"); else if (j < 5) sound::playDelayed(CH[j], 0.045f * j, 0.6f); }
    if (S.staticSlow && !killed) E.slowDown(cur, 0.2f, 1.0f);
    if (killed) t.kills++;
    fx.zap(e.pos, E.bodyZ(cur));
    // leap on: the nearest foe it hasn't struck yet
    from = e.pos;
    int next = -1; float nd = S.jumpRange;
    for (int i = 0; i < (int)foes.size(); i++) {
      const Enemy& f = foes[i];
      if (!f.targetable() || std::find(struck.begin(), struck.end(), f.id) != struck.end()) continue;
      const float d = groundDist(f.pos, from);
      if (d < nd) { nd = d; next = i; }
    }
    cur = next; dmg *= S.falloff;
  }
  if (b.charged) sound::play("tw_spire_discharge", 0.8f, panOf(t.pos.x), 1, 0.2f);   // the stored charge let go
  bolts.push_back(b);
  t.gunCd = S.reload * (0.95f + 0.1f * std::fmod(ti * 0.37f + E.now(), 1.0f));
  t.fired = true;
}

void Towers::gunOf(const Tower& t, Vector2& ground, float& z) const {
  ground = t.pos;
  z = mortarMount(t.spec ? 3 : t.level).at[0].z * 2;   // texels -> world px
}
void Towers::muzzleOf(const Tower& t, int barrel, Vector2& ground, float& z) const {
  Vector2 g; float gz; gunOf(t, g, gz);
  const float fx = std::sin(t.gunYaw), fy = std::cos(t.gunYaw);   // the gun's facing on the ground (yaw 0 = toward the camera)
  const float side = (t.level >= 3 || t.spec) ? (barrel ? 3.6f : -3.6f) * 2 : 0;
  ground = { g.x + fx * 22 + fy * side * GUN_SCALE, g.y + (fy * 22 - fx * side * GUN_SCALE) * WK };
  z = gz + 27;
}

void Towers::burst(Vector2 at, float damage, float radius, int tower, Enemies& E, Particles& fx, float scale) {
  if (scale >= 1) sound::playVarEx("tw_mortar_impact", 3, 0.8f, panOf(at.x), 1, 0.1f, "mortar_impact");   // a shell lands
  else sound::play("tw_mortar_cluster_pop", 0.6f, panOf(at.x), 1, 0.15f);   // the bomblets (one pop for the scatter)
  fx.coalBurst(at, radius, scale);                             // flash, coal chunks, sparks, soot, scorch
  for (int k = (int)E.all().size() - 1; k >= 0; k--) {
    const Enemy& e = E.all()[k];
    if (e.alt > 4 || e.airborne() || !e.targetable()) continue;   // it cannot touch the sky (or a leaping hopper, or a floating yogi)
    float d = groundDist(e.pos, at);
    if (d > radius + enemyDef(e.kind).radius) continue;
    if (tower >= 0 && tower < (int)list.size()) E.sink = &list[tower].dealt;
    E.src = TW_MORTAR; bool killed = E.damage(k, damage * (d < radius * 0.35f ? 1.0f : 0.7f), at, 0.1f, Hit::Blast);
    if (!killed) E.burn(k, 4, 2);
    if (killed && tower >= 0 && tower < (int)list.size()) list[tower].kills++;
  }
}

void Towers::updateMortar(int ti, float dt, Enemies& E, Particles& fx) {
  Tower& t = list[ti];
  const MortarStats S = mortarStats(t.level, t.spec);
  const auto& foes = E.all();
  t.recoil = std::max(0.0f, t.recoil - dt * 2.4f);
  t.gunCd -= dt;
  // targets on the ground, beyond its dead zone and within reach
  int best = -1, second = -1; float bestScore = -1e9f, secondScore = -1e9f;
  for (int i = 0; i < (int)foes.size(); i++) {
    const Enemy& e = foes[i];
    if (!e.targetable() || enemyDef(e.kind).flying) continue;
    float d = groundDist(e.pos, t.pos);
    if (d > S.range || d < S.minRange) continue;
    float score = t.targeting == Targeting::First ? E.progress(i) : t.targeting == Targeting::Strong ? e.hp : -d;
    if (score > bestScore) { second = best; secondScore = bestScore; bestScore = score; best = i; }
    else if (score > secondScore) { secondScore = score; second = i; }
  }
  if (best < 0) { t.gunYaw = wrapPi(t.gunYaw + wrapPi(t.dir * TAU / 16 - t.gunYaw) * (1 - std::exp(-dt * 0.6f))); return; }   // idle: drifts back to face the road
  // a heavy gun: it traverses slowly toward where its target will be when the coal comes down
  const float flight = 1.0f + groundDist(t.pos, foes[best].pos) / 700;
  Vector2 aim = E.predict(best, flight);
  float goal = yawOf({ aim.x - t.pos.x, aim.y - t.pos.y });
  t.gunYaw = wrapPi(t.gunYaw + wrapPi(goal - t.gunYaw) * (1 - std::exp(-dt * 3.2f)));
  if (t.gunCd > 0 || std::abs(wrapPi(goal - t.gunYaw)) > 0.22f) return;
  for (int k = 0; k < S.shells; k++) {
    const int tgt = (k == 1 && second >= 0) ? second : best;
    const Enemy& e = foes[tgt];
    Vector2 mz; float mzz; muzzleOf(t, k, mz, mzz);
    const float dist = groundDist(mz, e.pos);
    Coal c;
    c.T = 1.0f + dist / 700;
    c.to = E.predict(tgt, c.T + k * 0.18f);
    if (k == 1 && second < 0) c.to = { c.to.x + 24, c.to.y - 10 };   // one foe: the second coal lands beside it
    c.from = mz; c.z0 = mzz; c.arc = 80 + dist * 0.32f;
    c.t = -k * 0.18f;                                               // the second barrel fires a beat later
    c.damage = S.damage; c.splash = S.splash; c.tower = ti; c.spec = t.spec;
    c.route = e.route; c.s = e.s + enemyDef(e.kind).speed * (1 - e.slow) * (c.T + k * 0.18f);
    c.cluster = S.cluster; c.slag = S.slag; c.spin = (float)(ti * 7 + k);
    sound::playVar("mortar_fire", 2, 0.95f, panOf(mz.x), 0.08f);
    if (c.T > 1.35f && k == 0) sound::playDelayed("tw_mortar_whistle", c.T - 1.1f, 0.45f);   // a long lob whistles down
    coals.push_back(c);
    fx.muzzle(mz, mzz);
  }
  t.gunCd = S.reload * (0.95f + 0.1f * std::fmod(ti * 0.37f + E.now(), 1.0f));
  t.recoil = 1; t.fired = true;
}

void Towers::updateCoals(float dt, Enemies& E, Particles& fx) {
  std::vector<Coal> scattered;   // Cluster Shell bomblets, thrown this frame
  for (auto& c : coals) {
    c.t += dt;
    if (c.t < 0 || c.phase == 3) continue;
    c.spin += dt * 9;
    if (c.t < c.T) continue;                                       // in the air
    // it lands: it bursts right there, and that is all (no rolling on)
    c.pos = c.to;
    burst(c.to, c.damage, c.splash, c.tower, E, fx, c.fxScale);
    if (c.slag) {                                                  // Slag Pit: it melts where it lands
      fires.push_back({ c.to, 6, 6, 10, 46, true, true });
      fx.slagSplash(c.to, 46, 6);
    }
    for (int k = 0; k < c.cluster; k++) {                          // Cluster Shell: bomblets fly out and burst around it
      const float a = (k + 0.5f) * TAU / c.cluster + c.spin * 0.37f, d = 34 + 10 * std::fmod(c.spin * 1.7f + k * 0.61f, 1.0f);
      Coal b;
      b.from = c.to; b.z0 = 4; b.to = { c.to.x + std::cos(a) * d, c.to.y + std::sin(a) * d * (44.0f / 64.0f) };
      b.T = 0.3f; b.arc = 22; b.t = -0.04f * k;
      b.damage = c.damage * 0.4f; b.splash = c.splash * 0.6f; b.fxScale = 0.6f;
      b.tower = c.tower; b.spec = c.spec; b.spin = c.spin + k;
      scattered.push_back(b);
    }
    c.phase = 3;
  }
  for (auto& b : scattered) coals.push_back(b);
  coals.erase(std::remove_if(coals.begin(), coals.end(), [](const Coal& c) { return c.phase == 3; }), coals.end());
  // fire on the ground burns whatever stands in it; slag also slows
  for (auto& f : fires) {
    f.life -= dt;
    if ((f.emit -= dt) <= 0) { f.emit = f.slag ? 0.12f : 0.3f; fx.cinder(f.pos, f.slag); }
    for (int k = 0; k < (int)E.all().size(); k++) {
      const Enemy& e = E.all()[k];
      if (e.alt > 4 || !e.targetable()) continue;
      if (groundDist(e.pos, f.pos) > f.radius + enemyDef(e.kind).radius * 0.5f) continue;
      E.burn(k, f.dps, 0.6f);
      if (f.slag) E.slowDown(k, 0.3f, 0.4f);
    }
  }
  fires.erase(std::remove_if(fires.begin(), fires.end(), [](const FirePatch& f) { return f.life <= 0; }), fires.end());
}

// ---------------------------------------------------------------- art
namespace {
std::string artDir() {
#ifdef EW_SOURCE_DIR
  if (std::filesystem::exists(EW_SOURCE_DIR "/src")) return std::string(EW_SOURCE_DIR) + "/art";   // development: in the project
#endif
  return "art";
}
// A painted tower strip (art/towers/<name>/l<n>_col|_nrm|_glow|_shadow.png: `frames` frames side by
// side, pivot at the foot) into the atlas: one lit sprite per frame (consecutive ids) with its glow,
// all sharing one baked shadow. Returns the first id, or -1 when the files are missing.
int loadTowerStrip(Atlas& at, const std::string& base, int frames, Vector2 pivot, Vector2 shadowPivot, int rows = 1, bool withShadow = true, float texelMul = 1) {
  // frames x rows cells (row-major ids: row r, frame f = first + r * frames + f); one shadow for all
  Image col = LoadImage((base + "_col.png").c_str()), nrm = LoadImage((base + "_nrm.png").c_str());
  Image glw = LoadImage((base + "_glow.png").c_str()), shd = withShadow ? LoadImage((base + "_shadow.png").c_str()) : Image{};
  if (!col.data || !nrm.data || !glw.data || (withShadow && !shd.data)) {
    std::fprintf(stderr, "tower art missing: %s\n", base.c_str());
    UnloadImage(col); UnloadImage(nrm); UnloadImage(glw); if (shd.data) UnloadImage(shd);
    return -1;
  }
  for (Image* im : { &col, &nrm, &glw }) ImageFormat(im, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
  if (shd.data) ImageFormat(&shd, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
  const Color *C = (const Color*)col.data, *N = (const Color*)nrm.data;
  const int fw = col.width / frames, fh = col.height / rows;
  const float texel = pix::TEXEL / TOWER_DETAIL * texelMul;   // finer art (the Firefly Jar): smaller texels, same size in the world
  const Vector3 FLAT = Vector3Normalize({ 0.0f, 0.35f, 0.94f });
  const Color* G = (const Color*)glw.data;
  std::vector<int> ids; std::vector<Rectangle> rects;
  for (int r = 0; r < rows; r++)
  for (int f = 0; f < frames; f++) {   // the frame trimmed to its pixels (colour or glow)
    int x0 = fw, y0 = fh, x1 = -1, y1 = -1;
    for (int y = 0; y < fh; y++) for (int x = 0; x < fw; x++) {
      const int i = (r * fh + y) * col.width + f * fw + x;
      if (C[i].a || G[i].a) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
    }
    if (x1 < 0) { x0 = y0 = 0; x1 = y1 = 0; }
    const Rectangle rc = { (float)(f * fw + x0), (float)(r * fh + y0), (float)(x1 - x0 + 1), (float)(y1 - y0 + 1) };
    Image a = ImageFromImage(col, rc), n = GenImageColor((int)rc.width, (int)rc.height, { 128, 128, 0, 0 });
    for (int y = 0; y < (int)rc.height; y++) for (int x = 0; x < (int)rc.width; x++) {
      const int i = (r * fh + y0 + y) * col.width + f * fw + x0 + x;
      if (!C[i].a) continue;
      Vector3 v = { N[i].r / 127.5f - 1, N[i].g / 127.5f - 1, N[i].b / 127.5f - 1 };   // screen-space normal, as the 3D sheets keep it
      v = Vector3Normalize(Vector3Lerp(Vector3Normalize(v), FLAT, 0.6f));
      ((Color*)n.data)[y * (int)rc.width + x] = { (uint8_t)std::lround((v.x * 0.5f + 0.5f) * 255), (uint8_t)std::lround((v.y * 0.5f + 0.5f) * 255), (uint8_t)std::lround(14 + 0.3f * 16), 255 };
    }
    ids.push_back(at.addImages(a, &n, { pivot.x - x0, pivot.y - y0 }, SPR_LIT, texel));
    rects.push_back(rc);
    UnloadImage(a); UnloadImage(n);
  }
  for (size_t k = 0; k < ids.size(); k++) {   // the glowing parts
    Image g = ImageFromImage(glw, rects[k]);
    const int f = (int)k % frames, r = (int)k / frames;
    const float x0 = rects[k].x - f * fw, y0 = rects[k].y - r * fh;
    at.linkGlow(ids[k], at.addImages(g, nullptr, { pivot.x - x0, pivot.y - y0 }, SPR_EMISSIVE, texel));
    UnloadImage(g);
  }
  if (shd.data) {   // one shadow for every frame
    const Color* S = (const Color*)shd.data;
    int x0 = shd.width, y0 = shd.height, x1 = -1, y1 = -1;
    for (int y = 0; y < shd.height; y++) for (int x = 0; x < shd.width; x++) if (S[y * shd.width + x].a) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
    if (x1 >= 0) {
      Image m = ImageFromImage(shd, { (float)x0, (float)y0, (float)(x1 - x0 + 1), (float)(y1 - y0 + 1) });
      const int sid = at.addImages(m, nullptr, { shadowPivot.x - x0, shadowPivot.y - y0 }, SPR_SHADOW, texel);
      for (int id : ids) at.linkShadow(id, sid);
      UnloadImage(m);
    }
    UnloadImage(shd);
  }
  UnloadImage(col); UnloadImage(nrm); UnloadImage(glw);
  return ids[0];
}
} // namespace

TowerArt makeTowerArt(Atlas& at, const Palette& p, Vector3 sun) {
  TowerArt a;
  for (int l = 0; l < 3; l++) a.spire[l] = loadTowerStrip(at, artDir() + "/towers/crystal_spire/l" + std::to_string(l + 1), SPIRE_FRAMES, { 60, 128 }, { 150, 30 });
  const int LV[6] = { 1, 2, 3, 3, 3, 3 }, SP[6] = { 0, 0, 0, 1, 2, 3 };
  for (int i = 0; i < 6; i++) a.keep[i] = pix3::addSheet(at, arrowTowerSheet(ARROW_CHOSEN, p, sun, pix3::DIRS, LV[i], SP[i]));
  a.archer = pix3::addSheet(at, archerSheet(p, sun));
  a.arrow = pix3::addSheet(at, arrowSheet(sun));
  const int ML[5] = { 1, 2, 3, 3, 3 }, MS[5] = { 0, 0, 0, 1, 2 };
  for (int i = 0; i < 5; i++) { a.mortar[i] = pix3::addSheet(at, mortarSheet(p, sun, ML[i], MS[i])); a.gun[i] = pix3::addSheet(at, mortarGunSheet(p, sun, ML[i], MS[i])); }
  a.coal = pix3::addSheet(at, coalSheet(sun));
  {   // the Big Top (painted by docs/designs/big_top/game_export.py)
    const std::string B = artDir() + "/towers/big_top/";
    for (int l = 0; l < 3; l++) a.perch[l] = loadTowerStrip(at, B + "perch_l" + std::to_string(l + 1), 1, { 24, 138 }, { 24, 138 });
    a.tent = loadTowerStrip(at, B + "tent", 1, { 48, 68 }, { 48, 68 });
    a.card = loadTowerStrip(at, B + "card", 1, { 52, 140 }, { 52, 140 });
    static const char* ACT[3] = { "balloon", "slime", "wand" };
    for (int k = 0; k < 3; k++) a.pip[k] = loadTowerStrip(at, B + "pip_" + ACT[k], PIP_ACT_FRAMES[k], { 20, 42 }, {}, 16, false);
    static const char* IDL[PIP_IDLES] = { "juggle", "handstand", "banana", "tipfez", "sit", "scratch", "backflip" };
    for (int k = 0; k < PIP_IDLES; k++) a.pipIdle[k] = loadTowerStrip(at, B + "pip_idle_" + IDL[k], PIP_IDLE_FRAMES[k], { 20, 42 }, {}, 1, false);
    a.lob[0] = loadTowerStrip(at, B + "lob_balloon", 4, { 12, 19 }, {}, 1, false);
    a.lob[1] = loadTowerStrip(at, B + "lob_slime", 4, { 12, 19 }, {}, 1, false);
    a.puddle = loadTowerStrip(at, B + "puddle", 1, { 15, 10 }, {}, 1, false);
  }
  for (int l = 0; l < 3; l++)   // the Firefly Jar (docs/designs/lantern_post/firefly.py): a tower texel per pixel, like the Spire
    a.firefly[l] = loadTowerStrip(at, artDir() + "/towers/firefly_jar/l" + std::to_string(l + 1), FIREFLY_FRAMES, { 94, 142 }, { 125, 29 }, 1, true, 1.0f);
  a.ok = true;
  return a;
}

// ---------------------------------------------------------------- building
void Towers::build(int site, Vector2 pos, int dir, int paid, Particles& fx, int type) {
  Tower t; t.type = type; t.site = site; t.gunYaw = dir * TAU / 16; t.pos = pos; t.dir = dir; t.invested = paid; t.build = 0;
  if (type == TW_BIGTOP) {   // its tent beside the plot (the map keeps a clear spot for it), Pip facing the camera
    t.tentPos = tents && site >= 0 && site < (int)tents->size() && (*tents)[site].x > 0 ? (*tents)[site] : Vector2{ pos.x - 46, pos.y + 8 };
    t.restT = 1.5f; t.wandCd = 3;
  }
  t.level = 1; t.spec = 0; t.kills = 0;   // every new tower is the base keep: one archer, no specialisation
  for (int a = 0; a < 3; a++) {
    Vector3 m = arrowMounts(ARROW_CHOSEN, 1).at[a];
    t.crew[a].yaw = dir * TAU / 16; t.crew[a].cd = 0.4f + a * 0.3f;
    t.crew[a].at = t.crew[a].goal = { m.x, m.y }; t.crew[a].wanderT = 1.0f + a * 0.9f;
  }
  list.push_back(t);
  fx.dustRing(pos, 46, true);
  sound::play(type == TW_MORTAR ? "build_mortar" : type == TW_STORM ? "build_storm" : type == TW_BIGTOP ? "build_bigtop" : type == TW_FIREFLY ? "build_firefly" : "build_keep",
              0.95f, panOf(pos.x));
}
void Towers::upgrade(int i, int paid, Particles& fx) {
  Tower& t = list[i]; if (t.level >= 3) return;
  t.level++; t.invested += paid; t.bump = 1;
  t.crew[t.level - 1].yaw = t.crew[0].yaw; t.crew[t.level - 1].cd = 0.5f;
  fx.dustRing(t.pos, 40, true);
  sound::play(t.level >= 3 ? "upgrade_lv3" : "upgrade_lv2", 0.9f, panOf(t.pos.x));
}
void Towers::specialise(int i, int spec, int paid, Particles& fx) {
  Tower& t = list[i]; if (t.level < 3 || t.spec) return;
  t.spec = spec; t.invested += paid; t.bump = 1;
  fx.dustRing(t.pos, 40, true);
  fx.flare({ t.pos.x, t.pos.y }, 120, spec, 30);
  sound::play(t.type == TW_MORTAR ? (spec == 2 ? "slag_hit" : "mortar_cluster")
                                  : spec == 1 ? "spec_fire" : spec == 2 ? "spec_poison" : "spec_blast",
              0.9f, panOf(t.pos.x));
}
int Towers::sell(int i, Particles& fx) {
  Tower& t = list[i];
  if (t.sinking >= 0) return 0;
  t.sinking = 0;
  fx.dustRing(t.pos, 50, false);
  sound::play("sell", 0.85f, panOf(t.pos.x));
  return refundOf(i);
}
int Towers::refundOf(int i) const { const Tower& t = list[i]; return (int)std::lround(t.invested * (t.fired ? econ().refund : 1.0f)); }

void Towers::handOf(const Tower& t, int a, Vector2& ground, float& z) const {
  Vector3 q = arrowMounts(ARROW_CHOSEN, t.level).at[a];
  q.x = t.crew[a].at.x; q.y = t.crew[a].at.y;   // where it stands now on the deck
  float yaw = t.dir * TAU / 16, c = std::cos(yaw), s = std::sin(yaw);
  Vector3 v = { q.x * c - q.y * s, q.x * s + q.y * c, q.z };   // model space turned to the tower's facing
  ground = { t.pos.x + v.x * 2, t.pos.y - v.y * 2 * WK };      // 1 texel = 2 world px; model depth squashes on screen
  z = v.z * 2;
}

// ---------------------------------------------------------------- the fight
void Towers::update(float dt, Enemies& E, Particles& fx) {
  static const bool burstTest = std::getenv("EW_BURSTTEST") != nullptr;   // dev: a coal burst every 2 s beside the first tower
  static float burstT = 0;
  static int burstN = 0;
  if (burstTest && !list.empty() && (burstT += dt) >= 2) {   // alternately a coal burst and a slag splash
    burstT = 0;
    if (burstN++ % 2 == 0) fx.coalBurst({ list[0].pos.x + 110, list[0].pos.y + 30 }, 50, 1);
    else fx.slagSplash({ list[0].pos.x + 110, list[0].pos.y + 30 }, 46, 6);
  }
  const auto& foes = E.all();
  for (int ti = 0; ti < (int)list.size(); ti++) {
    Tower& t = list[ti];
    if (t.sinking >= 0) { t.sinking += dt / 0.8f; continue; }
    if (t.build < 1) { t.build = std::min(1.0f, t.build + dt / 1.1f); if (t.build >= 1) fx.dustRing(t.pos, 30, false); continue; }
    t.bump = std::max(0.0f, t.bump - dt * 2.5f);
    if (t.type == TW_MORTAR) { updateMortar(ti, dt, E, fx); continue; }
    if (t.type == TW_STORM) { updateStorm(ti, dt, E, fx); continue; }
    if (t.type == TW_BIGTOP) { updateBigTop(ti, dt, E, fx); continue; }
    if (t.type == TW_FIREFLY) continue;   // its fireflies do the work (updateFireflies)
    const TowerStats S = arrowStats(t.level, t.spec);
    for (int a = 0; a < t.level; a++) {
      Archer& ar = t.crew[a];
      Vector2 hand; float hz; handOf(t, a, hand, hz);
      ar.cd -= dt; ar.loosedT += dt; ar.idleT += dt;
      // choose a target (each archer on its own: they spread over a pack)
      int best = -1; float bestScore = -1e9f;
      for (int i = 0; i < (int)foes.size(); i++) {
        const Enemy& e = foes[i];
        if (!e.targetable()) continue;
        float d = groundDist(e.pos, t.pos);
        if (d > S.range) continue;
        float score = t.targeting == Targeting::First ? E.progress(i) : t.targeting == Targeting::Strong ? e.hp : -d;
        if (e.id == ar.target) score += t.targeting == Targeting::Near ? 15 : 0.02f;   // a little loyalty: no flicker between equals
        if (a > 0 && foes.size() > 1 && e.id == t.crew[0].target) score -= t.targeting == Targeting::Strong ? 30 : 0.03f;   // spread the crew
        if (score > bestScore) { bestScore = score; best = i; }
      }
      ar.target = best >= 0 ? foes[best].id : 0;
      // where to stand: at the parapet facing the target, or strolling the deck when idle
      auto hash = [&](float k) { float v = std::sin(k * 12.9898f + ti * 78.233f + a * 37.719f) * 43758.5453f; return v - std::floor(v); };
      if (best >= 0) {
        Vector2 d = { (foes[best].pos.x - t.pos.x) / 2, -(foes[best].pos.y - t.pos.y) / (2 * WK) };   // toward the target, model space
        float l = std::sqrt(d.x * d.x + d.y * d.y); if (l > 1e-3f) { d.x /= l; d.y /= l; }
        float off = (a - (t.level - 1) * 0.5f) * 0.5f;   // stand side by side along the wall
        float an = std::atan2(d.y, d.x) + off;
        ar.goal = { std::cos(an) * DECK_EDGE, std::sin(an) * DECK_EDGE };
      } else if ((ar.wanderT -= dt) <= 0) {
        float an = hash(E.now()) * TAU, r = std::sqrt(hash(E.now() + 1.7f)) * DECK_IDLE;
        ar.goal = { std::cos(an) * r, std::sin(an) * r };
        ar.wanderT = 2.5f + hash(E.now() + 3.1f) * 3.5f;
      }
      for (int b = 0; b < t.level; b++) if (b != a) {   // keep apart from the others
        Vector2 o = t.crew[b].at; float dx = ar.goal.x - o.x, dy = ar.goal.y - o.y, dd = std::sqrt(dx * dx + dy * dy);
        if (dd < 4.5f && dd > 1e-3f) { ar.goal.x += dx / dd * (4.5f - dd) * 0.5f; ar.goal.y += dy / dd * (4.5f - dd) * 0.5f; }
      }
      {
        float gl = std::sqrt(ar.goal.x * ar.goal.x + ar.goal.y * ar.goal.y);
        if (gl > DECK_EDGE) { ar.goal.x *= DECK_EDGE / gl; ar.goal.y *= DECK_EDGE / gl; }
        Vector2 mv = { ar.goal.x - ar.at.x, ar.goal.y - ar.at.y };
        float ml = std::sqrt(mv.x * mv.x + mv.y * mv.y), step = ARCHER_WALK * dt * (best >= 0 ? 1.5f : 1.0f);
        // walk only when really away from its spot (fighting: 3 texels; idle: a stroll), never mid-draw,
        // so a slowly shifting aim point doesn't keep cancelling the shot
        const float startAt = best >= 0 ? 3.0f : 0.4f;
        if (!ar.moving) ar.moving = ml > startAt && ar.drawT < 0;
        else ar.moving = ml > 0.3f;
        if (ar.moving) {
          if (ml < step) ar.at = ar.goal; else { ar.at.x += mv.x / ml * step; ar.at.y += mv.y / ml * step; }
          ar.walk += dt * 6;
          float wy = std::atan2(mv.x, -mv.y);            // face the way it walks (model: -y toward the camera)
          ar.yaw = wrapPi(ar.yaw + wrapPi(wy - ar.yaw) * (1 - std::exp(-dt * 12)));
          ar.drawT = -1;
        }
      }
      if (best < 0 || ar.moving) { if (best < 0) ar.drawT = -1; continue; }
      // turn toward where it will be
      Vector2 aim = E.predict(best, 0.35f);
      float goal = yawOf({ aim.x - hand.x, aim.y - hand.y });
      ar.yaw = wrapPi(ar.yaw + wrapPi(goal - ar.yaw) * (1 - std::exp(-dt * 10)));
      if (ar.drawT < 0 && ar.cd <= 0) ar.drawT = 0;           // nock and draw
      if (ar.drawT >= 0) {
        ar.drawT += dt;
        if (ar.drawT >= 0.36f) {                               // loose
          float dist = groundDist(hand, foes[best].pos);
          float T = std::max(0.12f, dist / S.arrowSpeed);
          Vector2 to = E.predict(best, T);
          T = std::max(0.12f, groundDist(hand, to) / S.arrowSpeed);
          Arrow w; w.from = hand; w.to = to; w.z0 = hz + 22; w.z1 = E.bodyZ(best); w.arc = std::min(60.0f, groundDist(hand, to) * 0.16f);
          w.T = T; w.target = foes[best].id; w.damage = S.damage; w.splash = S.splash; w.pierce = S.pierce; w.spec = t.spec; w.tower = ti;
          sound::playVarEx("tw_keep_release", 3, 0.4f, panOf(hand.x), 1, 0.09f, "keep_release");   // soft: the hit is what you hear
          arrows.push_back(w); t.fired = true;
          ar.drawT = -1; ar.loosedT = 0; ar.cd = S.reload * (0.92f + 0.16f * std::fmod(ti * 0.37f + a * 0.61f + E.now(), 1.0f));
        }
      }
    }
  }
  // arrows in flight
  for (auto& w : arrows) {
    w.t += dt;
    int i = E.find(w.target);
    if (w.t < w.T) {   // it reaches the body before its mark: it strikes there and is gone
      if (i < 0 || w.t < w.T * 0.5f) continue;
      const Vector2 g = Vector2Lerp(w.from, w.to, w.t / w.T);
      if (groundDist(E.all()[i].pos, g) > enemyDef(E.all()[i].kind).radius * 0.9f) continue;
      w.to = g;
    }
    const bool hit = i >= 0 && groundDist(E.all()[i].pos, w.to) < enemyDef(E.all()[i].kind).radius + (enemyDef(E.all()[i].kind).trait == Trait::Weave ? 8 : 22);   // weavers slip arrows aimed where they were going
    if (w.splash > 0) {   // blast: everything near the impact point
      fx.flare(w.to, w.z1, 3, w.splash);
      sound::play("tw_keep_blast_hit", 0.75f, panOf(w.to.x), 1, 0.08f);
      for (int k = (int)E.all().size() - 1; k >= 0; k--) {
        float d = groundDist(E.all()[k].pos, w.to);
        if (d < w.splash + enemyDef(E.all()[k].kind).radius) {
          if (w.tower >= 0 && w.tower < (int)list.size()) E.sink = &list[w.tower].dealt;
          E.src = TW_KEEP; bool killed = E.damage(k, w.damage * (k == i ? 1.0f : 0.6f), w.to, w.pierce, Hit::Blast);
          if (killed && w.tower < (int)list.size()) list[w.tower].kills++;
        }
      }
    } else if (hit) {
      if (w.tower >= 0 && w.tower < (int)list.size()) E.sink = &list[w.tower].dealt;
      if (w.spec == 1) sound::play("tw_keep_fire_hit", 0.6f, panOf(w.to.x), 1, 0.07f, "keep_hit");
      else if (w.spec == 2) sound::play("tw_keep_poison_hit", 0.6f, panOf(w.to.x), 1, 0.07f, "keep_hit");
      else if (enemyDef(E.all()[i].kind).armor >= 0.3f) sound::play("tw_keep_hit_3", 0.55f, panOf(w.to.x), 1, 0.07f, "keep_hit");   // it rings off armour
      else sound::playVarEx("tw_keep_hit", 2, 0.55f, panOf(w.to.x), 1, 0.07f, "keep_hit");
      E.src = TW_KEEP; bool killed = E.damage(i, w.damage, w.from, w.pierce, w.spec == 1 ? Hit::Fire : Hit::Pierce);
      if (w.spec == 1) { E.burn(i, 9, 3); fx.flare(E.all()[i].pos, E.bodyZ(i), 1, 8); }
      if (w.spec == 2) { E.poison(i, 7, 3, 0.33f); fx.flare(E.all()[i].pos, E.bodyZ(i), 2, 8); }
      if (killed && w.tower < (int)list.size()) list[w.tower].kills++;
    }
    w.t = 1e9f;   // done
  }
  arrows.erase(std::remove_if(arrows.begin(), arrows.end(), [](const Arrow& w) { return w.t > 1e8f; }), arrows.end());
  updateCoals(dt, E, fx);
  updateLobs(dt, E, fx);
  updateFireflies(dt, E);
  static const bool boltTest = std::getenv("EW_BOLTTEST") != nullptr;   // dev: every spire keeps a bolt leaping through three points beside it
  if (boltTest)
    for (int ti = 0; ti < (int)list.size(); ti++) {
      const Tower& t = list[ti];
      if (t.type != TW_STORM || t.build < 1 || ti % 2) continue;
      Bolt b; b.seed = (uint32_t)(ti * 31 + (int)(E.now() * 20)); b.charged = t.level >= 3; b.max = 0.05f;
      b.pts = { { t.pos.x, t.pos.y, spireTipZ(t.level) }, { t.pos.x + 70, t.pos.y + 50, 14 }, { t.pos.x + 120, t.pos.y + 30, 14 }, { t.pos.x + 160, t.pos.y + 70, 14 } };
      bolts.push_back(b);
    }
  for (auto& b : bolts) b.life += dt;
  bolts.erase(std::remove_if(bolts.begin(), bolts.end(), [](const Bolt& b) { return b.life >= b.max; }), bolts.end());
  {   // loop channels follow the field state every tick
    bool slag = false; for (auto& f : fires) if (f.slag && f.life > 0) slag = true;
    sound::loopSet("tw_slag_hiss", slag ? 0.6f : 0.0f);   // a slag pool hisses while it lies
    float charge = 0;
    for (auto& t : list) if (t.type == TW_STORM && t.build >= 1)
      charge = std::max(charge, std::clamp(t.idle / stormStats(t.level, t.spec).chargeTime, 0.0f, 1.0f));
    sound::loopSet("spire_charge_hum", charge * 0.85f);
  }
  list.erase(std::remove_if(list.begin(), list.end(), [](const Tower& t) { return t.sinking >= 1; }), list.end());
}

void Towers::submit(Renderer& R, const TowerArt& art, float t, float lightK) const {
  if (!art.ok) return;
  for (const Tower& tw : list) {
    if (tw.type == TW_FIREFLY) {   // the jar on its stump; the fireflies inside it glow through the glass
      const int lv = std::clamp(tw.level, 1, 3) - 1;
      if (art.firefly[lv] < 0) continue;
      DrawItem d; d.sprite = art.firefly[lv] + (int)(t * 5 + tw.pos.x * 0.37f) % FIREFLY_FRAMES;
      d.pos = tw.pos; d.depth = depthAt(tw.pos.y); d.shadow = 1; d.contact = 24;
      const float rise = tw.sinking >= 0 ? 1 - std::clamp(tw.sinking, 0.0f, 1.0f) : easeOutBack(tw.build);
      d.stretchY = std::max(0.02f, rise) * (1 + 0.05f * std::sin(tw.bump * 9) * tw.bump);
      if (tw.build < 1 || tw.sinking >= 0) { unsigned char g = (unsigned char)(170 + 85 * std::min(1.0f, rise)); d.tint = { g, (unsigned char)(g * 0.95f), (unsigned char)(g * 0.88f), 255 }; d.shadow = rise; }
      R.draw(d);
      const float on = tw.sinking >= 0 ? 1 - std::clamp(tw.sinking, 0.0f, 1.0f) : std::clamp(tw.build, 0.0f, 1.0f);
      const float flick = 0.9f + 0.1f * std::sin(t * 2.1f + tw.pos.x);
      R.light({ tw.pos, 50.0f, 120 * lightK, { 0.75f, 1.0f, 0.5f, 1 }, 0.5f * flick * lightK * on, false });
      if (tw.build < 1 || tw.sinking >= 0) continue;
      for (int j = 0; j < jarCount(tw.level); j++)   // the ones that live in the jars: a few in each, drifting
        for (int k = 0; k < (j ? 2 : 4); k++) {
          const float s = k * 2.39f + j * 1.3f + tw.pos.x * 0.01f;
          const Vector3 p = inJar(tw, j, t * (0.5f + 0.2f * k) + s, 0.3f + 0.2f * (k % 3), 0.5f + 0.42f * std::sin(t * (0.6f + 0.1f * k) + s));
          const float tw_ = 0.7f + 0.3f * std::sin(t * 3.3f + s * 5);
          R.spark({ p.x, p.y - p.z }, { 246, 255, 200, (unsigned char)(200 * tw_) }, 0.9f);
        }
      continue;
    }
    if (tw.type == TW_BIGTOP) {   // the tent beside the plot, the perch on it, Pip on top
      const int lv = std::clamp(tw.level, 1, 3) - 1;
      if (art.perch[lv] < 0 || art.tent < 0) continue;
      const float rise = tw.sinking >= 0 ? 1 - std::clamp(tw.sinking, 0.0f, 1.0f) : easeOutBack(tw.build);
      DrawItem tn; tn.sprite = art.tent; tn.pos = tw.tentPos; tn.depth = depthAt(tw.tentPos.y); tn.shadow = 1; tn.contact = 26;
      tn.stretchY = std::max(0.02f, rise) * (1 + 0.04f * std::sin(tw.bump * 9) * tw.bump);
      DrawItem d; d.sprite = art.perch[lv]; d.pos = tw.pos; d.depth = depthAt(tw.pos.y); d.shadow = 1; d.contact = 14;
      d.stretchY = std::max(0.02f, rise) * (1 + 0.05f * std::sin(tw.bump * 9) * tw.bump);
      if (tw.build < 1 || tw.sinking >= 0) { unsigned char g = (unsigned char)(170 + 85 * std::min(1.0f, rise)); d.tint = tn.tint = { g, (unsigned char)(g * 0.95f), (unsigned char)(g * 0.88f), 255 }; d.shadow = tn.shadow = rise; }
      R.draw(tn); R.draw(d);
      const float on = tw.sinking >= 0 ? 1 - std::clamp(tw.sinking, 0.0f, 1.0f) : std::clamp(tw.build, 0.0f, 1.0f);
      R.light({ tw.tentPos, 14.0f, 90 * lightK, { 1.0f, 0.7f, 0.4f, 1 }, 0.55f * lightK * on, false });   // lantern light from the doorway
      if (tw.build < 1 || tw.sinking >= 0) continue;
      DrawItem p;
      const float top = perchTopZ(tw.level);
      if (tw.pipAct >= PIP_BALLOON && tw.pipAct <= PIP_WAND) {
        const int a = tw.pipAct - PIP_BALLOON, n = PIP_ACT_FRAMES[a];
        static const float FT[3] = { 0.07f, 0.08f, 0.08f };
        p.sprite = art.pip[a] < 0 ? -1 : art.pip[a] + dirOfYaw(tw.pipYaw) * n + std::min(n - 1, (int)(tw.pipT / FT[a]));
      } else if (tw.pipAct >= PIP_IDLE0) {
        const int k = tw.pipAct - PIP_IDLE0, n = PIP_IDLE_FRAMES[k];
        p.sprite = art.pipIdle[k] < 0 ? -1 : art.pipIdle[k] + (int)(tw.pipT / 0.11f) % n;
      } else {   // resting: standing ready on the platform, feet planted, facing where he looks (the throw's first frame)
        const int a = tw.level >= 2 ? 1 : 0;
        p.sprite = art.pip[a] < 0 ? -1 : art.pip[a] + dirOfYaw(tw.pipYaw) * PIP_ACT_FRAMES[a];
      }
      if (p.sprite < 0) continue;
      p.pos = { tw.pos.x, tw.pos.y - top }; p.lift = top; p.shadow = 0;
      p.depth = depthAt(tw.pos.y) + 0.05f;
      R.draw(p);
      continue;
    }
    const bool mortar = tw.type == TW_MORTAR, spire = tw.type == TW_STORM;
    if (spire && art.spire[std::clamp(tw.level, 1, 3) - 1] < 0) continue;   // its art is missing
    int body = tw.spec ? 2 + tw.spec : tw.level - 1;
    DrawItem d;
    if (spire) d.sprite = art.spire[std::clamp(tw.level, 1, 3) - 1] + (int)(t * 9 + tw.pos.x * 0.37f) % SPIRE_FRAMES;   // the star turns, the orb pulses
    else d.sprite = (mortar ? art.mortar[std::min(body, 4)] : art.keep[body]) + tw.dir * TOWER_FRAMES + (int)(t * 6 + tw.pos.x) % TOWER_FRAMES;
    d.pos = tw.pos; d.depth = depthAt(tw.pos.y); d.shadow = 1; d.contact = 30;
    float rise = tw.sinking >= 0 ? 1 - std::clamp(tw.sinking, 0.0f, 1.0f) : easeOutBack(tw.build);
    d.stretchY = std::max(0.02f, rise) * (1 + 0.05f * std::sin(tw.bump * 9) * tw.bump);
    if (tw.build < 1 || tw.sinking >= 0) { unsigned char g = (unsigned char)(170 + 85 * std::min(1.0f, rise)); d.tint = { g, (unsigned char)(g * 0.95f), (unsigned char)(g * 0.88f), 255 }; d.shadow = rise; }
    R.draw(d);
    {   // its own light: a warm brazier glow round the keep (tinted by its specialisation)
      static const Col LC[4] = { { 1.0f, 0.72f, 0.42f, 1 }, { 1.0f, 0.52f, 0.24f, 1 }, { 0.62f, 1.0f, 0.42f, 1 }, { 1.0f, 0.82f, 0.4f, 1 } };
      float flick = 0.92f + 0.05f * std::sin(t * 7.3f + tw.pos.x) + 0.03f * std::sin(t * 13.1f + tw.pos.y);
      float on = tw.sinking >= 0 ? 1 - std::clamp(tw.sinking, 0.0f, 1.0f) : std::clamp(tw.build, 0.0f, 1.0f);
      const Col MC = tw.spec == 2 ? Col{ 1.0f, 0.42f, 0.18f, 1 } : Col{ 1.0f, 0.58f, 0.28f, 1 };   // the furnace: deeper orange
      if (spire) {   // a cool crystal light from the orb (the star: warm gold)
        const float charge = std::min(1.0f, tw.idle / stormStats(tw.level, tw.spec).chargeTime);
        const Col SC = tw.level >= 3 ? Col{ 1.0f, 0.84f, 0.5f, 1 } : Col{ 0.6f, 0.8f, 1.0f, 1 };
        R.light({ tw.pos, spireTipZ(tw.level), (130 + 10.0f * tw.level) * lightK, SC, (0.55f + 0.25f * charge) * flick * lightK * on, false });
      } else
      R.light({ tw.pos, mortar ? 30.0f : 70.0f, (150 + 12.0f * tw.level) * lightK, mortar ? MC : LC[tw.spec % 4], (mortar ? 0.85f : 0.75f) * flick * lightK * on, false });
    }
    if (tw.build < 1 || tw.sinking >= 0 || spire) continue;
    if (mortar) {   // the gun on its deck, turned to its aim, kicking back when it fires
      Vector2 g; float z; gunOf(tw, g, z);
      DrawItem p;
      const int frame = tw.recoil > 0.7f ? 1 : tw.recoil > 0.3f ? 2 : 0;
      p.sprite = art.gun[std::min(body, 4)] + dirOfYaw(tw.gunYaw) * GUN_FRAMES + frame;
      p.pos = { g.x, g.y - z }; p.lift = z; p.shadow = 0;
      p.depth = depthAt(tw.pos.y) + 0.05f;
      R.draw(p);
      continue;
    }
    for (int a = 0; a < tw.level; a++) {   // the crew
      const Archer& ar = tw.crew[a];
      Vector2 g; float z; handOf(tw, a, g, z);
      int frame = ar.drawT >= 0 ? 2 + std::min(2, (int)(ar.drawT / 0.12f)) : ar.loosedT < 0.18f ? 5 : ar.moving ? ((int)ar.walk % 2) : ((int)(ar.idleT * 1.6f + a) % 2);
      if (ar.moving) z += std::abs(std::sin(ar.walk * PIF)) * 1.5f;   // a little bob as it walks
      DrawItem p;
      p.sprite = art.archer + dirOfYaw(ar.yaw) * ARCHER_FRAMES + frame;
      p.pos = { g.x, g.y - z }; p.lift = z; p.shadow = 0;
      p.depth = depthAt(tw.pos.y) + 0.05f + (g.y - tw.pos.y) * 0.0005f;   // the crew stands on its tower: always drawn over it, front ones over back ones
      R.draw(p);
    }
  }
  for (const Arrow& w : arrows) {   // arrows in flight
    float u = std::clamp(w.t / w.T, 0.0f, 1.0f);
    Vector2 g = { w.from.x + (w.to.x - w.from.x) * u, w.from.y + (w.to.y - w.from.y) * u };
    float z = w.z0 + (w.z1 - w.z0) * u + w.arc * 4 * u * (1 - u);
    // its true flight direction: heading over the ground, and pitch from the climb / fall of the arc
    const float hs = std::max(1.0f, groundDist(w.from, w.to) / w.T);                  // ground speed
    const float vz = ((w.z1 - w.z0) + w.arc * 4 * (1 - 2 * u)) / w.T;                 // vertical speed
    const float pitch = std::atan2(vz, hs) * 180.0f / PIF;
    const int pf = std::clamp((int)std::lround((pitch + 64.0f) / 128.0f * (ARROW_PITCHES - 1)), 0, ARROW_PITCHES - 1);
    DrawItem p;
    p.sprite = art.arrow + dirOfYaw(yawOf({ w.to.x - w.from.x, w.to.y - w.from.y })) * ARROW_PITCHES + pf;
    const float zf = z - ARROW_MID * 2;                                               // the sprite's foot sits below the arrow's middle
    p.pos = { g.x, g.y - zf }; p.lift = std::max(0.0f, zf); p.depth = depthAt(g.y) + 0.3f; p.shadow = 0.5f;
    if (w.spec == 1) p.tint = { 255, 190, 140, 255 }; else if (w.spec == 2) p.tint = { 190, 255, 150, 255 }; else if (w.spec == 3) p.tint = { 255, 230, 160, 255 };
    R.draw(p);
  }
  for (const Puddle& pd : puddles) {   // slime on the road, shrinking away in its last second
    if (art.puddle < 0) break;
    DrawItem p; p.sprite = art.puddle; p.pos = pd.pos; p.depth = depthAt(pd.pos.y) - 0.4f; p.shadow = 0;
    p.scale = std::min(1.0f, (pd.max - pd.life) / 0.8f) * std::min(1.0f, pd.life / 0.12f + 0.4f);
    R.draw(p);
  }
  for (const Lob& l : lobs) {   // Pip's balloons and slime balls, wobbling through their arc
    const int base = art.lob[l.slime ? 1 : 0];
    if (base < 0) continue;
    const float u = std::clamp(l.t / l.T, 0.0f, 1.0f);
    const Vector2 g = { l.from.x + (l.to.x - l.from.x) * u, l.from.y + (l.to.y - l.from.y) * u };
    const float z = l.z0 * (1 - u) + l.arc * 4 * u * (1 - u);
    DrawItem p; p.sprite = base + (int)(l.t * 12) % 4;
    p.pos = { g.x, g.y - z }; p.lift = z; p.depth = depthAt(g.y) + 0.3f; p.shadow = 0.6f; p.contact = z < 3 ? 4 : 0;
    R.draw(p);
  }
  for (const Coal& c : coals) {   // coals: in a high arc, hopping, or rolling along the road
    if (c.t < 0 || c.phase == 3) continue;
    Vector2 g = c.pos; float z = 0;
    if (c.phase == 0) { float u = std::clamp(c.t / c.T, 0.0f, 1.0f); g = { c.from.x + (c.to.x - c.from.x) * u, c.from.y + (c.to.y - c.from.y) * u }; z = c.z0 * (1 - u) + c.arc * 4 * u * (1 - u); }
    else if (c.phase == 1) { float u = std::clamp(c.hopT, 0.0f, 1.0f); z = 16 * 4 * u * (1 - u); }
    DrawItem p;
    p.sprite = art.coal + ((int)c.spin % COAL_FRAMES + COAL_FRAMES) % COAL_FRAMES;
    p.pos = { g.x, g.y - z }; p.lift = z; p.depth = depthAt(g.y) + 0.3f; p.shadow = 0.6f; p.contact = z < 2 ? 6 : 0;
    R.draw(p);
    R.light({ g, z + 6, 70 * lightK, { 1.0f, 0.55f, 0.25f, 1 }, 0.8f * lightK, false });
  }
  for (const Bolt& b : bolts) {   // lightning: a jagged line of light from the tip through every foe it leapt to
    const float k = 1 - b.life / b.max;
    const uint32_t flick = b.seed + (uint32_t)(t * 30);   // it re-forks a few times while it lasts
    auto hash = [](uint32_t h) { h ^= h >> 16; h *= 0x7feb352dU; h ^= h >> 15; h *= 0x846ca68bU; h ^= h >> 16; return (h & 0xffff) / 65535.0f; };
    const Color core = b.charged ? Color{ 255, 248, 220, (unsigned char)(255 * k) } : Color{ 220, 240, 255, (unsigned char)(255 * k) };
    const Color halo = b.charged ? Color{ 255, 214, 120, (unsigned char)(110 * k) } : Color{ 120, 180, 255, (unsigned char)(110 * k) };
    for (size_t i = 1; i < b.pts.size(); i++) {
      const Vector2 a = { b.pts[i - 1].x, b.pts[i - 1].y - b.pts[i - 1].z }, c = { b.pts[i].x, b.pts[i].y - b.pts[i].z };
      const float len = std::sqrt((c.x - a.x) * (c.x - a.x) + (c.y - a.y) * (c.y - a.y));
      const Vector2 nrm = { -(c.y - a.y) / std::max(1.0f, len), (c.x - a.x) / std::max(1.0f, len) };
      const int segs = std::max(3, (int)(len / 14));
      Vector2 prev = a;
      for (int s = 1; s <= segs; s++) {
        const float u = (float)s / segs, j = s == segs ? 0 : (hash(flick * 131 + (uint32_t)(i * 17 + s)) - 0.5f) * std::min(14.0f, len * 0.2f);
        const Vector2 cur = { a.x + (c.x - a.x) * u + nrm.x * j, a.y + (c.y - a.y) * u + nrm.y * j };
        const float sl = std::sqrt((cur.x - prev.x) * (cur.x - prev.x) + (cur.y - prev.y) * (cur.y - prev.y));
        const int n = std::max(1, (int)(sl / 1.2f));
        for (int q = 0; q <= n; q++) {
          const Vector2 p = { prev.x + (cur.x - prev.x) * q / n, prev.y + (cur.y - prev.y) * q / n };
          R.dot(p, core, 1.4f, true);
          if (q % 3 == 0) R.dot(p, halo, 3.6f, true);
        }
        prev = cur;
      }
      R.light({ { b.pts[i].x, b.pts[i].y }, b.pts[i].z, 90 * lightK, b.charged ? Col{ 1.0f, 0.85f, 0.55f, 1 } : Col{ 0.55f, 0.75f, 1.0f, 1 }, 1.1f * k * lightK, false });
    }
  }
  for (const Firefly& f : flies) {   // fireflies out of the jar: a soft point of light, a short fading trail
    const float tw_ = 0.75f + 0.25f * std::sin(t * 4.1f + f.seed * 3);
    if (f.state == 0) {   // resting in the jar
      R.spark({ f.p.x, f.p.y - f.p.z }, { 246, 255, 200, (unsigned char)(210 * tw_) }, 0.9f);
      continue;
    }
    for (int k = 2; k >= 1; k--) {
      const Vector3 q = Vector3Subtract(f.p, Vector3Scale(f.v, 0.035f * k));
      R.spark({ q.x, q.y - q.z }, { 220, 250, 150, (unsigned char)(90 / k) }, 0.7f);
    }
    R.spark({ f.p.x, f.p.y - f.p.z }, { 250, 255, 214, 255 }, 1.4f);
    R.light({ { f.p.x, f.p.y }, f.p.z, (f.state == 2 ? 34.0f : 24.0f) * lightK, { 0.75f, 1.0f, 0.5f, 1 }, (f.state == 2 ? 0.55f : 0.35f) * tw_ * lightK, false });
  }
  for (const FirePatch& f : fires) {   // burning ground glows (a slag pool brightly)
    if (!f.slag && !f.lit) continue;
    float k = std::clamp(f.life / std::min(1.2f, f.max), 0.0f, 1.0f), flick = 0.85f + 0.15f * std::sin(t * 11 + f.pos.x);
    R.light({ f.pos, 6, (f.slag ? 120.0f : 60.0f) * lightK, { 1.0f, 0.45f, 0.18f, 1 }, (f.slag ? 0.9f : 0.5f) * k * flick * lightK, false });
  }
}

} // namespace ew
