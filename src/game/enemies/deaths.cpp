#include "game/enemies/death_sheets.h"
#include "game/enemies/deaths.h"
#include "engine/render/renderer.h"
#include "game/fx/particles.h"
#include "game/world/world_view.h"
#include "game/world/map.h"
#include "raymath.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace ew {
constexpr float PLAY_END = 2.6f;   // a baked death: 0.57 s of frames, a rest, then it fades into the ground

namespace {
constexpr float G = 520;            // gravity, world px / s²
constexpr int MAX_PIECES = 9000;    // all bodies together (past it, new bodies break coarser)
enum Mat { INK, FLESH, PLANT, BONE, SPIRIT, SLIME };

Mat matOf(EnemyKind k) {
  switch (k) {
    case EnemyKind::Husk: case EnemyKind::ElderBramble: return PLANT;
    case EnemyKind::Thornboar: case EnemyKind::Goblin: case EnemyKind::Wolf: case EnemyKind::Mongoose: case EnemyKind::Bat: return FLESH;
    case EnemyKind::BogHopper: case EnemyKind::InkSlime: case EnemyKind::Inklet: return SLIME;
    case EnemyKind::Bonewalker: return BONE;
    case EnemyKind::Ifrit: case EnemyKind::AzureIfrit: return SPIRIT;
    case EnemyKind::Magus: case EnemyKind::UmbralMagus: case EnemyKind::Shinobi: case EnemyKind::CrimsonShinobi:
    case EnemyKind::Rakshasa: case EnemyKind::WhiteRakshasa: case EnemyKind::Nehebkau: case EnemyKind::BloodNehebkau:
    case EnemyKind::Yogi: case EnemyKind::EmberYogi: return FLESH;
    case EnemyKind::Shade: case EnemyKind::Voidray: case EnemyKind::Elf: return SPIRIT;
    default: return INK;   // Gloamling, Skitterling, HollowHound, Duskmoth
  }
}
float ease(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3 - 2 * x); }
float sat(float x) { return std::clamp(x, 0.0f, 1.0f); }
Color mix(Color a, Color b, float t) {
  t = sat(t);
  return { (unsigned char)(a.r + (b.r - a.r) * t), (unsigned char)(a.g + (b.g - a.g) * t), (unsigned char)(a.b + (b.b - a.b) * t), (unsigned char)(a.a + (b.a - a.a) * t) };
}
}

const char* deathName(Death d) {
  static const char* N[] = { "Topple", "Slice", "Crush", "Splat", "Crumble", "Melt", "Explode", "Burn", "Disintegrate" };
  return N[std::clamp((int)d, 0, (int)Death::COUNT - 1)];
}

Death deathOf(EnemyKind k, Hit h) {
  //                         Pierce          Slash          Blunt           Blast           Fire         Shock
  static const Death T[6][6] = {
    /* INK    */ { Death::Melt,         Death::Slice,        Death::Splat,        Death::Explode,      Death::Burn, Death::Disintegrate },
    /* FLESH  */ { Death::Topple,       Death::Slice,        Death::Crush,        Death::Explode,      Death::Burn, Death::Burn },
    /* PLANT  */ { Death::Topple,       Death::Slice,        Death::Crumble,      Death::Explode,      Death::Burn, Death::Burn },
    /* BONE   */ { Death::Crumble,      Death::Crumble,      Death::Crumble,      Death::Explode,      Death::Burn, Death::Crumble },
    /* SPIRIT */ { Death::Disintegrate, Death::Disintegrate, Death::Disintegrate, Death::Disintegrate, Death::Burn, Death::Disintegrate },
    /* SLIME  */ { Death::Splat,        Death::Splat,        Death::Splat,        Death::Explode,      Death::Burn, Death::Disintegrate },
  };
  const Death d = T[matOf(k)][std::clamp((int)h, 0, 5)];
  if (enemyDef(k).flying && d != Death::Burn && d != Death::Disintegrate && d != Death::Explode)   // flyers fall, then break where they land
    return matOf(k) == FLESH ? Death::Crush : matOf(k) == SPIRIT ? Death::Disintegrate : Death::Crumble;
  return d;
}

int Deaths::pieces() const { int n = 0; for (const Body& b : bodies) n += (int)b.bits.size(); return n; }

// ---------------------------------------------------------------- birth: the body broken into its pixels

