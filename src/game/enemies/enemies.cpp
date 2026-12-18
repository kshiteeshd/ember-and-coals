#include "game/enemies/death_sheets.h"
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include "game/ui/theme.h"
#include "game/enemies/enemies.h"
#include "game/economy/economy.h"
#include "game/fx/particles.h"
#include "game/sound.h"
#include "engine/render/renderer.h"
#include "game/world/world_view.h"
#include "game/fx/particles.h"
#include <algorithm>
#include "engine/core/rng.h"
#include <cmath>

namespace ew {

// Names the way most invented-language names work (and real ones): syllables of an onset, a
// vowel and an optional coda, onsets and codas drawn from clusters a speaker can say, weighted so
// plain consonants and short vowels come most. The sounds lean dark and soft (th, sh, v, r, l; few
// hard stops), fitting creatures of the gloam. A word is built to an exact length by trying
// syllable runs until one lands on it.
std::string enemyName(uint32_t id) {
  struct W { const char* s; int w; };
  static const W ON[] = { { "", 3 }, { "b", 2 }, { "d", 3 }, { "g", 2 }, { "k", 2 }, { "l", 4 }, { "m", 4 }, { "n", 3 }, { "r", 4 }, { "s", 4 },
                          { "t", 2 }, { "v", 4 }, { "z", 2 }, { "th", 3 }, { "sh", 3 }, { "gr", 1 }, { "dr", 2 }, { "kr", 1 }, { "vr", 1 },
                          { "sk", 1 }, { "br", 1 }, { "h", 2 }, { "y", 1 }, { "w", 1 } };
  static const W NU[] = { { "a", 6 }, { "e", 5 }, { "i", 4 }, { "o", 5 }, { "u", 4 }, { "ae", 1 }, { "ai", 1 }, { "au", 1 }, { "ei", 1 }, { "ou", 1 } };
  static const W CO[] = { { "", 12 }, { "n", 3 }, { "r", 3 }, { "l", 3 }, { "s", 2 }, { "k", 2 }, { "th", 2 }, { "m", 2 }, { "x", 1 }, { "sh", 1 }, { "sk", 1 } };
  uint64_t st = hash64(id * 0x9E3779B97F4A7C15ULL + 0x51ED);
  auto next = [&]() { st = hash64(st + 0x2545F4914F6CDD1DULL); return st; };
  auto pick = [&](const W* t, int n) { int tot = 0; for (int i = 0; i < n; i++) tot += t[i].w; int r = (int)(next() % tot); for (int i = 0; i < n; i++) { if ((r -= t[i].w) < 0) return t[i].s; } return t[0].s; };
  auto word = [&](int len) {
    for (int tries = 0; tries < 60; tries++) {
      std::string w;
      bool closed = false;   // the last syllable ended in a consonant: the next starts on a plain one
      while ((int)w.size() < len) {
        std::string syl = pick(ON, 24);
        if (closed) while (syl.size() > 1 || syl.empty()) syl = pick(ON, 24);   // no clusters meeting (no "shsk")
        else if (!w.empty() && syl.empty()) syl = "r";                       // no two vowels meeting across syllables
        syl += pick(NU, 10);
        closed = next() % 3 == 0;
        if (closed) { const char* c = pick(CO, 11); closed = *c != 0; syl += c; }
        w += syl;
      }
      if ((int)w.size() == len) { w[0] = (char)std::toupper((unsigned char)w[0]); return w; }
    }
    std::string w = std::string(pick(ON + 1, 23)) + pick(NU, 5);   // (a short fallback)
    w[0] = (char)std::toupper((unsigned char)w[0]);
    return w;
  };
  if (next() % 3 == 0) { const int a = 2 + (int)(next() % 4), b = 2 + (int)(next() % 4); return word(a) + " " + word(b); }
  return word(2 + (int)(next() % 7));
}

namespace {
float wrapPi(float a) { while (a > PIF) a -= TAU; while (a < -PIF) a += TAU; return a; }
/** Facing (radians, 0 = toward the camera) of a screen-space movement vector; same convention as
 *  the 16 sheet directions (see dirToward in map.h). */
float yawOf(Vector2 v) { return std::atan2(v.x, v.y * (64.0f / 44.0f)); }
int nearestIndex(const std::vector<Vector2>& L, Vector2 p) {
  int bi = 0; float bd = 1e9f;
  for (int i = 0; i < (int)L.size(); i++) { float d = groundDist(L[i], p); if (d < bd) { bd = d; bi = i; } }
  return bi;
}
}

void Enemies::setMap(const Map& m) {
  routes.clear();
  rifts = m.rifts(); hearts = m.hearts(); roadHalf = m.roadHalf; widen = m.widen; world = m.world;
  mandala = m.spawnIsMandala() && !m.spawnIsEdge(); edge = m.spawnIsEdge(); lastSpawn.assign(rifts.size(), -1e9f);
  water.clear();   // the shore: where lake arrivals climb out
  for (auto& p : m.ponds) for (int k = 0; k < 16; k++) { float a = k * TAU / 16; water.push_back({ p.c.x + std::cos(a) * p.rx * 0.85f, p.c.y + std::sin(a) * p.ry * 0.85f }); }
  for (auto& l : m.lakes) for (int k = 0; k < 24; k++) { float a = k * TAU / 24; water.push_back({ l.c.x + std::cos(a) * l.r * 0.8f, l.c.y + std::sin(a) * l.r * 0.8f * 0.55f }); }
  for (auto& rv : m.rivers) for (size_t k = 0; k < rv.line.size(); k += 3) water.push_back(rv.line[k]);
  // entry paths: the trunk from its start, or a branch line + the trunk from the junction
  struct Part { std::vector<Vector2> pts; int entry; };
  std::vector<Part> starts = { { m.roadLine, 0 } };
  for (auto& b : m.branches) {
    if (!b.entry || b.line.size() < 2) continue;
    std::vector<Vector2> p = b.line;
    int j = nearestIndex(m.roadLine, b.line.back());
    p.insert(p.end(), m.roadLine.begin() + std::min(j + 1, (int)m.roadLine.size()), m.roadLine.end());
    starts.push_back({ p, 1 + b.portal });
  }
  for (auto& st : starts) {
    // exits: stay on the trunk to the main Heartflame, or leave at a fork
    std::vector<std::pair<std::vector<Vector2>, int>> ends = { { st.pts, 0 } };
    for (auto& b : m.branches) {
      if (b.entry || b.line.size() < 2) continue;
      int j = nearestIndex(st.pts, b.line.front());
      std::vector<Vector2> p(st.pts.begin(), st.pts.begin() + j + 1);
      p.insert(p.end(), b.line.begin() + 1, b.line.end());
      ends.push_back({ p, 1 + b.portal });
    }
    for (auto& [pts, ex] : ends) {
      Route ro; ro.pts = pts; ro.entry = st.entry; ro.exit = ex; ro.acc.push_back(0);
      if (edge && ro.pts.size() >= 2) {   // they walk in from off screen: the road runs on behind the spawn
        Vector2 back = Vector2Normalize(Vector2Subtract(ro.pts[0], ro.pts[std::min<size_t>(4, ro.pts.size() - 1)]));
        for (int k = 1; k <= 4; k++) ro.pts.insert(ro.pts.begin(), Vector2Add(pts[0], Vector2Scale(back, 60.0f * k)));   // nearest first: each goes in front, so the farthest leads
      }
      for (size_t i = 1; i < ro.pts.size(); i++) { ro.len += groundDist(ro.pts[i - 1], ro.pts[i]); ro.acc.push_back(ro.len); }
      routes.push_back(ro);
    }
  }
  list.clear(); queue.clear();
}

Vector2 Enemies::at(const Route& ro, float s, Vector2* tangent) const {
  auto it = std::upper_bound(ro.acc.begin(), ro.acc.end(), s);
  int i = std::clamp((int)(it - ro.acc.begin()) - 1, 0, (int)ro.pts.size() - 2);
  float seg = std::max(1e-4f, ro.acc[i + 1] - ro.acc[i]), t = std::clamp((s - ro.acc[i]) / seg, 0.0f, 1.0f);
  // tangent averaged over a short window: smooth turning through bends
  if (tangent) {
    int a = std::max(0, i - 3), b = std::min((int)ro.pts.size() - 1, i + 4);
    *tangent = Vector2Normalize(Vector2Subtract(ro.pts[b], ro.pts[a]));
  }
  return Vector2Lerp(ro.pts[i], ro.pts[i + 1], t);
}

// ---------------------------------------------------------------- sound (tools/audio/creatures.py)
// Each family has its own voice (hurt), its own death (an effect, no voice) and a quiet attack.
// An enhanced form is its family, three semitones deeper. Hurt is kept sparse: a real blow, a
// family heard at most every 0.4 s, and no more than a dozen foes a second across the field.
namespace {
const char* famOf(EnemyKind k) {
  static const char* F[] = { "gloamling", "husk", "duskmoth", "bramble", "skitterling", "thornboar", "boghopper",
                             "inkslime", "inklet", "bonewalker", "shade", "hollowhound", "voidray", "elf", "goblin",
                             "wolf", "mongoose", "bat", "ifrit", "ifrit", "magus", "magus", "shinobi", "shinobi",
                             "rakshasa", "rakshasa", "nehebkau", "nehebkau", "yogi", "yogi" };
  static_assert(sizeof(F) / sizeof(F[0]) == ENEMY_KINDS, "one family per kind");
  return F[(int)k];
}
float pitchOf(const Enemy& e) { return isEnhanced(e.kind, e.tier) ? 0.84f : 1.0f; }
float famLast[ENEMY_KINDS] = {};
bool enemySfx(const Enemy& e, const char* ev, int n, float vol, float famGap, float now) {
  const int f = (int)e.kind;
  if (famGap > 0) { if (now - famLast[f] < famGap && now >= famLast[f]) return false; famLast[f] = now; }
  char base[48]; std::snprintf(base, sizeof(base), "en_%s_%s", famOf(e.kind), ev);
  sound::playVarEx(base, n, vol, sound::panOf(e.pos.x), pitchOf(e), 0.0f, nullptr);
  return true;
}
void traitSfx(const char* cue, Vector2 at, float vol, float gap) { sound::play(cue, vol, sound::panOf(at.x), 1, gap); }
} // namespace

void Enemies::spawn(EnemyKind k, int entry, int tier, int from) {
  const EnemyDef& d = enemyDef(k);
  kindStats(k).spawned++;
  Enemy e; e.kind = k; e.tier = std::clamp(tier, 0, ENEMY_TIERS - 1); e.hp = e.maxHp = e.trail = tierHp(d, e.tier) * hpScale; e.seed = r.range(0, 100); e.id = nextId++;
  if (mandala && from == ARRIVE_ROAD) e.rise = 0;
  if (!rifts.empty() && entry % (int)rifts.size() < (int)lastSpawn.size()) lastSpawn[entry % rifts.size()] = clock;
  {   // every enemy follows the road, flyers too (above it)
    std::vector<int> mine;
    for (int i = 0; i < (int)routes.size(); i++) if (routes[i].entry == entry % (int)rifts.size()) mine.push_back(i);
    if (mine.empty()) return;
    e.route = mine[r.rangei(0, (int)mine.size() - 1)];   // its exit, chosen at the rift
    Vector2 tg; e.pos = at(routes[e.route], 0, &tg); e.yaw = yawOf(tg);
    e.lane = e.laneGoal = r.range(-0.7f, 0.7f);
    const Route& ro = routes[e.route];
    if (from == ARRIVE_SKY && !d.flying) {   // drifts down under a parachute onto the road, somewhere along it
      e.arrive = ARRIVE_SKY; e.s = ro.len * r.range(0.22f, 0.55f);
      Vector2 tg; e.pos = at(ro, e.s, &tg); e.yaw = yawOf(tg);
      e.alt = 330 + r.range(0, 60);
    } else if (from == ARRIVE_LAKE && !d.flying && !water.empty()) {   // climbs out of the water nearest the road
      float best = 1e18f; int bi = 0, bs = 0;
      for (int si = (int)(ro.len * 0.12f); si < (int)(ro.len * 0.7f); si += 24) {
        Vector2 c = at(ro, (float)si, nullptr);
        for (int w = 0; w < (int)water.size(); w++) { float dd = groundDist(c, water[w]) * groundDist(c, water[w]) + r.range(0, 900); if (dd < best) { best = dd; bi = w; bs = si; } }
      }
      e.arrive = ARRIVE_LAKE; e.s = (float)bs; e.from = water[bi]; e.pos = water[bi]; e.rise = 0;
      e.yaw = yawOf(Vector2Subtract(at(ro, e.s, nullptr), e.pos));
    }
  }
  list.push_back(e);
  if (!frozen) {
    if (d.size >= 128) traitSfx("arr_boss", e.pos, 1.0f, 4.0f);
    else if (e.arrive == ARRIVE_SKY) traitSfx("arr_sky", e.pos, 0.7f, 1.2f);
    else if (e.arrive == ARRIVE_LAKE) traitSfx("arr_lake", e.pos, 0.7f, 1.2f);
    else if (e.rise < 1) traitSfx("arr_mandala", e.pos, 0.6f, 1.5f);
  }
}

void Enemies::showcase(Vector2 c) {
  list.clear(); queue.clear(); frozen = true;
  std::vector<int> only;   // dev: EW_KINDS=2,9,7 shows just those, in one row
  if (const char* v = std::getenv("EW_KINDS")) for (const char* p = v; *p;) { only.push_back(std::atoi(p)); while (*p && *p != ',') p++; if (*p) p++; }
  for (int k = 0; k < ENEMY_KINDS; k++) {
    const int at = only.empty() ? k : (int)(std::find(only.begin(), only.end(), k) - only.begin());
    if (!only.empty() && at >= (int)only.size()) continue;
    const EnemyDef& d = enemyDef((EnemyKind)k);
    Enemy e; e.kind = (EnemyKind)k; e.hp = e.maxHp = e.trail = d.hp; e.seed = (float)k * 7; e.id = nextId++;
    const int row = only.empty() ? (k < 9 ? 0 : 1) : 0, col = only.empty() ? k % 9 : at;
    e.pos = only.empty() ? Vector2{ c.x + (col - 4) * 58.0f, c.y + (row ? 70.0f : -20.0f) } : Vector2{ c.x + (col - (only.size() - 1) * 0.5f) * 80.0f, c.y + 20 };
    e.alt = d.flying ? 26 : 0; e.yaw = 0.35f; e.route = 0;
    list.push_back(e);
  }
}

void Enemies::hitTestStep(int n) {
  if (list.empty()) return;
  const int i = n % (int)list.size(), k = (n / (int)list.size() + i) % 6;
  const float a = 2.4f + std::sin(n * 1.7f) * 0.8f;   // blows from the camera's side, varied
  damage(i, list[i].maxHp * 0.08f, { list[i].pos.x + std::cos(a) * 60, list[i].pos.y + std::sin(a) * 40 }, 0, (Hit)k);
  if (k == (int)Hit::Slash) bleed(i, list[i].maxHp * 0.01f, 3);
}

void Enemies::stun(int i, float secs) {
  if (i < 0 || i >= (int)list.size() || enemyDef(list[i].kind).flying) return;
  Enemy& e = list[i];
  secs *= ccTake(enemyDef(e.kind), e.tier);
  if (secs >= 0.5f) {   // a real stun counts: the same foe stunned again within 6 s gets half, then a quarter, then 4 s free
    if (e.stunImmune > 0) return;
    secs *= e.stunN == 0 ? 1.0f : e.stunN == 1 ? 0.5f : 0.25f;
    if (e.stunN == 0) e.stunWin = 6;
    if (++e.stunN >= 3) { e.stunImmune = secs + 4; e.stunN = 0; }
  }
  e.stunT = std::max(e.stunT, secs);
}

void Enemies::fireOn(Enemy& e, float& dps, float& secs) {
  if (wet(e)) {   // steam: the fire hisses out sooner, and the foe stumbles in the cloud
    secs *= 0.5f; e.slowT = std::max(e.slowT, 1.0f); e.slow = std::max(e.slow, 0.2f * ccTake(enemyDef(e.kind), e.tier));
    if (fx && r.chance(0.5f)) fx->smoke(e.pos, e.alt + enemyDef(e.kind).height * 0.5f, 2, enemyDef(e.kind).radius * 0.5f);
  }
  if (e.coatKind == 2 && e.coatT > 0) dps *= 1.5f;   // slime catches
  if (weather == Weather::Ash) dps *= 1.25f;
  if (weather == Weather::Snow) secs *= 0.75f;
  if (isSpecial(e.tier)) dps *= 0.5f;
}

void Enemies::slipped(const Enemy& e) { if (!frozen) traitSfx("tr_slip", e.pos, 0.55f, 0.6f); }

static KindStats g_kindStats[ENEMY_KINDS];
KindStats& kindStats(EnemyKind k) { return g_kindStats[(int)k % ENEMY_KINDS]; }
void resetKindStats() { for (auto& s : g_kindStats) s = {}; }

bool Enemies::damage(int i, float amount, Vector2 from, float pierce, Hit hit) {
  const int from_ = src; src = -1;   // who struck (the ledger), cleared whatever happens next
  float* sk = sink; sink = nullptr;
  if (i < 0 || i >= (int)list.size()) return false;
  Enemy& e = list[i];
  if (e.hidden) return false;   // phased out, or lying as bones: the blow passes through
  const EnemyDef& d = enemyDef(e.kind);
  const float mul = hitMul(e.kind, hit);
  if (mul <= 0) { kindStats(e.kind).immune += amount; if (fx && r.chance(0.3f)) fx->smoke(e.pos, bodyZ(i), 1, d.radius * 0.4f); return false; }   // it cannot be hurt that way
  if (d.trait == Trait::Dodge && !heroBlow && e.litT <= 0 && (hit == Hit::Pierce || hit == Hit::Shock) && r.chance(folkVariant(e.kind) ? 0.5f : 0.35f)) {   // sidestepped
    e.dodgeT = 0.22f; if (fx) fx->footDust(e.pos); kindStats(e.kind).dodged += amount; traitSfx("tr_dodge", e.pos, 0.7f, 0.25f);
    return false;
  }
  amount *= mul;
  if (e.stunt == 1) amount *= 0.5f;   // the Yogi on his stick, unshaken
  e.trail = std::max(e.trail, e.hp);
  if (hit == Hit::Shock && wet(e)) amount *= 1.25f;                 // lightning through water
  if (hit == Hit::Fire && weather == Weather::Ash) amount *= 1.25f;   // ash in the air: fire runs hotter
  float dealt = amount * (1 - tierArmor(d, e.tier) * (1 - pierce));
  if (e.ward > 0) { traitSfx("tr_ward_hit", e.pos, 0.6f, 0.15f); const float soak = std::min(e.ward, dealt); e.ward -= soak; dealt -= soak; kindStats(e.kind).warded += soak; if (e.ward <= 0 && fx) fx->zap(e.pos, bodyZ(i)); }   // the Magus's ward takes it first
  if (e.exposedT > 0 && !heroBlow) dealt *= 1.15f;
  if (e.markedT > 0 || e.litT > 0) dealt *= std::max(e.markedT > 0 ? 1.2f : 1.0f, e.litT > 0 ? 1 + e.litBonus : 1.0f);   // a mark and a firefly don't stack: the stronger holds
  { const float got = std::min(dealt, std::max(0.0f, e.hp)); KindStats& ks = kindStats(e.kind);
    if (sk) *sk += got;
    ks.dmg[std::clamp((int)hit, 0, 5)] += got; ks.bySrc[heroBlow ? 4 : from_ >= 0 && from_ < 4 ? from_ : 5] += got; }
  e.hp -= dealt;
  Vector2 dir = from.x > -1e8f ? Vector2{ e.pos.x - from.x, e.pos.y - from.y } : Vector2{ r.range(-1, 1), r.range(-1, 1) };
  if (fx)   // what struck it, in its own fluid
    fx->impact(hit, e.pos, bodyZ(i), dir, fluidOf(e.kind), std::clamp(dealt / e.maxHp * 40, 2.0f, 10.0f) * (d.size >= 128 ? 1.6f : 1.0f), d.radius, d.height);
  // the reaction: a white-hot blink, then pink; a flinch away from the blow; a squash if it was heavy
  const bool boss = d.size >= 128, heavy = hit == Hit::Blunt || hit == Hit::Blast || dealt > e.maxHp * 0.15f;
  e.hitFlash = 0.14f;
  e.whiteT = boss ? 0.02f : 0.035f;
  if (hit == Hit::Shock) e.shockT = 0.05f;
  const float dl = std::sqrt(dir.x * dir.x + dir.y * dir.y);
  if (dl > 1e-3f && (!boss || heavy)) { e.flinchDir = { dir.x / dl, dir.y / dl * 0.69f }; e.flinch = std::max(e.flinch, heavy ? 2.5f : 1.5f); }
  if (heavy) e.squash = boss ? 0.5f : 1.0f;
  if (hit == Hit::Fire) e.scorch = std::min(0.35f, e.scorch + 0.03f);
  e.lastHit = hit;
  e.barT = 3.0f;
  if (d.trait == Trait::Charge && e.chargeCd <= 0 && e.hp > 0) { e.chargeT = 1.3f; e.chargeCd = 5.0f; if (fx) fx->dustRing(e.pos, 22, false); traitSfx("tr_charge", e.pos, 0.8f, 0.4f); }   // struck: it charges
  if (d.trait == Trait::Brute && e.hp > 0 && e.hp < e.maxHp * 0.4f && e.hp + dealt >= e.maxHp * 0.4f) traitSfx("tr_brute", e.pos, 0.9f, 0.5f);   // it begins to rage
  if (e.hp > 0 && !frozen && (dealt >= e.maxHp * 0.04f || hit == Hit::Blast || hit == Hit::Blunt)) {
    static float hurtAt = -1; static int hurtN = 0;   // a dozen a second at most, field-wide
    if (clock - hurtAt > 1 || clock < hurtAt) { hurtAt = clock; hurtN = 0; }
    if (hurtN < 12 && enemySfx(e, "hurt", 3, 0.75f, 0.4f, clock)) hurtN++;
  }
  return e.hp <= 0;
}

Vector2 Enemies::predict(int i, float secs) const {
  const Enemy& e = list[i];
  const EnemyDef& d = enemyDef(e.kind);
  const float spd = d.speed * tierDef(e.tier).speed * speedScale * paceMul(e) * (1 - e.slow);
  if (e.rise < 1) return e.pos;
  Vector2 tg; Vector2 c = at(routes[e.route], e.s + spd * secs, &tg);
  return { c.x + (e.pos.x - at(routes[e.route], e.s, nullptr).x), c.y + (e.pos.y - at(routes[e.route], e.s, nullptr).y) };   // keep its lane offset
}

float Enemies::progress(int i) const {
  const Enemy& e = list[i];
  return routes[e.route].len > 0 ? e.s / routes[e.route].len : 0;
}

int Enemy::frame() const {
  const EnemyDef& d = enemyDef(kind);
  if (stunt && isYogi(kind) && atkT < 0) {   // the Yogi's stunts: onto the stick and the tree pose, or the lotus float
    const int b = d.frames + 2 * ATK_FRAMES;
    if (stunt == 1) {
      const float u = stuntT, dur = TREE_T;
      if (u < 0.24f) return b + std::min(1, (int)(u / 0.12f));
      if (u > dur - 0.24f) return b + 8 + std::min(1, (int)((u - (dur - 0.24f)) / 0.12f));
      return b + 2 + (int)((u - 0.24f) / 0.2f) % 6;
    }
    return b + YOGI_TREE + std::clamp((int)(stuntT / lotusT() * YOGI_LOTUS), 0, YOGI_LOTUS - 1);
  }
  if (atkT >= 0 && enemyAttacks(kind)) {   // fighting: the attack's frames, then standing between blows
    float t = atkT;
    for (int f = 0; f < ATK_FRAMES; f++) { if (t < ATK_DUR[f]) return d.frames + (atk - 1) * ATK_FRAMES + f; t -= ATK_DUR[f]; }
    return 0;
  }
  return ((int)std::floor(anim * d.frames) % d.frames + d.frames) % d.frames;
}

void Enemies::smite(Vector2 p, float radius, float frac) {
  for (int i = 0; i < (int)list.size(); i++)
    if (groundDist(list[i].pos, p) < radius + enemyDef(list[i].kind).radius) damage(i, list[i].maxHp * frac);
}

// Death: the body collapses into ink (a corpse that flattens, darkens and fades), an ink burst and
// a puddle mark the spot, and the bounty floats up as embers.
void Enemies::kill(size_t i) {
  const Enemy& e = list[i];
  const EnemyDef& d = enemyDef(e.kind);
  int dir = ((int)std::lround(e.yaw / (TAU / 16)) % 16 + 16) % 16;
  if (sheets && sheets->ok && deaths.atlas) {   // broken into its own pixels, the way the killing blow decides
    deaths.fx = fx;
    const int dt = folkKind(e.kind) ? 0 : std::clamp(e.tier, 0, (int)ENHANCED);
    const int fall = sheets->death[DS_FALL][dt][(int)e.kind], cut = sheets->death[DS_CUT][dt][(int)e.kind];
    deaths.spawn(e.kind, sheets->of(e.kind, e.tier) + dir * enemyFrames(e.kind) + e.frame(), e.pos, e.alt, e.lastHit, e.flinchDir, e.scorch,
                 fall ? fall + dir * DEATH_FRAMES : 0, cut ? cut + dir * DEATH_FRAMES : 0);
  } else corpses.push_back({ e.kind, e.tier, e.pos, e.alt, 0, dir, e.frame(), 0 });
  if (kindling && e.burnT > 0 && !d.flying && kindled.size() < 16) kindled.push_back(e.pos);
  if (fx) {
    if (!sheets) fx->gush(e.pos, e.alt, fluidOf(e.kind), d.size * 0.25f);   // (a death makes its own)
    const float z = e.alt + d.height * 0.45f;   // the last blow's mark
    if (!sheets) {   // (a death makes its own)
      if (e.lastHit == Hit::Fire) { fx->smoke(e.pos, z, 2, d.radius * 0.5f); fx->flare(e.pos, z, 1, 8); }   // ash and embers
      else if (e.lastHit == Hit::Shock) { fx->zap(e.pos, z); fx->zap(e.pos, z * 0.5f); }
    }
  }
  const int bounty = std::max(1, (int)std::lround(bountyOf(e.kind, e.tier) * bountyMul));   // by threat, scaled by the level's tier and wave (economy.h)
  floaters.push_back({ { e.pos.x, e.pos.y - e.alt - d.height }, 0, bounty });
  embers += bounty; earned += bounty; kills++;
  if (!frozen) {   // its body's own end (no voice); a big wave's deaths thin out
    static float deathAt = -1; static int deathN = 0;
    if (clock - deathAt > 0.5f || clock < deathAt) { deathAt = clock; deathN = 0; }
    if (deathN++ < 5) enemySfx(e, "death", 2, d.size >= 128 ? 1.0f : 0.8f, 0, clock);
  }
}

void Enemies::riftOpen(std::vector<float>& out) const {
  out.assign(rifts.size(), 0.0f);
  for (size_t i = 0; i < rifts.size(); i++) {
    float next = 1e9f;
    for (auto& q : queue) if (q.entry % (int)rifts.size() == (int)i) next = std::min(next, q.t);
    float form = 1 - std::clamp((next - clock) / FORM_T, 0.0f, 1.0f);
    float last = i < lastSpawn.size() ? lastSpawn[i] : -1e9f;
    float hold = 1 - std::clamp((clock - last - HOLD_T) / UNFORM_T, 0.0f, 1.0f);
    out[i] = std::max(form, hold);
  }
}

void Enemies::split(const Enemy& pa) {
  const EnemyDef& d = enemyDef(EnemyKind::Inklet);
  for (int k = 0; k < 2; k++) {
    Enemy c; c.kind = EnemyKind::Inklet; c.tier = pa.tier; c.hp = c.maxHp = c.trail = tierHp(d, c.tier) * hpScale; c.seed = r.range(0, 100); c.id = nextId++;
    c.route = pa.route; c.s = std::max(0.0f, pa.s + (k ? 7.0f : -7.0f)); c.lane = c.laneGoal = std::clamp(pa.lane + (k ? 0.35f : -0.35f), -0.9f, 0.9f);
    c.pos = { pa.pos.x + (k ? 5.0f : -5.0f), pa.pos.y }; c.yaw = pa.yaw; c.anim = k * 0.5f;
    born.push_back(c);
  }
}

void Enemies::testWave(uint64_t seed) {
  r.reseed(seed);
  if (rifts.empty()) return;
  float t = clock + FORM_T + 0.2f;   // time for the mandala to draw itself first
  auto add = [&](EnemyKind k, int n, float gap) { for (int i = 0; i < n; i++) { queue.push_back({ t, k, r.rangei(0, (int)rifts.size() - 1) }); t += gap; } };
  if (world == World::Dark) {   // the dark world's five: Inkborn, Bonewalkers, Shades, Hollow Hounds, Voidrays
    add(EnemyKind::HollowHound, 6, 0.45f); t += 1.0f;
    add(EnemyKind::Bonewalker, 5, 0.9f); t += 0.5f;
    add(EnemyKind::InkSlime, 3, 1.4f); t += 0.5f;
    add(EnemyKind::Shade, 4, 1.0f); t += 0.5f;
    add(EnemyKind::Voidray, 3, 1.4f); t += 1.0f;
    add(EnemyKind::HollowHound, 5, 0.4f);
    add(EnemyKind::Bonewalker, 4, 0.8f);
    return;
  }
  add(EnemyKind::BogHopper, 5, 0.7f); t += 0.5f;
  add(EnemyKind::Gloamling, 10, 0.55f); t += 1.0f;
  add(EnemyKind::Husk, 3, 1.6f); t += 0.5f;
  add(EnemyKind::Skitterling, 6, 0.5f); t += 0.5f;
  add(EnemyKind::Thornboar, 3, 1.2f); t += 0.5f;
  add(EnemyKind::Duskmoth, 6, 0.6f); t += 1.0f;
  add(EnemyKind::Gloamling, 8, 0.5f);
  add(EnemyKind::ElderBramble, 1, 1); t += 1.0f;
  add(EnemyKind::Husk, 2, 1.4f); t += 1.0f;
  add(EnemyKind::Goblin, 6, 0.45f); t += 0.5f;
  add(EnemyKind::Wolf, 4, 0.5f); t += 0.5f;
  add(EnemyKind::Elf, 4, 0.9f); t += 0.5f;
  add(EnemyKind::Mongoose, 4, 0.5f); t += 0.5f;
  add(EnemyKind::Bat, 6, 0.4f);
}

void Enemies::sendBack(int i, float dist) {
  if (i < 0 || i >= (int)list.size()) return;
  Enemy& e = list[i];
  const Route& r = routes[e.route];
  const Vector2 c0 = at(r, e.s, nullptr);
  e.s = std::max(0.0f, e.s - dist);
  const Vector2 c1 = at(r, e.s, nullptr);
  e.pos = { e.pos.x + c1.x - c0.x, e.pos.y + c1.y - c0.y };   // its lane kept
  e.sentBack = true; e.dizzyT = 0.8f; e.knock = 0;
}

void Enemies::update(float dt) {
  clock += dt;
  for (size_t i = 0; i < queue.size();)
    if (queue[i].t <= clock) { spawn(queue[i].k, queue[i].entry, queue[i].tier, queue[i].from); queue.erase(queue.begin() + i); } else i++;
  int drippers = 0;
  for (auto& e : list) {
    const EnemyDef& d = enemyDef(e.kind);
    Vector2 vel{};
    // taking blows: the blink, the flinch and the squash ease off; arrows fall out
    e.whiteT = std::max(0.0f, e.whiteT - dt); e.shockT = std::max(0.0f, e.shockT - dt);
    e.flinch = damp(e.flinch, 0.0f, 20.0f, dt); e.squash = std::max(0.0f, e.squash - dt * 7);
    // wounds: an open wound bleeds its damage away; a hurt body drips, a badly hurt one leaves a trail
    if (e.bleedT > 0) { e.bleedT -= dt; { const float t = e.bleedDps * dt; kindStats(e.kind).dmg[1] += std::min(t, std::max(0.0f, e.hp)); kindStats(e.kind).bySrc[5] += std::min(t, std::max(0.0f, e.hp)); e.hp -= t; } e.barT = std::max(e.barT, 0.5f); if (e.bleedT <= 0) { e.bleedStacks = 0; e.bleedDps = 0; } }
    const float health = e.hp / e.maxHp;
    if (e.rise >= 1 && !e.hidden && e.hp > 0 && (health < 0.65f || e.bleedT > 0) && (e.dripT -= dt) <= 0) {
      const bool bad = health < 0.35f || e.bleedT > 0;
      e.dripT = (bad ? r.range(0.25f, 0.4f) : r.range(0.6f, 1.0f)) * (e.bleedT > 0 ? 0.6f : 1.0f);
      if (fx && drippers < 24) {
        drippers++;
        fx->drip({ e.pos.x + r.range(-0.4f, 0.4f) * d.radius, e.pos.y + r.range(-1, 1) }, e.alt + d.height * r.range(0.2f, 0.6f), fluidOf(e.kind), bad && !d.flying && e.alt < 1);
      }
    }
    if (frozen) {   // dev showcase: they stand still, healed when low
      e.hitFlash = std::max(0.0f, e.hitFlash - dt); e.barT = 3;
      if (e.trail > e.hp) e.trail = std::max(e.hp, e.trail - e.maxHp * 0.6f * dt);
      if (frozenHeal && e.hp < e.maxHp * 0.15f) e.hp = e.trail = e.maxHp;
      if (d.flying) e.anim += dt * 2.0f;
      continue;
    }
    if (e.rise < 1) {   // still rising out of the mandala (or the water): grows up in place
      e.rise = std::min(1.0f, e.rise + dt / (e.arrive == ARRIVE_LAKE ? RISE_T * 1.4f : RISE_T));
      e.anim += dt * 0.6f;
      if (e.arrive == ARRIVE_LAKE && fx && r.chance(dt * 6)) { static const Fluid lakeWater{ { 150, 190, 210, 255 }, { 70, 100, 130, 255 }, 0.4f, 1.0f, true, 1.5f }; fx->bleed(e.pos, d.height * 0.3f, { 0, 1 }, lakeWater, 2); }
      continue;
    }
    if (e.arrive == ARRIVE_SKY) {   // under the canopy: sways down, lands, sheds it and walks on
      e.alt = std::max(0.0f, e.alt - 52 * dt);
      e.anim += dt * 0.3f;
      e.yaw = wrapPi(e.yaw + std::sin(clock * 1.3f + e.seed) * 0.4f * dt);
      if (e.alt <= 0) { e.arrive = ARRIVE_ROAD; if (fx) fx->dustRing(e.pos, d.radius + 8, false); }
      continue;
    }
    if (e.arrive == ARRIVE_LAKE) {   // dripping, it walks up the bank to the road
      const Vector2 goal = at(routes[e.route], e.s, nullptr), dv = Vector2Subtract(goal, e.pos);
      const float dist = Vector2Length(dv), step = d.speed * tierDef(e.tier).speed * speedScale * paceMul(e) * (1 - e.slow) * dt;
      if (dist <= step + 1) { e.arrive = ARRIVE_ROAD; e.lane = e.laneGoal = 0; }
      else {
        e.pos = Vector2Add(e.pos, Vector2Scale(dv, step / dist));
        e.anim += step / d.stride;
        e.yaw = wrapPi(e.yaw + wrapPi(yawOf(dv) - e.yaw) * (1 - std::exp(-dt * 7)));
        if (fx && r.chance(dt * 3)) { static const Fluid lakeWater{ { 150, 190, 210, 255 }, { 70, 100, 130, 255 }, 0.4f, 1.0f, true, 1.5f }; fx->bleed(e.pos, d.height * 0.3f, { 0, 1 }, lakeWater, 2); }
      }
      e.hitFlash = std::max(0.0f, e.hitFlash - dt); e.barT = std::max(0.0f, e.barT - dt);
      continue;
    }
    // status effects: burning, poison (and its slow)
    if (e.burnT > 0) { e.burnT -= dt; { const float t = e.burnDps * dt * hitMul(e.kind, Hit::Fire); kindStats(e.kind).dmg[4] += std::min(t, std::max(0.0f, e.hp)); kindStats(e.kind).bySrc[5] += std::min(t, std::max(0.0f, e.hp)); e.hp -= t; } e.barT = std::max(e.barT, 0.5f); if (e.burnT <= 0) { e.burnStacks = 0; e.burnDps = 0; } }
    if (e.poisonT > 0) { e.poisonT -= dt; { const float t = e.poisonDps * dt; kindStats(e.kind).dmg[0] += std::min(t, std::max(0.0f, e.hp)); kindStats(e.kind).bySrc[5] += std::min(t, std::max(0.0f, e.hp)); e.hp -= t; } e.barT = std::max(e.barT, 0.5f); if (e.poisonT <= 0) e.poisonDps = 0; }
    if (e.slowT > 0) { e.slowT -= dt; if (e.slowT <= 0) e.slow = 0; }
    if (e.burnT > 0 && fx) {   // burning: tongues of flame lick up its body, now and then a wisp of smoke
      const float n = dt * (18 + d.radius * 0.6f);
      for (int k = (int)n + (r.f() < n - (int)n ? 1 : 0); k > 0; k--) {
        const float h = r.range(0.05f, 0.8f) * d.height, wd = d.radius * 0.7f * (1 - h / d.height * 0.5f);
        fx->flameLick({ e.pos.x + r.range(-wd, wd), e.pos.y + r.range(-2, 2) }, e.alt + h, r.chance(0.06f));
      }
    }
    if (e.poisonT > 0 && (e.tick -= dt) <= 0) {
      e.tick = 0.45f;
      if (fx) fx->flare({ e.pos.x, e.pos.y }, e.alt + d.height * 0.4f, 2, 6);
    }
    if (d.trait == Trait::Revive && e.downT > 0) {   // lying as bones: it pulls itself back together
      e.downT -= dt;
      if (e.downT <= 0) { e.hidden = false; e.barT = 2; if (fx) fx->dustRing(e.pos, 16, false); traitSfx("tr_revive_up", e.pos, 0.8f, 0.3f); }
      continue;
    }
    if (d.trait == Trait::Phase) {   // fades out of the world for 1.2 s in every 4.5
      e.phaseT += dt;
      const float cyc = std::fmod(e.phaseT + e.seed * 0.045f, 4.5f);
      const bool was = e.hidden;
      e.hidden = cyc > 3.3f;
      if (e.hidden != was) traitSfx(e.hidden ? "tr_phase_out" : "tr_phase_in", e.pos, 0.6f, 0.3f);
      e.fade = damp(e.fade, e.hidden ? 0.16f : 1.0f, 7.0f, dt);
    }
    e.chargeCd = std::max(0.0f, e.chargeCd - dt);
    float boost = 1;
    if (e.dodgeT > 0) e.dodgeT -= dt;
    if (e.wardT > 0 && (e.wardT -= dt) <= 0) e.ward = 0;
    if (d.trait == Trait::Ward && (e.wardCd -= dt) <= 0) {   // the Magus raises his star: a ward on all around him
      e.wardCd = 6;
      const float W = folkVariant(e.kind) ? 45.0f : 20.0f;
      for (auto& o : list) if (&o != &e && o.hp > 0 && !o.hidden && groundDist(o.pos, e.pos) < 72) { o.ward = std::max(o.ward, W * hpScale); o.wardT = 8; }   // its company, not itself: kill it first
      if (fx) { fx->flare(e.pos, e.alt + d.height * 0.85f, 4, 14); fx->dustRing(e.pos, 60, true); }
      traitSfx("tr_ward", e.pos, 0.8f, 0.5f);
    }
    if (d.trait == Trait::Brute && e.hp < e.maxHp * 0.4f) boost *= 1.45f;   // badly hurt, the Rakshasa rages on
    if (e.chargeT > 0) { e.chargeT -= dt; boost = 2.6f; }
    if (d.trait == Trait::Pack) {   // with two of its pack near, it runs faster
      int near = 0;
      for (auto& o : list) if (&o != &e && o.kind == e.kind && groundDist(o.pos, e.pos) < 75) near++;
      if (near >= 2 && !e.packed) traitSfx("tr_pack", e.pos, 0.75f, 4.0f);   // the pack finds itself: one call
      e.packed = near >= 2;
      if (e.packed) boost *= 1.35f;
    }
    if (e.stunT > 0) e.stunT -= dt;
    if (e.exposedT > 0) e.exposedT -= dt;
    if (e.markedT > 0) e.markedT -= dt;
    if (e.litT > 0 && (e.litT -= dt) <= 0) e.litBonus = 0;
    if (e.dizzyT > 0) e.dizzyT -= dt;
    if (e.stunWin > 0 && (e.stunWin -= dt) <= 0) e.stunN = 0;
    if (e.stunImmune > 0) e.stunImmune -= dt;
    if (e.coatT > 0) {   // wet or slimed: drips fall from it as it dries off
      e.coatT -= dt;
      if ((e.coatDrip -= dt) <= 0) {
        e.coatDrip = e.coatKind == 2 ? 0.22f : 0.3f;
        const Fluid f = e.coatKind == 2 ? Fluid{ { 128, 182, 84, 255 }, { 84, 124, 56, 255 }, 0.9f, 1.0f, false, 3.0f } : Fluid{ { 176, 214, 240, 255 }, { 120, 150, 170, 120 }, 0.05f, 1.0f, false, 0.8f };
        if (fx) fx->drip({ e.pos.x + (std::fmod(e.seed * 7.3f + e.coatT * 13, 1.0f) - 0.5f) * d.radius, e.pos.y }, e.alt + d.height * 0.35f, f, false);
      }
      if (e.coatT <= 0) e.coatKind = 0;
    }
    if (e.knock > 0 && !d.flying) {   // thrown back: it slides back along its road, lane kept
      const float k = std::min(e.knock, 240 * dt); e.knock -= k;
      const Route& kr = routes[e.route];
      const Vector2 c0 = at(kr, e.s, nullptr);
      e.s = std::max(0.0f, e.s - k);
      const Vector2 c1 = at(kr, e.s, nullptr);
      e.pos = { e.pos.x + c1.x - c0.x, e.pos.y + c1.y - c0.y };
    }
    if (e.heldT > 0) e.heldT -= dt;
    if ((e.stunT > 0 || e.heldT > 0) && !d.flying) {   // held by a hero, or stunned: it stands (and fights)
      if (e.heldT > 0) {
        const Vector2 dv = Vector2Subtract(e.holdAt, e.pos);
        if (Vector2Length(dv) > 1) e.yaw = wrapPi(e.yaw + wrapPi(yawOf(dv) - e.yaw) * (1 - std::exp(-dt * 8)));
      }
      // it fights: an attack, a breath, the next (mostly the other one, now and then the same again)
      if (e.heldT > 0 && e.stunT <= 0 && enemyAttacks(e.kind)) {
        if (e.atkT < 0) { e.atk = r.chance(0.5f) ? 1 : 2; e.atkGap = r.range(0.2f, 0.5f); e.atkT = ATK_TIME + e.atkGap - r.range(0.05f, 0.35f); }
        e.atkT += dt;
        if (e.atkT >= ATK_TIME + e.atkGap) { e.atkT = 0; if (r.chance(0.7f)) e.atk = (uint8_t)(3 - e.atk); e.atkGap = r.range(0.2f, 0.5f);
          char c[48]; std::snprintf(c, sizeof(c), "en_%s_attack_%d", famOf(e.kind), e.atk);   // the motion only, quiet
          sound::play(c, 0.55f, sound::panOf(e.pos.x), pitchOf(e), 0.12f, "en_attack"); }
      } else e.atkT = -1;
      if (d.trait != Trait::Hop) e.alt = 0;
      e.hitFlash = std::max(0.0f, e.hitFlash - dt);
      e.barT = std::max(0.0f, e.barT - dt);
      if (e.trail > e.hp) e.trail = std::max(e.hp, e.trail - e.maxHp * 0.6f * dt * (e.barT < 2.6f ? 1.0f : 0.0f));
      continue;
    }
    e.atkT = -1;   // free again: it walks on
    if (d.trait == Trait::Levitate) {   // the Yogi: now and then onto his stick (stands still), or up into the lotus (floats on)
      if (e.stunt == 0 && (e.stuntCd -= dt) <= 0) { e.stunt = (e.stuntN++ % 2) ? 2 : 1; e.stuntT = 0; if (e.stunt == 2) traitSfx("tr_levitate", e.pos, 0.6f, 1.0f); }
      if (e.stunt) {
        e.stuntT += dt;
        if (e.stuntT >= (e.stunt == 1 ? Enemy::TREE_T : e.lotusT())) { e.stunt = 0; e.stuntCd = r.range(2.5f, 4.0f); }
      }
      if (e.stunt == 1) {
        e.hitFlash = std::max(0.0f, e.hitFlash - dt); e.barT = std::max(0.0f, e.barT - dt);
        if (e.trail > e.hp) e.trail = std::max(e.hp, e.trail - e.maxHp * 0.6f * dt * (e.barT < 2.6f ? 1.0f : 0.0f));
        continue;
      }
    }
    const float spd = d.speed * tierDef(e.tier).speed * speedScale * paceMul(e) * (1 - (e.airborne() ? 0.0f : e.slow)) * boost;
    {
      const Route& ro = routes[e.route];
      if (d.trait == Trait::Hop) {   // crouch, leap, land: it covers ground only in the air, where slows can't hold it
        const float fr = e.anim - std::floor(e.anim);
        const bool air = fr >= 0.25f && fr < 0.85f;
        const float rate = d.speed * tierDef(e.tier).speed * speedScale * paceMul(e) * boost * (air ? 1.0f : 1 - e.slow) / d.stride;   // hops per second
        e.anim += rate * dt;
        if (air) e.s += rate * d.stride / 0.6f * dt;
        const float fr2 = e.anim - std::floor(e.anim);
        e.alt = fr2 >= 0.25f && fr2 < 0.85f ? std::sin((fr2 - 0.25f) / 0.6f * PIF) * 20 : 0;
        if (fr < 0.25f && fr2 >= 0.25f) traitSfx("tr_hop", e.pos, 0.45f, 0.18f);           // it leaps
        if (fr < 0.85f && fr2 >= 0.85f) { if (fx) fx->dustRing(e.pos, 10, false); traitSfx("tr_land", e.pos, 0.45f, 0.18f); }   // it lands
      } else {
        e.s += spd * dt;
        if (!d.flying) e.anim += spd * dt / d.stride;
      }
      if (d.flying) {   // flies over the road: climbs off the spawn, glides down onto the Heartflame
        const float rise = std::min(1.0f, e.s / 90) * std::min(1.0f, (ro.len - e.s) / 70);
        e.alt = 6 + (d.alt - 6) * std::max(0.0f, rise) + std::sin(clock * 2.2f + e.seed) * 4;
      }
      if (d.trait == Trait::Phase) e.alt = 3 + std::sin(clock * 2.0f + e.seed) * 0.8f;   // it hovers just off the road
      // lane: wander across the road, gathering to the middle at the portals
      e.laneT -= dt;
      if (d.trait == Trait::Weave || d.trait == Trait::Dodge) {   // darts from side to side across the whole road
        if (e.laneT <= 0) { e.laneGoal = e.laneGoal > 0 ? r.range(-0.9f, -0.5f) : r.range(0.5f, 0.9f); e.laneT = r.range(0.45f, 0.8f);
          if (d.trait == Trait::Weave && r.chance(0.3f)) traitSfx("tr_weave", e.pos, 0.4f, 0.5f); }
        e.lane = damp(e.lane, e.laneGoal, 5.0f, dt);
      } else {
        if (e.laneT <= 0) { e.laneGoal = r.range(-0.7f, 0.7f); e.laneT = r.range(1.5f, 4); }
        e.lane = damp(e.lane, e.laneGoal, 0.8f, dt);
      }
      Vector2 tg; Vector2 c = at(ro, e.s, &tg);
      float edge = std::min(1.0f, std::min(e.s, ro.len - e.s) / 60);
      const float k = 64.0f / 44.0f;
      Vector2 gp = Vector2Normalize({ -tg.y * k, tg.x });                  // perpendicular, in ground space
      float off = e.lane * (roadHalf + widenAt(widen, c)) * edge;
      Vector2 p = { c.x + gp.x * off, c.y + gp.y * off / k };
      vel = Vector2Subtract(p, e.pos); e.pos = p;
    }
    if (d.flying) e.anim += dt * (e.kind == EnemyKind::Voidray ? 0.8f : 3.2f);   // wingbeats by time (the ray glides)
    if (Vector2Length(vel) > 1e-3f) {   // turn smoothly toward the way it moves
      float goal = yawOf(vel);
      e.yaw = wrapPi(e.yaw + wrapPi(goal - e.yaw) * (1 - std::exp(-dt * (d.flying ? 4.0f : 7.0f))));
    }
    e.hitFlash = std::max(0.0f, e.hitFlash - dt);
    e.barT = std::max(0.0f, e.barT - dt);
    if (e.trail > e.hp) e.trail = std::max(e.hp, e.trail - e.maxHp * 0.6f * dt * (e.barT < 2.6f ? 1.0f : 0.0f));   // chip drains after a beat
  }
  // deaths
  for (size_t i = 0; i < list.size();) {
    Enemy& e = list[i];
    if (e.hp > 0) { i++; continue; }
    const EnemyDef& d = enemyDef(e.kind);
    if (d.trait == Trait::Revive && !e.revived) {   // it falls apart, and will rise once at half health
      e.revived = true; e.hp = e.trail = e.maxHp * 0.5f; e.downT = 2.6f; e.hidden = true;
      e.burnT = e.poisonT = e.bleedT = 0; e.bleedStacks = 0; e.scorch = 0;
      if (fx) fx->gush(e.pos, 0, fluidOf(e.kind), d.size * 0.2f);
      traitSfx("tr_revive_down", e.pos, 0.8f, 0.2f);
      i++; continue;
    }
    if (d.trait == Trait::Split) { split(e); traitSfx("tr_split", e.pos, 0.8f, 0.2f); }
    kill(i); list.erase(list.begin() + i);
  }
  for (auto& b : born) list.push_back(b);
  born.clear();
  deaths.update(dt);
  for (auto& c : corpses) {
    c.t += dt;
    if (c.alt > 0) { c.vz += 260 * dt; c.alt = std::max(0.0f, c.alt - c.vz * dt); if (c.alt == 0 && fx) fx->gush(c.pos, 0, fluidOf(c.kind), enemyDef(c.kind).size * 0.18f); }   // flyers fall, then splat
  }
  corpses.erase(std::remove_if(corpses.begin(), corpses.end(), [](const Corpse& c) { return c.alt <= 0 && c.t > 1.4f; }), corpses.end());
  for (auto& f : floaters) f.t += dt;
  floaters.erase(std::remove_if(floaters.begin(), floaters.end(), [](const Floater& f) { return f.t > 1.2f; }), floaters.end());
  // arrivals
  size_t before = list.size();
  list.erase(std::remove_if(list.begin(), list.end(), [&](const Enemy& e) {
    const EnemyDef& d = enemyDef(e.kind);
    bool arrived = e.s >= routes[e.route].len - 4;
    if (arrived) kindStats(e.kind).leaked++;
    if (arrived) leakDamage += d.size >= 128 || isSpecial(e.tier) ? 5 : d.flying ? (d.armor > 0.2f ? 2 : 1) : d.size >= 64 ? 2 : 1;   // moths are many and light   // it reaches the Heartflame
    return arrived;
  }), list.end());
  leaked += (int)(before - list.size());
}

void Enemies::submit(Renderer& R, const EnemySheets& art, float t) const {
  if (!art.ok) return;
  for (const Enemy& e : list) {
    const EnemyDef& d = enemyDef(e.kind);
    int dir = ((int)std::lround(e.yaw / (TAU / 16)) % 16 + 16) % 16;
    DrawItem it;
    it.sprite = art.of(e.kind, e.tier) + dir * enemyFrames(e.kind) + e.frame();
    it.depth = depthAt(e.pos.y) + 0.2f;
    if (isSpecial(e.tier)) it.scale = 1.2f;   // the crowned: a head taller than their kin
    if (d.flying) { it.pos = { e.pos.x, e.pos.y - e.alt }; it.lift = e.alt; it.shadow = 0.7f; }
    if (e.arrive == ARRIVE_SKY && art.parachute > 0) {   // the canopy above it, strings to its shoulders
      DrawItem pc; pc.sprite = art.parachute; pc.depth = depthAt(e.pos.y) + 0.21f;
      const float top = e.alt + d.height * 0.85f;
      pc.pos = { e.pos.x + std::sin(t * 1.3f + e.seed) * 3, e.pos.y - top }; pc.lift = top; pc.shadow = 0.5f;
      pc.scale = std::clamp(d.height / 34.0f, 0.8f, 1.8f);
      R.draw(pc);
    }
    if (e.arrive == ARRIVE_LAKE && e.rise < 1) it.tint = { 150, 175, 200, (unsigned char)(255 * std::min(1.0f, e.rise * 2.5f)) };   // wet and dark, out of the water
    if (d.flying) {} else if (e.alt > 0.5f) { it.pos = { e.pos.x, e.pos.y - e.alt }; it.lift = e.alt; it.shadow = 0.9f; it.contact = d.radius * 0.8f * std::max(0.3f, 1 - e.alt / 30); }   // a leaping or hovering walker
    else { it.pos = e.pos; it.shadow = 1; it.contact = d.radius * 0.8f; }
    if (e.hitFlash > 0) {   // struck: white-hot for two frames, then a pink that fades
      const float k = std::min(1.0f, e.hitFlash / 0.14f);
      it.tint = { 255, (unsigned char)(255 - 85 * k), (unsigned char)(255 - 85 * k), 255 };
    }
    else if (e.burnT > 0) {   // burning: a warm, flickering cast over the whole body
      const float fl = 0.5f + 0.5f * std::sin(t * 23 + e.seed * 7) * std::sin(t * 9.7f + e.seed);
      it.tint = { 255, (unsigned char)(196 - 46 * fl), (unsigned char)(140 - 50 * fl), 255 };
      R.light({ e.pos, e.alt + d.height * 0.5f, 60 + d.radius * 2, { 1.0f, 0.55f, 0.22f, 1 }, 0.55f + 0.25f * fl, false });
    }
    if (e.downT > 0) {   // lying as a heap of bones; it gathers itself up in the last half second
      const float up = 1 - std::clamp(e.downT / 0.5f, 0.0f, 1.0f);
      it.stretchY = 0.22f + 0.78f * up * up;
      it.tint = { 200, 190, 210, 255 };
    }
    if (d.trait == Trait::Phase && e.fade < 0.999f) {   // phasing: thin and cold
      it.tint = { (unsigned char)(150 + 105 * e.fade), (unsigned char)(170 + 85 * e.fade), 255, (unsigned char)(255 * e.fade) };
      it.shadow *= e.fade; it.contact *= e.fade;
    }
    {   // scorched by fire, darker when badly hurt
      const float dk = (1 - e.scorch) * (e.hp < e.maxHp * 0.35f ? 0.9f : 1.0f);
      if (dk < 0.999f) { it.tint.r = (unsigned char)(it.tint.r * dk); it.tint.g = (unsigned char)(it.tint.g * dk * 0.97f); it.tint.b = (unsigned char)(it.tint.b * dk * 0.95f); }
    }
    if (e.coatT > 0 && e.coatKind) {   // splashed: a cool wet sheen, or a green coat of slime, drying off
      const float k = std::clamp(e.coatT / std::max(0.5f, e.coatMax * 0.4f), 0.0f, 1.0f);
      const Color C = e.coatKind == 2 ? Color{ 168, 222, 128, 255 } : Color{ 160, 190, 236, 255 };
      it.tint.r = (unsigned char)(it.tint.r * (1 - k + k * C.r / 255.0f));
      it.tint.g = (unsigned char)(it.tint.g * (1 - k + k * C.g / 255.0f));
      it.tint.b = (unsigned char)(it.tint.b * (1 - k + k * C.b / 255.0f));
    }
    if (e.dizzyT > 0) it.pos.x += std::sin(t * 30) * 1.5f * e.dizzyT;   // popped out of the wand's puff, wobbling
    if (e.ward > 0) {   // warded: a cool shimmer of the Magus's star
      const float k = 0.35f + 0.15f * std::sin(t * 6 + e.seed);
      it.tint = { (unsigned char)(it.tint.r * (1 - k * 0.3f)), (unsigned char)(it.tint.g * (1 - k * 0.1f)), it.tint.b, it.tint.a };
      R.light({ e.pos, e.alt + d.height * 0.5f, 34, { 0.6f, 0.8f, 1.0f, 1 }, 0.35f, false });
    }
    if (d.trait == Trait::Brute && e.hp < e.maxHp * 0.4f) { it.tint.g = (unsigned char)(it.tint.g * 0.8f); it.tint.b = (unsigned char)(it.tint.b * 0.75f); }   // raging
    if (e.dodgeT > 0) { it.pos.x += (e.lane >= 0 ? 1 : -1) * 4 * (e.dodgeT / 0.22f); it.tint.a = (unsigned char)(it.tint.a * 0.6f); }   // a sidestep, an afterimage
    if (isIfrit(e.kind) && !e.hidden) {   // living fire lights the road around it
      const bool az = e.kind == EnemyKind::AzureIfrit;
      R.light({ e.pos, e.alt + d.height * 0.5f, 70, az ? Col{ 0.45f, 0.65f, 1.0f, 1 } : Col{ 1.0f, 0.6f, 0.25f, 1 }, 0.5f + 0.1f * std::sin(t * 11 + e.seed), false });
    }
    if (e.whiteT > 0 || e.shockT > 0) { it.flash = e.shockT > 0 ? 1.0f : 0.85f; it.flashTint = e.shockT > 0 ? Color{ 150, 200, 255, 255 } : Color{ 255, 250, 240, 255 }; }
    if (e.flinch > 0.05f) { it.pos.x += e.flinchDir.x * e.flinch; it.pos.y += e.flinchDir.y * e.flinch; }   // pushed away from the blow
    if (e.squash > 0) it.stretchY *= 1 - 0.09f * e.squash;
    if (e.rise < 1) {   // grows up out of the ground: squashed at first, ink-dark, fading in
      float k = e.rise, ek = 1 - (1 - k) * (1 - k);
      it.stretchY = std::max(0.05f, ek);
      unsigned char ink = (unsigned char)(80 + 175 * smooth(0.25f, 0.9f, k));
      it.tint = { (unsigned char)(ink * 0.8f + 20), (unsigned char)(ink * 0.7f + 15), ink, (unsigned char)(255 * std::min(1.0f, k * 2.5f)) };
      it.shadow *= ek; it.contact *= ek;
    }
    R.draw(it);
  }
  deaths.submit(R);
  // corpses (no atlas): collapse (squash), sink into ink colour, fade
  for (const Corpse& c : corpses) {
    float k = std::clamp((c.t - (c.alt > 0 ? 10.0f : 0.0f)) / 1.4f, 0.0f, 1.0f);
    DrawItem it;
    it.sprite = art.of(c.kind, c.tier) + c.dir * enemyFrames(c.kind) + c.frame;
    it.depth = depthAt(c.pos.y) + 0.2f;
    it.pos = { c.pos.x, c.pos.y - c.alt };
    it.lift = c.alt;
    it.stretchY = c.alt > 0 ? 1.0f : std::max(0.08f, 1 - k * k * 1.1f);
    unsigned char ink = (unsigned char)(255 - 175 * std::min(1.0f, k * 2.5f));
    it.tint = { (unsigned char)(ink * 0.7f + 20), (unsigned char)(ink * 0.55f + 10), ink, (unsigned char)(255 * (1 - smooth(0.55f, 1.0f, k))) };
    it.shadow = c.alt > 0 ? 0.6f : 0;
    R.draw(it);
  }
}

void Enemies::drawBars(const Camera2D& cam) const {
  // Thin health line above the head (no border): faint track, pale chip of recent damage, colour
  // fill; shown for 3 s after a hit, then fading.
  const float px = std::max(2.0f, std::round(cam.zoom * 2));   // one art pixel in screen px
  for (const Enemy& e : list) {
    if (barMode == 0 || (e.barT <= 0 && barMode == 1) || e.hp <= 0) continue;
    const EnemyDef& d = enemyDef(e.kind);
    float a = e.barT > 0 ? std::max(barMode == 2 ? 0.85f : 0.0f, std::min(1.0f, e.barT / 0.4f)) : 0.85f;
    int cells = d.size >= 128 ? 18 : d.size >= 64 ? 12 : 8;   // bar length in art pixels by size class
    Vector2 top = GetWorldToScreen2D({ e.pos.x, e.pos.y - e.alt - d.height - 6 }, cam);
    float x0 = std::round((top.x - cells * px / 2) / px) * px, y0 = std::round(top.y / px) * px;
    float f = std::clamp(e.hp / e.maxHp, 0.0f, 1.0f), ft = std::clamp(e.trail / e.maxHp, 0.0f, 1.0f);
    Color fill = f > 0.5f ? Color{ 132, 214, 110, 255 } : f > 0.25f ? Color{ 238, 196, 84, 255 } : Color{ 226, 86, 74, 255 };
    auto A = [&](Color c) { c.a = (unsigned char)(c.a * a); return c; };
    // a single thin line: no border; a faint track, the pale chip of recent damage, the fill
    const float h = std::max(3.0f, px);   // one art pixel tall
    DrawRectangle((int)x0, (int)y0, (int)(cells * px), (int)h, A({ 255, 255, 255, 46 }));
    DrawRectangle((int)x0, (int)y0, (int)(std::round(cells * ft * px)), (int)h, A({ 255, 240, 220, 150 }));
    DrawRectangle((int)x0, (int)y0, (int)(std::round(cells * f * px)), (int)h, A(fill));
    if (isSpecial(e.tier)) {   // the crowned: a rose-gold rim and three crown points over the bar
      const Color rose = A({ 255, 150, 200, 235 });
      DrawRectangleLinesEx({ x0 - px * 0.5f, y0 - px * 0.5f, cells * px + px, h + px }, std::max(1.0f, px * 0.5f), rose);
      for (int c = 0; c < 3; c++) DrawRectangle((int)(x0 + cells * px * (0.3f + 0.2f * c) - px / 2), (int)(y0 - px * (c == 1 ? 3 : 2)), (int)std::max(1.0f, px), (int)(px * (c == 1 ? 2 : 1)), rose);
    } else if (isEnhanced(e.kind, e.tier)) {   // enhanced: a gold rim round the bar
      const Color gold = A({ 235, 196, 96, 220 });
      DrawRectangleLinesEx({ x0 - px * 0.5f, y0 - px * 0.5f, cells * px + px, h + px }, std::max(1.0f, px * 0.5f), gold);
    }
  }
  for (const Floater& fl : floaters) {   // "+N" embers rising
    Vector2 p = GetWorldToScreen2D({ fl.pos.x, fl.pos.y - fl.t * 18 }, cam);
    unsigned char al = (unsigned char)(255 * (1 - smooth(0.6f, 1.2f, fl.t)));
    const char* txt = TextFormat("+%d", fl.amount);
    int fs = (int)std::max(10.0f, 5 * px);
    int w = (int)ui::measure(txt, fs).x;
    ui::drawText(txt, (int)(p.x - w / 2) + 1, (int)p.y + 1, fs, { 40, 20, 10, al });
    ui::drawText(txt, (int)(p.x - w / 2), (int)p.y, fs, { 255, 196, 92, al });
  }
}

int Enemies::pushers(Vector4* out, int max) const {
  int n = 0;
  for (const Enemy& e : list) {
    if (n >= max) break;
    const EnemyDef& d = enemyDef(e.kind);
    if (!d.flying && e.alt < 2) out[n++] = { e.pos.x, e.pos.y, d.radius * 1.6f, 1.0f };
  }
  return n;
}

} // namespace ew
