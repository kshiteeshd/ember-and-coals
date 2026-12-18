#include "game/enemies/enemy_art.h"
#include "game/fx/fluids.h"
#include "game/enemies/waves.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

namespace ew {
using namespace pix3;
using pix::ramp;
using pix::rgba;

Fluid fluidOf(EnemyKind k) {
  switch (k) {
    case EnemyKind::Gloamling: return fluids::ink();
    case EnemyKind::Husk: return fluids::sap();
    case EnemyKind::Duskmoth: return fluids::dust();
    case EnemyKind::Skitterling: return fluids::ink();
    case EnemyKind::Thornboar: return fluids::ichor();
    case EnemyKind::BogHopper: return fluids::sap();
    case EnemyKind::InkSlime: case EnemyKind::Inklet: case EnemyKind::Shade: case EnemyKind::Voidray: return fluids::ink();
    case EnemyKind::Bonewalker: return fluids::bone();
    case EnemyKind::HollowHound: return fluids::ink();
    case EnemyKind::Wolf: case EnemyKind::Mongoose: case EnemyKind::Bat: return fluids::blood();
    case EnemyKind::Goblin: return fluids::darkBlood();
    case EnemyKind::Elf: return fluids::elfSap();
    case EnemyKind::Ifrit: return { { 255, 170, 70, 255 }, { 0, 0, 0, 0 }, 0.0f, 0.15f, true, 0.0f };        // sparks, no stain
    case EnemyKind::AzureIfrit: return { { 140, 200, 255, 255 }, { 0, 0, 0, 0 }, 0.0f, 0.15f, true, 0.0f };
    case EnemyKind::Nehebkau: case EnemyKind::BloodNehebkau: return fluids::darkBlood();
    case EnemyKind::Magus: case EnemyKind::UmbralMagus: case EnemyKind::Shinobi: case EnemyKind::CrimsonShinobi:
    case EnemyKind::Rakshasa: case EnemyKind::WhiteRakshasa: case EnemyKind::Yogi: case EnemyKind::EmberYogi: return fluids::blood();
    default: return fluids::ichor();
  }
}

// Health is fixed for the whole game (2026-12-13): levels differ only in what is sent, how many,
// how many waves and how many plots, never in how tough an enemy is.
const EnemyDef& enemyDef(EnemyKind k) {
  static EnemyDef D[ENEMY_KINDS] = {
    { "Gloamling", 48, 8, 44, 40, false, 0, 7, 22, 0, 42 },
    { "Husk", 64, 8, 20, 285, false, 0, 13, 30, 200, 66 },
    { "Duskmoth", 64, 6, 34, 70, true, 46, 10, 40, 0, 40 },
    { "Old Bramblehorn", 128, 8, 25, 400, false, 0, 26, 64, 300, 170 },
    { "Skitterling", 48, 8, 58, 35, false, 0, 7, 20, 0, 40, Trait::Weave },
    { "Thornboar", 64, 8, 32, 165, false, 0, 12, 26, 35, 44, Trait::Charge },
    { "Bog Hopper", 64, 8, 32, 125, false, 0, 10, 48, 0, 30, Trait::Hop },          // stride = one hop's length
    { "Ink Slime", 64, 8, 21, 200, false, 0, 13, 24, 35, 26, Trait::Split },
    { "Inklet", 48, 8, 40, 45, false, 0, 7, 16, 0, 16 },
    { "Bonewalker", 64, 8, 25, 155, false, 0, 9, 26, 55, 44, Trait::Revive },
    { "Shade", 64, 8, 31, 170, false, 0, 9, 40, 0, 46, Trait::Phase },
    { "Hollow Hound", 64, 8, 44, 110, false, 0, 11, 36, 0, 30, Trait::Pack },
    { "Voidray", 64, 8, 25, 300, true, 58, 16, 40, 100, 30 },
    { "Elf", 64, 8, 40, 110, false, 0, 8, 30, 35, 58 },
    { "Goblin", 48, 8, 36, 55, false, 0, 8, 20, 35, 36 },
    { "Wolf", 64, 8, 62, 105, false, 0, 11, 34, 0, 36, Trait::Pack },        // it never walks: a gallop
    { "Mongoose", 48, 8, 64, 35, false, 0, 6, 22, 0, 20, Trait::Slip },
    { "Bat", 48, 6, 54, 22, true, 40, 6, 30, 0, 16 },
    // the folk of legend, and their stronger variants (2.5x the health, a little quicker, more armour)
    { "Ifrit", 64, 8, 34, 200, false, 0, 9, 30, 35, 54 },
    { "Azure Ifrit", 64, 8, 37, 500, false, 0, 9, 30, 70, 54 },
    { "Magus", 64, 8, 27, 170, false, 0, 9, 24, 0, 56, Trait::Ward },
    { "Umbral Magus", 64, 8, 29, 425, false, 0, 9, 24, 35, 56, Trait::Ward },
    { "Shinobi", 64, 8, 60, 100, false, 0, 8, 46, 0, 44, Trait::Dodge },
    { "Crimson Shinobi", 64, 8, 68, 250, false, 0, 8, 46, 35, 44, Trait::Dodge },
    { "Rakshasa", 64, 8, 23, 320, false, 0, 14, 32, 160, 60, Trait::Brute },
    { "White Rakshasa", 64, 8, 25, 800, false, 0, 14, 32, 195, 60, Trait::Brute },
    { "Nehebkau", 64, 8, 31, 200, false, 0, 9, 30, 55, 54, Trait::Revive },
    { "Blood Nehebkau", 64, 8, 34, 500, false, 0, 9, 30, 90, 54, Trait::Revive },
    { "Old Yogi", 64, 8, 36, 155, false, 0, 8, 26, 0, 42, Trait::Levitate },
    { "Ember Yogi", 64, 8, 40, 390, false, 0, 8, 26, 35, 42, Trait::Levitate },
  };
  // Sweeps only (tools): EW_KINDHP="thornboar:0.85,husk:0.9" tries other fixed values game-wide.
  static const bool tuned = [] {
    for (auto& d : D) { d.rating = d.armor; d.armor = armorShare(d.rating); }   // the table's armour is a rating: keep it, and the share it blocks
    if (const char* v = std::getenv("EW_KINDHP")) {
      std::string s = v;
      for (size_t a = 0; a < s.size();) {
        size_t b = s.find(',', a); if (b == std::string::npos) b = s.size();
        const std::string kv = s.substr(a, b - a); const size_t c = kv.find(':');
        EnemyKind k;
        if (c != std::string::npos && kindFromKey(kv.substr(0, c), k)) D[(int)k].hp *= (float)std::atof(kv.c_str() + c + 1);
        a = b + 1;
      }
    }
    return true;
  }();
  (void)tuned;
  return D[(int)k % ENEMY_KINDS];
}

float enemyAttack(EnemyKind k, int tier) {
  // Damage per second to the hero or companion holding it, on the health scale. Set by hand per family
  // (docs/BALANCE.md): small 5-7, medium 8-14, large 16-26, the boss 40; enhanced x2.5, crowned x3.
  static const float A[ENEMY_KINDS] = {
    6, 17, 0, 40, 5, 12,        // gloamling, husk, duskmoth, bramblehorn, skitterling, thornboar
    10, 12, 5, 11, 11, 9, 0,    // bog hopper, ink slime, inklet, bonewalker, shade, hollow hound, voidray
    10, 6, 10, 5, 0,            // elf, goblin, wolf, mongoose, bat
    13, 33, 9, 23, 12, 30,      // ifrit, azure, magus, umbral, shinobi, crimson (variants x2.5)
    24, 60, 13, 33, 9, 23,      // rakshasa, white, nehebkau, blood, yogi, ember yogi
  };
  return A[(int)k % ENEMY_KINDS] * (tier >= SPECIAL ? 3.0f : tier == ENHANCED ? 2.5f : 1.0f);
}

bool darkKind(EnemyKind k) { return k >= EnemyKind::InkSlime && k <= EnemyKind::Voidray; }
int enemyCategory(EnemyKind k) {
  switch (k) {
    case EnemyKind::Gloamling: case EnemyKind::Skitterling: return 0;
    case EnemyKind::Husk: return 1;
    case EnemyKind::Thornboar: case EnemyKind::ElderBramble: return 2;
    case EnemyKind::BogHopper: return 3;
    case EnemyKind::Duskmoth: return 4;
    case EnemyKind::InkSlime: case EnemyKind::Inklet: return 5;
    case EnemyKind::Bonewalker: return 6;
    case EnemyKind::Shade: return 7;
    case EnemyKind::HollowHound: return 8;
    case EnemyKind::Elf: return 10;
    case EnemyKind::Goblin: return 11;
    case EnemyKind::Wolf: return 12;
    case EnemyKind::Mongoose: return 13;
    case EnemyKind::Bat: return 14;
    case EnemyKind::Ifrit: case EnemyKind::AzureIfrit: return 15;
    case EnemyKind::Magus: case EnemyKind::UmbralMagus: return 16;
    case EnemyKind::Shinobi: case EnemyKind::CrimsonShinobi: return 17;
    case EnemyKind::Rakshasa: case EnemyKind::WhiteRakshasa: return 18;
    case EnemyKind::Nehebkau: case EnemyKind::BloodNehebkau: return 19;
    case EnemyKind::Yogi: case EnemyKind::EmberYogi: return 20;
    default: return 9;
  }
}
const char* categoryName(int c) {
  static const char* N[21] = { "Gloamlings", "Husks", "Bramblehorns", "Bogspawn", "Duskmoths", "Inkborn", "Bonewalkers", "Shades", "Hollow Hounds", "Voidrays",
                               "Elves", "Goblins", "Wolves", "Mongooses", "Bats", "Ifrits", "Magi", "Shinobi", "Rakshasas", "Serpent-walkers", "Yogis" };
  return N[std::clamp(c, 0, 20)];
}

float hitMul(EnemyKind k, ew::Hit h) {
  // docs/BALANCE.md section 2: every family has one weakness (x1.5) and at most one resistance
  // (x0.65); the Ifrit alone is immune (Fire). Hits: Pierce, Slash, Blunt, Blast, Fire, Shock.
  enum { P, SL, BL, BS, F, SH, NO = -1 };
  struct WR { int weak, resist; };
  static const WR T[ENEMY_KINDS] = {
    { F, NO },  // Gloamling
    { F, P },   // Husk
    { SH, P },  // Duskmoth
    { F, NO },  // Old Bramblehorn
    { BS, NO }, // Skitterling
    { BL, NO }, // Thornboar
    { SH, F },  // Bog Hopper
    { F, P },   // Ink Slime
    { F, NO },  // Inklet
    { BL, P },  // Bonewalker
    { F, BL },  // Shade
    { BS, NO }, // Hollow Hound
    { P, SH },  // Voidray
    { BL, P },  // Elf
    { BS, NO }, // Goblin
    { P, BL },  // Wolf
    { SH, P },  // Mongoose
    { SH, NO }, // Bat
    { BL, P }, { BL, P },     // Ifrit, Azure Ifrit (and immune to Fire, below)
    { P, SH }, { P, SH },     // Magus
    { BS, NO }, { BS, NO },   // Shinobi
    { F, P }, { F, P },       // Rakshasa
    { BL, P }, { BL, P },     // Nehebkau
    { SH, P }, { SH, P },     // Old Yogi
  };
  const int i = std::clamp((int)h, 0, 5);
  if (isIfrit(k) && i == F) return 0;
  const WR& w = T[(int)k % ENEMY_KINDS];
  return i == w.weak ? 1.5f : i == w.resist ? 0.65f : 1.0f;
}

const char* enhancedName(EnemyKind k) {
  static const char* N[ENEMY_KINDS] = { "Nightling", "Ironbark", "Lunar Moth", "Bramblehorn Regrown", "Venom Skitterling", "Ember Boar",
                                        "Cobalt Hopper", "Tar Slime", "Tar Inklet", "Bone Knight", "Pale Shade", "Grave Hound", "Starray",
                                        "Autumn Elf", "Hobgoblin", "Dire Wolf", "Golden Mongoose", "Vampire Bat",
                                        "Azure Ifrit", "Azure Ifrit", "Umbral Magus", "Umbral Magus", "Crimson Shinobi", "Crimson Shinobi",
                                        "White Rakshasa", "White Rakshasa", "Blood Nehebkau", "Blood Nehebkau", "Ember Yogi", "Ember Yogi" };
  return N[(int)k % ENEMY_KINDS];
}

float spacingPx(EnemyKind k) {
  switch (k) {
    case EnemyKind::Gloamling: case EnemyKind::Inklet: return 36;                                   // swarm
    case EnemyKind::Goblin: return 30;                                                               // mob
    case EnemyKind::Skitterling: case EnemyKind::Mongoose: case EnemyKind::Shinobi: case EnemyKind::CrimsonShinobi: return 50;   // runners
    case EnemyKind::Wolf: case EnemyKind::HollowHound: return 44;                                    // packs
    case EnemyKind::Thornboar: case EnemyKind::BogHopper: return 90;                                 // chargers, hoppers
    case EnemyKind::Husk: case EnemyKind::Rakshasa: case EnemyKind::WhiteRakshasa: case EnemyKind::InkSlime: return 160;   // tanks
    case EnemyKind::Duskmoth: return 80;                                                             // flyers
    case EnemyKind::Bat: return 28;                                                                  // a flock
    case EnemyKind::Voidray: return 180;                                                             // heavy flyer
    case EnemyKind::ElderBramble: return 200;
    default: return 70;                                                                              // soldiers and the folk
  }
}

namespace {
Vector3 V(float x, float y, float z) { return { x, y, z }; }
int glow(Model& m, Col c) { Mat g; g.ramp = ramp(c); g.emissive = true; g.glow = rgba(c); return m.mat(g); }

// ---- The attack rig. While a model is built, its parts are tagged (part()) and it names a few
// pivots (rig()): neck, shoulders, hips. An attack frame is the standing model (legs planted, LIFT
// 0) with the tagged parts swung about those pivots, so every creature attacks with its own body.
// Animals bite: a lunge with the head thrust out and the jaws open (a dark mouth), or a rear-up and
// snap down. The rest strike with their hands: a one-arm swipe from over the shoulder, or an
// overhead two-handed slam.
enum Part : uint8_t { P_BODY, P_HEAD, P_ARM_A, P_ARM_B, P_LEG, P_LEG_F };
struct Rig {
  Model* m = nullptr;
  std::vector<uint8_t> tag;
  uint8_t cur = P_BODY;
  bool beast = false;               // bites (else strikes with its hands)
  Vector3 neck{}, shA{}, shB{}, hip{}, rear{}, mouth{};
  float mouthR = 0, lunge = 3;      // texels
  void set(uint8_t p) { while (tag.size() < m->prims.size()) tag.push_back(cur); cur = p; }
};
thread_local Rig* RIG = nullptr;
thread_local float LIFT = 1;        // feet lift in the walk (0: planted, for the attack frames)
Rig& rig() { static thread_local Rig none; return RIG ? *RIG : none; }
void part(uint8_t p) { if (RIG) RIG->set(p); }

// p swung about the x axis through o: a > 0 swings what hangs below o forward (-y) and up, and
// what stands in front of o upward.
Vector3 pitch(Vector3 p, Vector3 o, float a) {
  const float dy = p.y - o.y, dz = p.z - o.z, c = std::cos(a), s = std::sin(a);
  return { p.x, o.y + dy * c + dz * s, o.z + dz * c - dy * s };
}
Vector3 twist(Vector3 p, Vector3 o, float a) {
  const float dx = p.x - o.x, dy = p.y - o.y, c = std::cos(a), s = std::sin(a);
  return { o.x + dx * c - dy * s, o.y + dx * s + dy * c, p.z };
}

void strike(Model& m, Rig& g, int atk, int f) {
  g.set(g.cur);
  auto each = [&](auto fn) {
    for (size_t i = 0; i < m.prims.size(); i++) {
      Prim& pr = m.prims[i];
      const uint8_t t = i < g.tag.size() ? g.tag[i] : P_BODY;
      pr.a = fn(pr.a, t);
      if (pr.kind == Kind::Cone) pr.b = fn(pr.b, t);
    }
  };
  Vector3 mouth = g.mouth;
  float open = 0;
  if (!g.beast) {
    const float side = g.shA.x >= 0 ? 1.0f : -1.0f;
    static const float A1[4] = { 3.3f, 1.15f, 0.8f, 0.3f }, B1[4] = { -0.35f, 0.3f, 0.2f, 0.05f };
    static const float T1[4] = { 0.35f, -0.4f, -0.3f, -0.1f }, L1[4] = { -0.1f, 0.22f, 0.17f, 0.06f };
    static const float A2[4] = { 2.95f, 0.95f, 0.8f, 0.3f }, L2[4] = { -0.16f, 0.3f, 0.24f, 0.08f };
    const float aA = atk == 1 ? A1[f] : A2[f], aB = atk == 1 ? B1[f] : A2[f];
    const float tw = atk == 1 ? T1[f] * side : 0, ln = atk == 1 ? L1[f] : L2[f];
    each([&](Vector3 p, uint8_t t) {
      if (t == P_LEG) return p;
      if (t == P_ARM_A) p = pitch(p, g.shA, aA);
      if (t == P_ARM_B) p = pitch(p, g.shB, aB);
      p = twist(p, g.hip, tw);
      return pitch(p, g.hip, -ln);
    });
  } else {
    // 1: lunge and bite; 2: rear up, then snap down
    static const float S1[4] = { 0.4f, -1.0f, -0.8f, -0.25f }, H1[4] = { 0.4f, -0.25f, -0.15f, 0.0f }, L1[4] = { -0.06f, 0.08f, 0.06f, 0.02f }, O1[4] = { 1.0f, 0.75f, 0.05f, 0.2f };
    static const float R2[4] = { 0.42f, -0.08f, -0.05f, 0.06f }, S2[4] = { 0.3f, -0.7f, -0.6f, -0.2f }, H2[4] = { 0.25f, -0.4f, -0.3f, -0.05f }, O2[4] = { 0.8f, 1.0f, 0.1f, 0.25f };
    const float hd = atk == 1 ? H1[f] : H2[f], sh = g.lunge * (atk == 1 ? S1[f] : S2[f]);
    open = atk == 1 ? O1[f] : O2[f];
    auto body = [&](Vector3 p, uint8_t t) {
      if (t == P_LEG) return p;
      if (atk == 1) { if (t != P_LEG_F) p = pitch(p, g.hip, -L1[f]); }
      else p = pitch(p, g.rear, R2[f]);
      p.y += t == P_LEG_F && atk == 1 ? sh * 0.6f : sh;
      return p;
    };
    each([&](Vector3 p, uint8_t t) {
      if (t == P_HEAD) p = pitch(p, g.neck, hd);
      return body(p, t);
    });
    mouth = body(pitch(mouth, g.neck, hd), P_HEAD);
  }
  if (g.beast && g.mouthR > 0 && open > 0.08f) {   // the open jaws: a dark mouth at the snout
    const int dk = m.mat(ramp(rgb(0x1c0e18)));
    m.ball(mouth, V(g.mouthR * 1.05f, g.mouthR * 0.9f, g.mouthR * (0.25f + 0.75f * open)), dk, 0);
  }
}

// Model space: x right, y north (the model's FRONT faces -y, toward the camera at direction 0),
// z up, units = texels, foot at the origin. `ph` = cycle phase 0..1.

// ---- Gloamling: a small ink imp, scuttling on two stubby legs, arms swinging, two glowing eyes.
void gloamling(Model& m, float ph, bool dark, const Palette& p) {
  Col ink = dark ? rgb(0xd8d0e8) : rgb(0x5a3a7a), eyeC = dark ? rgb(0xc8a0ff) : rgb(0xffcf6a);
  Mat bm; bm.ramp = ramp(ink, 1.15f); bm.speck = 0.05f; int body = m.mat(bm), eye = glow(m, eyeC), horn = m.mat(ramp(dark ? rgb(0x8a84a0) : rgb(0x4a3050)));
  float sw = std::sin(ph * TAU), bob = std::abs(std::cos(ph * TAU)) * 1.2f;
  Rig& g = rig(); g.neck = V(0, -0.6f, 11 + bob); g.shA = V(4.2f, -0.5f, 10 + bob); g.shB = V(-4.2f, -0.5f, 10 + bob); g.hip = V(0, 0, 5 + bob);
  part(P_LEG);
  for (int s = -1; s <= 1; s += 2) {   // legs: alternate swing along y, lift when swinging forward
    float f = sw * s;
    m.cone(V(s * 2.2f, 0, 5 + bob), V(s * 2.4f, -f * 3.2f, std::max(0.0f, -f) * 1.6f * LIFT + 0.6f), 1.3f, 1.0f, body, 0);
  }
  part(P_BODY);
  m.ball(V(0, 0, 8 + bob), V(4.6f, 4.0f, 4.4f), body, 0);                          // round body
  part(P_HEAD);
  m.ball(V(0, -1.2f, 13.5f + bob), V(4.2f, 3.8f, 3.6f), body, 0);                  // head
  for (int s = -1; s <= 1; s += 2) {
    part(P_HEAD);
    m.cone(V(s * 2.6f, 0, 15.5f + bob), V(s * 4.2f, 1, 19.5f + bob), 0.9f, 0.1f, horn, 0);   // horns
    m.ball(V(s * 1.6f, -4.7f, 13.8f + bob), V(1.0f, 0.8f, 1.0f), eye, 0);          // eyes
    part(s > 0 ? P_ARM_A : P_ARM_B);
    m.cone(V(s * 4.2f, -0.5f, 10 + bob), V(s * 5.6f, sw * s * 2.4f - 1, 6.5f + bob), 0.9f, 0.7f, body, 0);   // arms
  }
  part(P_BODY);
  m.cone(V(0, 3.8f, 7 + bob), V(sw * 1.5f, 8.5f, 9.5f + bob), 1.2f, 0.2f, body, 0);   // tail
  (void)p;
}

// ---- Husk: a lumbering bark golem: barrel torso, stump legs, heavy arms, a glowing heart-knot.
void husk(Model& m, float ph, bool dark, const Palette& p) {
  Col barkC = dark ? rgb(0x9a90a8) : mix(p.trunk, rgb(0x5a4030), 0.3f);
  Mat bm; bm.ramp = ramp(barkC); bm.speck = 0.12f;
  bm.paint = [](const pix3::Hit& h, int& sh, Color&, Color&) { if (std::abs(std::sin(h.local.y * 4 + h.p.z * 0.3f)) > 0.93f) sh = std::max(0, sh - 1); };   // bark furrows
  int bark = m.mat(bm), moss = m.mat(ramp(dark ? rgb(0x5a4a7a) : p.moss), 0.15f), core = glow(m, dark ? rgb(0xc8a0ff) : rgb(0xff9a3a));
  float sw = std::sin(ph * TAU), bob = std::abs(std::cos(ph * TAU)) * 1.0f, lean = sw * 0.6f;
  Rig& g = rig(); g.neck = V(lean, 0, 27 + bob); g.shA = V(lean + 9.5f, 0, 23 + bob); g.shB = V(lean - 9.5f, 0, 23 + bob); g.hip = V(lean, 0, 9 + bob);
  part(P_LEG);
  for (int s = -1; s <= 1; s += 2) {
    float f = sw * s;
    m.cone(V(s * 4.5f, 0, 9 + bob), V(s * 4.8f, -f * 4.5f, std::max(0.0f, -f) * 2.2f * LIFT), 2.8f, 3.2f, bark, 0);   // stump legs
  }
  part(P_BODY);
  m.cone(V(lean, 0, 8 + bob), V(lean, 0, 24 + bob), 7.5f, 8.5f, bark, 0);          // barrel torso
  m.ball(V(lean, 0, 25 + bob), V(8.6f, 7.6f, 3.6f), moss, 0);                       // mossy shoulders
  part(P_HEAD);
  m.ball(V(lean, -1.5f, 30.5f + bob), V(4.0f, 3.6f, 3.6f), bark, 0);                 // small head
  for (int s = -1; s <= 1; s += 2) m.ball(V(lean + s * 1.6f, -4.8f, 31.0f + bob), V(0.8f, 0.5f, 0.7f), core, 0);
  part(P_BODY);
  m.ball(V(lean, -7.4f, 17 + bob), V(2.0f, 1.0f, 2.4f), core, 0);                   // glowing knot in the chest
  for (int s = -1; s <= 1; s += 2) {   // long heavy arms swinging opposite the legs
    part(s > 0 ? P_ARM_A : P_ARM_B);
    float a = -sw * s;
    m.cone(V(lean + s * 9.5f, 0, 23 + bob), V(lean + s * 12, a * 4 - 1, 12 + bob), 2.3f, 2.8f, bark, 0);
    m.cone(V(lean + s * 12, a * 4 - 1, 12 + bob), V(lean + s * 12.5f, a * 4.5f - 2, 6 + bob), 2.8f, 1.8f, bark, 0);
  }
}

// ---- Duskmoth: a fuzzy moth with four dusky wings beating, feathered antennae, eye-spots.
void duskmoth(Model& m, float ph, bool dark, const Palette& p) {
  Col bodyC = dark ? rgb(0x3a3448) : rgb(0x4a3a48), wingC = dark ? rgb(0x8a80b0) : rgb(0x6a5a7a);
  int body = m.mat(ramp(bodyC), 0.2f), fur = m.mat(ramp(mix(bodyC, rgb(0xd8c8b0), 0.4f)), 0.3f);
  Mat wm; wm.ramp = ramp(wingC); Color spot = rgba(dark ? rgb(0x7ff0e6) : rgb(0xf0b048));
  wm.paint = [spot](const pix3::Hit& h, int&, Color& col, Color& g) { float d = std::hypot(h.p.x - (h.p.x > 0 ? 6.5f : -6.5f), h.p.y + 1.5f); if (d < 1.6f) { col = spot; g = spot; } else if (d < 2.4f) col = { 20, 14, 26, 255 }; };
  int wing = m.mat(wm);
  float flap = std::sin((ph + 1.0f / 12) * TAU) * 0.9f, bob = std::sin((ph + 1.0f / 12) * TAU) * 0.8f;   // offset: 6 distinct frames
  const float Z = 14;   // the model is posed around a hover height; the game adds altitude
  m.cone(V(0, 3.5f, Z + bob), V(0, -3.5f, Z + 0.6f + bob), 1.6f, 2.0f, body, 0);    // abdomen -> thorax
  m.ball(V(0, -4.2f, Z + 0.8f + bob), V(2.0f, 1.8f, 1.8f), fur, 0);                 // fuzzy head
  for (int s = -1; s <= 1; s += 2) {
    m.cone(V(s * 0.8f, -5.5f, Z + 1.5f + bob), V(s * 3.2f, -8.5f, Z + 4.5f + bob), 0.4f, 0.6f, fur, 0);   // antennae
    for (int pair = 0; pair < 2; pair++) {   // fore and hind wings: thin discs hinged at the body
      float span = pair == 0 ? 9.0f : 6.5f, yoff = pair == 0 ? -1.5f : 2.0f;
      float ang = flap * (pair == 0 ? 1.0f : 0.85f);
      Vector3 c = V(s * span * 0.55f * std::cos(ang), yoff, Z + bob + span * 0.55f * std::sin(ang));
      Vector3 n = Vector3Normalize(V(-std::sin(ang) * s, 0, std::cos(ang)));
      m.cone(V(c.x - n.x * 0.2f, c.y, c.z - n.z * 0.2f), V(c.x + n.x * 0.2f, c.y, c.z + n.z * 0.2f), span * 0.55f, span * 0.5f, wing, 0);
    }
  }
  (void)p;
}

// ---- Elder Bramblehorn: a great corrupted stag, ink-branch antlers, a four-legged walk.
void elder(Model& m, float ph, bool dark, const Palette& p) {
  Col hide = dark ? rgb(0xb8b0c8) : rgb(0x5a4038), thornC = dark ? rgb(0x2a2236) : rgb(0x1e1424);
  int body = m.mat(ramp(hide), 0.08f), mane = m.mat(ramp(dark ? rgb(0x6a5a8a) : mix(p.foliage[2], rgb(0x3a2030), 0.5f)), 0.2f);
  int thorn = m.mat(ramp(thornC)), hoof = m.mat(ramp(rgb(0x2a2026))), eye = glow(m, dark ? rgb(0xc8a0ff) : rgb(0xff6a3a));
  const float H = 30;   // shoulder height
  float bob = std::abs(std::sin(ph * TAU)) * 1.5f;
  Rig& g = rig(); g.beast = true; g.neck = V(0, -19, H + 16 + bob); g.hip = V(0, 0, H + bob); g.rear = V(0, 13, H - 2 + bob);
  g.mouth = V(0, -27.6f, H + 16.4f + bob); g.mouthR = 2.2f; g.lunge = 5;
  // legs in a walk gait: diagonal pairs move together
  const float LX[4] = { -6, 6, -6, 6 }, LY[4] = { -11, -11, 13, 13 }, PH[4] = { 0, 0.5f, 0.5f, 0 };
  for (int i = 0; i < 4; i++) {
    part(i < 2 ? P_LEG_F : P_LEG);
    float sw = std::sin((ph + PH[i]) * TAU), lift = std::max(0.0f, std::cos((ph + PH[i]) * TAU)) * 4 * LIFT;
    Vector3 hip = V(LX[i], LY[i], H - 2 + bob), knee = V(LX[i], LY[i] - sw * 4, H * 0.45f + lift * 0.5f), foot = V(LX[i], LY[i] - sw * 7, lift);
    m.cone(hip, knee, 3.2f, 2.0f, body, 0); m.cone(knee, foot, 2.0f, 1.4f, body, 0);
    m.ball(foot, V(1.8f, 2.0f, 1.2f), hoof, 0);
  }
  part(P_BODY);
  m.cone(V(0, 14, H + bob), V(0, -11, H + 2 + bob), 8.5f, 9.5f, body, 0);           // barrel body
  m.ball(V(0, -11, H + 2 + bob), V(9, 8, 9), body, 0);
  m.ball(V(0, -12, H + 8 + bob), V(7.5f, 6, 6), mane, 0);                           // shaggy chest / mane
  m.cone(V(0, -13, H + 6 + bob), V(0, -19, H + 17 + bob), 4.5f, 3.4f, body, 0);     // neck
  part(P_HEAD);
  m.ball(V(0, -22, H + 18 + bob), V(4, 6.5f, 4), body, 0);                          // head (muzzle forward)
  for (int s = -1; s <= 1; s += 2) {
    m.ball(V(s * 3.2f, -24.5f, H + 19.5f + bob), V(0.9f, 0.8f, 0.9f), eye, 0);
    // ink-branch antlers: forked tines sweeping up and back
    Vector3 a0 = V(s * 2.5f, -20, H + 21.5f + bob), a1 = V(s * 9, -17, H + 33 + bob), a2 = V(s * 13, -13, H + 44 + bob);
    m.cone(a0, a1, 1.4f, 1.0f, thorn, 0); m.cone(a1, a2, 1.0f, 0.5f, thorn, 0);
    m.cone(a1, V(s * 6, -24, H + 41 + bob), 0.8f, 0.3f, thorn, 0);
    m.cone(V((a1.x + a2.x) * 0.5f, (a1.y + a2.y) * 0.5f, (a1.z + a2.z) * 0.5f), V(s * 17, -18, H + 47 + bob), 0.7f, 0.2f, thorn, 0);
  }
  part(P_BODY);
  for (int i = 0; i < 6; i++) m.cone(V((i % 2 ? 1 : -1) * 2.0f, 10 - i * 4.0f, H + 8 + bob), V((i % 2 ? 1 : -1) * 3.0f, 9 - i * 4.0f, H + 13 + bob), 1.0f, 0.1f, thorn, 0);   // thorns along the back
  m.cone(V(0, 14, H + 3 + bob), V(0, 18, H - 3 + bob), 2.2f, 0.6f, mane, 0);         // tail
}
// ---- Skitterling: a Gloamling grown lean and quick: long jointed legs, a ridge of spines, a long
// whip tail, three teal eyes. It runs low, weaving.
void skitterling(Model& m, float ph, bool dark, const Palette& p) {
  Col ink = dark ? rgb(0xc8d8e0) : rgb(0x6a3a8a), eyeC = dark ? rgb(0xa0fff0) : rgb(0x7ff0d0);
  Mat bm; bm.ramp = ramp(ink, 1.2f); bm.speck = 0.05f; int body = m.mat(bm), eye = glow(m, eyeC), spine = m.mat(ramp(dark ? rgb(0x6a7a88) : rgb(0x2a1838)));
  float sw = std::sin(ph * TAU), bob = std::abs(std::cos(ph * TAU)) * 0.9f;
  Rig& g = rig(); g.beast = true; g.neck = V(0, -2.2f, 9.2f + bob); g.hip = V(0, 0.6f, 6 + bob); g.rear = V(0, 1, 6 + bob);
  g.mouth = V(0, -7.3f, 8.6f + bob); g.mouthR = 1.3f; g.lunge = 3;
  part(P_LEG);
  for (int s = -1; s <= 1; s += 2) {   // long, jointed legs, knees out
    float f = sw * s;
    Vector3 hip = V(s * 2.4f, 0, 6 + bob), knee = V(s * 4.6f, -f * 2.4f, 4.2f + std::max(0.0f, -f) * 1.2f * LIFT), foot = V(s * 3.4f, -f * 4.2f, std::max(0.0f, -f) * 1.8f * LIFT + 0.4f);
    m.cone(hip, knee, 1.0f, 0.8f, body, 0); m.cone(knee, foot, 0.8f, 0.5f, body, 0);
  }
  part(P_BODY);
  m.ball(V(0, 0.6f, 7.6f + bob), V(3.6f, 4.8f, 3.2f), body, 0);                     // low, long body
  part(P_HEAD);
  m.ball(V(0, -4.2f, 9.6f + bob), V(3.2f, 3.0f, 2.8f), body, 0);                   // head, thrust forward
  part(P_BODY);
  for (int i = 0; i < 4; i++) m.cone(V(0, 3 - i * 1.8f, 10.2f + bob), V(0, 3.6f - i * 1.8f, 13.6f + bob - i * 0.3f), 0.7f, 0.05f, spine, 0);   // spines
  part(P_HEAD);
  for (int s = -1; s <= 1; s += 2) m.ball(V(s * 1.3f, -7.0f, 10.2f + bob), V(0.7f, 0.5f, 0.7f), eye, 0);
  m.ball(V(0, -7.2f, 11.6f + bob), V(0.6f, 0.5f, 0.6f), eye, 0);                    // the third eye
  part(P_BODY);
  m.limb({ V(0, 4.8f, 7.4f + bob), V(sw * 1.2f, 8.5f, 8.6f + bob), V(-sw * 2.4f, 12, 10.5f + bob) }, 0.9f, 0.1f, body, 0);   // whip tail
  (void)p;
}

// ---- Thornboar: a heavy boar overgrown with bramble: a hunched back of thorns, curling tusks, short
// legs, small burning eyes. Strike it and it charges.
void thornboar(Model& m, float ph, bool dark, const Palette& p) {
  Col hide = dark ? rgb(0xa8a0b8) : rgb(0x5a3c30), bristle = dark ? rgb(0x4a4260) : mix(p.foliage[2], rgb(0x2a1a14), 0.55f);
  int body = m.mat(ramp(hide), 0.1f), bush = m.mat(ramp(bristle), 0.2f), thorn = m.mat(ramp(dark ? rgb(0x2a2236) : rgb(0x1e1420)));
  int tusk = m.mat(ramp(rgb(0xe8dcc0))), hoof = m.mat(ramp(rgb(0x2a2026))), eye = glow(m, dark ? rgb(0xc8a0ff) : rgb(0xff7a3a));
  const float H = 11;   // shoulder height
  float bob = std::abs(std::sin(ph * TAU)) * 0.8f;
  Rig& g = rig(); g.beast = true; g.neck = V(0, -6.5f, H + 1 + bob); g.hip = V(0, 1, H + bob); g.rear = V(0, 6, H - 2 + bob);
  g.mouth = V(0, -14.6f, H - 2.6f + bob); g.mouthR = 1.4f; g.lunge = 3.5f;
  const float LX[4] = { -3.6f, 3.6f, -3.4f, 3.4f }, LY[4] = { -5, -5, 6, 6 }, PH[4] = { 0, 0.5f, 0.5f, 0 };
  for (int i = 0; i < 4; i++) {   // short legs, diagonal pairs together
    part(i < 2 ? P_LEG_F : P_LEG);
    float sw = std::sin((ph + PH[i]) * TAU), lift = std::max(0.0f, std::cos((ph + PH[i]) * TAU)) * 1.8f * LIFT;
    m.cone(V(LX[i], LY[i], H - 2 + bob), V(LX[i], LY[i] - sw * 2.4f, lift + 0.6f), 1.6f, 1.1f, body, 0);
    m.ball(V(LX[i], LY[i] - sw * 2.4f, lift + 0.4f), V(1.1f, 1.3f, 0.7f), hoof, 0);
  }
  part(P_BODY);
  m.ball(V(0, 1, H + 1 + bob), V(5.6f, 9, 5.4f), body, 0);                          // barrel body, high at the shoulder
  m.ball(V(0, -1, H + 5 + bob), V(5.2f, 7.4f, 3.6f), bush, 0);                     // the bramble back
  for (int i = 0; i < 7; i++) {   // thorns along the back and flanks
    float y = -6 + i * 2.0f, s = i % 2 ? 1.0f : -1.0f;
    m.cone(V(s * 1.8f, y, H + 7 + bob), V(s * 3.2f, y + 0.6f, H + 11 + bob - std::abs(y) * 0.15f), 0.6f, 0.05f, thorn, 0);
  }
  part(P_HEAD);
  m.ball(V(0, -9, H + bob), V(3.8f, 4.2f, 3.6f), body, 0);                          // head, low
  m.cone(V(0, -12, H - 1 + bob), V(0, -14.6f, H - 1.8f + bob), 2.2f, 1.8f, body, 0); // snout
  for (int s = -1; s <= 1; s += 2) {
    m.limb({ V(s * 1.6f, -13.4f, H - 2.4f + bob), V(s * 3.0f, -14.4f, H - 0.6f + bob), V(s * 2.8f, -13.2f, H + 1.4f + bob) }, 0.6f, 0.15f, tusk, 0);   // curling tusks
    m.ball(V(s * 2.2f, -11.8f, H + 1.6f + bob), V(0.6f, 0.5f, 0.6f), eye, 0);
    m.cone(V(s * 2.4f, -8.4f, H + 3 + bob), V(s * 3.6f, -7.2f, H + 5.6f + bob), 0.9f, 0.2f, body, 0);   // ears
  }
  part(P_BODY);
  m.cone(V(0, 9.6f, H + 2 + bob), V(0, 11.4f, H + 0.4f + bob), 0.6f, 0.2f, body, 0);  // tail
}

// ---- Bog Hopper: a fat, mire-corrupted toad. It moves in hops: the cycle is crouch (0-0.25),
// leap (0.25-0.85: body stretched, hind legs thrown back), land (0.85-1: squash). The game lifts it
// along the arc; the model stays on its foot.
void bogHopper(Model& m, float ph, bool dark, const Palette& p) {
  Col hideC = dark ? rgb(0xb0b8a8) : mix(p.moss, rgb(0x2a3e34), 0.62f), bellyC = dark ? rgb(0xd8d4c8) : rgb(0xc8c08a);
  Mat hm; hm.ramp = ramp(hideC); hm.speck = 0.06f;
  const Color wart = rgba(dark ? rgb(0x8a8498) : rgb(0x3e4436));
  hm.paint = [wart](const pix3::Hit& h, int&, Color& col, Color&) {   // ink warts on the back
    if (h.n.z < 0.35f) return;
    const int cx = (int)std::floor(h.p.x / 3.2f), cy = (int)std::floor(h.p.y / 3.2f);
    if (pix::hashf(cx, cy * 7, 61) > 0.3f) return;
    const float ox = (cx + 0.5f) * 3.2f, oy = (cy + 0.5f) * 3.2f;
    if (std::hypot(h.p.x - ox, h.p.y - oy) < 1.1f) col = wart; };
  int hide = m.mat(hm), belly = m.mat(ramp(bellyC)), eye = glow(m, dark ? rgb(0xc8a0ff) : rgb(0xffc04a)), mouth = m.mat(ramp(rgb(0x2a1a24)));
  // pose by phase
  float squash, lift, kick;   // body squash (z scale), body raise, hind legs thrown back (0 folded .. 1 out)
  if (ph < 0.25f) { float t = ph / 0.25f; squash = 1 - 0.22f * std::sin(t * PIF * 0.5f); lift = 0; kick = 0; }
  else if (ph < 0.85f) { float t = (ph - 0.25f) / 0.6f; squash = 1.18f - 0.18f * t; lift = 1.5f; kick = std::sin(std::min(1.0f, t * 1.6f) * PIF * 0.5f) * (1 - t * 0.6f); }
  else { float t = (ph - 0.85f) / 0.15f; squash = 0.8f + 0.2f * t; lift = 0; kick = 0.15f * (1 - t); }
  const float Z = 6.5f * squash + lift;
  Rig& g = rig(); g.beast = true; g.neck = V(0, -4, Z + 0.5f); g.hip = V(0, 1, Z - 2); g.rear = V(0, 5, Z - 2);
  g.mouth = V(0, -9.8f, Z - 0.2f); g.mouthR = 2.0f; g.lunge = 3.5f;
  part(P_BODY);
  m.ball(V(0, 1, Z), V(7.5f, 8.5f, 6.0f * squash), hide, 0);                       // fat body
  m.ball(V(0, -1, Z - 2.5f * squash), V(6.2f, 7.0f, 3.6f * squash), belly, 0);      // pale belly
  part(P_HEAD);
  m.ball(V(0, -6.5f, Z + 1.2f), V(5.6f, 3.8f, 3.6f * squash), hide, 0);              // broad head
  m.box(V(0, -9.6f, Z + 0.2f), V(4.2f, 0.3f, 0.35f), 0, mouth);                      // the wide mouth
  for (int s = -1; s <= 1; s += 2) {
    part(P_HEAD);
    m.ball(V(s * 3.0f, -6.8f, Z + 4.4f * squash), V(1.8f, 1.8f, 1.8f), hide, 0);    // bulging eye sockets
    m.ball(V(s * 3.2f, -8.0f, Z + 4.8f * squash), V(1.0f, 0.8f, 1.0f), eye, 0);
    part(P_LEG_F);
    // fore legs: braced in front, reaching forward in the leap
    Vector3 sh = V(s * 4.5f, -5, Z - 2), fh = V(s * 5.5f, -8 - kick * 3, lift > 0 ? Z - 5 : 0.6f);
    m.cone(sh, fh, 1.3f, 1.0f, hide, 0); m.ball(fh, V(1.5f, 1.6f, 0.6f), hide, 0);
    part(P_LEG);
    // hind legs: folded at the hip (thigh forward, shin back) or kicked out behind
    Vector3 hip = V(s * 6.0f, 5, Z - 1), knee = V(s * (8.5f - kick * 2), 1 + kick * 8, Z - 3 + kick * 1), foot = V(s * (7.5f - kick), 7 + kick * 10, lift > 0 ? Z - 4 - kick * 2 : 0.6f);
    m.cone(hip, knee, 2.6f, 1.6f, hide, 0); m.cone(knee, foot, 1.6f, 1.0f, hide, 0);
    m.ball(foot, V(1.8f, 2.4f, 0.6f), hide, 0);
  }
}

// ---- Ink Slime: a crawling heap of living ink. It moves by a pulse that runs from its back to its
// front (squash-stretch); a glossy top, two eyes adrift inside, bubbles rising. `k` scales it (the
// Inklets it splits into are small copies).
void inkSlime(Model& m, float ph, bool dark, float k) {
  Col inkC = dark ? rgb(0x3a2a5a) : rgb(0x2e1e44);
  Mat im; im.ramp = ramp(inkC, 1.0f);
  im.paint = [](const pix3::Hit& h, int& sh, Color& col, Color&) {   // a glossy highlight where it faces up and toward the light
    if (h.n.z > 0.9f && h.n.x < -0.05f) { sh = 4; col = { 150, 128, 196, 255 }; } };
  int ink = m.mat(im), eye = glow(m, dark ? rgb(0xa0fff0) : rgb(0xd8a0ff)), pool = m.mat(pix::Ramp{ { { 10, 6, 16, 255 }, { 14, 9, 22, 255 }, { 18, 12, 28, 255 }, { 24, 16, 36, 255 }, { 30, 20, 44, 255 } } });
  const float w = std::sin(ph * TAU), w2 = std::sin(ph * TAU - 1.6f);
  Rig& g = rig(); g.beast = true; g.neck = V(0, -1 * k, 3 * k); g.hip = V(0, 2 * k, 1 * k); g.rear = V(0, 7 * k, 0.5f * k);
  g.mouth = V(0, -10.2f * k, 3.6f * k); g.mouthR = 2.4f * k; g.lunge = 4 * k;
  part(P_LEG);
  m.ball(V(0, 0, 0.2f), V(10.5f * k, 12.5f * k, 0.8f), pool, 0);                     // the wet pool it drags
  part(P_BODY);
  m.ball(V(0, 2.5f * k, (6 - 1.2f * w) * k), V((9.0f + 1.0f * w) * k, (8.0f + 1.4f * w) * k, (7.0f - 1.3f * w) * k), ink, 0);   // the heap
  part(P_HEAD);
  m.ball(V(0, (-5.0f - 1.6f * w2) * k, (4.2f + 0.8f * w2) * k), V(6.5f * k, (5.5f + 1.2f * w2) * k, (4.5f + 0.8f * w2) * k), ink, 0);   // the leading lobe
  for (int s = -1; s <= 1; s += 2) m.ball(V(s * 2.4f * k, -6.2f * k, (8.2f + 0.6f * w2) * k), V(1.1f * k, 0.8f * k, 1.1f * k), eye, 0);
  part(P_BODY);
  for (int i = 0; i < 3; i++) {                                                       // bubbles rising through it
    float t = std::fmod(ph + i / 3.0f, 1.0f);
    m.ball(V((i - 1) * 3.0f * k, (2 - i) * 2.0f * k, (3 + t * 9) * k), V(1.1f * k * (1 - t * 0.5f), 1.1f * k * (1 - t * 0.5f), 1.1f * k * (1 - t * 0.5f)), ink, 0);
  }
}

// ---- Bonewalker: a hunched skeleton in a torn shroud, shambling: skull with violet eye-light,
// ribs, bony arms swinging, a rag of cloak behind.
void bonewalker(Model& m, float ph, bool dark, const Palette& p) {
  (void)p;
  Col boneC = dark ? rgb(0xd8d0c0) : rgb(0xcfc4ac), ragC = dark ? rgb(0x3a3048) : rgb(0x4a3e48);
  int bone = m.mat(ramp(boneC, 0.9f)), rag = m.mat(ramp(ragC), 0.12f), eye = glow(m, rgb(0xb88aff)), dk = m.mat(ramp(rgb(0x1e1424)));
  float sw = std::sin(ph * TAU), bob = std::abs(std::cos(ph * TAU)) * 1.0f, hunch = 2.5f;
  Rig& g = rig(); g.neck = V(0, -hunch * 0.7f, 26 + bob); g.shA = V(3.8f, -hunch * 0.5f, 24.5f + bob); g.shB = V(-3.8f, -hunch * 0.5f, 24.5f + bob); g.hip = V(0, 0, 15.5f + bob);
  part(P_LEG);
  for (int s = -1; s <= 1; s += 2) {   // legs: thin, knees bent
    float f = sw * s;
    Vector3 hip = V(s * 2.4f, 0, 15 + bob), knee = V(s * 2.6f, -f * 3 - 1, 8 + std::max(0.0f, -f) * 1.5f * LIFT), foot = V(s * 2.6f, -f * 5, std::max(0.0f, -f) * 2 * LIFT + 0.5f);
    m.cone(hip, knee, 0.9f, 0.8f, bone, 0); m.cone(knee, foot, 0.8f, 0.6f, bone, 0);
    m.ball(V(foot.x, foot.y - 0.8f, foot.z), V(1.0f, 1.6f, 0.5f), bone, 0);
  }
  part(P_BODY);
  m.ball(V(0, 0, 15.5f + bob), V(3.2f, 2.2f, 1.6f), bone, 0);                         // pelvis
  m.cone(V(0, 0.5f, 16 + bob), V(0, -hunch * 0.5f, 25 + bob), 0.8f, 0.8f, bone, 0);   // spine
  for (int i = 0; i < 4; i++) {                                                        // ribs: hoops round the spine
    float z = 19.5f + i * 1.6f + bob, y = -hunch * 0.3f - i * 0.25f, r = 3.6f - std::abs(i - 1.5f) * 0.5f;
    m.cone(V(0, y, z), V(0, y, z + 0.7f), r, r, bone, 0);
    m.cone(V(0, y - 0.1f, z - 0.1f), V(0, y - 0.1f, z + 0.8f), r - 0.8f, r - 0.8f, dk, 0);
  }
  m.cone(V(0, 2.2f - hunch * 0.3f, 25 + bob), V(sw * 0.8f, 5.5f, 12 + bob), 4.2f, 2.6f, rag, 0.6f);   // shroud down the back
  part(P_HEAD);
  m.ball(V(0, -hunch, 28.5f + bob), V(3.0f, 3.2f, 3.2f), bone, 0);                     // skull
  m.ball(V(0, -hunch - 2.0f, 26.6f + bob), V(1.8f, 1.6f, 1.0f), bone, 0);             // jaw
  for (int s = -1; s <= 1; s += 2) {
    part(P_HEAD);
    m.ball(V(s * 1.2f, -hunch - 2.7f, 28.8f + bob), V(0.9f, 0.4f, 0.8f), dk, 0);      // sockets
    m.ball(V(s * 1.2f, -hunch - 2.9f, 28.8f + bob), V(0.45f, 0.3f, 0.45f), eye, 0);
    part(s > 0 ? P_ARM_A : P_ARM_B);
    float a = -sw * s;                                                                 // arms dangle and swing
    Vector3 sh = V(s * 3.8f, -hunch * 0.5f, 24.5f + bob), el = V(s * 4.6f, a * 3 - 1.5f, 18.5f + bob), hd = V(s * 4.4f, a * 4.5f - 3.5f, 13.5f + bob);
    m.cone(sh, el, 0.8f, 0.7f, bone, 0); m.cone(el, hd, 0.7f, 0.5f, bone, 0);
    m.ball(hd, V(1.0f, 1.0f, 1.4f), bone, 0);
  }
}

// ---- Shade: a hooded wraith with no feet. A robe narrows to wisps that trail and ripple; the hood
// holds a void and two cold eyes; long sleeves drift. The game hovers it just off the road.
void shade(Model& m, float ph, bool dark, const Palette& p) {
  (void)p;
  Col robeC = dark ? rgb(0x4a4268) : rgb(0x2a2440);
  Mat rm; rm.ramp = ramp(robeC, 1.1f); rm.bias = 0.15f;
  rm.paint = [](const pix3::Hit& h, int& sh, Color&, Color&) { if (std::fmod(std::atan2(h.p.y, h.p.x) * 3.0f + h.p.z * 0.12f + 40, 1.0f) < 0.18f) sh = std::max(0, sh - 1); };   // folds
  int robe = m.mat(rm), voidm = m.mat(ramp(rgb(0x08040e))), eye = glow(m, dark ? rgb(0x9ff0ff) : rgb(0xc8f0ff));
  Mat wm; wm.ramp = ramp(mix(robeC, rgb(0x6a5a9a), 0.3f), 1.0f); int wisp = m.mat(wm);
  const float b = std::sin(ph * TAU) * 1.0f, Z = 6;
  Rig& g = rig(); g.neck = V(0, -0.5f, Z + 21 + b); g.shA = V(4.5f, -0.5f, Z + 19 + b); g.shB = V(-4.5f, -0.5f, Z + 19 + b); g.hip = V(0, 0, Z + 6 + b);
  part(P_BODY);
  m.cone(V(0, 0, Z + 4 + b), V(0, -0.5f, Z + 22 + b), 6.5f, 3.4f, robe, 0);            // the robe
  part(P_HEAD);
  m.ball(V(0, -0.8f, Z + 23.5f + b), V(4.0f, 4.0f, 4.4f), robe, 0);                    // hood
  m.cone(V(0, -3.6f, Z + 21 + b), V(0, -3.0f, Z + 26 + b), 2.4f, 1.6f, voidm, 0);       // the face: a void
  for (int s = -1; s <= 1; s += 2) m.ball(V(s * 1.1f, -4.2f, Z + 23.6f + b), V(0.55f, 0.35f, 0.4f), eye, 0);
  m.cone(V(0, 2.5f, Z + 26 + b), V(0, 5.5f, Z + 22 + b), 2.0f, 0.3f, robe, 0);          // the hood's peak, drawn back
  for (int s = -1; s <= 1; s += 2) {                                                    // sleeves drifting
    part(s > 0 ? P_ARM_A : P_ARM_B);
    const float a = std::sin(ph * TAU + s) * 1.2f;
    m.cone(V(s * 4.5f, -0.5f, Z + 19 + b), V(s * 8.0f, -3.5f + a, Z + 12 + b + a), 1.8f, 2.4f, robe, 0);
    m.cone(V(s * 8.0f, -3.5f + a, Z + 12 + b + a), V(s * 8.6f, -3.0f + a, Z + 8.5f + b + a), 2.2f, 0.3f, wisp, 0);
  }
  part(P_LEG);
  for (int i = 0; i < 5; i++) {                                                         // the hem: wisps trailing and rippling
    const float an = i * TAU / 5 + 0.3f, rr = std::sin(ph * TAU + i * 1.3f);
    const Vector3 a0 = V(std::cos(an) * 5.0f, std::sin(an) * 5.0f + 0.5f, Z + 5 + b);
    m.cone(a0, V(std::cos(an) * 5.5f + rr * 1.0f, std::sin(an) * 4.0f + 4.5f, Z - 3 + rr * 1.5f + b), 2.2f, 0.25f, wisp, 0);
  }
}

// ---- Hollow Hound: a starved hound of the dark: ribs showing, a long snout, tall ears, a ragged
// tail; a loping gallop (front legs together, then the back), its spine flexing.
void hollowHound(Model& m, float ph, bool dark, const Palette& p) {
  (void)p;
  Col hideC = dark ? rgb(0x5a5070) : rgb(0x3a3044);
  Mat hm; hm.ramp = ramp(hideC); hm.speck = 0.05f;
  hm.paint = [](const pix3::Hit& h, int& sh, Color&, Color&) { if (h.p.y > -4 && h.p.y < 5 && h.n.z < 0.5f && std::fmod(h.p.y + 40, 1.6f) < 0.45f) sh = std::max(0, sh - 1); };   // ribs
  int hide = m.mat(hm), dk = m.mat(ramp(rgb(0x1a1222))), eye = glow(m, dark ? rgb(0xa0fff0) : rgb(0xc8a0ff)), fang = m.mat(ramp(rgb(0xe8e0d0)));
  const float H = 13, c = std::cos(ph * TAU), s1 = std::sin(ph * TAU);
  const float flex = s1 * 1.6f, bob = std::abs(c) * 1.4f;
  Rig& g = rig(); g.beast = true; g.neck = V(0, -10.5f, H + bob + 5.5f); g.hip = V(0, 0, H + bob); g.rear = V(0, 7, H + bob - 1);
  g.mouth = V(0, -18.2f, H + bob + 4.4f); g.mouthR = 1.1f; g.lunge = 4;
  // gallop: front pair moves together, back pair half a beat later; legs reach while the body stretches
  for (int i = 0; i < 4; i++) {
    const bool front = i < 2; const float sx = (i % 2 ? 1.0f : -1.0f) * 2.6f;
    part(front ? P_LEG_F : P_LEG);
    const float lph = ph + (front ? 0.0f : 0.5f) + (i % 2 ? 0.06f : 0.0f), sw = std::sin(lph * TAU), lf = std::max(0.0f, std::cos(lph * TAU)) * 3 * LIFT;
    const float hy = front ? -6 - flex * 0.5f : 7 + flex * 0.5f;
    Vector3 hip = V(sx, hy, H + bob - 1), knee = V(sx, hy - sw * 3.5f + (front ? 0 : 2), H * 0.5f + lf * 0.6f), foot = V(sx, hy - sw * 5.5f, lf + 0.4f);
    m.cone(hip, knee, front ? 1.5f : 1.9f, 1.0f, hide, 0); m.cone(knee, foot, 1.0f, 0.7f, hide, 0);
  }
  part(P_BODY);
  m.cone(V(0, 7 + flex * 0.5f, H + bob + 0.5f), V(0, -6 - flex * 0.5f, H + bob + 1.5f), 3.4f, 4.4f, hide, 0);   // lean chest-to-haunch
  m.ball(V(0, -6.5f - flex * 0.5f, H + bob + 1), V(3.8f, 4.0f, 4.4f), hide, 0);           // deep chest
  m.cone(V(0, -8, H + bob + 3), V(0, -11.5f, H + bob + 6.5f), 2.4f, 2.0f, hide, 0);      // neck
  part(P_HEAD);
  m.ball(V(0, -12.5f, H + bob + 7), V(2.6f, 3.0f, 2.4f), hide, 0);                        // skull
  m.cone(V(0, -14, H + bob + 6.2f), V(0, -18.5f, H + bob + 5.2f), 1.6f, 0.9f, hide, 0);  // long snout
  m.box(V(0, -16.5f, H + bob + 4.9f), V(0.9f, 1.8f, 0.2f), 0, dk);                        // the jaw line
  for (int s = -1; s <= 1; s += 2) {
    m.cone(V(s * 1.4f, -11.8f, H + bob + 9), V(s * 1.9f, -11.2f, H + bob + 13.5f), 1.0f, 0.1f, hide, 0);   // tall ears
    m.ball(V(s * 1.5f, -14.6f, H + bob + 7.6f), V(0.55f, 0.5f, 0.45f), eye, 0);
    m.cone(V(s * 0.6f, -17.6f, H + bob + 4.9f), V(s * 0.6f, -17.8f, H + bob + 3.8f), 0.3f, 0.05f, fang, 0);
  }
  part(P_BODY);
  m.limb({ V(0, 9, H + bob + 1.5f), V(s1 * 1.2f, 13, H + bob + 3), V(-s1 * 1.8f, 16.5f, H + bob + 1) }, 1.2f, 0.3f, hide, 0);   // ragged tail
}

// ---- Voidray: a great manta of the void gliding over the dark: a flat body, broad wings rippling in
// a wave that runs out to the tips, horn-like head fins, a long whip tail; points of cold light along
// the wing edges like stars.
void voidray(Model& m, float ph, bool dark, const Palette& p) {
  (void)p; (void)dark;
  Mat bm; bm.ramp = ramp(rgb(0x2a2050), 1.2f);
  const Color star = rgba(rgb(0x8ff0ff));
  bm.paint = [star](const pix3::Hit& h, int&, Color& col, Color& g) {
    const float r = std::abs(h.p.x);
    if (r > 9 && h.n.z > 0.3f && pix::hashf((int)std::floor(h.p.x / 2.6f), (int)std::floor(h.p.y / 2.6f) * 11, 83) < 0.06f) { col = star; g = star; } };
  int body = m.mat(bm), belly = m.mat(ramp(rgb(0x4a3a7a))), eye = glow(m, rgb(0x8ff0ff));
  const float Z = 14;
  const float bob = std::sin(ph * TAU) * 0.6f;
  m.ball(V(0, 0, Z + bob), V(6.0f, 9.0f, 2.6f), body, 0);                               // the body
  m.ball(V(0, 0.5f, Z - 1 + bob), V(4.5f, 7.5f, 1.6f), belly, 0);
  for (int s = -1; s <= 1; s += 2) {
    for (int i = 0; i < 9; i++) {                                                       // the wing: segments riding a wave out to the tip
      const float u = (i + 1) / 9.0f, x = s * (4 + u * 22), wz = std::sin(ph * TAU - u * 2.4f) * 5.0f * u;
      const float chord = 8.5f * (1 - u * 0.75f), yc = -1.5f + u * 3.5f;
      m.ball(V(x, yc, Z + wz + bob), V(3.2f, chord, 0.9f + (1 - u) * 0.8f), body, 0);
    }
    m.cone(V(s * 3.2f, -8, Z + 0.5f + bob), V(s * 4.2f, -13, Z + 1.5f + bob), 1.4f, 0.4f, body, 0);   // head fins
    m.ball(V(s * 3.0f, -7.6f, Z + 1.8f + bob), V(0.7f, 0.6f, 0.6f), eye, 0);
  }
  m.limb({ V(0, 8, Z + bob), V(std::sin(ph * TAU) * 1.5f, 15, Z + 1 + bob), V(-std::sin(ph * TAU) * 2.5f, 23, Z + 2.5f + bob) }, 0.9f, 0.15f, body, 0);   // whip tail
}

// ---- Elf: a slender wood-elf raider: long legs, a leaf-green tunic flaring at the hem, a short
// mantle and a cloak behind, pale hair tied back, long swept ears, a leaf-bladed knife in its hand.
void elf(Model& m, float ph, bool dark, const Palette& p) {
  (void)p;
  const int skin = m.mat(ramp(dark ? rgb(0xd8d0e0) : rgb(0xe6cdb2))), tunic = m.mat(ramp(dark ? rgb(0x4a5a7a) : rgb(0x3e6a40)));
  const int cloak = m.mat(ramp(dark ? rgb(0x3a3458) : rgb(0x4a5a2c)), 0.05f), hair = m.mat(ramp(dark ? rgb(0xe8e4f0) : rgb(0xe6cf8a)));
  const int boot = m.mat(ramp(rgb(0x4a3426))), belt = m.mat(ramp(rgb(0x6a4a2a))), steel = m.mat(ramp(rgb(0xdce4ea), 0.8f));
  const int eye = glow(m, dark ? rgb(0xa0fff0) : rgb(0xb8ff9a));
  const float sw = std::sin(ph * TAU), bob = std::abs(std::cos(ph * TAU)) * 0.8f;
  Rig& g = rig(); g.neck = V(0, 0, 23 + bob); g.shA = V(3.3f, 0, 20.4f + bob); g.shB = V(-3.3f, 0, 20.4f + bob); g.hip = V(0, 0, 12 + bob);
  part(P_LEG);
  for (int s = -1; s <= 1; s += 2) {   // long legs, a light stride
    const float f = sw * s;
    const Vector3 hip = V(s * 1.5f, 0, 12 + bob), knee = V(s * 1.7f, -f * 2.2f - 0.6f, 6.5f + std::max(0.0f, -f) * 1.4f * LIFT), foot = V(s * 1.6f, -f * 3.6f, std::max(0.0f, -f) * 1.6f * LIFT + 0.5f);
    m.cone(hip, knee, 1.2f, 1.0f, tunic, 0); m.cone(knee, foot, 1.0f, 0.8f, boot, 0);
    m.ball(V(foot.x, foot.y - 0.6f, foot.z), V(0.9f, 1.6f, 0.6f), boot, 0);
  }
  part(P_BODY);
  m.cone(V(0, 0, 11.5f + bob), V(0, 0, 21 + bob), 2.4f, 2.9f, tunic, 0);           // torso
  m.cone(V(0, 0, 14 + bob), V(0, 0, 10 + bob), 2.6f, 3.4f, tunic, 0);              // the tunic's flared hem
  m.cone(V(0, 0, 13.2f + bob), V(0, 0, 14.2f + bob), 2.7f, 2.7f, belt, 0);         // belt
  m.ball(V(0, 0.2f, 21 + bob), V(3.5f, 2.3f, 1.6f), cloak, 0);                     // mantle
  m.cone(V(0, 1.7f, 20.6f + bob), V(sw * 0.6f, 4.4f, 8.5f + bob), 2.8f, 3.8f, cloak, 0);   // cloak behind
  m.cone(V(0, 0, 21.4f + bob), V(0, -0.2f, 23.2f + bob), 0.8f, 0.8f, skin, 0);     // neck
  part(P_HEAD);
  m.ball(V(0, -0.3f, 25 + bob), V(2.2f, 2.2f, 2.5f), skin, 0);                     // head
  m.ball(V(0, 0.6f, 25.9f + bob), V(2.5f, 2.2f, 2.4f), hair, 0);                   // hair
  m.cone(V(0, 1.9f, 25.2f + bob), V(0, 3.4f, 20.5f + bob), 1.3f, 0.4f, hair, 0);   // tied back
  for (int s = -1; s <= 1; s += 2) {
    part(P_HEAD);
    m.cone(V(s * 2.0f, -0.1f, 25.4f + bob), V(s * 5.2f, 1.1f, 27.8f + bob), 0.8f, 0.05f, skin, 0);   // long ears
    m.ball(V(s * 0.85f, -2.4f, 25.1f + bob), V(0.5f, 0.3f, 0.4f), eye, 0);
    part(s > 0 ? P_ARM_A : P_ARM_B);   // arms swinging with the stride
    const float a = -sw * s;
    const Vector3 sh = V(s * 3.3f, 0, 20.4f + bob), el = V(s * 3.8f, a * 2.2f - 0.3f, 16.5f + bob), hd = V(s * 3.6f, a * 3.4f - 1.4f, 13 + bob);
    m.cone(sh, el, 0.9f, 0.75f, tunic, 0); m.cone(el, hd, 0.75f, 0.6f, skin, 0);
    m.ball(hd, V(0.7f, 0.7f, 0.75f), skin, 0);
    if (s > 0) m.cone(V(hd.x, hd.y + 0.3f, hd.z + 0.2f), V(hd.x + 0.1f, hd.y - 2.4f, hd.z - 3.4f), 0.55f, 0.05f, steel, 0);   // the knife, along the arm
  }
}

// ---- Goblin: squat and pot-bellied, a big head thrust forward with a long nose, wide ears and a
// toothy grin, bowed legs, long arms; it drags a knobbed bone club.
void goblin(Model& m, float ph, bool dark, const Palette& p) {
  (void)p;
  Mat sm; sm.ramp = ramp(dark ? rgb(0xb8c8a8) : rgb(0x7a9a4a)); sm.speck = 0.03f;
  const int skin = m.mat(sm), cloth = m.mat(ramp(rgb(0x6a4a34)), 0.08f), vest = m.mat(ramp(rgb(0x5a3a2a)));
  const int club = m.mat(ramp(rgb(0xd8ccb0))), dk = m.mat(ramp(rgb(0x2a1418))), tooth = m.mat(ramp(rgb(0xf0e8d0)));
  const int eye = glow(m, dark ? rgb(0xc8a0ff) : rgb(0xffd84a));
  const float sw = std::sin(ph * TAU), bob = std::abs(std::cos(ph * TAU)) * 1.0f;
  Rig& g = rig(); g.neck = V(0, -1.2f, 11.6f + bob); g.shA = V(3.6f, -0.4f, 10.6f + bob); g.shB = V(-3.6f, -0.4f, 10.6f + bob); g.hip = V(0, 0, 5.5f + bob);
  part(P_LEG);
  for (int s = -1; s <= 1; s += 2) {   // short bowed legs
    const float f = sw * s;
    const Vector3 hip = V(s * 1.8f, 0, 5.5f + bob), knee = V(s * 2.8f, -f * 1.8f - 0.3f, 3 + std::max(0.0f, -f) * 1.0f * LIFT), foot = V(s * 2.2f, -f * 3.0f, std::max(0.0f, -f) * 1.4f * LIFT + 0.4f);
    m.cone(hip, knee, 1.1f, 0.9f, skin, 0); m.cone(knee, foot, 0.9f, 0.8f, skin, 0);
    m.ball(V(foot.x, foot.y - 0.5f, foot.z), V(1.0f, 1.5f, 0.6f), skin, 0);
  }
  part(P_BODY);
  m.cone(V(0, 0, 6.8f + bob), V(0, -0.2f, 3.8f + bob), 3.0f, 3.4f, cloth, 0);      // loincloth
  m.ball(V(0, -0.4f, 8.4f + bob), V(3.8f, 3.4f, 3.6f), skin, 0);                   // pot belly
  m.ball(V(0, 0.9f, 9.8f + bob), V(3.9f, 2.9f, 2.9f), vest, 0);                    // ragged vest over the back
  part(P_HEAD);
  m.ball(V(0, -1.6f, 13.6f + bob), V(3.6f, 3.2f, 3.2f), skin, 0);                  // big head
  m.cone(V(0, -4.4f, 13.5f + bob), V(0, -6.6f, 12.4f + bob), 1.0f, 0.35f, skin, 0);   // long nose
  m.box(V(0, -4.3f, 11.9f + bob), V(1.5f, 0.3f, 0.3f), 0, dk);                     // grin
  for (int s = -1; s <= 1; s += 2) {
    part(P_HEAD);
    m.cone(V(s * 3.0f, -1.2f, 14.2f + bob), V(s * 7.4f, 0.2f, 15.2f + bob), 1.4f, 0.1f, skin, 0);   // wide ears
    m.ball(V(s * 1.3f, -4.3f, 14.4f + bob), V(0.65f, 0.4f, 0.55f), eye, 0);
    m.cone(V(s * 0.7f, -4.6f, 11.8f + bob), V(s * 0.7f, -4.7f, 12.6f + bob), 0.3f, 0.05f, tooth, 0);
    part(s > 0 ? P_ARM_A : P_ARM_B);   // long arms
    const float a = -sw * s;
    const Vector3 sh = V(s * 3.6f, -0.4f, 10.6f + bob), el = V(s * 4.8f, a * 1.8f - 0.6f, 7.8f + bob), hd = V(s * 4.6f, a * 2.6f - 1.6f, 5.2f + bob);
    m.cone(sh, el, 0.95f, 0.8f, skin, 0); m.cone(el, hd, 0.8f, 0.7f, skin, 0);
    m.ball(hd, V(0.9f, 0.9f, 0.9f), skin, 0);
    if (s > 0) {   // the club, carried along the arm's line
      const Vector3 tip = V(hd.x + 0.2f, hd.y - 2.4f, hd.z - 3.0f);
      m.cone(V(hd.x, hd.y + 0.4f, hd.z + 0.5f), tip, 0.45f, 1.0f, club, 0);
      m.ball(tip, V(1.3f, 1.3f, 1.3f), club, 0);
    }
  }
}

// ---- Wolf: a grey timber wolf: deep chest under a thick ruff, a long snout, pointed ears, a pale
// belly and a bushy tail. It never walks: its cycle is a rotary gallop. The hind pair strikes the
// ground (left, then right), the body gathers with the back arched, the fore pair lands (left, then
// right) and drives it out into a long stretched flight with all four feet off the ground. The head
// dips as the forefeet land; ears laid back, the tail streams out behind.
void wolf(Model& m, float ph, bool dark, const Palette& p) {
  (void)p;
  Mat fm; fm.ramp = ramp(dark ? rgb(0x6a6080) : rgb(0x7a7470)); fm.speck = 0.04f;
  const Color belly = rgba(dark ? rgb(0xb8b0c8) : rgb(0xd0c8b8));
  fm.paint = [belly](const pix3::Hit& h, int& sh, Color& col, Color&) {
    if (h.n.z < -0.25f) col = belly;                                   // pale belly and throat
    else if (h.n.z > 0.7f && h.p.y > -7) sh = std::max(0, sh - 1); };  // a darker saddle
  const int fur = m.mat(fm), ruff = m.mat(ramp(dark ? rgb(0x8a84a0) : rgb(0x9a948c)), 0.08f);
  const int dk = m.mat(ramp(rgb(0x1a1418))), eye = glow(m, dark ? rgb(0xa0fff0) : rgb(0xffc04a));
  const bool run = LIFT > 0;                                           // attack frames: stood square
  const float H = 12.5f, c = std::cos(ph * TAU);
  // the spine: stretched (+) in flight, gathered (-) as the feet come under it; flight lifts it
  const float flex = run ? c * 2.2f : 0, bob = run ? std::max(0.0f, c) * 1.8f - 0.4f : 0;
  const float tilt = run ? std::sin(ph * TAU) * 0.8f : 0;            // chest up as it drives off, down as it lands
  const float fz = H + bob - tilt, rz = H + bob + tilt * 0.6f;        // shoulder and hip heights
  Rig& g = rig(); g.beast = true; g.neck = V(0, -10.5f - flex * 0.5f, fz + 5.5f); g.hip = V(0, 0, H + bob); g.rear = V(0, 7, rz - 1);
  g.mouth = V(0, -17.6f - flex * 0.6f, fz + 4.4f); g.mouthR = 1.3f; g.lunge = 4;
  // legs: rotary gallop phases (hind L, hind R, fore L, fore R); a foot on the ground sweeps back
  // under the body for `DUTY` of the cycle, then lifts, folds and swings forward
  constexpr float DUTY = 0.36f;
  const float LPH[4] = { 0.50f, 0.60f, 0.0f, 0.09f };   // fore L, fore R, hind L, hind R
  for (int i = 0; i < 4; i++) {
    const bool front = i < 2; const float sx = (i % 2 ? 1.0f : -1.0f) * 2.7f;
    part(front ? P_LEG_F : P_LEG);
    const float hy = front ? -6.2f - flex * 0.5f : 7.0f + flex * 0.5f, hz = front ? fz - 1 : rz - 1;
    const float reach = front ? 6.0f : 5.2f, lift = front ? 4.2f : 3.6f;
    float fy = hy, lf = 0, fold = 0;
    if (run) {
      const float lp = std::fmod(ph + LPH[i] + 1.0f, 1.0f);
      if (lp < DUTY) { const float u = lp / DUTY; fy = hy - reach + 2 * reach * u; }          // planted: sweeps back
      else {
        const float u = (lp - DUTY) / (1 - DUTY), e = u * u * (3 - 2 * u);
        fy = hy + reach - 2 * reach * e - std::sin(u * PI) * (front ? 1.5f : 0);          // swings forward
        lf = std::sin(u * PI) * lift; fold = std::sin(u * PI);
      }
    }
    const Vector3 hip = V(sx, hy, hz), foot = V(sx, fy, lf + 0.4f);
    if (front) {   // shoulder, elbow, wrist folding back as the paw is carried forward
      const Vector3 elbow = V(sx, (hip.y + foot.y) * 0.5f + 0.8f, hz * 0.55f + lf * 0.5f);
      const Vector3 wrist = V(sx, foot.y + fold * 2.2f, foot.z + 1.6f + fold * 1.2f);
      m.cone(hip, elbow, 1.9f, 1.15f, fur, 0); m.cone(elbow, wrist, 1.15f, 0.85f, fur, 0); m.cone(wrist, foot, 0.85f, 0.75f, fur, 0);
    } else {       // thigh forward to the stifle, back to the hock, down to the paw
      const Vector3 stifle = V(sx, hip.y - 2.0f + (foot.y - hy) * 0.3f, hz * 0.62f + lf * 0.4f);
      const Vector3 hock = V(sx, foot.y + 2.2f - fold * 0.6f, 3.4f + lf * 0.8f);
      m.cone(hip, stifle, 2.5f, 1.4f, fur, 0); m.cone(stifle, hock, 1.3f, 0.9f, fur, 0); m.cone(hock, foot, 0.85f, 0.75f, fur, 0);
    }
    m.ball(V(foot.x, foot.y - 0.5f, foot.z), V(0.9f, 1.2f, 0.6f), fur, 0);
  }
  part(P_BODY);
  m.cone(V(0, 7 + flex * 0.5f, rz + 0.8f), V(0, -5 - flex * 0.5f, fz + 1.6f), 4.0f, 4.8f, fur, 0);   // body
  m.ball(V(0, -6 - flex * 0.5f, fz + 1.2f), V(4.4f, 4.4f, 4.8f), fur, 0);    // deep chest
  m.ball(V(0, 6.5f + flex * 0.5f, rz + 0.6f), V(3.6f, 3.8f, 3.8f), fur, 0);  // haunch
  const float hy = -flex * 0.6f, dip = run ? -tilt * 0.9f : 0;              // the head thrust low and forward
  m.ball(V(0, -8.2f + hy, fz + 4.0f + dip * 0.4f), V(4.2f, 3.0f, 4.0f), ruff, 0);   // the ruff
  m.cone(V(0, -8.5f + hy, fz + 3.5f), V(0, -11.4f + hy, fz + 5.6f + dip), 3.0f, 2.6f, fur, 0);   // neck, stretched out
  part(P_HEAD);
  const float hz = fz + 6.4f + dip, hh = -12.4f + hy;
  m.ball(V(0, hh, hz), V(3.0f, 3.2f, 2.7f), fur, 0);                          // skull
  m.cone(V(0, hh - 1.8f, hz - 0.8f), V(0, hh - 5.6f, hz - 1.8f), 1.8f, 1.0f, fur, 0);   // snout, level with the run
  m.ball(V(0, hh - 5.9f, hz - 1.5f), V(0.6f, 0.5f, 0.5f), dk, 0);             // nose
  if (run) m.ball(V(0, hh - 3.6f, hz - 2.4f), V(0.7f, 1.4f, 0.35f), dk, 0);   // panting, jaws a little open
  for (int s = -1; s <= 1; s += 2) {
    if (run) m.cone(V(s * 1.7f, hh + 0.6f, hz + 1.8f), V(s * 2.3f, hh + 3.4f, hz + 3.6f), 1.2f, 0.15f, fur, 0);   // ears laid back
    else m.cone(V(s * 1.7f, hh + 0.6f, hz + 2.0f), V(s * 2.2f, hh + 1.2f, hz + 5.4f), 1.2f, 0.15f, fur, 0);      // pricked
    m.ball(V(s * 1.5f, hh - 2.4f, hz + 0.6f), V(0.55f, 0.45f, 0.45f), eye, 0);
  }
  part(P_BODY);
  const float tw = std::sin(ph * TAU + 1.2f);
  m.limb({ V(0, 8.5f + flex * 0.5f, rz + 2), V(tw * 0.8f, 12.5f + flex * 0.5f, rz + 2.4f - tw * 0.8f), V(-tw * 1.2f, 16.5f + flex * 0.6f, rz + 1.2f + tw * 1.4f) }, 1.9f, 0.9f, ruff, 0);   // the tail streams out
}

// ---- Mongoose: long, low and quick: a slender banded body on short legs, a pointed face with small
// round ears, and a long tapering tail with a dark tip; it bounds, its back arching.
void mongoose(Model& m, float ph, bool dark, const Palette& p) {
  (void)p;
  Mat fm; fm.ramp = ramp(dark ? rgb(0xa8a0b8) : rgb(0x9a7a56)); fm.speck = 0.04f;
  fm.paint = [](const pix3::Hit& h, int& sh, Color&, Color&) { if (h.n.z > 0.3f && h.p.y > -4 && std::fmod(h.p.y + 40, 2.2f) < 0.6f) sh = std::max(0, sh - 1); };   // bands across the back
  const int fur = m.mat(fm), dk = m.mat(ramp(rgb(0x2a1a14))), eye = glow(m, dark ? rgb(0xc8a0ff) : rgb(0xff8a4a));
  const float H = 5.5f, c = std::cos(ph * TAU), s1 = std::sin(ph * TAU);
  const float arch = std::max(0.0f, s1) * 1.0f, bob = std::abs(c) * 0.7f;
  Rig& g = rig(); g.beast = true; g.neck = V(0, -5.5f, H + bob + 1.6f); g.hip = V(0, 0, H + bob); g.rear = V(0, 4, H + bob - 0.5f);
  g.mouth = V(0, -11.1f, H + bob + 1.0f); g.mouthR = 0.9f; g.lunge = 3;
  for (int i = 0; i < 4; i++) {   // bounding: the front pair together, then the back
    const bool front = i < 2; const float sx = (i % 2 ? 1.0f : -1.0f) * 1.6f;
    part(front ? P_LEG_F : P_LEG);
    const float lph = ph + (front ? 0.0f : 0.5f), sw = std::sin(lph * TAU), lf = std::max(0.0f, std::cos(lph * TAU)) * 1.4f * LIFT;
    const float hy = front ? -4.2f : 4.0f;
    m.cone(V(sx, hy, H + bob - 1), V(sx, hy - sw * 2.4f, lf + 0.4f), 0.95f, 0.6f, fur, 0);
  }
  part(P_BODY);
  m.cone(V(0, 5, H + bob), V(0, -4, H + bob + 0.4f), 2.4f, 2.2f, fur, 0);          // long body
  m.ball(V(0, 0.5f, H + bob + 0.5f + arch), V(2.4f, 4.6f, 2.4f), fur, 0);          // the back, arching
  m.cone(V(0, -4.5f, H + bob + 0.6f), V(0, -6.8f, H + bob + 2.2f), 1.7f, 1.5f, fur, 0);   // neck
  part(P_HEAD);
  m.ball(V(0, -7.4f, H + bob + 2.6f), V(1.8f, 2.0f, 1.7f), fur, 0);                // head
  m.cone(V(0, -8.6f, H + bob + 2.2f), V(0, -11.2f, H + bob + 1.6f), 1.1f, 0.45f, fur, 0);   // pointed snout
  m.ball(V(0, -11.3f, H + bob + 1.7f), V(0.4f, 0.4f, 0.4f), dk, 0);                // nose
  for (int s = -1; s <= 1; s += 2) {
    m.ball(V(s * 1.3f, -6.8f, H + bob + 4.0f), V(0.7f, 0.4f, 0.6f), fur, 0);      // small round ears
    m.ball(V(s * 0.9f, -8.9f, H + bob + 3.0f), V(0.45f, 0.35f, 0.35f), eye, 0);
  }
  part(P_BODY);
  m.limb({ V(0, 5, H + bob), V(s1 * 1.0f, 9, H + bob + 0.6f), V(-s1 * 1.4f, 13, H + bob + 0.2f), V(s1 * 0.8f, 15.5f, H + bob - 0.8f) }, 1.6f, 0.4f, fur, 0);   // long tail
  m.cone(V(s1 * 0.8f, 15.5f, H + bob - 0.8f), V(s1 * 0.6f, 17.2f, H + bob - 1.4f), 0.45f, 0.1f, dk, 0);   // its dark tip
}

// ---- Bat: a fuzzy body, tall ears and glowing eyes, little fangs; leathery wings on finger bones
// beating. The model hovers; the game adds altitude.
void bat(Model& m, float ph, bool dark, const Palette& p) {
  (void)p;
  const int fur = m.mat(ramp(dark ? rgb(0x4a4058) : rgb(0x5a4038)), 0.15f), wingM = m.mat(ramp(dark ? rgb(0x3a3048) : rgb(0x4a3236)));
  const int bone = m.mat(ramp(dark ? rgb(0x2a2236) : rgb(0x2e1e20))), tooth = m.mat(ramp(rgb(0xf0e8d8))), eye = glow(m, dark ? rgb(0xa0fff0) : rgb(0xff5a3a));
  const float flap = std::sin((ph + 1.0f / 12) * TAU), bob = -flap * 0.8f, Z = 12;
  m.ball(V(0, 0.4f, Z + bob), V(2.0f, 2.4f, 2.4f), fur, 0);                        // body
  m.ball(V(0, -2.2f, Z + 1.6f + bob), V(1.7f, 1.6f, 1.6f), fur, 0);                 // head
  for (int s = -1; s <= 1; s += 2) {
    m.cone(V(s * 1.0f, -2.0f, Z + 2.8f + bob), V(s * 2.1f, -1.6f, Z + 5.4f + bob), 0.9f, 0.1f, fur, 0);   // tall ears
    m.ball(V(s * 0.7f, -3.6f, Z + 1.9f + bob), V(0.45f, 0.3f, 0.35f), eye, 0);
    m.cone(V(s * 0.4f, -3.5f, Z + 0.7f + bob), V(s * 0.4f, -3.6f, Z + 0.0f + bob), 0.25f, 0.05f, tooth, 0);   // fangs
    // the wing: an arm bone out to the wrist, three finger bones fanning back from it, and the
    // membrane between them (thin discs tilted with the beat), its trailing edge scalloped
    const float ang = flap * 0.85f, ca = std::cos(ang), sa = std::sin(ang);
    const Vector3 n = Vector3Normalize(V(-sa * s, 0, ca));
    auto at = [&](float d, float y) { return V(s * (1.4f + d * ca), y, Z + bob + 0.8f + d * sa); };
    auto disc = [&](Vector3 c, float rad) { m.cone(V(c.x - n.x * 0.18f, c.y, c.z - n.z * 0.18f), V(c.x + n.x * 0.18f, c.y, c.z + n.z * 0.18f), rad, rad, wingM, 0); };
    disc(at(2.4f, 1.6f), 2.8f); disc(at(4.6f, 2.0f), 2.6f); disc(at(7.0f, 1.4f), 2.2f); disc(at(8.8f, 0.2f), 1.4f);
    const Vector3 sh = at(0, -0.6f), wr = at(5.2f, -1.4f);
    m.cone(sh, wr, 0.5f, 0.35f, bone, 0);                                            // arm
    m.cone(wr, at(10.6f, -0.6f), 0.32f, 0.12f, bone, 0);                             // fingers
    m.cone(wr, at(8.4f, 3.4f), 0.3f, 0.12f, bone, 0);
    m.cone(wr, at(5.4f, 4.4f), 0.3f, 0.12f, bone, 0);
  }
}
} // namespace

pix3::Sheet enemySheetBase(EnemyKind k, World w, const Palette& p, Vector3 sun);

// ---------------------------------------------------------------- strength tiers (colour coded)
namespace {
// Each tier is the same creature recoloured: every hue turned toward the tier's, greys tinted
// too, eyes and glows in the tier's glow colour. Blue is the weakest, purple the strongest.
struct Tint { float hue, amount, sat, val; Color glow; };
// The enhanced form's colours, one per family (docs/BALANCE.md section 4). A first pass: the whole
// sheet turned toward them; the per-family detail parts come with the art pass.
const Tint ENHANCED_TINT[ENEMY_KINDS] = {
  { 270, 0.50f, 0.60f, 0.45f, { 255, 210, 110, 255 } },   // Nightling: near-black ink, gold eyes
  { 210, 0.60f, 0.25f, 1.05f, { 150, 210, 255, 255 } },   // Ironbark: silver-grey bark, a cold blue heart
  { 150, 0.85f, 0.45f, 1.20f, { 220, 255, 230, 255 } },   // Lunar Moth: pale moon-green
  {  32, 0.80f, 1.10f, 1.05f, { 255, 200,  90, 255 } },   // Bramblehorn Regrown: autumn gold and rust
  {  95, 0.90f, 1.00f, 1.00f, { 170, 255,  90, 255 } },   // Venom Skitterling: acid green
  {  20, 0.70f, 0.50f, 0.50f, { 255, 150,  60, 255 } },   // Ember Boar: charcoal, ember cracks
  { 220, 0.90f, 0.80f, 0.90f, { 140, 200, 255, 255 } },   // Cobalt Hopper
  {  30, 0.60f, 0.40f, 0.35f, { 255, 180,  70, 255 } },   // Tar Slime: black tar, amber
  {  30, 0.60f, 0.40f, 0.35f, { 255, 180,  70, 255 } },   // Tar Inklet
  {  30, 0.40f, 0.20f, 0.45f, { 255, 200, 110, 255 } },   // Bone Knight: blackened bone
  { 210, 0.30f, 0.10f, 1.60f, { 170, 220, 255, 255 } },   // Pale Shade: bone-white shroud
  { 260, 0.30f, 0.20f, 0.45f, { 200, 255, 210, 255 } },   // Grave Hound: black, ghost-fire eyes
  { 228, 0.90f, 0.80f, 0.60f, { 255, 215, 120, 255 } },   // Starray: midnight blue, gold stars
  {  22, 0.80f, 1.00f, 0.95f, { 255, 210, 120, 255 } },   // Autumn Elf: russet and copper
  { 215, 0.85f, 0.45f, 0.90f, { 255, 220, 120, 255 } },   // Hobgoblin: blue-grey
  { 220, 0.50f, 0.30f, 0.45f, { 150, 210, 255, 255 } },   // Dire Wolf: black, ice-blue eyes
  {  45, 0.90f, 1.10f, 1.15f, { 255, 235, 150, 255 } },   // Golden Mongoose
  { 355, 0.85f, 1.00f, 0.75f, { 255,  90,  80, 255 } },   // Vampire Bat: crimson membranes
};
const TierDef TIERS[ENEMY_TIERS] = {
  //  name        hp     speed  armour  ui colour
  { "Base",     1.00f, 1.00f, 0.00f, { 220, 220, 210, 255 } },
  { "Enhanced", 2.50f, 1.10f,   35, { 235, 196,  96, 255 } },   // x2.5 health and attack (tierHp, enemyAttack)
  { "Crowned",  1.00f, 1.15f,  250, { 255, 120, 210, 255 } },   // the special grade: 500 health, or x3 (tierHp)
};
Color tintPx(Color c, const Tint& t) {
  if (!c.a) return c;
  const float r = c.r / 255.f, g = c.g / 255.f, b = c.b / 255.f;
  const float mx = std::max({ r, g, b }), mn = std::min({ r, g, b }), d = mx - mn;
  float h = 0, sat = mx > 0 ? d / mx : 0, v = mx;
  if (d > 1e-5f) { h = mx == r ? std::fmod((g - b) / d, 6.0f) : mx == g ? (b - r) / d + 2 : (r - g) / d + 4; h *= 60; if (h < 0) h += 360; }
  // hue: turned toward the variant's (the short way round); greys take a little of it
  float dh = std::fmod(t.hue - h + 540.0f, 360.0f) - 180.0f;
  h = std::fmod(h + dh * t.amount + 360.0f, 360.0f);
  sat = std::clamp(sat * t.sat + 0.34f * t.amount * (1 - sat), 0.0f, 1.0f);
  v = std::clamp(v * t.val, 0.0f, 1.0f);
  const float C = v * sat, X = C * (1 - std::fabs(std::fmod(h / 60, 2.0f) - 1)), m = v - C;
  float R = 0, G = 0, B = 0;
  if (h < 60) { R = C; G = X; } else if (h < 120) { R = X; G = C; } else if (h < 180) { G = C; B = X; }
  else if (h < 240) { G = X; B = C; } else if (h < 300) { R = X; B = C; } else { R = C; B = X; }
  return { (unsigned char)std::lround((R + m) * 255), (unsigned char)std::lround((G + m) * 255), (unsigned char)std::lround((B + m) * 255), c.a };
}
void recolour(pix3::Sheet& sh, const Tint& t) {
  for (auto& row : sh.dirs)
    for (auto& f : row.frames) {
      for (auto& c : f.col) c = tintPx(c, t);
      for (auto& g : f.glow) {   // glows keep their brightness, take the variant's colour
        if (!g.a) continue;
        const float k = std::max({ g.r, g.g, g.b }) / 255.f;
        g = { (unsigned char)(t.glow.r * k), (unsigned char)(t.glow.g * k), (unsigned char)(t.glow.b * k), g.a };
      }
    }
}
}

const TierDef& tierDef(int t) { return TIERS[std::clamp(t, 0, ENEMY_TIERS - 1)]; }
int tierFromName(const std::string& s) {
  if (s == "base") return BASE;
  if (s == "enhanced") return ENHANCED;
  if (s == "special" || s == "crowned") return SPECIAL;
  return -1;
}

namespace {
std::string folkDir() {
#ifdef EW_SOURCE_DIR
  if (std::filesystem::exists(EW_SOURCE_DIR "/src")) return std::string(EW_SOURCE_DIR) + "/art/enemies/folk";
#endif
  return "art/enemies/folk";
}
// A painted folk sheet (docs/designs/folk/folk_anim.py): 16 rows (directions) of frames, each frame
// 62 x 71 texels at 1/0.71 world px per texel, the foot at (31.2, 59.6); colour, normals, glow, shadow.
pix3::Sheet folkSheet(EnemyKind k) {
  static const char* KEY[12] = { "ifrit", "ifrit2", "magus", "magus2", "shinobi", "shinobi2", "rakshasa", "rakshasa2", "nehebkau", "nehebkau2", "yogi", "yogi2" };
  constexpr int FW = 62, FH = 71; constexpr float RES = 0.71f;
  const std::string base = folkDir() + "/" + KEY[(int)k - (int)EnemyKind::Ifrit];
  Image col = LoadImage((base + "_col.png").c_str()), nrm = LoadImage((base + "_nrm.png").c_str());
  Image glw = LoadImage((base + "_glow.png").c_str()), shd = LoadImage((base + "_shadow.png").c_str());
  pix3::Sheet sh; sh.size = 64; sh.texel = 1.0f / RES; sh.frames = enemyFrames(k);
  const bool ok = col.data && nrm.data && glw.data && shd.data;
  if (!ok) std::fprintf(stderr, "enemy art missing: %s\n", base.c_str());
  for (Image* im : { &col, &nrm, &glw, &shd }) if (im->data) ImageFormat(im, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
  const Vector2 pivot = { 44.0f * RES, 84.0f * RES };
  for (int d = 0; d < 16; d++) {
    pix::Strip st, ss; st.pivot = ss.pivot = pivot;
    for (int f = 0; f < sh.frames; f++) {
      pix::Frame fr(FW, FH), sf(FW, FH);
      if (ok && (f + 1) * FW <= col.width) {
        for (int y = 0; y < FH; y++) for (int x = 0; x < FW; x++) {
          const int i = (d * FH + y) * col.width + f * FW + x, o = y * FW + x;
          const Color c = ((Color*)col.data)[i];
          if (c.a) {
            fr.col[o] = c;
            const Color n = ((Color*)nrm.data)[i];
            fr.nrm[o] = Vector3Normalize({ n.r / 127.5f - 1, n.g / 127.5f - 1, n.b / 127.5f - 1 });
            fr.bump[o] = 0.3f;
          }
          const Color g = ((Color*)glw.data)[i];
          // the painted glow is strong (the flame body is mostly glow): at full strength it washes the
          // Ifrit out to cream in the game's light, so it is kept to a warm undertone
          if (g.a) { fr.glow[o] = { g.r, g.g, g.b, (unsigned char)(g.a * 0.4f) }; st.hasGlow = true; }
          sf.col[o] = ((Color*)shd.data)[i];
        }
      }
      st.frames.push_back(std::move(fr)); ss.frames.push_back(std::move(sf));
    }
    sh.dirs.push_back(std::move(st)); sh.shadows.push_back(std::move(ss));
  }
  for (Image* im : { &col, &nrm, &glw, &shd }) if (im->data) UnloadImage(*im);
  return sh;
}
} // namespace

pix3::Sheet enemySheet(EnemyKind k, World w, const Palette& p, Vector3 sun, int tier) {
  if (folkKind(k)) return folkSheet(k);   // their colours are their own: tiers only make them tougher
  pix3::Sheet sh = enemySheetBase(k, w, p, sun);
  if (tier >= ENHANCED && (int)k < (int)EnemyKind::Ifrit) recolour(sh, ENHANCED_TINT[(int)k]);   // the base wears its own designed colours
  return sh;
}

pix3::Sheet enemySheetBase(EnemyKind k, World w, const Palette& p, Vector3 sun) {
  struct NoSnow { int was = snow; NoSnow() { snow = 0; } ~NoSnow() { snow = was; } } noSnow;   // creatures carry no snow
  const EnemyDef& d = enemyDef(k);
  const bool dark = w == World::Dark;
  return make(0xE5E3 + (int)k, enemyFrames(k), [&](Model& m, Rng&, int f, int) {
    // the walk (or flap) cycle, then the two attacks: the standing model, posed by its rig
    const int atk = f < d.frames ? 0 : 1 + (f - d.frames) / ATK_FRAMES, af = (f - d.frames) % ATK_FRAMES;
    const float ph = atk ? 0.0f : (float)f / d.frames;
    Rig g; g.m = &m; RIG = &g; LIFT = atk ? 0.0f : 1.0f;
    // drawn: one body, inked (pix3d Model::blend); bulky kinds melt less so their limbs stay their own
    m.blend = k == EnemyKind::Husk ? 0.9f : k == EnemyKind::Duskmoth || k == EnemyKind::Bat ? 1.0f : k == EnemyKind::Elf ? 1.3f : k == EnemyKind::ElderBramble || k == EnemyKind::Goblin ? 1.8f : 2.4f;
    m.smooth = true;
    switch (k) {
      case EnemyKind::Gloamling: gloamling(m, ph, dark, p); break;
      case EnemyKind::Husk: husk(m, ph, dark, p); break;
      case EnemyKind::Duskmoth: duskmoth(m, ph, dark, p); break;
      case EnemyKind::Skitterling: skitterling(m, ph, dark, p); break;
      case EnemyKind::Thornboar: thornboar(m, ph, dark, p); break;
      case EnemyKind::BogHopper: bogHopper(m, ph, dark, p); break;
      case EnemyKind::InkSlime: inkSlime(m, ph, dark, 1.0f); break;
      case EnemyKind::Inklet: inkSlime(m, ph, dark, 0.55f); break;
      case EnemyKind::Bonewalker: bonewalker(m, ph, dark, p); break;
      case EnemyKind::Shade: shade(m, ph, dark, p); break;
      case EnemyKind::HollowHound: hollowHound(m, ph, dark, p); break;
      case EnemyKind::Voidray: voidray(m, ph, dark, p); break;
      case EnemyKind::Elf: elf(m, ph, dark, p); break;
      case EnemyKind::Goblin: goblin(m, ph, dark, p); break;
      case EnemyKind::Wolf: wolf(m, ph, dark, p); break;
      case EnemyKind::Mongoose: mongoose(m, ph, dark, p); break;
      case EnemyKind::Bat: bat(m, ph, dark, p); break;
      default: elder(m, ph, dark, p); break;
    }
    if (atk) strike(m, g, atk, af);
    RIG = nullptr; LIFT = 1;
  }, sun, DIRS, d.size);
}

} // namespace ew