void Deaths::spawn(EnemyKind kind, int sprite, Vector2 pos, float alt, Hit hit, Vector2 dir, float scorch, int fall, int cut) {
  if (!atlas || sprite <= 0) return;
  const EnemyDef& d = enemyDef(kind);
  static const char* force = std::getenv("EW_DEATH");   // dev: "fall" or "cut" for every death (captures)
  if (force && (fall > 0 || cut > 0)) { const bool c = !std::strcmp(force, "cut") && cut > 0; played.push_back({ c ? cut : fall, pos, alt, 0, c }); return; }
  if (const Death st = deathOf(kind, hit); (st == Death::Crush && fall > 0) || (st == Death::Slice && cut > 0)) {   // the baked sheet: falls over, or cut in two
    played.push_back({ st == Death::Slice ? cut : fall, pos, alt, 0, st == Death::Slice });
    if (fx) fx->gush(pos, alt, fluidOf(kind), d.size * 0.25f);
    return;
  }
  const Sprite& sp = (*atlas)[sprite];
  Body b;
  b.kind = kind; b.hit = hit; b.sprite = sprite; b.fluid = fluidOf(kind);
  b.style = deathOf(kind, hit);
  b.pos = pos; b.boss = d.size >= 128; b.k = b.boss ? 1.5f : 1.0f;
  b.flyer = d.flying; b.R = d.radius;
  const float dl = std::sqrt(dir.x * dir.x + dir.y * dir.y);
  b.dir = dl > 1e-3f ? Vector2{ dir.x / dl, dir.y / dl } : Vector2{ rnd() < 0.5f ? -1.0f : 1.0f, 0 };
  b.sideSign = std::abs(b.dir.x) > 0.15f ? (b.dir.x > 0 ? 1.0f : -1.0f) : (rnd() < 0.5f ? -1.0f : 1.0f);
  // the seam's colour: fire, lightning, or the creature's own light
  if (hit == Hit::Fire) b.edge = { 255, 140, 50, 255 };
  else if (hit == Hit::Shock) b.edge = { 160, 210, 255, 255 };
  else if (kind == EnemyKind::Elf) b.edge = { 210, 255, 190, 255 };
  else if (kind == EnemyKind::Shade) b.edge = { 200, 205, 230, 255 };
  else if (kind == EnemyKind::Voidray) b.edge = { 175, 120, 255, 255 };
  else if (hit == Hit::Blast) b.edge = { 255, 226, 170, 255 };
  else b.edge = { 196, 150, 255, 255 };
  // break the sprite into pieces of cs × cs texels (only the solid ones)
  int cs = d.size >= 128 ? 4 : d.size >= 64 ? 3 : 2;
  if (pieces() > MAX_PIECES) cs *= 2;
  const int W = (int)sp.src.width, Hh = (int)sp.src.height;
  float top = 1;
  for (int y = 0; y < Hh; y += cs)
    for (int x = 0; x < W; x += cs) {
      const int w = std::min(cs, W - x), h = std::min(cs, Hh - y);
      int solid = 0;
      for (int yy = 0; yy < h; yy++) for (int xx = 0; xx < w; xx++) if (atlas->alphaAt(sprite, x + xx, y + yy) > 110) solid++;
      if (solid * 5 < w * h * 2) continue;   // under 40% solid: air
      Bit q;
      q.sx = (uint8_t)x; q.sy = (uint8_t)y; q.w = (uint8_t)w; q.h = (uint8_t)h;
      q.ox = (x + w * 0.5f - sp.pivot.x) * sp.texel;
      q.oz = (sp.pivot.y - (y + h * 0.5f)) * sp.texel;
      q.noise = rnd();
      q.charred = std::min(0.7f, scorch * 2);
      top = std::max(top, q.oz);
      b.bits.push_back(q);
    }
  if (b.bits.empty()) return;
  b.H = top;
  for (Bit& q : b.bits) q.hn = sat(q.oz / b.H);
  for (Piece& p : b.pc) { p.x = pos.x; p.y = pos.y; p.z = alt; }
  if (b.flyer && alt > 2) {
    if (b.style == Death::Burn || b.style == Death::Disintegrate) { b.pc[0].vz = -22; b.pc[0].spin = rr(-0.6f, 0.6f); }   // taken in the air, drifting down
    else if (b.style != Death::Explode) {   // it falls, tumbling, and breaks where it lands
      b.falling = true;
      Piece& p = b.pc[0];
      p.pz = b.H * 0.5f; p.z = alt + p.pz; p.vx = b.dir.x * 30; p.vy = b.dir.y * 15; p.vz = 30; p.spin = rr(-6, 6);
    }
  }
  bodies.push_back(std::move(b));
}

Vector3 Deaths::at(const Piece& p, float ox, float oz, float* rot) const {
  const float lx = ox * p.sqx - p.px, lu = oz * p.sqz - p.pz;
  const float c = std::cos(p.rot), s = std::sin(p.rot);
  const float dx = lx * c + lu * s, dy = lx * s - lu * c;   // (lx, -lu) turned by rot (screen: y down)
  if (rot) *rot = p.rot;
  return { p.x + dx, p.y, p.z - dy };
}

int Deaths::shatter(Body& b, int from, int n, float jag) {
  std::vector<int> idx;
  for (int i = 0; i < (int)b.bits.size(); i++) if (b.bits[i].state == 0 && b.bits[i].piece == from) idx.push_back(i);
  const int base = (int)b.pc.size();
  if (idx.empty()) return base;
  n = std::clamp(n, 1, (int)idx.size());
  // seeds spread out: each next one the farthest of a few random picks from those already chosen
  std::vector<Vector2> sd;
  sd.push_back({ b.bits[idx[(int)(rnd() * idx.size()) % idx.size()]].ox, b.bits[idx[0]].oz });
  sd[0].y = b.bits[idx[(int)(rnd() * idx.size()) % idx.size()]].oz;
  while ((int)sd.size() < n) {
    Vector2 best{}; float bd = -1;
    for (int t = 0; t < 6; t++) {
      const Bit& q = b.bits[idx[(int)(rnd() * idx.size()) % idx.size()]];
      float m = 1e9f;
      for (const Vector2& v : sd) m = std::min(m, (q.ox - v.x) * (q.ox - v.x) + (q.oz - v.y) * (q.oz - v.y));
      if (m > bd) { bd = m; best = { q.ox, q.oz }; }
    }
    sd.push_back(best);
  }
  const Piece par = b.pc[from];
  b.pc.resize(base + n);
  std::vector<float> sx(n, 0), sz(n, 0); std::vector<int> cnt(n, 0);
  for (int i : idx) {   // nearest seed, the distance roughened per bit: ragged, splintered edges
    Bit& q = b.bits[i];
    int best = 0; float bd = 1e18f;
    for (int s = 0; s < n; s++) {
      const float d = ((q.ox - sd[s].x) * (q.ox - sd[s].x) + (q.oz - sd[s].y) * (q.oz - sd[s].y)) * (1 + jag * 1.1f * (q.noise - 0.5f));
      if (d < bd) { bd = d; best = s; }
    }
    q.piece = (uint16_t)(base + best); sx[best] += q.ox; sz[best] += q.oz; cnt[best]++;
  }
  for (int s = 0; s < n; s++) {
    Piece& p = b.pc[base + s];
    p = par; p.free = cnt[s] > 0; p.down = false; p.delay = p.restT = 0;
    if (!cnt[s]) continue;
    p.cx = sx[s] / cnt[s]; p.cz = sz[s] / cnt[s];
    p.px = p.cx * par.sqx; p.pz = p.cz * par.sqz;
    const Vector3 w = at(par, p.cx, p.cz, nullptr);
    p.x = w.x; p.y = w.y; p.z = w.z; p.rad = 1;
  }
  for (int i : idx) { const Bit& q = b.bits[i]; Piece& p = b.pc[q.piece]; p.rad = std::max(p.rad, std::sqrt((q.ox - p.cx) * (q.ox - p.cx) + (q.oz - p.cz) * (q.oz - p.cz)) * std::max(par.sqx, par.sqz)); }
  return base;
}

