// The balance bot (--simulate=A-B): plays campaign levels at speed and logs every wave, so the
// economy and difficulty numbers (economy.h) are tuned against measurements, not guesses.
//
// It plays like a thoughtful player, with everything a player has:
//
//  * It reads the level. Every road a foe can walk is sampled (each route, so the trunk past a
//    junction or before a fork counts for every lane that uses it), and so is every line a flyer
//    takes from a rift to a Heartflame.
//  * It reads what is coming. The rest of the level's waves are boiled down to a "mix": how much
//    of the health flies, the armour it wears, how close together the foes walk (crowds favour
//    splash), how many weave, whether a boss is coming. The next wave counts double.
//  * It values every purchase the same way: how much damage the defence deals to one foe walking
//    the road (each tower's damage per second against that mix, times the road it covers, divided
//    by the foes' pace), per ember. Building a keep or a mortar on any plot, upgrading any tower,
//    and each specialisation are all candidates; the best one wins. It saves up for the best when
//    that is close, and spends on the best affordable one when it is not, or when foes are leaking.
//    A Big Top deals next to nothing: it is valued by the time it buys, the slow stretching the
//    other towers' fire where their reaches overlap its own, and (III) its wand making foes walk again.
//  * It aims: mortars on the first foe, keeps on the strongest while a boss is out.
//  * It sells a mortar that can do nothing (the rest of the level flies) and builds a keep there.
//  * It calls waves early (for the ember bonus) when the defence beat the last wave cleanly, the
//    road is clear, and the next wave is not much tougher than the last; never a boss wave.
//  * It commands the hero. A melee hero holds the road where the towers hit hardest (on the trunk,
//    ahead of the Heartflame); a ranged hero stands beside the road where the towers are weakest.
//    It sends the hero to cut off a foe slipping past the towers, shifts it to the lane under the
//    most pressure, and pulls it back to mend when it is nearly down.
//
// EW_BOT=casual plays like a beginner instead: no early calls, no specialising beyond fire, the
// hero left where it starts. A level the expert loses is too hard; one the casual bot wins untouched
// is too easy.
//
// How hard was it? Each run ends with a `difficulty` line: its STRAIN (0..100) and the target
// strain for the level's slot in the campaign curve (economy.h curveSlot: five tiers of ten levels).
//   strain = lives lost (70%) + how close foes came to the Heartflame (20%) + how starved for
//            embers it was while fighting (10%); a loss is 75 + how early it fell.
// tools/difficulty.ps1 runs both bots over a range of levels and prints the curve: the level's
// difficulty is the mean of the two strains. Heroes hold one foe at a time (the rest walk past),
// and the bots plan for that: towers must cover the whole road.
//
// Output (appended, in the working directory):
//   balance.csv        one row per level: result, lives, embers earned / spent, towers
//   balance_waves.csv  one row per wave: threat, total enemy HP, what the defence had, leaks
#include "game/meta/meta.h"
#include "game/scene/world_scene.h"
#include "game/world/ground.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace ew {

