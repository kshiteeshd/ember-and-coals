#include "game/heroes/hero_art.h"
#include "game/art/pix.h"
#include <algorithm>
#include <cmath>
#include <string>
#include "raymath.h"

namespace ew {
using namespace pix3;
using pix::ramp;

namespace {

Vector3 V(float x, float y, float z) { return { x, y, z }; }

// A pose for frame f: the feet's stride, the body's bob and breath, the swing of the arms, and the
// weapon's phase (0 rest, 1 wound up, 2 the blow, 3 recovering, 4 casting).
struct Pose { float strideL = 0, strideR = 0, liftL = 0, liftR = 0, bob = 0, breathe = 0, swing = 0; int act = 0; };
Pose poseOf(int f) {
  Pose p;
  if (f <= 1) { p.breathe = f * 0.18f; return p; }
  if (f >= HF_RUN) {   // running: a long stride, feet lifted high, a deeper bob, arms pumping
    const float a = (f - HF_RUN) / 4.0f * 6.2831853f;
    p.strideL = std::sin(a) * 3.0f; p.strideR = -p.strideL;
    p.liftL = std::max(0.0f, std::cos(a)) * 1.8f; p.liftR = std::max(0.0f, -std::cos(a)) * 1.8f;
    p.bob = std::abs(std::sin(a)) * 0.75f; p.swing = std::sin(a) * 1.7f;
    return p;
  }
  if (f >= HF_WALK && f < HF_ATTACK) {
    const float a = (f - HF_WALK) / 4.0f * 6.2831853f;
    p.strideL = std::sin(a) * 1.9f; p.strideR = -p.strideL;
    p.liftL = std::max(0.0f, std::cos(a)) * 0.9f; p.liftR = std::max(0.0f, -std::cos(a)) * 0.9f;
    p.bob = std::abs(std::sin(a)) * 0.35f; p.swing = std::sin(a);
    return p;
  }
  if (f >= HF_ATTACK && f < HF_CAST) { p.act = 1 + (f - HF_ATTACK); p.strideL = -0.8f; p.strideR = 0.9f; return p; }
  p.act = 4; p.breathe = 0.2f;
  return p;
}

struct Body { Col skin, hair, top, top2, legs, boot, belt; float k = 1, wide = 1; };

// Legs, boots, torso, belt and head (hair or not), scaled by b.k (1 = an archer's size) and b.wide.
// Returns the shoulder height.
float person(Model& m, const Body& b, const Pose& p, bool hood, int* cloakMat = nullptr) {
  const float k = b.k, w = b.wide;
  int sk = m.mat(ramp(b.skin)), tp = m.mat(ramp(b.top), 0.04f), tr = m.mat(ramp(b.legs)), bo = m.mat(ramp(b.boot)), be = m.mat(ramp(b.belt)), hr = m.mat(ramp(b.hair));
  const float up = p.bob * k;
  m.cone(V(-1.3f * k * w, p.strideL * k, (0.6f + p.liftL) * k), V(-1.1f * k * w, 0, 7 * k + up), 1.1f * k * w, 1.3f * k * w, tr, 0);
  m.cone(V(1.3f * k * w, p.strideR * k, (0.6f + p.liftR) * k), V(1.1f * k * w, 0, 7 * k + up), 1.1f * k * w, 1.3f * k * w, tr, 0);
  m.ball(V(-1.3f * k * w, (p.strideL - 0.6f) * k, (0.7f + p.liftL) * k), V(1.05f * k * w, 1.6f * k, 0.85f * k), bo, 0);
  m.ball(V(1.3f * k * w, (p.strideR - 0.6f) * k, (0.7f + p.liftR) * k), V(1.05f * k * w, 1.6f * k, 0.85f * k), bo, 0);
  const float top = (13.2f + p.breathe) * k + up;
  m.cone(V(0, 0, 6.6f * k + up), V(0, 0, top), 2.8f * k * w, 2.5f * k * w, tp, 0);
  m.cone(V(0, 0, 8.4f * k + up), V(0, 0, 9.3f * k + up), 2.95f * k * w, 2.9f * k * w, be, 0);
  m.ball(V(0, -0.3f * k, top + 2.2f * k), V(1.75f * k, 1.75f * k, 1.95f * k), sk, 0);                     // head
  if (!hood) m.ball(V(0, 0.45f * k, top + 2.9f * k), V(1.85f * k, 1.7f * k, 1.45f * k), hr, 0);           // hair
  if (cloakMat) *cloakMat = tp;
  return top;
}

// An arm from the shoulder (side s = -1 left, +1 right) through an elbow to a hand.
void arm(Model& m, float k, float w, float top, int s, Vector3 hand, int mat, int skin) {
  const Vector3 sh = V(s * 2.4f * k * w, -0.1f * k, top - 0.6f * k);
  const Vector3 el = V((sh.x + hand.x) * 0.5f + s * 0.6f * k, (sh.y + hand.y) * 0.5f, (sh.z + hand.z) * 0.5f - 0.6f * k);
  m.limb({ sh, el, hand }, 0.85f * k * w, 0.68f * k * w, mat, 0);
  m.ball(hand, V(0.65f * k, 0.65f * k, 0.65f * k), skin, 0);
}

// ---- Maren the Lampwarden: steel cap, slate cloak, a round shield on the left arm, a short sword,
// a storm-lantern at her belt.
// Pell, her lamp-boy (the assistant): sandy-haired in a cloth cap and an olive jerkin, a small
// buckler, and for a sword a lantern hung on a short pole.
void maren(Model& m, int f, bool aide) {
  const Pose p = poseOf(f);
  Body b{ rgb(0xe8b496), rgb(0x8a4a2a), rgb(0x4e6a8a), rgb(0x3a4e68), rgb(0x5a5048), rgb(0x3a2a22), rgb(0x8a6038), 1.2f, 1.0f };
  if (aide) b = { rgb(0xf0c4a0), rgb(0xc89a5a), rgb(0x6e7a42), rgb(0x56603a), rgb(0x6a5a48), rgb(0x4a3426), rgb(0x9a7040), 1.2f * 0.85f, 0.95f };
  const float k = b.k;
  const float top = person(m, b, p, false);
  int steel = m.mat(ramp(rgb(0xb8bcc8))), wood = m.mat(ramp(rgb(0x8a5a32))), sk = m.mat(ramp(b.skin)), cl = m.mat(ramp(rgb(0x6a2e2a)), 0.05f), rim = m.mat(ramp(rgb(0xd8a84a)));
  Mat lm; lm.ramp = ramp(rgb(0xffc060)); lm.emissive = true; lm.glow = { 255, 196, 96, 255 }; int glow = m.mat(lm);
  int tunic = m.mat(ramp(b.top), 0.04f);
  if (aide) {
    const int cap = m.mat(ramp(rgb(0xc8a060)), 0.03f), scarf = m.mat(ramp(rgb(0xc8783a)), 0.03f);
    m.ball(V(0, 0.4f * k, top + 3.2f * k), V(1.95f * k, 2.05f * k, 1.15f * k), cap, 0);                    // a cloth cap
    m.ball(V(0, -1.0f * k, top + 3.0f * k), V(1.4f * k, 0.9f * k, 0.35f * k), cap, 0);                     // its brim
    m.cone(V(0, 0, top - 0.2f * k), V(0, 0, top + 0.6f * k), 2.2f * k, 1.7f * k, scarf, 0);                // a scarf at the neck
    m.cone(V(0.6f * k, 1.6f * k, top + 0.2f * k), V(1.0f * k, 2.4f * k, top - 3.2f * k), 0.7f * k, 0.3f * k, scarf, 0);   // its tail
  } else {
    m.cone(V(0, 1.3f * k, top), V(0, 2.4f * k, 4.6f * k), 2.6f * k, 3.4f * k, cl, 0);                     // a madder cloak down the back
    m.ball(V(0, 0.2f * k, top + 3.3f * k), V(1.95f * k, 1.95f * k, 1.2f * k), steel, 0);                   // steel cap
    // the lantern at her right hip
    m.cone(V(2.9f * k, -0.6f * k, 6.2f * k), V(2.9f * k, -0.6f * k, 7.8f * k), 0.75f * k, 0.75f * k, glow, 0);
    m.cone(V(2.9f * k, -0.6f * k, 7.8f * k), V(2.9f * k, -0.6f * k, 8.4f * k), 0.85f * k, 0.3f * k, steel, 0);
  }
  // shield arm (left): the shield faces forward; raised on the blow
  const float raise = p.act == 2 ? 1.2f : p.act == 4 ? 2.0f : 0;
  const Vector3 sh = V(-2.9f * k, -2.3f * k - p.swing * 0.4f * k, (10.6f + raise) * k);
  arm(m, k, 1, top, -1, sh, tunic, sk);
  const float bk = aide ? 0.7f : 1.0f;   // Pell's buckler is small
  m.ball(V(sh.x - 0.2f * k, sh.y - 0.9f * k, sh.z), V(2.3f * k * bk, 0.55f * k, 2.5f * k * bk), wood, 0);   // the shield
  m.ball(V(sh.x - 0.2f * k, sh.y - 1.3f * k, sh.z), V(0.7f * k, 0.3f * k, 0.7f * k), rim, 0);               // its boss
  // sword arm (right)
  Vector3 hand = V(2.7f * k, -1.4f * k + p.swing * 0.6f * k, 9.2f * k), tip = V(3.0f * k, -6.0f * k, 9.6f * k);
  if (p.act == 1) { hand = V(2.8f * k, 0.6f * k, 14.6f * k); tip = V(2.4f * k, 2.6f * k, 19.6f * k); }      // raised behind
  if (p.act == 2) { hand = V(1.6f * k, -4.0f * k, 11.2f * k); tip = V(0.4f * k, -9.4f * k, 9.0f * k); }    // the cut
  if (p.act == 3) { hand = V(2.2f * k, -2.6f * k, 9.6f * k); tip = V(2.2f * k, -7.4f * k, 7.6f * k); }
  if (p.act == 4) { hand = V(2.6f * k, -1.0f * k, 16.4f * k); tip = V(2.6f * k, -1.4f * k, 21.4f * k); }   // held high: the flare
  arm(m, k, 1, top, 1, hand, tunic, sk);
  if (aide) {   // the lantern-pole: the lamp swings at its end
    m.cone(V(hand.x * 2 - tip.x, hand.y * 2 - tip.y, hand.z * 2 - tip.z) , tip, 0.3f * k, 0.28f * k, wood, 0);
    m.cone(V(tip.x, tip.y, tip.z - 2.2f * k), V(tip.x, tip.y, tip.z - 0.4f * k), 0.85f * k, 0.85f * k, glow, 0);
    m.cone(V(tip.x, tip.y, tip.z - 0.4f * k), V(tip.x, tip.y, tip.z + 0.3f * k), 0.95f * k, 0.25f * k, rim, 0);
    m.height = 26 * k; m.light = V(tip.x, tip.y, tip.z - 1.2f * k);
    return;
  }
  m.cone(hand, tip, 0.45f * k, 0.2f * k, steel, 0);
  m.cone(V(hand.x - 1.0f * k, hand.y, hand.z), V(hand.x + 1.0f * k, hand.y, hand.z), 0.3f * k, 0.3f * k, rim, 0);   // crossguard
  m.height = 26 * k; m.light = V(2.9f * k, -0.6f * k, 7 * k);
}

// ---- Corvin of the Long Grass: a moss-green hood and cloak, leather, a longbow.
// Linnet, his young ranger (the assistant): a sage hood with a jay's blue feather, an ochre tunic,
// a short cloak and a shortbow.
void corvin(Model& m, int f, bool aide) {
  const Pose p = poseOf(f);
  Body b{ rgb(0xd8a07a), rgb(0x4a3a2a), rgb(0x6a7a3a), rgb(0x55652e), rgb(0x6a5236), rgb(0x3a2a20), rgb(0x8a5a32), 1.15f, 0.95f };
  if (aide) b = { rgb(0xe8b890), rgb(0x8a5a2a), rgb(0xa8884a), rgb(0x8a6e3a), rgb(0x5a5a3a), rgb(0x4a3424), rgb(0x6a4a2a), 1.15f * 0.85f, 0.9f };
  const float k = b.k;
  const float top = person(m, b, p, true);
  int hood = m.mat(ramp(rgb(aide ? 0x5e8a72 : 0x4a6a3a)), 0.05f), sk = m.mat(ramp(b.skin)), le = m.mat(ramp(rgb(0x8a5a32))), tunic = m.mat(ramp(b.top), 0.04f);
  int bow = m.mat(ramp(rgb(0xb88a4a))), str = m.mat(ramp(rgb(0xe8e0d0))), fl = m.mat(ramp(rgb(0xd8d0c0))), tip = m.mat(ramp(rgb(0x9a9aa6)));
  m.ball(V(0, 0.5f * k, top + 2.8f * k), V(2.4f * k, 2.3f * k, 2.4f * k), hood, 0);
  m.cone(V(0, 1.4f * k, top + 4.0f * k), V(0, 3.2f * k, top + 1.6f * k), 1.0f * k, 0.2f * k, hood, 0);   // hood point
  m.cone(V(0, 1.3f * k, top), V(0, 2.5f * k, aide ? 8.0f * k : 4.0f * k), 2.5f * k, 3.4f * k, hood, 0);   // cloak (Linnet's short)
  if (aide) {   // the jay feather in her hood
    const int jay = m.mat(ramp(rgb(0x3a6ab8))), jw = m.mat(ramp(rgb(0xe8e4dc)));
    m.cone(V(1.6f * k, 0.6f * k, top + 3.6f * k), V(2.6f * k, 2.2f * k, top + 6.4f * k), 0.45f * k, 0.12f * k, jay, 0);
    m.ball(V(2.1f * k, 1.4f * k, top + 5.0f * k), V(0.3f * k, 0.3f * k, 0.4f * k), jw, 0);
  }
  m.cone(V(1.2f * k, 2.5f * k, 8.6f * k), V(1.8f * k, 3.1f * k, 15.4f * k), 0.95f * k, 1.05f * k, le, 0); // quiver
  for (int i = 0; i < 3; i++) m.ball(V((1.5f + i * 0.35f) * k, (3.0f + (i % 2) * 0.3f) * k, (16.0f + i * 0.2f) * k), V(0.4f * k, 0.4f * k, 0.7f * k), fl, 0);
  // the bow: held out in front; drawn in the attack (6 nock, 7 full draw, 8 loosed), up for the volley
  const float draw = p.act == 1 ? 0.5f : p.act == 2 ? 1.0f : p.act == 4 ? 0.8f : 0;
  const bool walk = (f >= HF_WALK && f < HF_ATTACK) || f >= HF_RUN;
  Vector3 bowHand = walk || f <= 1 ? V(-2.8f * k, -2.4f * k, 9.6f * k) : V(-3.0f * k, -4.6f * k, (p.act == 4 ? 15.4f : 12.6f) * k);
  arm(m, k, 0.95f, top, -1, bowHand, tunic, sk);
  std::vector<Vector3> pts;
  for (int i = 0; i <= 8; i++) {
    const float t = i / 8.0f, a = (t - 0.5f) * 2.4f;
    pts.push_back(V(bowHand.x, bowHand.y - 0.6f * k + (1 - std::cos(a)) * 2.1f * k * (0.6f + draw * 0.4f), bowHand.z + std::sin(a) * (aide ? 5.6f : 7.4f) * k));
  }
  m.limb(pts, 0.5f * k, 0.4f * k, bow, 0);
  Vector3 drawHand = draw > 0 ? V(bowHand.x + 3.0f * draw * k, bowHand.y + 4.2f * draw * k, bowHand.z + 1.2f * draw * k) : p.act == 3 ? V(1.8f * k, 1.4f * k, 13.4f * k) : V(2.5f * k, -1.2f * k + p.swing * 0.6f * k, 9.4f * k);
  arm(m, k, 0.95f, top, 1, drawHand, tunic, sk);
  const Vector3 mid = draw > 0 ? drawHand : V(bowHand.x, bowHand.y + 2.4f * k, bowHand.z);
  m.cone(pts.front(), mid, 0.15f * k, 0.15f * k, str, 0); m.cone(mid, pts.back(), 0.15f * k, 0.15f * k, str, 0);
  if (draw > 0) { m.cone(drawHand, V(bowHand.x, bowHand.y - 3.4f * k, bowHand.z), 0.2f * k, 0.2f * k, str, 0); m.cone(V(bowHand.x, bowHand.y - 3.4f * k, bowHand.z), V(bowHand.x, bowHand.y - 4.6f * k, bowHand.z), 0.45f * k, 0.05f * k, tip, 0); }
  m.height = 26 * k; m.light = V(0, 0, 15 * k);
}

// ---- Ottilie Cinderhand: a long ember-red robe, a wide-brimmed hat, a crooked staff with a coal in
// its head; she throws embers from her open hand.
// Tansy, her apprentice (the assistant): auburn hair, a rust-orange smock to the knee, a smaller moss-
// green hat bent the other way, soot on her cheeks, and a copper pail of live coals for a staff.
void ottilie(Model& m, int f, bool aide) {
  const Pose p = poseOf(f);
  Body b{ rgb(0xf0c8a8), rgb(0xd8d0c8), rgb(0x8a3a2a), rgb(0x6a2a22), rgb(0x5a2a22), rgb(0x2a1e1a), rgb(0xc89a4a), 1.15f, 1.0f };
  if (aide) b = { rgb(0xf4ccac), rgb(0x9a4a26), rgb(0xb8622e), rgb(0x9a5026), rgb(0x5a4a3a), rgb(0x2e221c), rgb(0x7a5a3a), 1.15f * 0.85f, 0.95f };
  const float k = b.k;
  const float top = person(m, b, p, false);
  int robe = m.mat(ramp(b.top), 0.05f), hat = m.mat(ramp(rgb(aide ? 0x3e5038 : 0x3a2a3a))), band = m.mat(ramp(rgb(aide ? 0xc87a4a : 0xc89a4a))), sk = m.mat(ramp(b.skin)), staff = m.mat(ramp(rgb(0x6a4a32)));
  Mat em; em.ramp = ramp(rgb(0xff8a3a)); em.emissive = true; em.glow = { 255, 140, 60, 255 }; int ember = m.mat(em);
  const float hk = aide ? 0.8f : 1.0f, bend = aide ? -1.0f : 1.0f;
  m.cone(V(0, 0.2f * k, 9.0f * k), V(0, 0.4f * k, aide ? 4.2f * k : 0.6f * k), 2.9f * k, 3.9f * k, robe, 0);   // the skirt of the robe (Tansy's smock, to the knee)
  m.cone(V(0, 0.3f * k, top + 3.2f * k), V(0, 0.3f * k, top + 3.5f * k), 3.6f * k * hk, 3.4f * k * hk, hat, 0);       // the brim
  m.cone(V(0, 0.3f * k, top + 3.4f * k), V(0.4f * k * bend, 1.4f * k, top + (3.4f + 5.0f * hk) * k), 1.9f * k * hk, 0.25f * k, hat, 0);   // the crown, bent back
  m.cone(V(0, 0.3f * k, top + 3.5f * k), V(0, 0.3f * k, top + 4.1f * k), 1.95f * k * hk, 1.85f * k * hk, band, 0);
  const Vector3 sh = V(-2.8f * k, -1.4f * k, (p.act == 4 ? 15.0f : 10.6f) * k);
  arm(m, k, 1, top, -1, sh, robe, sk);
  if (aide) {   // soot on her cheeks; the copper pail of coals in her left hand
    const int soot = m.mat(ramp(rgb(0x8a7a76))), copper = m.mat(ramp(rgb(0xc8784a)), 0.03f);
    for (int sd = -1; sd <= 1; sd += 2) m.ball(V(sd * 1.05f * k, -1.75f * k, top + 1.8f * k), V(0.4f * k, 0.2f * k, 0.3f * k), soot, 0);
    const Vector3 pl = V(sh.x, sh.y - 0.4f * k, sh.z - 2.4f * k);
    m.cone(V(pl.x, pl.y, pl.z - 2.0f * k), V(pl.x, pl.y, pl.z), 1.1f * k, 1.45f * k, copper, 0);
    m.ball(V(pl.x, pl.y, pl.z + 0.1f * k), V(1.25f * k, 1.25f * k, 0.4f * k), ember, 0);                   // coals glowing in it
    m.limb({ V(pl.x - 1.3f * k, pl.y, pl.z), V(pl.x, pl.y, pl.z + 1.8f * k), V(pl.x + 1.3f * k, pl.y, pl.z) }, 0.15f * k, 0.15f * k, copper, 0);   // the handle
  } else {   // the staff in her left hand
    m.cone(V(sh.x, sh.y, sh.z - (p.act == 4 ? 12.0f : 10.0f) * k), V(sh.x, sh.y, sh.z + 7.0f * k), 0.42f * k, 0.36f * k, staff, 0);
    m.ball(V(sh.x, sh.y, sh.z + 7.8f * k), V(0.95f * k, 0.95f * k, 1.1f * k), ember, 0);
  }
  // the throwing hand (right): back, forward with an ember, open
  Vector3 hand = V(2.5f * k, -1.0f * k + p.swing * 0.6f * k, 9.6f * k);
  if (p.act == 1) hand = V(2.8f * k, 1.6f * k, 14.0f * k);
  if (p.act == 2) hand = V(1.6f * k, -5.0f * k, 13.0f * k);
  if (p.act == 3) hand = V(2.4f * k, -3.4f * k, 11.0f * k);
  if (p.act == 4) hand = V(2.6f * k, -1.6f * k, 17.2f * k);
  arm(m, k, 1, top, 1, hand, robe, sk);
  if (p.act == 1 || p.act == 4) m.ball(V(hand.x, hand.y - 0.6f * k, hand.z + 0.6f * k), V(0.8f * k, 0.8f * k, 0.8f * k), ember, 0);   // an ember in the palm
  m.height = 30 * k; m.light = aide ? V(sh.x, sh.y, sh.z - 2.4f * k) : V(sh.x, sh.y, sh.z + 7.8f * k);
}

// ---- Gorran Oakheart: broad as a door, bald with a great beard, a flour-pale apron over his
// shirt, a two-handed maul.
// Bram, the miller's lad (the assistant): no beard yet, a mop of flour-dusted hair, a blue shirt, a
// sack-cloth apron and a wooden mallet.
void gorran(Model& m, int f, bool aide) {
  const Pose p = poseOf(f);
  Body b{ rgb(0xe8b08a), rgb(0x8a5a3a), rgb(0x8a6a4a), rgb(0x6a5038), rgb(0x4a3e34), rgb(0x2e2420), rgb(0x5a3a26), 1.32f, 1.25f };
  if (aide) b = { rgb(0xf0c09a), rgb(0xd8c8a4), rgb(0x56688a), rgb(0x445470), rgb(0x5a4a3a), rgb(0x34281e), rgb(0x6a4a2e), 1.32f * 0.85f, 1.12f };
  const float k = b.k;
  const float top = person(m, b, p, !aide);
  int beard = m.mat(ramp(rgb(0x6a3a22))), apron = m.mat(ramp(rgb(aide ? 0xb8a07a : 0xe0d4bc)), 0.04f), sk = m.mat(ramp(b.skin)), shaft = m.mat(ramp(rgb(0x7a5232)));
  int head = m.mat(ramp(rgb(aide ? 0x9a7048 : 0x6a6670)), 0.06f), band = m.mat(ramp(rgb(aide ? 0x5a3a22 : 0x3a3640)));
  int shirt = m.mat(ramp(b.top), 0.04f);
  if (!aide) m.ball(V(0, -1.2f * k, top + 1.0f * k), V(1.7f * k, 1.2f * k, 1.9f * k), beard, 0);          // the beard
  else m.ball(V(0, 0.2f * k, top + 3.4f * k), V(1.7f * k, 1.6f * k, 0.9f * k), m.mat(ramp(b.hair)), 0);   // a mop of floury hair
  m.cone(V(0, -2.0f * k, 12.4f * k), V(0, -2.4f * k, 3.4f * k), 2.6f * k, 3.0f * k, apron, 0);             // the apron in front
  // the maul, two-handed: at rest the head on the ground beside him; raised over the head; slammed down
  Vector3 hL, hR, a, z;
  if (p.act == 0) { hR = V(2.9f * k, -1.4f * k + p.swing * 0.4f * k, 9.0f * k); hL = V(1.6f * k, -2.6f * k, 9.6f * k); a = V(3.4f * k, -2.6f * k, 0.6f * k); z = V(2.6f * k, -0.8f * k, 13.0f * k); }
  else if (p.act == 1 || p.act == 4) { hR = V(1.0f * k, -0.4f * k, 18.0f * k); hL = V(-1.0f * k, -0.4f * k, 18.0f * k); a = V(0, 2.6f * k, 25.0f * k); z = V(0, -1.2f * k, 15.6f * k); }
  else if (p.act == 2) { hR = V(1.0f * k, -4.2f * k, 10.6f * k); hL = V(-1.0f * k, -4.0f * k, 11.0f * k); a = V(0, -10.6f * k, 1.2f * k); z = V(0, -2.6f * k, 12.2f * k); }
  else { hR = V(1.4f * k, -3.6f * k, 9.4f * k); hL = V(-1.0f * k, -3.4f * k, 9.8f * k); a = V(0.4f * k, -9.0f * k, 1.0f * k); z = V(0.4f * k, -1.8f * k, 11.6f * k); }
  arm(m, k, 1.15f, top, -1, hL, shirt, sk);
  arm(m, k, 1.15f, top, 1, hR, shirt, sk);
  m.cone(z, a, 0.42f * k, 0.42f * k, shaft, 0);                                                           // the haft
  const Vector3 d = V(a.x - z.x, a.y - z.y, a.z - z.z);
  const float len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
  const Vector3 u = V(d.x / len, d.y / len, d.z / len);
  const float hs = aide ? 0.8f : 1.0f;   // Bram's mallet head is smaller
  // the head: a block across the haft's end
  Vector3 side = std::abs(u.x) < 0.9f ? V(1, 0, 0) : V(0, 1, 0);
  Vector3 c = V(a.x - u.x * 0.8f * k, a.y - u.y * 0.8f * k, a.z - u.z * 0.8f * k);
  m.cone(V(c.x - side.x * 2.0f * k * hs, c.y - side.y * 2.0f * k * hs, c.z - side.z * 2.0f * k * hs), V(c.x + side.x * 2.0f * k * hs, c.y + side.y * 2.0f * k * hs, c.z + side.z * 2.0f * k * hs), 1.45f * k * hs, 1.45f * k * hs, head, 0);
  m.cone(V(c.x - side.x * 0.5f * k, c.y - side.y * 0.5f * k, c.z - side.z * 0.5f * k), V(c.x + side.x * 0.5f * k, c.y + side.y * 0.5f * k, c.z + side.z * 0.5f * k), 1.55f * k * hs, 1.55f * k * hs, band, 0);
  m.height = 30 * k; m.light = V(0, 0, 16 * k);
}

// ================================================================ the companions (upgrade II)
// Four-legged: front is -y. Frames: 0-1 idle (breathing), 2-5 a trot (diagonal pairs), 6-8 the
// attack (crouch, lunge, recover), 9 its move (roar, howl, the armadillo curled). The parrot flaps
// through 0-5, dives in 6-8 and tucks in 9.
constexpr float PI2 = 6.2831853f;
struct PPose { float ph = 0, stride = 0, lift = 0, bob = 0, breathe = 0, lean = 0, crouch = 0, head = 0, jaw = 0; int act = 0; };
PPose petPose(int f) {
  PPose p;
  if (f <= 1) { p.breathe = f * 0.25f; return p; }
  if (f < PF_ATTACK) { const float a = (f - PF_RUN) / 4.0f; p.ph = a; p.stride = 3.4f; p.lift = 2.0f; p.bob = std::abs(std::sin(a * PI2)) * 0.8f; return p; }
  if (f == PF_ATTACK) { p.act = 1; p.crouch = 1.6f; p.lean = 1.4f; return p; }
  if (f == PF_ATTACK + 1) { p.act = 2; p.crouch = -0.6f; p.lean = -3.2f; p.jaw = 1; p.head = -0.6f; return p; }
  if (f == PF_ATTACK + 2) { p.act = 3; p.lean = -1.2f; return p; }
  p.act = 4; p.head = 1; p.jaw = 1;
  return p;
}
int glowMat(Model& m, Col c) { Mat g; g.ramp = ramp(c); g.emissive = true; g.glow = pix::rgba(c); return m.mat(g); }

void legs4(Model& m, float H, float fy, float by, float sx, const PPose& p, float r, int mat, int paw, float pawR) {
  for (int i = 0; i < 4; i++) {
    const bool front = i < 2; const float side = i % 2 ? sx : -sx;
    const float lph = p.ph + (front ? 0.0f : 0.5f) + (i % 2 ? 0.5f : 0.0f);
    float sw = std::sin(lph * PI2) * p.stride, lf = std::max(0.0f, std::cos(lph * PI2)) * p.lift;
    if (front && p.act == 2) { sw = 2.8f; lf = 2.4f; }   // the lunge: forepaws reaching
    const float hy = (front ? fy : by) + p.lean * (front ? 1.0f : 0.4f), hz = H - 1 - p.crouch + p.bob;
    const Vector3 hip = V(side, hy, hz), knee = V(side, hy - sw * 0.5f + (front ? 0 : 1.2f), hz * 0.5f + lf * 0.6f), foot = V(side, hy - sw, lf + 0.4f);
    m.cone(hip, knee, r, r * 0.68f, mat, 0); m.cone(knee, foot, r * 0.68f, r * 0.55f, mat, 0);
    m.ball(V(foot.x, foot.y - 0.4f, foot.z), V(pawR, pawR * 1.25f, pawR * 0.7f), paw, 0);
  }
}

// ---- Sunmane, Maren's lion: honey-gold, a great russet mane, a dark tail-tuft.
void lion(Model& m, int f) {
  const PPose p = petPose(f);
  Mat fm; fm.ramp = ramp(rgb(0xd8a256)); fm.speck = 0.02f;
  const Color belly = pix::rgba(rgb(0xf0d8a6));
  fm.paint = [belly](const pix3::Hit& h, int&, Color& col, Color&) { if (h.n.z < -0.3f) col = belly; };
  const int fur = m.mat(fm), mane = m.mat(ramp(rgb(0x9a5230)), 0.06f), mane2 = m.mat(ramp(rgb(0xb8703a)), 0.05f);
  const int muzzle = m.mat(ramp(rgb(0xf0d8aa))), dk = m.mat(ramp(rgb(0x3a2418))), tuft = m.mat(ramp(rgb(0x6a3a22)));
  const float H = 11, L = p.lean, z = H - p.crouch + p.bob + p.breathe * 0.4f;
  legs4(m, H, -5.5f, 6.0f, 2.6f, p, 2.0f, fur, fur, 1.1f);
  m.cone(V(0, 6.5f + L * 0.4f, z + 0.6f), V(0, -4.5f + L, z + 1.4f), 4.0f, 4.5f, fur, 0);      // body
  m.ball(V(0, 6.5f + L * 0.4f, z + 0.6f), V(4.0f, 4.0f, 4.1f), fur, 0);                       // haunch
  m.ball(V(0, -5.5f + L, z + 1.0f), V(4.4f, 4.2f, 4.6f), fur, 0);                             // chest
  const float hz = z + 5.4f + p.head * 2.0f, hy = -10.2f + L - p.head * 0.6f;
  const float mk = p.act == 4 ? 1.15f : 1.0f;                                                 // the roar: the mane flares
  m.ball(V(0, hy + 2.4f, hz - 0.6f), V(3.8f * mk, 3.0f, 4.0f * mk), mane, 0);                 // the mane: a full back
  for (int l = 0; l < 9; l++) {                                                               // and shaggy locks round the face
    const float a = l / 9.0f * PI2 + 0.2f, rr = 3.3f * mk;
    m.ball(V(std::cos(a) * rr, hy + 1.0f + (l % 2) * 0.6f, hz + std::sin(a) * rr * 1.05f - 0.3f), V(1.7f, 1.6f, 1.7f), l % 3 == 0 ? mane2 : mane, 0);
  }
  m.ball(V(0, hy + 0.6f, hz - 3.4f), V(2.8f * mk, 2.6f, 2.6f * mk), mane2, 0);                // its chest ruff
  m.ball(V(0, hy - 0.8f, hz), V(2.6f, 2.8f, 2.6f), fur, 0);                                     // head, forward of the mane
  m.ball(V(0, hy - 3.2f, hz - 1.0f), V(1.7f, 1.5f, 1.3f), muzzle, 0);                          // muzzle
  m.ball(V(0, hy - 4.4f, hz - 0.2f), V(0.7f, 0.5f, 0.5f), dk, 0);                              // nose
  for (int sd = -1; sd <= 1; sd += 2) {
    m.ball(V(sd * 1.1f, hy - 3.0f, hz + 0.9f), V(0.42f, 0.35f, 0.38f), dk, 0);                 // eyes
    m.ball(V(sd * 1.9f, hy - 0.4f, hz + 2.5f), V(0.8f, 0.6f, 0.8f), fur, 0);                   // ears
  }
  if (p.jaw > 0) m.ball(V(0, hy - 3.4f, hz - 2.1f), V(1.1f, 1.1f, 0.7f), dk, 0);               // the open mouth
  const float sw = std::sin(p.ph * PI2) * 1.2f;
  m.limb({ V(0, 9.5f + L * 0.4f, z + 1.2f), V(sw, 13.0f, z - 1.6f), V(-sw * 0.6f, 15.6f, z + 1.6f) }, 0.8f, 0.45f, fur, 0);   // tail
  m.ball(V(-sw * 0.6f, 16.0f, z + 2.0f), V(0.9f, 1.1f, 1.0f), tuft, 0);
  m.height = H + 12; m.light = V(0, -9, H + 4);
}

// ---- Ash, Corvin's wolf: soft ash-grey with a cream belly, amber eyes, a moss-green scarf.
void wolfPet(Model& m, int f) {
  const PPose p = petPose(f);
  Mat fm; fm.ramp = ramp(rgb(0x8e8a84)); fm.speck = 0.03f;
  const Color belly = pix::rgba(rgb(0xe2d8c4));
  fm.paint = [belly](const pix3::Hit& h, int& sh, Color& col, Color&) {
    if (h.n.z < -0.25f) col = belly; else if (h.n.z > 0.75f && h.p.y > -6) sh = std::max(0, sh - 1); };
  const int fur = m.mat(fm), ruff = m.mat(ramp(rgb(0xa8a29a)), 0.06f), dk = m.mat(ramp(rgb(0x221a18)));
  const int scarf = m.mat(ramp(rgb(0x5e8a44)), 0.03f), eye = glowMat(m, rgb(0xffc85a)), cream = m.mat(ramp(rgb(0xe2d8c4)));
  const float H = 10.5f, L = p.lean, z = H - p.crouch + p.bob + p.breathe * 0.4f;
  legs4(m, H, -5.0f, 6.2f, 2.2f, p, 1.6f, fur, fur, 0.9f);
  m.cone(V(0, 6.5f + L * 0.4f, z + 0.6f), V(0, -4.5f + L, z + 1.4f), 3.4f, 4.0f, fur, 0);
  m.ball(V(0, -5.2f + L, z + 1.0f), V(3.8f, 3.8f, 4.2f), fur, 0);                            // chest
  // the howl: the head thrown back, snout to the sky
  const bool howl = p.act == 4;
  const float hz = z + 5.6f + (howl ? 2.6f : p.head * 1.2f), hy = -9.6f + L + (howl ? 1.2f : 0);
  m.ball(V(0, hy + 1.4f, hz - 2.6f), V(3.4f, 2.6f, 3.2f), ruff, 0);                          // ruff
  m.cone(V(0, hy + 1.2f, hz - 3.8f), V(0, hy + 0.8f, hz - 2.6f), 3.3f, 3.1f, scarf, 0);      // the scarf
  m.cone(V(0, hy - 0.8f, hz - 3.6f), V(0, hy - 1.4f, hz - 5.6f), 1.3f, 0.2f, scarf, 0);      // its point under the chin
  m.cone(V(0.8f, hy + 3.2f, hz - 3.4f), V(1.2f, hy + 4.8f, hz - 5.6f), 0.8f, 0.3f, scarf, 0);   // its knot-tail
  m.ball(V(0, hy, hz), V(2.6f, 2.8f, 2.4f), fur, 0);                                          // skull
  const Vector3 sn0 = V(0, hy - 1.6f, hz - 0.6f), sn1 = howl ? V(0, hy - 2.6f, hz + 3.4f) : V(0, hy - 5.2f, hz - 1.2f);
  m.cone(sn0, sn1, 1.5f, 0.85f, fur, 0);                                                      // snout
  m.ball(V(sn0.x, (sn0.y + sn1.y) / 2, (sn0.z + sn1.z) / 2 - 0.5f), V(1.1f, 1.4f, 0.8f), cream, 0);
  m.ball(sn1, V(0.55f, 0.45f, 0.45f), dk, 0);                                                 // nose
  if (p.jaw > 0 && !howl) m.ball(V(0, hy - 4.0f, hz - 2.0f), V(0.8f, 1.2f, 0.5f), dk, 0);
  for (int sd = -1; sd <= 1; sd += 2) {
    m.cone(V(sd * 1.5f, hy + 0.6f, hz + 1.6f), V(sd * 1.9f, hy + 1.2f, hz + 4.4f), 1.0f, 0.15f, fur, 0);   // ears
    m.ball(V(sd * 1.15f, hy - 1.9f, hz + 0.6f), V(0.42f, 0.36f, 0.36f), eye, 0);
  }
  const float sw = std::sin(p.ph * PI2) * 1.4f;
  m.limb({ V(0, 9.0f + L * 0.4f, z + 1.4f), V(sw, 12.4f, z + 0.4f), V(-sw * 0.8f, 15.4f, z - 1.8f) }, 1.7f, 0.8f, ruff, 0);   // brush tail
  m.height = H + 12; m.light = V(0, -9, H + 4);
}

// ---- Pepper, Ottilie's parrot: scarlet, with wings banded gold and blue, a long blue tail, a pale
// face and a hooked horn beak. Drawn at the ground; the game lifts her into the air.
void parrot(Model& m, int f) {
  const bool dive = f >= PF_ATTACK, tuck = f == PF_MOVE;
  const float ph = dive ? 0.25f : f / 6.0f, flap = std::sin(ph * PI2);
  const int red = m.mat(ramp(rgb(0xd03a2c)), 0.02f), gold = m.mat(ramp(rgb(0xe8b03a))), blue = m.mat(ramp(rgb(0x2e5eb0)));
  const int face = m.mat(ramp(rgb(0xf0e8dc))), beak = m.mat(ramp(rgb(0xe8dcc0))), dk = m.mat(ramp(rgb(0x1e1614)));
  const float Z = 4.5f, pitch = dive ? -1.8f : 0;   // the dive: nose down
  m.ball(V(0, 0, Z), V(2.0f, 3.2f, 2.0f), red, 0);                                             // body
  m.ball(V(0, -2.8f, Z + 1.6f + pitch), V(1.6f, 1.7f, 1.6f), red, 0);                          // head
  for (int sd = -1; sd <= 1; sd += 2) {
    m.ball(V(sd * 0.9f, -3.6f, Z + 1.9f + pitch), V(0.6f, 0.6f, 0.7f), face, 0);               // the pale face
    m.ball(V(sd * 1.1f, -3.8f, Z + 2.1f + pitch), V(0.25f, 0.25f, 0.25f), dk, 0);              // eye
  }
  m.limb({ V(0, -4.1f, Z + 1.8f + pitch), V(0, -5.0f, Z + 1.3f + pitch), V(0, -5.1f, Z + 0.5f + pitch) }, 0.6f, 0.2f, beak, 0);   // the hooked beak
  m.cone(V(0, 2.4f, Z - 0.2f), V(0, 7.8f, Z - 1.4f - pitch * 0.5f), 0.9f, 0.4f, blue, 0);     // the long tail
  m.cone(V(0, 2.4f, Z + 0.1f), V(0, 5.0f, Z - 0.4f), 1.0f, 0.5f, red, 0);
  // the wings: three feathers each (scarlet, gold, blue), fanning; beating, swept back in the dive
  for (int sd = -1; sd <= 1; sd += 2) {
    const Vector3 sh = V(sd * 1.6f, -0.8f, Z + 0.9f);
    for (int k = 0; k < 3; k++) {
      const float span = tuck ? 2.0f : dive ? 3.2f : 5.4f - k * 0.5f;
      const float up = tuck ? 0 : dive ? 0.6f : flap * 3.6f;
      const Vector3 tip = V(sh.x + sd * span * (dive ? 0.6f : 1.0f), sh.y + 1.2f + k * 1.6f + (dive ? 2.4f : 0), sh.z + up - k * 0.2f);
      const Vector3 mid = V((sh.x + tip.x) / 2, (sh.y + tip.y) / 2, (sh.z + tip.z) / 2 + 0.3f);
      m.cone(sh, mid, 1.0f, 0.8f, red, 0);
      m.cone(mid, tip, 0.8f, 0.35f, k == 0 ? gold : blue, 0);
    }
  }
  m.ball(V(0, 0.6f, Z - 2.0f), V(0.5f, 0.5f, 0.4f), dk, 0);                                    // tucked feet
  m.height = Z + 6; m.light = V(0, 0, Z);
}

// ---- Pebble, Gorran's armadillo: a banded shell of warm stone-brown, a pale snout, tall ears, a
// little red kerchief. Curled (frame 9) he is a banded ball.
void armadillo(Model& m, int f) {
  const PPose p = petPose(f);
  Mat sm; sm.ramp = ramp(rgb(0x8e7a62));
  const Color band = pix::rgba(rgb(0x6a5644)), rim = pix::rgba(rgb(0xb8a07e));
  sm.paint = [band, rim](const pix3::Hit& h, int&, Color& col, Color&) {                       // the bands, pale-rimmed
    const float a = std::atan2(h.p.z - 2.0f, h.p.y) * 3.2f + 20;
    const float fr = a - std::floor(a);
    if (((int)std::floor(a)) % 2 == 0) col = band; else if (fr < 0.22f) col = rim; };
  const int shell = m.mat(sm), skin = m.mat(ramp(rgb(0xc8a488))), dk = m.mat(ramp(rgb(0x2a1e18))), kerchief = m.mat(ramp(rgb(0xb84a3a)), 0.03f);
  if (p.act == 4) {   // curled
    m.ball(V(0, 0, 3.8f), V(3.9f, 4.0f, 3.8f), shell, 0);
    m.cone(V(0, -2.6f, 4.8f), V(0, -3.6f, 3.8f), 1.2f, 0.9f, kerchief, 0);                    // the kerchief peeping out
    m.ball(V(0, -3.0f, 1.6f), V(1.2f, 0.9f, 1.0f), skin, 0);                                    // the snout tucked in
    m.height = 9; m.light = V(0, 0, 4);
    return;
  }
  const float H = 4.6f, L = p.lean * 0.6f, z = H - p.crouch * 0.5f + p.bob * 0.5f + p.breathe * 0.3f;
  PPose q = p; q.stride *= 0.6f; q.lift *= 0.6f;
  legs4(m, H, -2.8f, 2.8f, 2.0f, q, 0.9f, skin, dk, 0.6f);
  m.ball(V(0, 0.6f + L * 0.4f, z + 0.9f), V(3.8f, 5.4f, 3.9f), shell, 0);                        // the shell, high-domed
  const float hy = -6.4f + L, hz = z + 0.2f + p.head * 0.8f;
  m.ball(V(0, hy, hz), V(1.4f, 1.6f, 1.35f), skin, 0);                                          // head
  m.cone(V(0, hy - 1.0f, hz - 0.2f), V(0, hy - 3.6f, hz - 0.8f), 0.9f, 0.35f, skin, 0);          // the long snout
  m.ball(V(0, hy - 3.7f, hz - 0.8f), V(0.35f, 0.3f, 0.3f), dk, 0);
  for (int sd = -1; sd <= 1; sd += 2) {
    m.cone(V(sd * 0.9f, hy + 0.4f, hz + 1.0f), V(sd * 1.3f, hy + 0.8f, hz + 3.0f), 0.55f, 0.2f, skin, 0);   // ears
    m.ball(V(sd * 0.9f, hy - 1.0f, hz + 0.5f), V(0.28f, 0.25f, 0.25f), dk, 0);
  }
  m.cone(V(0, hy + 1.3f, hz - 0.9f), V(0, hy + 1.0f, hz + 0.2f), 1.75f, 1.6f, kerchief, 0);     // the kerchief at his neck
  m.cone(V(0, hy + 0.2f, hz - 1.0f), V(0, hy - 0.6f, hz - 2.6f), 1.3f, 0.2f, kerchief, 0);     // its point
  m.cone(V(0, 5.4f + L * 0.4f, z - 0.4f), V(0, 9.4f, 0.8f), 0.9f, 0.3f, shell, 0);              // tail
  m.height = 10; m.light = V(0, 0, 5);
}

} // namespace

Sheet heroSheet(int hero, Vector3 sun, int dirs, bool aide) {
  struct NoSnow { int was = snow; NoSnow() { snow = 0; } ~NoSnow() { snow = was; } } noSnow;
  return make(0x4E50 + hero + (aide ? 16 : 0), HERO_FRAMES, [&](Model& m, Rng&, int f, int) {
    switch (hero) { case HERO_CORVIN: corvin(m, f, aide); break; case HERO_OTTILIE: ottilie(m, f, aide); break; case HERO_GORRAN: gorran(m, f, aide); break; default: maren(m, f, aide); }
    m.smooth = true;
  }, sun, dirs, HERO_SIZE);
}

// The companion's emblem: a flat, softly lit symbol drawn from smooth shapes (no eyes), in a round
// -1..1 square, y down. Returns the colour at (u, v); `pix` is one output pixel in those units.
namespace {
float sdCircle(float u, float v, float cx, float cy, float r) { return std::hypot(u - cx, v - cy) - r; }
float sdEllipse(float u, float v, float cx, float cy, float rx, float ry) { const float k = std::hypot((u - cx) / rx, (v - cy) / ry); return (k - 1) * std::min(rx, ry); }
float sdPoly(float u, float v, std::initializer_list<Vector2> pts) {   // any simple polygon
  std::vector<Vector2> P(pts);
  float d = 1e9f; bool in = false;
  for (size_t i = 0, j = P.size() - 1; i < P.size(); j = i++) {
    const Vector2 e = { P[j].x - P[i].x, P[j].y - P[i].y }, w = { u - P[i].x, v - P[i].y };
    const float t = std::clamp((w.x * e.x + w.y * e.y) / (e.x * e.x + e.y * e.y), 0.0f, 1.0f);
    d = std::min(d, std::hypot(w.x - e.x * t, w.y - e.y * t));
    if (((P[i].y > v) != (P[j].y > v)) && (u < (P[j].x - P[i].x) * (v - P[i].y) / (P[j].y - P[i].y) + P[i].x)) in = !in;
  }
  return in ? -d : d;
}
}

Color petEmblem(int hero, float u, float v, float pix) {
  float r = 0, g = 0, b = 0, a = 0;
  auto lay = [&](float d, Color c) {   // a layer over what is below, its edge anti-aliased; lit from above
    const float cov = std::clamp(0.5f - d / pix, 0.0f, 1.0f);
    if (cov <= 0) return;
    const float l = 1.08f - 0.22f * (v + 1) * 0.5f;
    r = r * (1 - cov) + c.r * l * cov; g = g * (1 - cov) + c.g * l * cov; b = b * (1 - cov) + c.b * l * cov; a = a * (1 - cov) + cov;
  };
  if (hero == HERO_CORVIN) {   // the wolf: a grey head, ears up, a pale muzzle
    lay(sdPoly(u, v, { { -0.5f, -0.05f }, { -0.42f, -0.62f }, { -0.12f, -0.3f } }) - 0.03f, { 128, 132, 144, 255 });
    lay(sdPoly(u, v, { { 0.5f, -0.05f }, { 0.42f, -0.62f }, { 0.12f, -0.3f } }) - 0.03f, { 128, 132, 144, 255 });
    lay(sdPoly(u, v, { { -0.38f, -0.12f }, { -0.36f, -0.45f }, { -0.2f, -0.27f } }), { 80, 74, 80, 255 });
    lay(sdPoly(u, v, { { 0.38f, -0.12f }, { 0.36f, -0.45f }, { 0.2f, -0.27f } }), { 80, 74, 80, 255 });
    lay(sdPoly(u, v, { { -0.48f, -0.2f }, { 0, -0.36f }, { 0.48f, -0.2f }, { 0.36f, 0.18f }, { 0, 0.58f }, { -0.36f, 0.18f } }) - 0.06f, { 168, 172, 184, 255 });
    lay(sdPoly(u, v, { { -0.17f, 0.02f }, { 0.17f, 0.02f }, { 0.1f, 0.4f }, { 0, 0.54f }, { -0.1f, 0.4f } }) - 0.04f, { 230, 224, 212, 255 });
    lay(sdPoly(u, v, { { -0.36f, 0.2f }, { -0.18f, 0.12f }, { -0.12f, 0.4f } }) - 0.02f, { 230, 224, 212, 255 });   // cheek ruffs
    lay(sdPoly(u, v, { { 0.36f, 0.2f }, { 0.18f, 0.12f }, { 0.12f, 0.4f } }) - 0.02f, { 230, 224, 212, 255 });
    lay(sdEllipse(u, v, 0, 0.5f, 0.08f, 0.055f), { 44, 36, 40, 255 });
    lay(sdPoly(u, v, { { -0.16f, -0.08f }, { -0.06f, -0.06f }, { -0.1f, -0.03f } }) - 0.01f, { 96, 96, 108, 255 });  // the brow marks
    lay(sdPoly(u, v, { { 0.16f, -0.08f }, { 0.06f, -0.06f }, { 0.1f, -0.03f } }) - 0.01f, { 96, 96, 108, 255 });
  } else if (hero == HERO_OTTILIE) {   // the parrot: a red head in profile, a pale cheek, a hooked beak
    lay(sdEllipse(u, v, -0.1f, 0.42f, 0.42f, 0.2f), { 56, 104, 196, 255 });                        // the wing's top
    lay(sdEllipse(u, v, -0.1f, 0.32f, 0.38f, 0.07f), { 240, 196, 70, 255 });
    lay(sdCircle(u, v, -0.06f, -0.04f, 0.38f), { 206, 58, 48, 255 });
    lay(sdPoly(u, v, { { -0.3f, -0.36f }, { -0.18f, -0.62f }, { -0.06f, -0.38f } }) - 0.02f, { 226, 80, 56, 255 });   // a crest feather
    lay(sdEllipse(u, v, 0.1f, 0.0f, 0.17f, 0.15f), { 242, 236, 224, 255 });
    lay(sdPoly(u, v, { { 0.22f, -0.16f }, { 0.48f, -0.08f }, { 0.56f, 0.12f }, { 0.44f, 0.3f }, { 0.4f, 0.12f }, { 0.24f, 0.12f } }) - 0.02f, { 238, 204, 120, 255 });
    lay(sdPoly(u, v, { { 0.24f, 0.08f }, { 0.4f, 0.1f }, { 0.36f, 0.2f }, { 0.24f, 0.18f } }), { 80, 66, 60, 255 });   // the lower beak
  } else if (hero == HERO_GORRAN) {   // the armadillo: a banded shell, a small head and ears
    lay(sdEllipse(u, v, -0.5f, 0.22f, 0.2f, 0.16f), { 204, 166, 136, 255 });                        // its head
    lay(sdPoly(u, v, { { -0.62f, 0.2f }, { -0.82f, 0.32f }, { -0.6f, 0.34f } }) - 0.03f, { 204, 166, 136, 255 });   // snout
    lay(sdEllipse(u, v, -0.46f, 0.04f, 0.05f, 0.1f), { 186, 146, 120, 255 });                       // an ear
    lay(sdPoly(u, v, { { 0.5f, 0.3f }, { 0.78f, 0.42f }, { 0.48f, 0.4f } }) - 0.02f, { 150, 118, 96, 255 });   // tail
    const float dome = std::max(sdEllipse(u, v, 0.02f, 0.28f, 0.56f, 0.56f), v - 0.36f);
    lay(dome, { 150, 116, 92, 255 });
    for (int k = -2; k <= 2; k++) lay(std::max(dome + 0.04f, std::fabs(u - 0.02f - k * 0.19f) - 0.025f), { 104, 76, 62, 255 });   // the bands
    lay(sdEllipse(u, v, -0.15f, 0.36f, 0.32f, 0.05f), { 184, 64, 52, 255 });                        // the kerchief
  } else {   // the lion: a full mane of locks, a golden face, a pale muzzle
    float mane = sdCircle(u, v, 0, 0.02f, 0.56f);
    for (int k = 0; k < 12; k++) { const float an = k * 6.2831853f / 12; mane = std::min(mane, sdCircle(u, v, std::cos(an) * 0.6f, 0.02f + std::sin(an) * 0.6f, 0.2f)); }
    lay(mane, { 176, 92, 40, 255 });
    lay(sdCircle(u, v, 0, 0.02f, 0.48f), { 204, 118, 50, 255 });
    lay(sdCircle(u, v, -0.25f, -0.28f, 0.1f), { 232, 176, 92, 255 });
    lay(sdCircle(u, v, 0.25f, -0.28f, 0.1f), { 232, 176, 92, 255 });
    lay(sdCircle(u, v, -0.25f, -0.28f, 0.05f), { 150, 84, 46, 255 });
    lay(sdCircle(u, v, 0.25f, -0.28f, 0.05f), { 150, 84, 46, 255 });
    lay(sdEllipse(u, v, 0, 0.06f, 0.3f, 0.34f), { 236, 186, 100, 255 });
    lay(sdPoly(u, v, { { -0.16f, -0.08f }, { -0.05f, -0.05f }, { -0.1f, -0.02f } }) - 0.01f, { 176, 108, 52, 255 });  // brow marks
    lay(sdPoly(u, v, { { 0.16f, -0.08f }, { 0.05f, -0.05f }, { 0.1f, -0.02f } }) - 0.01f, { 176, 108, 52, 255 });
    lay(std::min(sdCircle(u, v, -0.08f, 0.2f, 0.1f), sdCircle(u, v, 0.08f, 0.2f, 0.1f)), { 250, 228, 184, 255 });
    lay(sdPoly(u, v, { { -0.08f, 0.07f }, { 0.08f, 0.07f }, { 0, 0.16f } }) - 0.02f, { 96, 54, 44, 255 });   // the nose
  }
  if (a > 0) { r /= a; g /= a; b /= a; }   // straight colour (the layers accumulate premultiplied)
  return { (unsigned char)std::clamp(r, 0.0f, 255.0f), (unsigned char)std::clamp(g, 0.0f, 255.0f), (unsigned char)std::clamp(b, 0.0f, 255.0f), (unsigned char)(255 * a) };
}

Image petPortrait(int hero, int px) {
  Image out = GenImageColor(px, px, BLANK);
  Color* o = (Color*)out.data;
  const float R = px / 2.0f;
  for (int y = 0; y < px; y++)
    for (int x = 0; x < px; x++) {
      const float dx = x + 0.5f - R, dy = y + 0.5f - R, d = std::sqrt(dx * dx + dy * dy);
      const float edge = std::clamp(R - d, 0.0f, 1.0f);
      if (edge <= 0) continue;
      // a cool slate ground, lit from the upper left and deepening to the rim; the emblem on it
      const float u = std::clamp((dx * 0.5f + dy) / (2 * R) + 0.5f, 0.0f, 1.0f), v = d / R;
      float br = 70 - 30 * u - 16 * v * v, bg = 84 - 34 * u - 18 * v * v, bb = 92 - 30 * u - 16 * v * v;
      const Color c = petEmblem(hero, (x + 0.5f) / R - 1, (y + 0.5f) / R - 1, 1.0f / R);
      const float a = c.a / 255.0f;
      br = br * (1 - a) + c.r * a; bg = bg * (1 - a) + c.g * a; bb = bb * (1 - a) + c.b * a;
      o[y * px + x] = { (unsigned char)std::clamp(br, 0.0f, 255.0f), (unsigned char)std::clamp(bg, 0.0f, 255.0f), (unsigned char)std::clamp(bb, 0.0f, 255.0f), (unsigned char)(255 * edge) };
    }
  return out;
}

Sheet petSheet(int hero, Vector3 sun, int dirs) {
  struct NoSnow { int was = snow; NoSnow() { snow = 0; } ~NoSnow() { snow = was; } } noSnow;
  return make(0x9E70 + hero, PET_FRAMES, [&](Model& m, Rng&, int f, int) {
    switch (hero) { case HERO_CORVIN: wolfPet(m, f); break; case HERO_OTTILIE: parrot(m, f); break; case HERO_GORRAN: armadillo(m, f); break; default: lion(m, f); }
    const float sc = hero == HERO_MAREN ? 0.8f : hero == HERO_CORVIN ? 0.84f : hero == HERO_GORRAN ? 1.1f : 1.0f;   // sized beside the heroes
    for (Prim& q : m.prims) { q.a = Vector3Scale(q.a, sc); q.b = Vector3Scale(q.b, sc); q.r = Vector3Scale(q.r, sc); }
    m.height *= sc; m.light = Vector3Scale(m.light, sc);
    m.smooth = true; m.blend = 1.6f;
  }, sun, dirs, HERO_SIZE);
}

HeroArt makeHeroArt(Atlas& at, Vector3 sun) {
  HeroArt a;
  for (int h = 0; h < HEROES; h++) {
    a.first[h] = addSheet(at, heroSheet(h, sun));
    a.aide[h] = addSheet(at, heroSheet(h, sun, pix3::DIRS, true));
    a.pet[h] = addSheet(at, petSheet(h, sun));
  }
  a.ok = true;
  return a;
}

int exportHeroSheets(const char* dir) {
  const Vector3 sun = Vector3Normalize({ -0.5f, -0.6f, 0.8f });
  const int DIRSHOW[4] = { 0, 2, 4, 12 };
  const int S = HERO_SIZE, cols = HERO_FRAMES, rows = HEROES * 4;
  Image out = GenImageColor(cols * S, rows * S, { 70, 86, 58, 255 });
  for (int h = 0; h < HEROES; h++) {
    Sheet sh = heroSheet(h, sun);
    for (int di = 0; di < 4; di++)
      for (int f = 0; f < HERO_FRAMES; f++) {
        const pix::Frame& fr = sh.dirs[DIRSHOW[di]].frames[f];
        for (int y = 0; y < fr.h; y++) for (int x = 0; x < fr.w; x++) { Color c = fr.col[fr.idx(x, y)]; if (c.a) ImageDrawPixel(&out, f * S + x, (h * 4 + di) * S + y, c); }
      }
  }
  for (int h = 0; h < HEROES; h++) {   // one full sheet per hero (transparent): a row per direction, a column per frame
    Sheet sh = heroSheet(h, sun);
    const int S = sh.dirs[0].frames[0].w;   // the frame (64 texels x the art detail)
    Image full = GenImageColor(HERO_FRAMES * S, 16 * S, BLANK);
    for (int dd = 0; dd < 16; dd++)
      for (int f = 0; f < HERO_FRAMES; f++) {
        const pix::Frame& fr = sh.dirs[dd].frames[f];
        for (int y = 0; y < fr.h; y++) for (int x = 0; x < fr.w; x++) { Color c = fr.col[fr.idx(x, y)]; if (c.a) ImageDrawPixel(&full, f * S + x, dd * S + y, c); }
      }
    ExportImage(full, TextFormat("%s/hero_%d.png", dir, h));
    UnloadImage(full);
  }
  Image big = ImageCopy(out); ImageResizeNN(&big, out.width * 3, out.height * 3);
  ExportImage(big, (std::string(dir) + "/heroes.png").c_str());
  UnloadImage(out); UnloadImage(big);
  {   // the assistants and the companions: per hero, its assistant (4 directions) then its animal
    Image cp = GenImageColor(cols * S, rows * 2 * S, { 70, 86, 58, 255 });
    for (int h = 0; h < HEROES; h++) {
      Sheet sa = heroSheet(h, sun, pix3::DIRS, true), sp = petSheet(h, sun);
      for (int di = 0; di < 4; di++) {
        for (int f = 0; f < HERO_FRAMES; f++) { const pix::Frame& fr = sa.dirs[DIRSHOW[di]].frames[f]; for (int y = 0; y < fr.h; y++) for (int x = 0; x < fr.w; x++) { Color c = fr.col[fr.idx(x, y)]; if (c.a) ImageDrawPixel(&cp, f * S + x, (h * 8 + di) * S + y, c); } }
        for (int f = 0; f < PET_FRAMES; f++) { const pix::Frame& fr = sp.dirs[DIRSHOW[di]].frames[f]; for (int y = 0; y < fr.h; y++) for (int x = 0; x < fr.w; x++) { Color c = fr.col[fr.idx(x, y)]; if (c.a) ImageDrawPixel(&cp, f * S + x, (h * 8 + 4 + di) * S + y, c); } }
      }
    }
    Image cb = ImageCopy(cp); ImageResizeNN(&cb, cp.width * 2, cp.height * 2);
    ExportImage(cb, (std::string(dir) + "/companions.png").c_str());
    UnloadImage(cp); UnloadImage(cb);
  }
  return 0;
}

} // namespace ew