float Deaths::restFor(const Body& b) {
  const bool bone = b.kind == EnemyKind::Bonewalker;
  return (b.style == Death::Crumble ? (bone ? 1.3f : 0.9f) : b.style == Death::Explode ? 0.7f
        : b.style == Death::Topple || b.style == Death::Melt ? 0.5f : 0.75f) * b.k;
}

void Deaths::release(Body& b, Bit& q, float vx, float vy, float vz, float spin, bool mote, float life) {
  float r = 0;
  const Vector3 w = placed(b, q, &r);
  q.x = w.x; q.y = w.y; q.z = std::max(0.0f, w.z);
  q.rot = r;
  const Piece& p = b.pc[q.piece];
  q.vx = vx + p.vx; q.vy = vy + p.vy; q.vz = vz + p.vz;
  q.rot = 0; q.spin = 0; (void)spin;   // single cells stay on the pixel grid: crisp debris, not spinning confetti
  q.mote = mote; q.life = life; q.t = 0;
  q.state = 1;
}

// ---------------------------------------------------------------- the styles: how each begins

void Deaths::start(Body& b) {
  b.started = true; b.t = 0;
  const float k = b.k;
  Particles* f = fx;
  const Vector2 at = { b.pc[0].x, b.pc[0].y };
  const float z0 = b.flyer ? 0 : b.pc[0].z;
  switch (b.style) {
    case Death::Topple:
      if (f) f->impact(b.hit, at, z0 + b.H * 0.5f, b.dir, b.fluid, 6, b.R, b.H);
      break;
    case Death::Slice: {   // the cut: a line across the body, sloped with the blow
      b.cut = std::clamp(-b.dir.y * 0.5f + rr(-0.45f, 0.45f), -0.6f, 0.6f);
      b.cutY = b.H * rr(0.42f, 0.6f);
      float cx = 0, cz = 0; int n = 0;
      const float edge = 2.2f * (b.boss ? 4 : 2) * 0.5f;
      for (Bit& q : b.bits) {
        const float line = b.cutY + b.cut * q.ox;
        if (q.oz > line) { q.piece = 1; cx += q.ox; cz += q.oz; n++; }
        if (std::abs(q.oz - line) < edge * 1.5f) q.wet = 0.85f;   // the wound along the cut
      }
      if (n == 0) { b.style = Death::Topple; break; }
      Piece& t = b.pc[1];
      t.px = cx / n; t.pz = cz / n; t.x = at.x + t.px; t.y = at.y; t.z = z0 + t.pz;
      const float slide = std::abs(b.cut) > 0.12f ? (b.cut > 0 ? -1.0f : 1.0f) : b.sideSign;   // down the cut
      t.vx = slide * rr(26, 44); t.vy = rr(-8, 8); t.vz = 12; t.spin = slide * rr(1.6f, 2.8f); b.sideSign = slide;
      if (f) {
        f->impact(Hit::Slash, { at.x, at.y }, z0 + b.cutY, b.dir, b.fluid, 10, b.R, b.H);
        f->gush(at, z0 + b.cutY, b.fluid, b.R * 0.8f);
      }
      break;
    }
    case Death::Crush: case Death::Splat: case Death::Melt:
      if (f && b.style == Death::Melt) f->gush(at, 1, b.fluid, b.R * 1.3f * k);
      if (f && b.style == Death::Crush) f->impact(Hit::Blunt, at, z0 + b.H * 0.4f, b.dir, b.fluid, 10, b.R, b.H);
      break;
    case Death::Crumble: {
      const bool bone = matOf(b.kind) == BONE;
      int n = 0; float cx = 0, cz = 0;
      if (bone) for (Bit& q : b.bits) if (q.hn > 0.8f) { q.piece = 1; cx += q.ox; cz += q.oz; n++; }   // the skull: it rolls away
      if (n) {
        Piece& s = b.pc[1];
        s.px = cx / n; s.pz = cz / n; s.x = at.x + s.px; s.y = at.y; s.z = z0 + s.pz;
      }
      for (Bit& q : b.bits) q.delay = (q.piece ? 0.1f : 0) + q.noise * 0.14f * k + (1 - q.hn) * 0.04f;
      if (f) f->dustRing(at, b.R + 4, false);
      break;
    }
    case Death::Explode: {   // jagged shards thrown from the blast's heart, white-hot, shedding sparks of debris
      const float cz = b.H * 0.45f;
      const float pow = std::sqrt(k);
      const int s0 = shatter(b, 0, std::clamp((int)b.bits.size() / 18 + 6, 7, b.boss ? 40 : 26), 0.9f);
      for (int i = s0; i < (int)b.pc.size(); i++) {
        Piece& p = b.pc[i];
        float nx = p.cx, nz = p.cz - cz;
        const float l = std::max(1.0f, std::sqrt(nx * nx + nz * nz)); nx /= l; nz /= l;
        const float sp = rr(28, 75) * pow * (1.3f - 0.5f * sat(p.rad / (b.H * 0.4f)));   // small shards fly further
        p.vx = nx * sp + b.dir.x * rr(20, 60);
        p.vy = rr(-1, 1) * sp * 0.45f + b.dir.y * 30;
        p.vz = std::max(15.0f, nz * sp) + rr(45, 100) * pow;
        p.spin = rr(-9, 9) / std::max(1.0f, p.rad * 0.15f);
      }
      for (Bit& q : b.bits) {
        q.heat = 1 - 0.5f * q.noise;
        if (q.noise < 0.06f) release(b, q, rr(-40, 40), rr(-30, 30), rr(10, 70), rr(-14, 14), false, 0);   // fine debris
      }
      if (f) {
        f->flare(at, z0 + cz, 3, b.R * 1.8f * k);
        f->gush(at, z0 + cz, b.fluid, b.R * 1.6f * k);
        f->dustRing(at, b.R * 2 * k, false);
      }
      break;
    }
    case Death::Burn:
      break;
    case Death::Disintegrate: {   // swept from the side struck: the order each piece goes in
      const float dx = b.dir.x >= 0 ? 1.0f : -1.0f;
      float lo = 1e9f, hi = -1e9f;
      for (Bit& q : b.bits) { const float p = q.ox * dx - q.oz * 0.35f; lo = std::min(lo, p); hi = std::max(hi, p); }
      for (Bit& q : b.bits) q.delay = sat(((q.ox * dx - q.oz * 0.35f) - lo) / std::max(1.0f, hi - lo)) * 0.72f + q.noise * 0.28f;
      if (f && b.hit == Hit::Shock) f->zap(at, z0 + b.H * 0.5f);
      break;
    }
    default: break;
  }
}