namespace {
struct Sample { Vector2 p; float len, prog, w; int route; };

// What the rest of the level brings, weighted by health.
struct Mix {
  float hp = 1, fly = 0, armor = 0, spacing = 60, weave = 0, fast = 0, speed = 40;
  float maxHp = 1;     // the toughest single foe of the next wave
  float needG = 1, needA = 0;   // damage one foe must take walking past, ground and air (crowds share the fire)
  bool boss = false;
  // the folk of legend: how hard each kind of blow lands on the mix (hitMul, health-weighted), and the
  // share of its health that dodges, wards, rages, floats, burns as living fire
  float hit[6] = { 1, 1, 1, 1, 1, 1 };
  float dodge = 0, ward = 0, brute = 0, levitate = 0, ifrit = 0;
};

// One thing the bot could buy.
struct Act {
  enum Kind { Build, Upgrade, Spec } kind;
  int site = -1, tower = -1, type = TW_KEEP, spec = 0, cost = 0;
  float gain = 0;
  float value() const { return gain / std::max(1, cost); }
};

// How a player of some skill plays: the same valuation for all, played worse or better. The knobs
// come from how real players differ (docs/PLAYTESTING.md): how quickly they act, how well they judge
// a purchase, how far ahead they read the waves, whether they save, how they use specialisations,
// the hero and early calls, and whether they know each foe's weakness.
struct Skill {
  const char* name;
  float think;      // seconds between decisions (reaction)
  float attention;  // chance it acts on a decision at all (looking elsewhere, hesitating)
  float noise;      // misjudgement: each purchase's worth is off by a factor e^(noise * gauss)
  int foresight;    // waves ahead it reads, beyond the next (99: the whole level)
  float know;       // 0..1 how well it knows the foes' gifts and weaknesses (the folk, flyers' lines)
  float buildBias;  // >1: prefers a new tower to an upgrade (beginners spread out)
  bool saves;       // saves up for the best buy
  int specs;        // 0 none, 1 keeps with fire only, 2 any, judged
  int hero;         // 0 leaves it, 1 posts it between waves, 2 posts, cuts off, rests, shifts lanes
  int early;        // 0 never calls early, 1 only after a clean wave into a smaller one, 2 freely
  bool aims, sells; // sets targeting; sells dead-weight mortars
};
const Skill SKILLS[3] = {
  { "noob",    1.6f, 0.70f, 0.60f, 0,  0.0f, 1.5f, false, 1, 0, 0, false, false },
  { "average", 0.7f, 0.90f, 0.25f, 2,  0.5f, 1.15f, true, 2, 1, 1, true,  false },
  { "expert",  0.25f, 1.0f, 0.04f, 99, 1.0f, 1.0f, true,  2, 2, 2, true,  true  },
};

struct Brain {
  bool expert = true;
  Skill skill = SKILLS[2];
  Rng rng{ 1 };
  float gauss() { float s = 0; for (int i = 0; i < 4; i++) s += rng.range(-1.0f, 1.0f); return s * 0.866f; }   // about N(0, 1)
  int buysWave = 0, spentWave = 0, openBuys = 0;
  std::vector<Sample> road, sky;
  float roadLen = 1, skyLen = 0;
  Mix mix; int mixFor = -2;
  // the hero
  Vector2 post{}; bool hasPost = false, intercepting = false, resting = false;
  float heroT = 0;
  // waves
  int lastWave = -1, livesAtWave = 0, leaksLast = 0, investedLast = 0; float hpLast = 0;
  // what it did (the summary line)
  int builds[TOWER_TYPES] = {}, ups = 0, specs = 0, early = 0, bonus = 0, moves = 0, cuts = 0, rests = 0, sells = 0;
  int specUse[TOWER_TYPES][4] = {};
  // how hard it was
  float fightT = 0, starveT = 0;   // seconds of fighting; of those, seconds when the best buy was out of reach
  int bankSum = 0, bankN = 0;      // embers sitting unspent at each wave's start
  const Towers* towers = nullptr;  // the defence (a Big Top is worth what it adds to the towers round it)
} B;

// ---- The sweep (tools/sweep.py): EW_JOBS=<file> plays a list of runs in one process, one line each:
//   <id> <level> <skill> <seed> <free 0|1|2> <layout> [hp]
// skill noob|average|expert; free 1: embers without end (the layout's ceiling); free 2: that and lives
// without end (measuring a tower's damage over the whole level); hp: enemy health times this; layout "-" for the
// bot's own judgement, or the towers to raise, in order, site:type:level[:spec] joined by commas,
// type k(eep) m(ortar) s(pire) b(ig top): "3:k:3:1,0:s:2" = a fire keep on plot 3, a level-2 spire on
// plot 0. EW_LAYOUT=<layout> does the same for a plain --simulate run. Each run prints a `job` line:
// the result and every tower's own damage.
struct Job { std::string id; int level = 1; std::string skill = "expert"; int seed = 0; int free = 0; std::string layout = "-"; float hp = 1; };
std::vector<Job> JOBS; int JOB = -1;
struct Goal { int site, type, level, spec; };
std::vector<Goal> GOALS;
void loadJobs() {
  static bool done = false; if (done) return; done = true;
  const char* p = std::getenv("EW_JOBS"); if (!p) return;
  std::ifstream f(p); std::string line;
  while (std::getline(f, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream s(line); Job j; int fr = 0;
    if (s >> j.id >> j.level >> j.skill >> j.seed >> fr >> j.layout) { j.free = fr; if (!(s >> j.hp)) j.hp = 1; JOBS.push_back(j); }
  }
  if (!JOBS.empty()) JOB = 0;
}
std::vector<Goal> parseLayout(const std::string& L) {
  std::vector<Goal> out; if (L.empty() || L == "-") return out;
  std::stringstream ss(L); std::string tok;
  while (std::getline(ss, tok, ',')) {
    Goal g{ -1, TW_KEEP, 1, 0 }; char t = 'k';
    if (std::sscanf(tok.c_str(), "%d:%c:%d:%d", &g.site, &t, &g.level, &g.spec) < 3) continue;
    g.type = t == 'm' ? TW_MORTAR : t == 's' ? TW_STORM : t == 'b' ? TW_BIGTOP : t == 'f' ? TW_FIREFLY : TW_KEEP;
    if (g.spec) g.level = 3;
    out.push_back(g);
  }
  return out;
}

float clampf(float v, float a, float b) { return std::max(a, std::min(b, v)); }

// Road (or sky) inside [rmin, rmax] of p, weighted by traffic and a little toward the Heartflame
// (a tower near the end also backs up the others).
float coverOf(const std::vector<Sample>& S, Vector2 p, float rmin, float rmax) {
  float c = 0;
  for (const Sample& s : S) { float d = groundDist(s.p, p); if (d <= rmax && d >= rmin) c += s.len * s.w * (0.85f + 0.3f * s.prog); }
  return c;
}

// A tower's damage per second against the mix: on the ground and in the air.
void towerDps(int type, int level, int spec, const Mix& m, float& ground, float& air) {
  const float crowd = clampf(2 * 90.0f / std::max(8.0f, m.spacing), 1, 6);   // foes near the one it shoots
  // what the folk's gifts take off: dodged shots, warded hits, a floating yogi above the shells
  const float dodged = 1 - m.dodge * 0.4f, warded = 1 - m.ward * 0.15f;
  if (type == TW_MORTAR) {
    const MortarStats s = mortarStats(level, spec);
    float hits = 1 + std::min(crowd - 1, 2 * s.splash / std::max(8.0f, m.spacing)) * 0.5f;
    if (s.cluster) hits *= 1 + s.cluster * 0.4f * 0.45f;   // bomblets: smaller bursts round the first, some on foes
    hits *= 0.7f;                                // a lobbed coal lands where the foe was: some miss
    float per = s.damage * (1 - m.armor);
    float dps = s.shells * per * hits / s.reload;
    if (s.slag) dps = dps * 1.15f + 5 * std::min(crowd, 4.0f) * 0.5f;   // the pool burns and slows
    dps *= 1 - 0.35f * m.fast;                   // quick foes are past before the coal lands
    dps *= m.hit[3] * warded * (1 - 0.35f * m.levitate);   // blast weakness; a yogi aloft a third of the time
    ground = dps; air = 0;
    return;
  }
  if (type == TW_FIREFLY) { ground = air = 0; return; }   // no damage of its own: its worth is the others' extra (worthOf)
  if (type == TW_BIGTOP) {   // a token splash; its worth is the time it buys (worthOf)
    const BigTopStats s = bigTopStats(level);
    const float hits = 1 + std::min(crowd - 1, 2 * s.splash / std::max(8.0f, m.spacing)) * 0.5f;
    ground = air = s.damage * hits / s.reload;
    ground += m.ifrit * hits * 0.06f * m.maxHp / s.reload;   // water scalds living fire: a real share of its health
    return;
  }
  if (type == TW_STORM) {   // one bolt, leaping on through the pack, weaker each leap
    const StormStats s = stormStats(level, spec);
    const float per = s.damage * (1 - m.armor * (1 - s.pierce)) * (1 + s.chargeBonus * 0.15f);   // a lull now and then charges it
    const float near = std::min((float)s.jumps, (crowd - 1) * std::min(1.0f, s.jumpRange / std::max(8.0f, m.spacing)));
    float hits = 1, k = 1;
    for (int j = 0; j < s.jumps; j++) { k *= s.falloff; hits += k * std::clamp(near - j, 0.0f, 1.0f); }
    ground = per * hits / s.reload * m.hit[5] * warded * (1 - m.dodge * 0.25f);   // only the first foe can dodge the bolt
    air = per * (1 + 0.25f * s.falloff) / s.reload;   // flyers come apart: it seldom leaps far
    return;
  }
  const TowerStats s = arrowStats(level, spec);
  const float archers = spec ? 3.0f : (float)level;
  const float rate = archers / s.reload;
  const float per = s.damage * (1 - m.armor * (1 - s.pierce));
  float dps = rate * per * (1 - 0.3f * m.weave * (s.splash > 0 ? 0.3f : 1));   // weavers slip single arrows
  const float dotTargets = std::min(rate * 3, crowd);
  dps *= m.hit[0] * dodged * warded;                           // pierce weakness, sidesteps, wards
  if (spec == 1) dps += 9 * dotTargets * 0.6f * (1 - m.ifrit); // burning (living fire doesn't)
  if (spec == 2) dps = dps * 1.2f + 7 * dotTargets * 0.55f;    // venom, and the slow keeps them in reach
  if (spec == 3) dps *= 1 + std::min(crowd - 1, 2 * s.splash / std::max(8.0f, m.spacing)) * 0.4f;
  ground = dps;
  air = rate * per;                              // flyers come one by one: no splash, no burn worth counting
}

// Damage the tower deals to one foe walking past it (ground) and flying past it (air).
struct Worth { float g = 0, a = 0; };
Worth worthOf(int type, int level, int spec, Vector2 at, const Mix& m) {
  float g, a; towerDps(type, level, spec, m, g, a);
  const float range = type == TW_FIREFLY ? fireflyStats(level).range : type == TW_BIGTOP ? bigTopStats(level).range : type == TW_MORTAR ? mortarStats(level, spec).range : type == TW_STORM ? stormStats(level, spec).range : arrowStats(level, spec).range;
  const float rmin = type == TW_MORTAR ? mortarStats(level, spec).minRange : 0;
  Worth w;
  w.g = g * coverOf(B.road, at, rmin, range) / std::max(1e-3f, B.roadLen) * 1000 / std::max(10.0f, m.speed);
  if (a > 0 && B.skyLen > 0) w.a = a * coverOf(B.sky, at, 0, range) / B.skyLen * 1000 / std::max(10.0f, m.speed);
  if (type == TW_FIREFLY && B.towers) {
    // a lit foe takes `bonus` more from every tower whose reach overlaps the jar's; its fireflies light
    // `flies` foes at a time, each for markT plus the flight there and back, out of those in reach
    const FireflyStats s = fireflyStats(level);
    const float inReach = clampf(2 * range / std::max(8.0f, m.spacing), 1, 12);
    const float lit = clampf(s.flies * s.markT / (s.markT + 2 * range * 0.5f / s.speed + s.rest) / inReach, 0, 1);
    for (const Tower& t : B.towers->list) {
      if (t.sinking >= 0 || t.type == TW_FIREFLY || t.type == TW_BIGTOP || groundDist(t.pos, at) < 1) continue;
      Worth o = worthOf(t.type, t.level, t.spec, t.pos, m);
      const float tr = towerRange(t);
      float both = 0;
      for (const Sample& q : B.road) if (groundDist(q.p, at) <= range && groundDist(q.p, t.pos) <= tr) both += q.len * q.w;
      const float share = both / std::max(1e-3f, coverOf(B.road, t.pos, 0, tr));
      w.g += o.g * share * s.bonus * lit * (1 + 0.5f * m.dodge);   // and a lit foe cannot sidestep
      w.a += o.a * share * s.bonus * lit;
    }
  }
  if (type == TW_BIGTOP && B.towers) {
    // the slow: foes linger 1/(1-slow) as long where its reach and another tower's overlap; it
    // splashes a few foes a throw and the slow wears off, so on a crowded road only some are slowed
    const BigTopStats s = bigTopStats(level);
    const float crowd = clampf(2 * 90.0f / std::max(8.0f, m.spacing), 1, 6);
    const float hits = 1 + std::min(crowd - 1, 2 * s.splash / std::max(8.0f, m.spacing)) * 0.5f;
    const float inReach = clampf(2 * range / std::max(8.0f, m.spacing), 1, 12);
    const float slowed = clampf(hits * (s.slowT + (s.slime ? 1.0f : 0)) / s.reload / inReach, 0, 1);
    const float hold = 1 - 0.5f * m.brute - 0.4f * m.levitate;   // brutes shrug half of it; a floating yogi none
    const float extra = (1 / (1 - s.slow * slowed) - 1) * hold;
    const float ownCover = coverOf(B.road, at, 0, range);
    const float slowReach = range + m.speed * (1 - s.slow) * s.slowT * 0.6f;   // a splashed foe walks on still slowed (the near side of the road: about half)
    float wand = 0;
    for (const Tower& t : B.towers->list) {
      if (t.sinking >= 0 || t.type == TW_BIGTOP || groundDist(t.pos, at) < 1) continue;
      Worth o = worthOf(t.type, t.level, t.spec, t.pos, m);
      const float tr = towerRange(t);
      float both = 0;   // the road in both reaches, as a share of the other tower's
      for (const Sample& q : B.road) if (groundDist(q.p, at) <= slowReach && groundDist(q.p, t.pos) <= tr) both += q.len * q.w * (0.85f + 0.3f * q.prog);
      const float share = both / std::max(1e-3f, coverOf(B.road, t.pos, 0, tr));
      w.g += o.g * share * extra;
      w.a += o.a * share * extra * 0.5f;   // flyers drift through the splash: half the gain
      wand += o.g;
    }
    if (s.wand) {   // a foe sent back walks a third of the road again past every tower; one spell per wandCd
      const float pass = 2 * range / std::max(10.0f, m.speed) * (ownCover > 0 ? 1 : 0);   // seconds a foe spends in reach
      const float perFoe = clampf(pass / s.wandCd / inReach * 2, 0, 1) * (m.boss ? 0.8f : 1);
      w.g += wand * 0.35f * perFoe;
    }
  }
  return w;
}
// How much a defence of (g, a) is worth against the mix: enough damage matters, surplus much less.
float utility(const Mix& m, Worth w) {
  auto U = [](float x, float need) { return need > 0 ? need * (1 - std::exp(-x / need)) + 0.04f * x : 0.0f; };
  return (1 - m.fly) * U(w.g, m.needG) + m.fly * U(w.a, std::max(1.0f, m.needA));
}

std::FILE* openCsv(const char* path, const char* header) {
  bool fresh = !std::filesystem::exists(path);
  std::FILE* f = std::fopen(path, "a");
  if (f && fresh) std::fputs(header, f);
  return f;
}
} // namespace

// The rest of the level's waves (from `from`), the next one counting double.
static Weather botWeather = Weather::Clear;   // the level's weather (set each bot step)
static Mix readMix(const WaveDirector& waves, float hpScale, int from, int ahead = 99, float know = 1) {
  Mix m; float hp = 0, fly = 0, arm = 0, spc = 0, wv = 0, fs = 0, spd = 0, cnt = 0, flyCnt = 0;
  float hitW[6] = {}, dg = 0, wd = 0, br = 0, lv = 0, fi = 0;
  const LevelPlan& P = waves.levelPlan();
  auto add = [&](EnemyKind k, int tier, int count, float gap, float wgt) {
    const EnemyDef& d = enemyDef(k);
    const float one = tierHp(d, tier) * hpScale;
    const float h = count * one * wgt;
    const float v = d.speed * tierDef(tier).speed * (d.flying ? (botWeather == Weather::Windy ? 1.2f : 1.0f) : (botWeather == Weather::Snow ? 0.9f : 1.0f));   // the weather's pace (docs/BALANCE.md)
    hp += h; if (d.flying) fly += h;
    cnt += count * wgt; if (d.flying) flyCnt += count * wgt;
    // the need: a pack walking close shares the towers' fire, so its foes each need more of it
    if (wgt > 1) {
      const float spacing = clampf(v * (gap > 0 ? gap : 1.2f), 8, 200);
      const float need = one * clampf(340 / spacing, 1, (float)count) * 0.5f;
      if (d.flying) m.needA = std::max(m.needA, need); else m.needG = std::max(m.needG, need);
    }
    arm += tierArmor(d, tier) * h;
    spc += clampf(v * (gap > 0 ? gap : 1.2f), 8, 200) * h;
    if (d.trait == Trait::Weave || d.trait == Trait::Dodge) wv += h;
    for (int x = 0; x < 6; x++) hitW[x] += hitMul(k, (Hit)x) * h;
    if (d.trait == Trait::Dodge) dg += h * (folkVariant(k) ? 0.5f : 0.35f) / 0.35f;
    if (d.trait == Trait::Ward) wd += h * 4;          // a magus wards the pack round it
    if (d.trait == Trait::Brute) br += h;
    if (d.trait == Trait::Levitate) lv += h;
    if (isIfrit(k)) fi += h;
    if (v > 52) fs += h;
    spd += v * h;
    if (d.size >= 128) m.boss = true;
  };
  if (!P.written.empty()) {
    for (int w = std::max(0, from); w < (int)P.written.size() && w <= from + ahead; w++)
      for (const WavePack& pk : P.written[w].packs) add(pk.kind, pk.tier, pk.count, pk.gap, w == from ? 2.0f : 1.0f);
    if (from >= 0 && from < (int)P.written.size())
      for (const WavePack& pk : P.written[from].packs) m.maxHp = std::max(m.maxHp, tierHp(enemyDef(pk.kind), pk.tier) * hpScale);
  } else {
    const WavePlan& n = waves.next();
    for (int t = 0; t < ENEMY_TIERS; t++) for (int k = 0; k < ENEMY_KINDS; k++) if (n.tierCount[t][k]) {
      add((EnemyKind)k, t, n.tierCount[t][k], 1.0f, 1.0f);
      m.maxHp = std::max(m.maxHp, enemyDef((EnemyKind)k).hp * tierDef(t).hp * hpScale);
    }
  }
  if (hp <= 0) return m;
  m.hp = hp; m.fly = std::max(fly / hp, cnt > 0 ? 0.8f * flyCnt / cnt : 0.0f);   // every flyer that gets through costs a life, however light
  m.armor = arm / hp; m.spacing = spc / hp; m.weave = wv / hp; m.fast = fs / hp; m.speed = spd / hp;
  for (int x = 0; x < 6; x++) m.hit[x] = hitW[x] / hp;
  m.dodge = clampf(dg / hp, 0, 1); m.ward = clampf(wd / hp, 0, 1); m.brute = br / hp; m.levitate = lv / hp; m.ifrit = fi / hp;
  // what it doesn't know, it plans as if it were plain: no weaknesses, no gifts
  for (int x = 0; x < 6; x++) m.hit[x] = 1 + know * (m.hit[x] - 1);
  m.dodge *= know; m.ward *= know; m.brute *= know; m.levitate *= know; m.ifrit *= know; m.weave *= 0.5f + 0.5f * know;
  return m;
}

void WorldScene::botLevelStart() {
  resetKindStats();
  botLog.clear(); botT = 0; botClock = 0; botSpent = 0; botDone = false;
  // EW_BOT=noob|average|expert (casual = noob); EW_SEED=n varies the run (the bot's slips and the fight's dice)
  loadJobs();
  const Job* job = JOB >= 0 && JOB < (int)JOBS.size() ? &JOBS[JOB] : nullptr;
  const char* style = job ? job->skill.c_str() : std::getenv("EW_BOT");
  int sk = 2;
  if (style && (!std::strcmp(style, "casual") || !std::strcmp(style, "noob"))) sk = 0;
  else if (style && (!std::strcmp(style, "average") || !std::strcmp(style, "avg"))) sk = 1;
  const int seed = job ? job->seed : std::getenv("EW_SEED") ? std::atoi(std::getenv("EW_SEED")) : 0;
  GOALS = parseLayout(job ? job->layout : std::getenv("EW_LAYOUT") ? std::getenv("EW_LAYOUT") : "-");
  if (job && job->free) { infiniteCoins = false; enemies.embers = 1000000; }
  if (job && job->free >= 2) lives = maxLives = 99999;
  if (job) enemies.hpScale *= job->hp;
  B = Brain{}; B.skill = SKILLS[sk]; B.expert = sk == 2;
  B.rng.reseed((uint64_t)seed * 1000 + campaignLevel * 7 + sk + 1);
  if (seed) enemies.reseed((uint64_t)seed * 7919 + campaignLevel);
  // the roads: every route, sampled every 12 px (the trunk shared by several routes counts for each)
  const int R = std::max(1, enemies.routeCount());
  for (int r = 0; r < enemies.routeCount(); r++) {
    const float len = enemies.routeLen(r);
    for (float s = 6; s < len; s += 12) {
      Vector2 p; if (!enemies.routePoint(r, s, p)) continue;
      B.road.push_back({ p, 12, s / len, 1.0f / R, r });
    }
  }
  B.roadLen = 0; for (auto& s : B.road) B.roadLen += s.len * s.w;
  // the sky: straight from each rift to each Heartflame
  const auto rifts = map.rifts(), hearts = map.hearts();
  const float pairs = std::max<size_t>(1, rifts.size() * hearts.size());
  for (Vector2 a : rifts) for (Vector2 h : hearts) {
    const float L = groundDist(a, h); const int N = std::max(4, (int)(L / 16));
    for (int i = 0; i < N; i++) B.sky.push_back({ Vector2Lerp(a, h, (i + 0.5f) / N), L / N, (i + 0.5f) / N, 1.0f / pairs, -1 });
  }
  B.skyLen = 0; for (auto& s : B.sky) B.skyLen += s.len * s.w;
  B.livesAtWave = lives;
}

void WorldScene::botWaveStarted() {
  const WavePlan& w = waves.current();
  BotWave b{};
  b.threat = w.threat;
  for (int t = 0; t < ENEMY_TIERS; t++) for (int k = 0; k < ENEMY_KINDS; k++) b.hp += w.tierCount[t][k] * tierHp(enemyDef((EnemyKind)k), t) * enemies.hpScale;
  for (auto& t : towers.list) if (t.sinking < 0) { b.invested += t.invested; b.towers++; }
  b.embers = enemies.embers;
  if (!botLog.empty()) { B.bankSum += enemies.embers; B.bankN++; }
  b.livesAt = lives; b.earnedAt = enemies.earned; b.clock = botClock;
  if (!botLog.empty()) { botLog.back().buys = B.buysWave; botLog.back().spent = B.spentWave; } else B.openBuys = B.buysWave;
  B.buysWave = 0; B.spentWave = 0;
  // how the last wave went: the early call reads it
  if (!botLog.empty()) { B.leaksLast = botLog.back().livesAt - lives; B.hpLast = botLog.back().hp; B.investedLast = botLog.back().invested; }
  botLog.push_back(b);
}

void WorldScene::botStep(float dt) {
  botWeather = map.weather;
  if (botDone || !campaignLevel) return;
  botClock += dt;
  const bool won = waves.state == WaveDirector::State::Won && enemies.count() == 0;
  if (botClock > 3600 && !won && lives > 0) {   // stuck: say what is on the road
    std::printf("stuck level=%d wave=%d state=%d count=%d pending=%d\n", campaignLevel, waves.wave, (int)waves.state, enemies.count(), enemies.pending());
    int n = 0;
    for (const Enemy& e : enemies.all()) if (n++ < 6)
      std::printf("  stuck %s hp=%.0f s=%.0f route=%d pos=%.0f,%.0f alt=%.0f rise=%.2f arrive=%d hidden=%d stun=%.1f held=%.1f down=%.1f knock=%.0f\n", kindKey(e.kind), e.hp, e.s, e.route,
                  e.pos.x, e.pos.y, e.alt, e.rise, e.arrive, e.hidden ? 1 : 0, e.stunT, e.heldT, e.downT, e.knock);
  }
  if (won || lives <= 0 || botClock > 3600) { botFinish(won); return; }
  B.heroT -= dt;
  if ((botT -= dt) > 0) return;
  const Skill& S = B.skill;
  botT = S.think * B.rng.range(0.8f, 1.25f);
  if (B.rng.range(0.0f, 1.0f) > S.attention) return;   // looking elsewhere this time

  // ---- what is coming (re-read as waves go by)
  const bool fighting = waves.state == WaveDirector::State::Spawning || waves.state == WaveDirector::State::Clearing;
  const int nextWave = waves.wave;   // the next to send
  if (B.mixFor != nextWave) { B.mix = readMix(waves, enemies.hpScale, nextWave, S.foresight, S.know); B.mixFor = nextWave; }
  Mix m = B.mix;
  if (fighting) {   // the wave on the field matters most right now: blend it in
    Mix cur = readMix(waves, enemies.hpScale, nextWave - 1, 0, S.know);
    m.fly = (m.fly + cur.fly) / 2; m.armor = (m.armor + cur.armor) / 2; m.spacing = (m.spacing + cur.spacing) / 2;
    m.weave = (m.weave + cur.weave) / 2; m.fast = (m.fast + cur.fast) / 2; m.speed = (m.speed + cur.speed) / 2;
  }

  // ---- danger: a foe deep down the road
  float deepest = 0; int deepIdx = -1;
  const auto& foes = enemies.all();
  for (int i = 0; i < (int)foes.size(); i++) {
    const Enemy& e = foes[i];
    if (e.hidden || e.rise < 1) continue;
    const float L = enemies.routeLen(e.route); if (L <= 0) continue;
    const float p = e.s / L;
    if (p > deepest) { deepest = p; deepIdx = i; }
  }
  const bool danger = fighting && (deepest > 0.72f || (!botLog.empty() && lives < botLog.back().livesAt));
  if (fighting && !botLog.empty()) botLog.back().closest = std::max(botLog.back().closest, deepest);

  // ---- the towers it may build
  std::vector<int> types;   // every tower unlocked by this level (a beginner tries the new ones too)
  // test runs (the Proving Ground, level 90): EW_TOWERS=keep,mortar,spire,bigtop holds it to some towers
  static const char* only = std::getenv("EW_TOWERS");
  static const char* TK[TOWER_TYPES] = { "keep", "mortar", "spire", "bigtop", "firefly" };
  for (int ty = 0; ty < TOWER_TYPES; ty++) if (towerInfo(ty).unlock <= campaignLevel && (!only || std::strstr(only, TK[ty]))) types.push_back(ty);
  // ... and EW_PLOTS=N to the level's first N plots (how many plots does a level need?)
  static const int plotCap = std::getenv("EW_PLOTS") ? std::atoi(std::getenv("EW_PLOTS")) : 1 << 20;

  // ---- aim
  bool bossOut = false;
  for (auto& e : foes) if (enemyDef(e.kind).size >= 128) bossOut = true;
  if (S.aims) for (auto& t : towers.list) {
    if (t.sinking >= 0) continue;
    t.targeting = t.type == TW_MORTAR || t.spec == 3 ? Targeting::First : bossOut ? Targeting::Strong : Targeting::First;
  }

  // ---- sell a mortar that has nothing left to hit
  if (S.sells && GOALS.empty() && m.fly > 0.7f && !fighting)
    for (int i = 0; i < (int)towers.list.size(); i++) {
      const Tower& t = towers.list[i];
      if (t.sinking >= 0 || t.type != TW_MORTAR) continue;
      enemies.embers += towers.sell(i, fx); B.sells++;
      break;
    }

  // ---- every purchase it could make, valued the same way: what it adds to the defence's utility
  B.towers = &towers;
  Worth have;
  int nType[TOWER_TYPES] = {};
  for (auto& t : towers.list) if (t.sinking < 0) { Worth w = worthOf(t.type, t.level, t.spec, t.pos, m); have.g += w.g; have.a += w.a; nType[t.type]++; }
  const float uHave = utility(m, have);
  auto gainOf = [&](Worth after, Worth before) { Worth n{ have.g + after.g - before.g, have.a + after.a - before.a }; return utility(m, n) - uHave; };
  std::vector<Act> acts;
  for (int s = 0; s < std::min((int)map.sites.size(), plotCap); s++) {
    if (towers.onSite(s) >= 0) continue;
    for (int type : types) {
      Act a{ Act::Build, s, -1, type, 0, towerBuildCost(type) };
      a.gain = gainOf(worthOf(type, 1, 0, map.sites[s], m), {});
      // a mix covers more than a monoculture: a type it has none of yet is worth trying, and each
      // tower more of one type than of the other is worth a little less
      const int mine = nType[type];
      int other = 0; for (int ty : types) if (ty != type) other = std::max(other, nType[ty]);   // the most-built of the others
      if (types.size() > 1) {
        if (mine == 0 && other > 0) a.gain *= 1.8f;
        a.gain /= 1 + 0.35f * std::max(0, mine - other);
      }
      acts.push_back(a);
    }
  }
  for (int i = 0; i < (int)towers.list.size(); i++) {
    const Tower& t = towers.list[i];
    if (t.sinking >= 0 || t.spec) continue;
    const Worth now = worthOf(t.type, t.level, 0, t.pos, m);
    if (t.level < 3) {
      Act a{ Act::Upgrade, t.site, i, t.type, 0, towerUpgradeCost(t.type, t.level + 1) };
      a.gain = gainOf(worthOf(t.type, t.level + 1, 0, t.pos, m), now);
      acts.push_back(a);
    } else if (S.specs >= 2) {
      for (int s = 1; s <= towerSpecCount(t.type); s++) {
        Act a{ Act::Spec, t.site, i, t.type, s, towerSpecCost(t.type, s) };
        a.gain = gainOf(worthOf(t.type, 3, s, t.pos, m), now);
        acts.push_back(a);
      }
    } else if (S.specs == 1 && towerSpecCount(t.type) > 0) {   // a beginner specialises its keeps with fire
      Act a{ Act::Spec, t.site, i, t.type, 1, towerSpecCost(t.type, 1) };
      a.gain = gainOf(worthOf(t.type, 3, 1, t.pos, m), now);
      acts.push_back(a);
    }
  }
  // a fixed layout (the sweep): only its next step, in order
  if (!GOALS.empty()) {
    acts.clear();
    for (const Goal& g : GOALS) {
      if (g.site < 0 || g.site >= (int)map.sites.size() || towerInfo(g.type).unlock > campaignLevel) continue;
      const int ti = towers.onSite(g.site);
      if (ti < 0) { acts.push_back({ Act::Build, g.site, -1, g.type, 0, towerBuildCost(g.type) }); break; }
      const Tower& t = towers.list[ti];
      if (t.level < g.level && !t.spec) { acts.push_back({ Act::Upgrade, g.site, ti, t.type, 0, towerUpgradeCost(t.type, t.level + 1) }); break; }
      if (g.spec && !t.spec && g.spec <= towerSpecCount(t.type)) { acts.push_back({ Act::Spec, g.site, ti, t.type, g.spec, towerSpecCost(t.type, g.spec) }); break; }
    }
    for (Act& a : acts) a.gain = 1;
  }
  // the first few towers are worth more than their numbers say: an empty road loses
  int built = 0; for (auto& t : towers.list) if (t.sinking < 0) built++;
  for (Act& a : acts) if (a.kind == Act::Build && built < 2) a.gain *= 1.6f;
  // the player's judgement: a beginner likes new towers, and everyone misjudges a little (some a lot)
  for (Act& a : acts) { if (a.kind == Act::Build) a.gain *= S.buildBias; a.gain *= std::exp(S.noise * B.gauss()); }
  auto best = std::max_element(acts.begin(), acts.end(), [](const Act& a, const Act& b) { return a.value() < b.value(); });
  if (fighting) { B.fightT += 0.25f; if (best != acts.end() && best->gain > 0 && enemies.embers < best->cost) B.starveT += 0.25f; }
  if (best != acts.end() && best->gain > 0) {
    const Act* pick = nullptr;
    if (enemies.embers >= best->cost) pick = &*best;
    else if (!S.saves) {   // it never saves: the best it can pay for now
      for (const Act& a : acts) if (a.cost <= enemies.embers && a.gain > 0 && (!pick || a.value() > pick->value())) pick = &a;
    } else {
      // save for the best, unless it is far off or foes are getting through: then the best affordable
      const bool farOff = best->cost - enemies.embers > (fighting ? 90 : 160);
      if (danger || farOff) {
        const Act* alt = nullptr;
        for (const Act& a : acts) if (a.cost <= enemies.embers && a.gain > 0 && (!alt || a.value() > alt->value())) alt = &a;
        if (alt && alt->value() >= (danger ? 0.2f : 0.55f) * best->value()) pick = alt;
      }
    }
    if (pick) {
      enemies.embers -= pick->cost; botSpent += pick->cost; B.buysWave++; B.spentWave += pick->cost;
      if (pick->kind == Act::Build) { towers.build(pick->site, map.sites[pick->site], 0, pick->cost, fx, pick->type); B.builds[pick->type]++; }
      else if (pick->kind == Act::Upgrade) { towers.upgrade(pick->tower, pick->cost, fx); B.ups++; }
      else { towers.specialise(pick->tower, pick->spec, pick->cost, fx); B.specs++; B.specUse[pick->type][pick->spec]++; }
    }
  }

  // ---- the hero
  if (S.hero >= 1 && hero.active && !hero.down()) {
    const HeroDef& hd = heroDef(hero.id);
    // where the towers hit hardest (melee holds foes there) and where they are weakest (ranged covers it)
    auto towerHeat = [&](Vector2 p) {
      float h = 0;
      for (auto& t : towers.list) if (t.sinking < 0) {
        const float d = groundDist(t.pos, p);
        const float rmin = t.type == TW_MORTAR ? mortarStats(t.level, t.spec).minRange : 0;
        if (d <= towerRange(t) && d >= rmin) { float g, a; towerDps(t.type, t.level, t.spec, m, g, a); h += g; }
      }
      return h;
    };
    auto pickPost = [&]() {
      Vector2 bestP = hero.post; float bestS = -1;
      if (!hd.ranged) {
        for (size_t i = 0; i < B.road.size(); i += 2) {
          const Sample& s = B.road[i];
          if (s.prog < 0.3f || s.prog > 0.9f) continue;
          float traffic = 0; for (const Sample& o : B.road) if (groundDist(o.p, s.p) < 24) traffic += o.w;
          const float sc = (towerHeat(s.p) + 4) * (0.6f + traffic) * (0.8f + 0.4f * s.prog);
          if (sc > bestS) { bestS = sc; bestP = s.p; }
        }
      } else {
        // beside the road, off the plots, reaching the most road and sky the towers cover least
        for (size_t i = 0; i < B.road.size(); i += 4) {
          const Sample& s = B.road[i];
          if (s.prog < 0.2f || s.prog > 0.92f) continue;
          for (int side = -1; side <= 1; side += 2) {
            Vector2 n = { 0, 0 };
            if (i + 1 < B.road.size()) { Vector2 d = Vector2Subtract(B.road[i + 1].p, s.p); n = Vector2Normalize({ -d.y, d.x }); }
            Vector2 p = Vector2Add(s.p, Vector2Scale(n, 60.0f * side));
            bool onPlot = false; for (Vector2 st : map.sites) if (groundDist(st, p) < 56) onPlot = true;
            if (onPlot || p.x < 20 || p.y < 20 || p.x > map.W - 20 || p.y > map.H - 20) continue;
            float sc = 0;
            for (const Sample& o : B.road) if (groundDist(o.p, p) <= hd.range) sc += o.len * o.w / (1 + towerHeat(o.p) * 0.05f);
            for (const Sample& o : B.sky) if (groundDist(o.p, p) <= hd.range) sc += o.len * o.w * m.fly * 2;
            if (sc > bestS) { bestS = sc; bestP = p; }
          }
        }
      }
      return bestP;
    };
    // rest: nearly down, step back toward the Heartflame behind the towers and mend
    if (S.hero >= 2 && hero.hp < hero.maxHp * 0.22f && !B.resting && fighting) {
      Vector2 back = map.hearts().empty() ? hero.post : Vector2Lerp(hero.pos, map.hearts()[0], 0.35f);
      hero.order(back); B.resting = true; B.rests++; B.heroT = 2;
    }
    if (B.resting && hero.hp >= hero.maxHp * 0.8f) { B.resting = false; B.intercepting = false; B.heroT = 0; }
    if (!B.resting && B.heroT <= 0) {
      B.heroT = 1.5f;
      // cut off a foe slipping past the towers
      bool cut = false;
      if (S.hero >= 2 && fighting && deepIdx >= 0 && deepest > 0.78f) {
        const Enemy& e = foes[deepIdx];
        if (towerHeat(e.pos) < 1 || deepest > 0.88f) {
          Vector2 ahead; const float L = enemies.routeLen(e.route);
          if (enemies.routePoint(e.route, std::min(L - 30, e.s + 70), ahead) && groundDist(hero.pos, ahead) / std::max(10.0f, hd.speed) < (L - e.s) / std::max(10.0f, enemyDef(e.kind).speed)) {
            hero.order(ahead); B.intercepting = true; B.cuts++; cut = true;
          }
        }
      }
      if (!cut) {
        // the post: re-chosen between waves (and when it has none yet); a lane under pressure pulls it
        if (!B.hasPost || (!fighting && B.lastWave != nextWave)) { B.post = pickPost(); B.hasPost = true; B.lastWave = nextWave; }
        Vector2 goal = B.post;
        if (S.hero >= 2 && fighting && enemies.routeCount() > 1) {
          // pressure per route: foe health over the towers' reach on it
          std::vector<float> press(enemies.routeCount(), 0.0f);
          for (auto& e : foes) if (e.route >= 0 && e.route < (int)press.size() && !enemyDef(e.kind).flying) press[e.route] += e.hp;
          int r = (int)(std::max_element(press.begin(), press.end()) - press.begin());
          float rDef = 0, all = 0;
          for (const Sample& s : B.road) { float h = towerHeat(s.p); all += h; if (s.route == r) rDef += h; }
          const float share = all > 0 ? rDef / all : 1;
          if (press[r] > 0 && share < 0.35f) {   // that lane is badly covered: hold it there
            Vector2 p; if (enemies.routePoint(r, enemies.routeLen(r) * 0.7f, p)) goal = p;
          }
        }
        if (groundDist(hero.post, goal) > 30 && (!fighting || B.intercepting || groundDist(hero.pos, goal) > 120)) { hero.order(goal); B.moves++; }
        B.intercepting = false;
      }
    }
  }

  // ---- call the next wave early, for embers
  if (S.early >= 1 && waves.state == WaveDirector::State::Countdown && waves.countdown > 3) {
    const bool clear = enemies.count() == 0;
    float nextHp = 0; bool bossNext = false, flyNext = false;
    const WavePlan& n = waves.next();
    for (int t = 0; t < ENEMY_TIERS; t++) for (int k = 0; k < ENEMY_KINDS; k++) if (n.tierCount[t][k]) {
      nextHp += n.tierCount[t][k] * enemyDef((EnemyKind)k).hp * tierDef(t).hp * enemies.hpScale;
      if (enemyDef((EnemyKind)k).size >= 128) bossNext = true;
      if (enemyDef((EnemyKind)k).flying) flyNext = true;
    }
    int invested = 0; for (auto& t : towers.list) if (t.sinking < 0) invested += t.invested;
    bool go = false;
    if (nextWave == 0) {
      // the first wave: once the purse is spent on a sound opening
      int cheapest = 1 << 30; for (const Act& a : acts) if (a.gain > 0) cheapest = std::min(cheapest, a.cost);
      go = built >= 2 && enemies.embers < cheapest;
    } else if (clear && !bossNext && B.leaksLast == 0 && B.hpLast > 0) {
      const float grown = (invested + 0.5f * enemies.embers) / std::max(1, B.investedLast);
      go = nextHp <= B.hpLast * (S.early >= 2 ? 1.1f * grown : 0.9f);   // an average player calls early only into a smaller wave
      if (flyNext && m.fly > 0.3f) {
        float airNow = 0; for (auto& t : towers.list) if (t.sinking < 0 && t.type != TW_MORTAR) airNow += coverOf(B.sky, t.pos, 0, towerRange(t));
        go = go && airNow >= 0.4f * B.skyLen;
      }
    }
    if (go) {
      const int before = enemies.embers;
      sendWave();
      B.early++; B.bonus += enemies.embers - before;
    }
  }
}

static const char* S_name() { return B.skill.name; }

void WorldScene::botFinish(bool won) {
  botDone = true;
  int built = 0, maxLevel = 0;
  for (auto& t : towers.list) if (t.sinking < 0) { built++; maxLevel = std::max(maxLevel, t.level + (t.spec ? 1 : 0)); }
  const int purse = design && design->purse > 0 ? design->purse : startingPurse(campaignLevel, mode);
  std::printf("hero %s: level %d, %s\n", heroDef(hero.id).name, hero.level, hero.down() ? "down" : "standing");
  std::printf("  bot %s: built %d keeps, %d mortars, %d spires, %d big tops; %d upgrades; specs keep fire %d venom %d blast %d, mortar cluster %d slag %d; sold %d; "
              "%d early calls (+%d embers); hero moved %d, cut off %d, rested %d; %.1f min\n",
              S_name(), B.builds[TW_KEEP], B.builds[TW_MORTAR], B.builds[TW_STORM], B.builds[TW_BIGTOP], B.ups, B.specUse[TW_KEEP][1], B.specUse[TW_KEEP][2], B.specUse[TW_KEEP][3], B.specUse[TW_MORTAR][1], B.specUse[TW_MORTAR][2],
              B.sells, B.early, B.bonus, B.moves, B.cuts, B.rests, botClock / 60);
  std::printf("level %2d %-7s %-4s waves %2d/%2d  lives %2d/%2d  purse %4d  earned %5d  spent %5d  left %4d  towers %d/%d  sites %d\n",
              campaignLevel, modeDef(mode).name, won ? "WIN" : "LOSS", (int)botLog.size(), waves.total(), lives, maxLives, purse,
              enemies.earned, botSpent, enemies.embers, built, (int)map.sites.size(), (int)map.sites.size());
  // the ledger per kind (the Proving Ground, or EW_KINDLOG): where each foe's damage came from
  if (campaignLevel == 90 || std::getenv("EW_KINDLOG")) {
    for (int k = 0; k < ENEMY_KINDS; k++) {
      const KindStats& s = kindStats((EnemyKind)k);
      if (!s.spawned) continue;
      float tot = 0; for (float v : s.dmg) tot += v;
      std::printf("kind %-16s came %3d leaked %2d  dmg %7.0f  pierce %3.0f%% slash %3.0f%% blunt %3.0f%% blast %3.0f%% fire %3.0f%% shock %3.0f%%  dodged %6.0f warded %6.0f immune %6.0f\n",
                  kindKey((EnemyKind)k), s.spawned, s.leaked, tot, 100 * s.dmg[0] / std::max(1.0f, tot), 100 * s.dmg[1] / std::max(1.0f, tot), 100 * s.dmg[2] / std::max(1.0f, tot),
                  100 * s.dmg[3] / std::max(1.0f, tot), 100 * s.dmg[4] / std::max(1.0f, tot), 100 * s.dmg[5] / std::max(1.0f, tot), s.dodged, s.warded, s.immune);
    }
  }
  // how hard it was, against the curve
  {
    const int ml = std::max(1, maxLives);
    float closest = 0; for (const BotWave& b : botLog) closest += b.closest; closest /= std::max<size_t>(1, botLog.size());
    const float starved = B.fightT > 0 ? B.starveT / B.fightT : 0;
    float strain;
    if (won) strain = 100 * std::min(1.0f, 0.7f * (ml - lives) / (float)ml + 0.2f * std::max(0.0f, closest - 0.4f) / 0.6f + 0.1f * starved);
    else strain = 75 + 25 * (1 - (float)botLog.size() / std::max(1, waves.total()));
    const CurveSlot c = curveSlot(campaignLevel);
    // ---- the analysts: economy and gameplay (docs/PLAYTESTING.md)
    if (!botLog.empty()) { botLog.back().buys = B.buysWave; botLog.back().spent = B.spentWave; }
    const char* seedS = std::getenv("EW_SEED");
    float src[6] = {}; for (int k = 0; k < ENEMY_KINDS; k++) for (int x = 0; x < 6; x++) src[x] += kindStats((EnemyKind)k).bySrc[x];
    float all = 0, tw = 0; for (int x = 0; x < 6; x++) all += src[x]; for (int x = 0; x < 4; x++) tw += src[x];
    float simpson = 0; for (int x = 0; x < 4; x++) if (tw > 0) simpson += (src[x] / tw) * (src[x] / tw);
    int types = 0; for (int x = 0; x < 4; x++) if (tw > 0 && src[x] / tw > 0.1f) types++;
    float buys = 0, dead = 0, income = 0; const int W = (int)botLog.size();
    for (int w = 0; w < W; w++) {
      buys += botLog[w].buys; if (botLog[w].buys == 0) dead++;
      income += (w + 1 < W ? botLog[w + 1].earnedAt : enemies.earned) - botLog[w].earnedAt;
    }
    const float perWave = W ? income / W : 0, bankAvg = B.bankN ? B.bankSum / (float)B.bankN : 0;
    std::printf("playtest level=%d style=%s seed=%s won=%d strain=%.0f lives=%d/%d waves=%d/%d closest=%.2f starved=%.2f bank=%.0f income=%.0f idle=%.2f "
                "buys=%.2f open=%d dead=%.2f fill=%.2f diversity=%.2f types=%d keep=%.2f mortar=%.2f spire=%.2f bigtop=%.2f hero=%.2f dot=%.2f early=%d minutes=%.1f\n",
                campaignLevel, S_name(), seedS ? seedS : "0", won ? 1 : 0, strain, lives, maxLives, W, waves.total(), closest, starved, bankAvg, perWave,
                perWave > 0 ? bankAvg / perWave : 0.0f, W ? buys / W : 0.0f, B.openBuys, W ? dead / W : 0.0f, (float)built / std::max<size_t>(1, map.sites.size()),
                1 - simpson, types, src[0] / std::max(1.0f, all), src[1] / std::max(1.0f, all), src[2] / std::max(1.0f, all), src[3] / std::max(1.0f, all),
                src[4] / std::max(1.0f, all), src[5] / std::max(1.0f, all), B.early, botClock / 60);
    for (int w = 0; w < W; w++) {
      const BotWave& b = botLog[w];
      const int after = w + 1 < W ? botLog[w + 1].livesAt : lives;
      std::printf("pwave level=%d style=%s seed=%s wave=%d threat=%d hp=%.0f leaks=%d closest=%.2f buys=%d spent=%d bank=%d towers=%d invested=%d\n",
                  campaignLevel, S_name(), seedS ? seedS : "0", w + 1, b.threat, b.hp, b.livesAt - after, b.closest, b.buys, b.spent, b.embers, b.towers, b.invested);
    }
    std::printf("difficulty level=%d style=%s strain=%.0f target=%.0f tier=%s pos=%d won=%d lives=%d/%d closest=%.2f starved=%.2f bank=%.0f\n",
                campaignLevel, S_name(), strain, c.target, c.tierName, c.pos, won ? 1 : 0, lives, maxLives, closest, starved,
                B.bankN ? B.bankSum / (float)B.bankN : 0.0f);
    if (JOB >= 0 && JOB < (int)JOBS.size()) {   // the sweep's line: the run and every tower's own damage
      const Job& j = JOBS[JOB];
      static const char TL[TOWER_TYPES] = { 'k', 'm', 's', 'b', 'f' };
      std::printf("job id=%s level=%d skill=%s seed=%d free=%d hp=%.2f won=%d strain=%.0f lives=%d/%d waves=%d/%d spent=%d minutes=%.1f layout=%s towers=",
                  j.id.c_str(), campaignLevel, j.skill.c_str(), j.seed, j.free, j.hp, won ? 1 : 0, strain, lives, maxLives, (int)botLog.size(), waves.total(),
                  botSpent, botClock / 60, j.layout.c_str());
      bool first = true;
      for (auto& t : towers.list) if (t.sinking < 0) { std::printf("%s%d:%c:%d:%d:%.0f", first ? "" : ",", t.site, TL[std::clamp(t.type, 0, TOWER_TYPES - 1)], t.level, t.spec, t.dealt); first = false; }
      std::printf("\n");
    }
  }
  std::fflush(stdout);
  if (std::FILE* f = openCsv("balance.csv", "level,mode,result,waves_reached,waves,lives,max_lives,purse,earned_kills,spent,left,towers,sites,minutes\n")) {
    std::fprintf(f, "%d,%s,%s,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.1f\n", campaignLevel, modeDef(mode).name, won ? "win" : "loss", (int)botLog.size(), waves.total(),
                 lives, maxLives, purse, enemies.earned, botSpent, enemies.embers, built, (int)map.sites.size(), botClock / 60);
    std::fclose(f);
  }
  if (std::FILE* f = openCsv("balance_waves.csv", "level,mode,wave,threat,enemy_hp,invested,towers,embers,leaks,hp_per_invested\n")) {
    for (size_t w = 0; w < botLog.size(); w++) {
      const BotWave& b = botLog[w];
      int after = w + 1 < botLog.size() ? botLog[w + 1].livesAt : lives;
      std::fprintf(f, "%d,%s,%d,%d,%.0f,%d,%d,%d,%d,%.2f\n", campaignLevel, modeDef(mode).name, (int)w + 1, b.threat, b.hp, b.invested, b.towers, b.embers,
                   b.livesAt - after, b.invested ? b.hp / b.invested : 0.0f);
    }
    std::fclose(f);
  }
  // the sweep: the next job, whatever its level
  if (JOB >= 0) { if (++JOB < (int)JOBS.size()) pendingLevel = JOBS[JOB].level; else app.quit = true; return; }
  // the next level, while there are designed levels left (the stubs past them have no waves)
  if (campaignLevel < simTo && (levelDesign(campaignLevel + 1) || FileExists(levelPath(campaignLevel + 1).c_str()))) pendingLevel = campaignLevel + 1;
  else { if (campaignLevel < simTo) std::printf("levels past %d are not designed yet: stopping\n", campaignLevel); app.quit = true; }
}

} // namespace ew