// ---------------------------------------------------------------- the styles: each frame

void Deaths::step(Body& b, float dt) {
  const float k = b.k, t = b.t;
  Particles* f = fx;
  const Mat mat = matOf(b.kind);
  auto once = [&](int bit) { if (b.events & (1 << bit)) return false; b.events |= 1 << bit; return true; };
  auto sinkAll = [&](float from, float spread, int piece) {   // the pieces still on the body settle into the ground and fade
    for (Bit& q : b.bits)
      if (q.state == 0 && (piece < 0 || q.piece == piece) && t >= from + q.noise * spread) {
        release(b, q, rr(-6, 6), rr(-4, 4), rr(-20, 0), 0, false, 0);
        q.vx -= b.pc[q.piece].vx; q.vy -= b.pc[q.piece].vy; q.vz -= b.pc[q.piece].vz;   // no fling: they slump where they are
      }
  };
  Piece& P = b.pc[0];
  switch (b.style) {
    case Death::Topple: {   // tips over like a cut tree, thuds, lies a moment, sinks away
      if (!P.down) {
        if (t < dt * 1.5f) P.spin = b.sideSign * 1.6f / std::sqrt(k);   // the blow starts it over
        P.spin += b.sideSign * (5.0f + std::abs(P.rot) * 14.0f) * dt / std::sqrt(k);
        P.rot += P.spin * dt;
        if (std::abs(P.rot) >= 1.42f) {
          P.rot = 1.42f * b.sideSign; P.down = true; P.spin = 0;
          if (f) {
            const Vector2 fall = { P.x + b.sideSign * b.H * 0.55f, P.y };
            f->dustRing(fall, b.R + 6 * k, false);
            f->gush(fall, 2, b.fluid, b.R * 0.9f * k);
          }
          b.cut = t;   // when it landed
        }
      } else {
        const float lay = t - b.cut;
        if (lay < 0.12f) P.rot = b.sideSign * (1.42f - 0.08f * std::sin(lay / 0.12f * PI));   // a small bounce
        sinkAll(b.cut + 0.5f * k, 0.55f * k, -1);
      }
      break;
    }
    case Death::Slice: {
      Piece& T = b.pc[1];
      if (t > 0.07f) {   // a beat for the cut to read, then the top slides off and falls
        if (!T.down) {
          T.vz -= G * dt * 0.8f; T.x += T.vx * dt; T.y += T.vy * dt; T.z += T.vz * dt; T.rot += T.spin * dt;
          float lowest = 1e9f;
          for (const Bit& q : b.bits) if (q.piece == 1 && q.state == 0) lowest = std::min(lowest, placed(b, q, nullptr).z);
          if (lowest <= 0) {   // it lands and breaks
            T.down = true;
            T.vz = 0;
            const int s0 = shatter(b, 1, std::clamp((int)b.bits.size() / 30 + 3, 4, b.boss ? 16 : 9), 0.8f);
            for (int i = s0; i < (int)b.pc.size(); i++) { Piece& p = b.pc[i]; p.vx = T.vx * 0.35f + rr(-25, 25); p.vy = rr(-15, 15); p.vz = rr(25, 70); p.spin = rr(-5, 5) + T.spin * 0.3f; }
            if (f) { f->gush({ T.x, T.y }, 1, b.fluid, b.R * 0.8f * k); f->dustRing({ T.x, T.y }, b.R, false); }
          }
        }
        if (f && t < 0.7f && std::fmod(t, 0.06f) < dt) f->drip({ P.x + rr(-0.5f, 0.5f) * b.R, P.y }, b.cutY * P.sqz, b.fluid, rnd() < 0.5f);   // the stump bleeds
      }
      if (t > 0.3f * k) { const float e = ease((t - 0.3f * k) / (0.5f * k)); P.sqz = 1 - 0.4f * e; P.rot = -b.sideSign * 0.22f * e; }   // the stump slumps
      sinkAll(0.95f * k, 0.5f * k, 0);
      break;
    }
    case Death::Crush: {   // flattened, then the pieces burst out low and heavy
      const float e = ease(t / 0.11f);
      P.sqz = 1 - 0.72f * e; P.sqx = 1 + 0.5f * e;
      if (t >= 0.11f && once(0)) {   // flattened slabs pushed out low along the ground
        const int s0 = shatter(b, 0, std::clamp((int)b.bits.size() / 36 + 4, 5, b.boss ? 16 : 10), 0.7f);
        for (int i = s0; i < (int)b.pc.size(); i++) {
          Piece& p = b.pc[i];
          const float out = p.cx / std::max(4.0f, b.R);
          p.vx = out * rr(35, 80) * std::sqrt(k) + b.dir.x * rr(10, 35);
          p.vy = rr(-1, 1) * 30 + b.dir.y * 25;
          p.vz = rr(30, 75) * (0.5f + p.cz / b.H);
          p.spin = rr(-5, 5);
        }
        for (Bit& q : b.bits) if (q.state == 0 && q.noise < 0.06f) release(b, q, rr(-50, 50), rr(-30, 30), rr(30, 90), rr(-10, 10), false, 0);
        if (f) { f->gush({ P.x, P.y }, 2, b.fluid, b.R * 1.4f * k); f->dustRing({ P.x, P.y }, b.R + 8, false); }
      }
      break;
    }
    case Death::Splat: {   // swells, then pops
      const float e = ease(t / 0.1f);
      P.sqx = P.sqz = 1 + 0.16f * e;
      for (Bit& q : b.bits) if (q.state == 0) q.heat = 0.25f * e;
      if (t >= 0.1f && once(0)) {   // pops: soft gobbets and a spray of droplets
        const int s0 = shatter(b, 0, std::clamp((int)b.bits.size() / 40 + 4, 5, b.boss ? 18 : 10), 0.8f);
        for (int i = s0; i < (int)b.pc.size(); i++) {
          Piece& p = b.pc[i];
          float nx = p.cx, nz = p.cz - b.H * 0.5f;
          const float l = std::max(1.0f, std::sqrt(nx * nx + nz * nz)); nx /= l; nz /= l;
          const float sp = rr(45, 110) * std::sqrt(k);
          p.vx = nx * sp; p.vy = rr(-1, 1) * sp * 0.5f; p.vz = rr(45, 120) * (0.5f + 0.5f * p.cz / b.H); p.spin = rr(-6, 6);
        }
        for (Bit& q : b.bits) {
          q.heat = 0; q.wet = 0.45f;
          if (q.state == 0 && q.noise < 0.08f) release(b, q, rr(-60, 60), rr(-35, 35), rr(30, 110), rr(-10, 10), false, 0);
        }
        if (f) { f->gush({ P.x, P.y }, b.H * 0.4f, b.fluid, b.R * 1.8f * k); f->gush({ P.x, P.y }, 1, b.fluid, b.R * 1.2f * k); }
      }
      break;
    }
    case Death::Melt: {   // slumps and pours out into a pool; its eyes last longest
      const float dur = 0.9f * k, e = sat(t / dur);
      const float g = 1 - (1 - e) * (1 - e);   // slumps at once, then spreads slowly
      P.sqz = 1 - 0.95f * g; P.sqx = 1 + 0.9f * g;
      for (Bit& q : b.bits) if (q.state == 0) q.wet = sat(e * 1.4f - q.hn * 0.4f);
      if (f && std::fmod(t, 0.08f) < dt && t < dur) f->drip({ P.x + rr(-1, 1) * b.R, P.y }, b.H * P.sqz * rr(0.2f, 0.8f), b.fluid, true);
      if (t >= dur && once(0))
        for (Bit& q : b.bits) if (q.state == 0) { release(b, q, 0, 0, 0, 0, false, 0); q.vx = q.vy = q.vz = 0; q.z = 0; q.state = 2; q.restT = 0.3f * q.noise; }
      break;
    }
    case Death::Crumble: {   // every piece lets go and falls in a heap; a skull rolls away
      const bool bone = mat == BONE;
      Piece& S = b.pc[1];
      if (once(1)) {   // it comes apart into its own lumps (bones), each letting go a moment apart
        const int s0 = shatter(b, 0, std::clamp((int)b.bits.size() / 10 + 5, 7, b.boss ? 48 : 30), bone ? 1.0f : 0.6f);
        for (int i = s0; i < (int)b.pc.size(); i++) {
          Piece& p = b.pc[i];
          p.delay = rr(0, 0.16f) * k + (p.cz / b.H) * 0.06f;
          p.vx = rr(-22, 22) + b.dir.x * 14; p.vy = rr(-12, 12); p.vz = rr(-5, 30); p.spin = rr(-5, 5);
        }
        for (Bit& q : b.bits) if (q.state == 0 && q.piece >= 2 && q.noise < 0.08f) { q.delay = rr(0, 0.2f); }
      }
      for (Bit& q : b.bits)
        if (q.state == 0 && q.piece >= 2 && q.noise < 0.08f && t >= q.delay)   // dust and splinters trickle off
          release(b, q, rr(-15, 15), rr(-10, 10), rr(-10, 20), rr(-6, 6), false, 0);
      if (bone && t >= 0.1f) {   // the skull: drops, bounces, rolls
        if (!S.free) { S.free = true; S.vx = b.dir.x * rr(30, 55) + rr(-15, 15); S.vy = rr(-10, 10); S.vz = rr(40, 80); S.spin = 0; }
        float lowest = 1e9f; bool any = false;
        for (const Bit& q : b.bits) if (q.piece == 1 && q.state == 0) { lowest = std::min(lowest, placed(b, q, nullptr).z); any = true; }
        if (any) {
          S.vz -= G * dt; S.z += S.vz * dt; S.x += S.vx * dt; S.y += S.vy * dt;
          if (lowest <= 0 && S.vz < 0) {
            S.z -= lowest;
            if (S.vz < -60) { S.vz = -S.vz * 0.35f; if (f) f->footDust({ S.x, S.y }); }
            else S.vz = 0;
          }
          if (lowest <= 0.5f) { S.rot += S.vx / std::max(3.0f, b.H * 0.12f) * dt; S.vx *= std::exp(-dt * 1.6f); S.vy *= std::exp(-dt * 1.6f); }   // rolling
          if (t > 1.3f * k) for (Bit& q : b.bits) if (q.piece == 1 && q.state == 0) { release(b, q, 0, 0, 0, 0, false, 0); q.vx = q.vy = q.vz = 0; }
        }
      }
      break;
    }
    case Death::Explode: break;   // all thrown at the start; the rest is flight
    case Death::Burn: {   // a glowing seam eats it from the ground up; what is left sinks into the fire; ash rises
      const bool shock = b.hit == Hit::Shock;
      const float dur = (shock ? 0.7f : mat == PLANT ? 1.6f : 1.25f) * k;
      const float front = t / dur;
      P.z = (b.flyer ? P.z : 0) - 0;   // (flyers drift down on their own velocity)
      P.pz = front * b.H;              // the body sinks into its burning base
      for (Bit& q : b.bits) {
        if (q.state != 0) continue;
        const float above = q.hn - front;
        q.charred = std::max(q.charred, sat(1 - above / 0.4f));
        const float flick = 0.75f + 0.25f * std::sin(t * 31 + q.noise * 20);
        q.heat = above < 0.1f ? sat(1 - above / 0.1f) * flick : 0;
        if (above < -0.03f * q.noise) {   // it reaches the seam: most burn away there; some lift off as embers and ash
          if (q.noise > 0.45f) { q.state = 3; continue; }
          const bool smoke = mat == SPIRIT && !shock;
          release(b, q, rr(-10, 10) + 8, rr(-6, 6), rr(18, 50) * (shock ? 0.6f : 1.0f), 0, true, rr(0.5f, 1.1f) * (smoke ? 1.4f : 1.0f));
          q.heat = smoke ? 0.25f : 1; q.scale = std::min(0.75f, 2.0f / std::max(q.w, q.h));   // fine flakes, an art pixel or so
        }
      }
      if (f && front < 1) {
        if (shock) { if (rnd() < dt * 14) f->zap({ P.x + rr(-1, 1) * b.R, P.y }, P.z + b.H * (1 - front) * rr(0, 0.8f)); }
        else {
          for (float n = dt * (mat == PLANT ? 46.0f : 34.0f) * k * (b.R / 9) * (1.15f - front); n > 0; n -= 1)   // tongues of fire all along the burning base
            if (rnd() < n && flames.size() < 900) {
              const float big = rr(0.7f, 1.0f) * (1.2f - 0.5f * front) * std::sqrt(k);
              flames.push_back({ P.x + rr(-1, 1) * b.R * 0.9f, P.y + rr(-2.5f, 2.5f), std::max(0.0f, P.z) + rr(0, 2), rr(-5, 5), rr(28, 48) * big, 0, rr(0.28f, 0.5f) * big, big, rr(0, 100), b.edge });
            }
          if (rnd() < dt * 14 * k) f->cinder({ P.x + rr(-0.5f, 0.5f) * b.R, P.y }, false);
        }
      }
      break;
    }
    case Death::Disintegrate: {   // swept away piece by piece into drifting motes
      const float dur = 0.75f * k;
      const bool up = mat == SPIRIT;
      for (Bit& q : b.bits) {
        if (q.state != 0) continue;
        const float when = q.delay * dur;
        q.heat = sat(1 - (when - t) / 0.14f) * 0.9f;
        if (t >= when) {
          release(b, q, b.dir.x * rr(25, 70) + rr(-10, 10), b.dir.y * rr(10, 30) + rr(-8, 8), up ? rr(25, 70) * (b.kind == EnemyKind::Voidray ? 1.5f : 1.0f) : rr(8, 40), rr(-4, 4), true, rr(0.45f, 0.9f));
          q.heat = 1;
        }
      }
      if (f && b.hit == Hit::Shock && rnd() < dt * 10 && t < dur) f->zap({ P.x + rr(-1, 1) * b.R, P.y }, P.z + rr(0.2f, 0.9f) * b.H);
      break;
    }
    default: break;
  }
}

// ---------------------------------------------------------------- update and draw

void Deaths::update(float dt) {
  for (Played& p : played) { p.t += dt; p.alt = std::max(0.0f, p.alt - dt * 90); }
  played.erase(std::remove_if(played.begin(), played.end(), [](const Played& p) { return p.t > PLAY_END; }), played.end());
  for (Flame& f : flames) {
    f.t += dt;
    f.vz *= std::exp(-dt * 2.2f);
    f.vx += std::sin(f.t * 11 + f.seed) * 60 * dt; f.vx *= std::exp(-dt * 4);
    f.x += f.vx * dt; f.z += f.vz * dt;
  }
  flames.erase(std::remove_if(flames.begin(), flames.end(), [](const Flame& f) { return f.t >= f.life; }), flames.end());
  for (Body& b : bodies) {
    const Mat mat = matOf(b.kind);
    if (b.falling) {   // a flyer tumbling down
      Piece& P = b.pc[0];
      P.vz -= G * dt; P.z += P.vz * dt; P.x += P.vx * dt; P.y += P.vy * dt; P.rot += P.spin * dt;
      float lowest = 1e9f;
      for (const Bit& q : b.bits) lowest = std::min(lowest, placed(b, q, nullptr).z);
      if (lowest <= 0) {
        P.z -= lowest; P.vx = P.vy = P.vz = 0; P.spin = 0;
        b.falling = false;
        if (fx) { fx->gush({ P.x, P.y }, 1, b.fluid, b.R * 1.2f * b.k); fx->dustRing({ P.x, P.y }, b.R + 4, false); }
      } else continue;
    }
    if (!b.started) start(b);
    b.t += dt;
    if (!b.falling && b.flyer && b.pc[0].vz < 0) {   // drifting down while it burns or fades
      Piece& P = b.pc[0];
      P.z = std::max(0.0f, P.z + P.vz * dt); P.rot += P.spin * dt;
    }
    step(b, dt);
    // shards: rigid, tumbling, bouncing; lying still a while, then crumbling away bit by bit
    const float restT = restFor(b);
    for (size_t pi = 2; pi < b.pc.size(); pi++) {
      Piece& p = b.pc[pi];
      if (!p.free) continue;
      if (p.delay > 0) { p.delay -= dt; continue; }
      if (!p.down) {
        p.vz -= G * dt;
        p.x += p.vx * dt; p.y += p.vy * dt; p.z += p.vz * dt; p.rot += p.spin * dt;
        const float floor = p.rad * 0.45f;
        if (p.z < floor) {
          p.z = floor;
          const float bounce = mat == BONE ? 0.42f : mat == PLANT ? 0.3f : mat == SLIME || mat == INK ? 0.12f : 0.22f;
          if (p.vz < -70) {
            p.vz = -p.vz * bounce; p.vx *= 0.6f; p.vy *= 0.6f; p.spin = p.spin * -0.5f + rr(-2, 2);
            if (fx && b.fluid.stain > 0 && rnd() < (mat == BONE ? 0.1f : 0.45f)) fx->drip({ p.x, p.y }, 0.5f, b.fluid, true);
            if (fx && mat == BONE && rnd() < 0.3f) fx->footDust({ p.x, p.y });
          } else {
            p.vz = 0;
            const float fr = std::exp(-dt * (mat == BONE ? 5.0f : 9.0f));   // sliding to a stop (bones skitter further)
            p.vx *= fr; p.vy *= fr; p.spin *= fr;
            if (p.vx * p.vx + p.vy * p.vy < 16) { p.down = true; p.vx = p.vy = p.spin = 0; }
          }
        }
      } else if ((p.restT += dt) > restT * (0.45f + 0.5f * std::fmod(pi * 0.618f, 1.0f))) {   // it crumbles where it lies
        p.free = false;
        for (Bit& q : b.bits) if (q.state == 0 && q.piece == pi) {
          float r = 0; const Vector3 w = placed(b, q, &r);
          q.x = w.x; q.y = w.y; q.z = std::max(0.0f, w.z); q.rot = r; q.state = 2;
          q.restT = restT * (0.6f + 0.8f * q.noise) - 0.05f - q.noise * 0.55f;   // the fade starts within half a second, bit by bit
        }
      }
    }
    const float restFor = restT;
    for (Bit& q : b.bits) {
      if (q.state == 0 && q.piece >= 2) {
        q.heat = std::max(0.0f, q.heat - dt * 2.5f);
        if (b.pc[q.piece].down && mat != BONE) q.wet = std::min(mat == PLANT ? 0.35f : 0.55f, q.wet + dt * 0.9f);
        continue;
      }
      if (q.state == 1) {
        q.t += dt;
        if (q.mote) {   // ash and motes: drift, rise, thin away
          q.vz *= std::exp(-dt * 1.2f); q.vx += 6 * dt;
          q.x += q.vx * dt; q.y += q.vy * dt; q.z += q.vz * dt; q.rot += q.spin * dt;
          const float u = q.t / q.life;
          q.heat = std::max(0.0f, q.heat - dt * 2.4f);
          q.charred = std::max(q.charred, std::min(1.0f, u * 1.5f));
          q.scale = std::min(0.75f, 2.0f / std::max(q.w, q.h)) * (1 - ease(u));
          q.a = 1 - ease((u - 0.7f) / 0.3f);
          if (q.t >= q.life) q.state = 3;
          continue;
        }
        q.vz -= G * dt;
        q.x += q.vx * dt; q.y += q.vy * dt; q.z += q.vz * dt; q.rot += q.spin * dt;
        q.heat = std::max(0.0f, q.heat - dt * 6);
        if (q.z <= 0) {
          q.z = 0;
          const float bounce = mat == BONE ? 0.42f : mat == PLANT ? 0.3f : 0.18f;
          if (q.vz < -70) { q.vz = -q.vz * bounce; q.vx *= 0.55f; q.vy *= 0.55f; q.spin *= 0.5f;
            if (mat == BONE && fx && rnd() < 0.05f) fx->footDust({ q.x, q.y }); }
          else {
            q.state = 2; q.restT = 0; q.vx = q.vy = q.vz = 0; q.spin = 0;
            if (fx && b.fluid.stain > 0 && rnd() < (b.style == Death::Splat ? 0.4f : 0.12f)) fx->drip({ q.x, q.y }, 0.5f, b.fluid, true);
          }
        }
      } else if (q.state == 2) {   // lying on the ground: soaks into its fluid's colour, sinks, fades
        q.restT += dt;
        const float hold = restFor * (0.6f + 0.8f * q.noise) * (q.piece >= 2 ? 1.0f : 0.5f);   // stray cells go sooner
        if (mat != BONE) q.wet = std::max(q.wet, sat(q.restT / 0.6f) * (mat == PLANT ? 0.35f : 0.55f));
        const float u = sat((q.restT - hold) / 0.45f);
        q.scale = 1 - u; q.a = 1 - u * u * u;   // it shrinks into the ground (stays solid, no ghostly fade)
        if (u >= 1) q.state = 3;
      }
    }
  }
  bodies.erase(std::remove_if(bodies.begin(), bodies.end(), [](const Body& b) {
    if (!b.started) return false;
    for (const Bit& q : b.bits) if (q.state != 3) return false;
    return true;
  }), bodies.end());
}

void Deaths::submit(Renderer& R) const {
  for (const Played& p : played) {   // its frames at 14 a second, then it lies a moment and sinks away
    DrawItem it;
    it.sprite = p.first + std::min(DEATH_FRAMES - 1, (int)(p.t * 14));
    it.pos = { p.pos.x, p.pos.y - p.alt }; it.lift = p.alt; it.depth = depthAt(p.pos.y) + 0.2f;
    it.shadow = p.alt > 0.5f ? 0.7f : 1; it.contact = 6;
    const float out = std::clamp((p.t - (PLAY_END - 0.7f)) / 0.7f, 0.0f, 1.0f);
    it.tint = { (unsigned char)(255 - 90 * out), (unsigned char)(255 - 100 * out), (unsigned char)(255 - 100 * out), (unsigned char)(255 * (1 - out)) };
    R.draw(it);
  }
  const Color charCol = { 46, 36, 34, 255 };
  if (glowSprite > 0)
    for (const Flame& f : flames) {   // a tongue: a wide hot base, narrowing, reddening to the tip; made of light only
      const float u = f.t / f.life;
      const int n = u < 0.5f ? 3 : 2;
      for (int i = 0; i < n; i++) {
        const float w = (3.6f - i * 1.2f - (u > 0.6f ? 0.8f : 0)) * f.size * (1 - 0.3f * u);
        if (w < 0.6f) continue;
        DrawItem g;
        g.sprite = glowSprite; g.part = { 0, 0, 4, 4 };
        const float z = f.z + i * 2.2f * f.size + i * u * 2;
        g.pos = { f.x + std::sin(f.t * 13 + f.seed + i) * 0.6f * i, f.y - z }; g.lift = z;
        g.scale = w * 2 / (4 * glowTexel);   // art pixels are 2 world px
        g.glowTint = { 0, 0, 0, 0 };
        const Color core = { 255, 214, 120, 255 };
        g.flashTint = mix(i == 0 && u < 0.4f ? core : f.hot, Color{ 200, 50, 30, 255 }, u * 0.8f + i * 0.15f);
        g.flash = (1 - ease((u - 0.5f) / 0.5f)) * (1.0f - 0.12f * i);
        g.tint = g.flashTint; g.tint.a = (unsigned char)(255 * g.flash);   // solid colour too: fire reads in daylight
        g.depth = depthAt(f.y) + 0.21f;
        R.draw(g);
      }
    }
  for (const Body& b : bodies) {
    const Color wetCol = { (unsigned char)(b.fluid.dry.r * 0.85f), (unsigned char)(b.fluid.dry.g * 0.85f), (unsigned char)(b.fluid.dry.b * 0.85f), 255 };
    const float bodyDepth = depthAt(b.pc[0].y) + 0.2f;
    const float texel = (*atlas)[b.sprite].texel;
    for (const Bit& q : b.bits) {
      if (q.state == 3 || q.a <= 0.01f) continue;
      DrawItem it;
      it.sprite = b.sprite;
      it.part = { (float)q.sx, (float)q.sy, (float)q.w, (float)q.h };
      float x, y, z, rot;
      if (q.state == 0) { const Vector3 w = placed(b, q, &rot); x = w.x; y = w.y; z = std::max(0.0f, w.z); }
      else { x = q.x; y = q.y; z = q.z; rot = q.rot; }
      it.pos = { x, y - z };
      it.lift = z;
      it.rot = rot;
      it.scale = std::max(0.05f, q.scale);
      if (q.state == 0) { const Piece& p = b.pc[q.piece]; it.scale *= std::max(p.sqx, p.sqz); }   // cells grow with the squash: no gaps
      it.depth = q.state == 0 ? (q.piece >= 2 ? depthAt(b.pc[q.piece].y) + 0.2f : bodyDepth) : depthAt(y) + 0.2f;
      Color c = mix(WHITE, charCol, q.charred);
      c = mix(c, wetCol, q.wet);
      c.a = (unsigned char)(255 * sat(q.a));
      it.tint = c;
      const float g = sat(q.a) * (1 - q.charred) * (1 - 0.7f * q.wet);
      it.glowTint = { (unsigned char)(255 * g), (unsigned char)(255 * g), (unsigned char)(255 * g), 255 };
      if (q.heat > 0.01f && glowSprite <= 0) { it.flash = sat(q.heat); it.flashTint = b.edge; }   // (else the glow square below carries it)
      R.draw(it);
      if (glowSprite > 0 && q.heat > 0.04f) {   // the hot seam / ember: a square of its own light over the cell
        DrawItem g = it;
        g.sprite = glowSprite; g.part = { 0, 0, 4, 4 };
        g.scale = it.scale * std::max(q.w, q.h) * texel / (4 * glowTexel);
        g.tint = { 255, 255, 255, 0 }; g.glowTint = { 0, 0, 0, 0 };
        g.flash = sat(q.heat) * (q.mote ? 0.9f : 0.75f); g.flashTint = b.edge;
        R.draw(g);
      }
    }
    // the light it gives: a burning body warms the ground, a blast flashes, a dissolving spirit glows faintly
    float li = 0;
    if (b.style == Death::Burn) li = 0.9f * sat(1 - b.t / ((b.hit == Hit::Shock ? 0.7f : 1.4f) * b.k)) * sat(b.t * 6);
    else if (b.style == Death::Explode) li = 2.2f * sat(1 - b.t / 0.3f);
    else if (b.style == Death::Disintegrate) li = 0.45f * sat(1 - b.t / (1.1f * b.k)) * sat(b.t * 5);
    if (li > 0.02f) {
      PointLight L;
      L.ground = { b.pc[0].x, b.pc[0].y + 1 }; L.z = std::max(6.0f, b.pc[0].z + b.H * 0.25f);
      L.radius = (b.style == Death::Explode ? 90.0f : 55.0f) * b.k;
      L.color = { b.edge.r / 255.0f, b.edge.g / 255.0f, b.edge.b / 255.0f, 1 };
      L.intensity = li; L.shadows = false;
      R.light(L);
    }
  }
}

} // namespace ew
