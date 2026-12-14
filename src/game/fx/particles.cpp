#include "game/fx/particles.h"
#include "engine/render/renderer.h"
#include <algorithm>
#include <cmath>

namespace ew {

namespace {
float curl(float x, float y, float t, float k) { return std::sin(x * 0.031f + t * 0.7f + k) + std::cos(y * 0.043f - t * 0.5f + k * 1.7f); }
}

void Particles::update(float dt, float t, const Map& m, const ViewState& v, const ArtSet& a) {
  const bool dark = m.world == World::Dark;
  darkWorld = dark;
  // ---- spawn (expected counts per second, scaled by dt)
  auto chance = [&](float perSec) { float n = perSec * dt * density; int k = (int)n; if (r.f() < n - k) k++; return k; };
  // Trees shed: pick random trees (broadleaf -> leaves / petals, conifers -> needles).
  if (!m.props.empty()) {
    for (int k = chance(m.props.size() * 0.2f); k > 0; k--) {
      const Prop& pr = m.props[r.rangei(0, (int)m.props.size() - 1)];
      if (pr.el != Element::Tree && pr.el != Element::Conifer) continue;
      bool blossom = pr.el == Element::Tree && pr.style == 9;
      if (pr.el == Element::Conifer && r.chance(0.6f)) continue;
      P q{};
      q.p = { pr.pos.x + r.range(-16, 16), pr.pos.y + r.range(-6, 8), r.range(48, 80) };
      q.kind = pr.el == Element::Conifer ? Needle : blossom ? Petal : Leaf;
      q.sheet = (uint8_t)r.rangei(0, 2);
      q.max = q.life = r.range(9, 15);
      q.yaw = r.range(0, TAU); q.yawRate = r.range(-2, 2);
      q.pitch = r.range(0, TAU); q.pitchRate = r.range(2, 5) * (r.chance(0.5f) ? 1 : -1);
      q.seed = r.range(0, 100);
      spawn(q);
      if (blossom && r.chance(0.7f)) { q.p.x += r.range(-8, 8); q.seed += 7; spawn(q); }
    }
  }
  // Pollen (light) / ink spores rising out of the Gloam (dark).
  for (int k = chance(dark ? 16.0f : 9.0f); k > 0; k--) {
    P q{};
    q.p = { r.range(10, m.W - 10), r.range(10, m.H - 10), r.range(2, 14) };
    bool lit = isLit(v.sources, { q.p.x, q.p.y });
    if (dark && lit) continue;
    q.kind = dark ? Spore : Pollen;
    q.max = q.life = r.range(5, 9);
    q.seed = r.range(0, 100);
    spawn(q);
  }
  // Fireflies gather in the light (light world: around lamps and the Heartflame; dark world: teal
  // swarms over every lit glade).
  int flies = 0; for (auto& q : ps) flies += q.kind == Firefly;
  if (flies < (dark ? 70 : 34 + (int)(night * 90)) && !v.sources.empty()) {
    for (int k = chance(dark ? 14.0f : 6.0f + night * 22.0f); k > 0; k--) {
      const LightSource& s = v.sources[r.rangei(0, (int)v.sources.size() - 1)];
      float ang = r.range(0, TAU), d = std::sqrt(r.f()) * s.radius * 0.85f;
      P q{}; q.kind = Firefly;
      q.p = { s.pos.x + std::cos(ang) * d, s.pos.y + std::sin(ang) * d * 0.7f, r.range(6, 34) };
      q.max = q.life = r.range(6, 12); q.seed = r.range(0, 100);
      spawn(q);
    }
  }
  // The Heartflame throws embers; lanterns spark.
  for (auto& s : v.sources) {
    float flameZ = s.heart ? 58.0f : 48.0f;
    for (int k = chance(s.heart ? 14.0f : 1.5f); k > 0; k--) {
      P q{}; q.kind = s.heart ? Ember : Spark;
      q.p = { s.pos.x + r.range(-3, 3), s.pos.y + r.range(-2, 2), flameZ + r.range(-4, 4) };
      q.v = { r.range(-6, 6), r.range(-3, 3), r.range(28, 46) };
      q.max = q.life = s.heart ? r.range(1.4f, 2.6f) : r.range(0.6f, 1.1f);
      q.seed = r.range(0, 100);
      spawn(q);
    }
  }
  // The rift draws in shards spiralling to its heart.
  for (int k = chance(dark ? 7.0f : 0.0f); k > 0; k--) {
    float ang = r.range(0, TAU), d = r.range(70, 100);
    P q{}; q.kind = Shard;
    q.p = { m.rift.x + std::cos(ang) * d, m.rift.y + std::sin(ang) * d * 0.6f, r.range(2, 20) };
    q.max = q.life = 6; q.yaw = r.range(0, TAU); q.yawRate = r.range(3, 6); q.pitch = r.range(0, TAU); q.pitchRate = r.range(3, 7); q.seed = ang;
    spawn(q);
  }
  // The island rim crumbles into the clouds.
  for (int k = chance(0.0f); k > 0; k--) {   // (the island rim is gone: the land continues)
    P q{}; q.kind = Crumb;
    q.p = { r.range(10, m.W - 10), m.H - 2, 0 };
    q.v = { r.range(-6, 6), r.range(2, 8), r.range(0, 8) };
    q.max = q.life = 8; q.yaw = r.range(0, TAU); q.yawRate = r.range(-4, 4); q.pitch = r.range(0, TAU); q.pitchRate = r.range(2, 6); q.seed = r.range(0, 100);
    spawn(q);
  }
  // Butterflies (light) / moths (dark): a few, always around.
  int critters = 0; for (auto& q : ps) critters += q.kind == Critter;
  if (critters < (dark ? 6 : 9) && r.chance(dt * 2)) {
    P q{}; q.kind = Critter;
    Vector2 at = !v.sources.empty() && (dark || r.chance(0.3f)) ? v.sources[r.rangei(0, (int)v.sources.size() - 1)].pos : Vector2{ r.range(60, m.W - 60), r.range(40, m.H - 40) };
    q.p = { at.x + r.range(-60, 60), at.y + r.range(-30, 30), r.range(14, 30) };
    q.max = q.life = r.range(14, 26); q.yaw = r.range(0, TAU); q.seed = r.range(0, 100);
    spawn(q);
  }

  for (auto& e : m.emitters) {   // editor-placed emitters
    switch ((EmitterKind)e.kind) {
      case EmitterKind::Fireflies: for (int k = chance(3); k > 0; k--) { P q{}; q.kind = Firefly; q.p = { e.pos.x + r.range(-40, 40), e.pos.y + r.range(-25, 25), r.range(6, 30) }; q.max = q.life = r.range(5, 9); q.seed = r.range(0, 100); spawn(q); } break;
      case EmitterKind::Mist: for (int k = chance(0.8f); k > 0; k--) { P q{}; q.kind = Mist; q.p = { e.pos.x + r.range(-40, 10), e.pos.y + r.range(-15, 15), 2 }; q.max = q.life = r.range(5, 8); q.seed = r.range(0, 100); spawn(q); } break;
      case EmitterKind::Embers: for (int k = chance(8); k > 0; k--) { P q{}; q.kind = Ember; q.p = { e.pos.x + r.range(-4, 4), e.pos.y, 6 }; q.v = { r.range(-6, 6), r.range(-3, 3), r.range(24, 40) }; q.max = q.life = r.range(1.4f, 2.4f); q.seed = r.range(0, 100); spawn(q); } break;
      case EmitterKind::Leaves: for (int k = chance(1.5f); k > 0; k--) { P q{}; q.kind = Leaf; q.p = { e.pos.x + r.range(-16, 16), e.pos.y + r.range(-6, 6), r.range(50, 80) }; q.sheet = (uint8_t)r.rangei(0, 2); q.max = q.life = r.range(8, 12); q.yaw = r.range(0, TAU); q.yawRate = r.range(-2, 2); q.pitch = r.range(0, TAU); q.pitchRate = r.range(2, 5); q.seed = r.range(0, 100); spawn(q); } break;
      case EmitterKind::Spores: for (int k = chance(5); k > 0; k--) { P q{}; q.kind = Spore; q.p = { e.pos.x + r.range(-30, 30), e.pos.y + r.range(-18, 18), r.range(2, 10) }; q.max = q.life = r.range(4, 7); q.seed = r.range(0, 100); spawn(q); } break;
      default: for (int k = chance(6); k > 0; k--) { P q{}; q.kind = Glint; q.p = { e.pos.x + r.range(-30, 30), e.pos.y + r.range(-18, 18), r.range(2, 24) }; q.max = q.life = r.range(0.3f, 0.7f); q.seed = r.range(0, 100); spawn(q); } break;
    }
  }
  water(dt, t, m, chance);
  if (weatherOn) weather(dt, t, m, v.visible, chance);
  if (m.weather == Weather::Windy)   // gusts tear more leaves loose
    for (int k = chance(m.props.size() * 0.12f); k > 0; k--) {
      const Prop& pr = m.props[r.rangei(0, (int)m.props.size() - 1)];
      if (pr.el != Element::Tree) continue;
      P q{}; q.kind = Leaf; q.p = { pr.pos.x + r.range(-16, 16), pr.pos.y + r.range(-6, 8), r.range(48, 80) };
      q.sheet = (uint8_t)r.rangei(0, 2); q.max = q.life = r.range(6, 10); q.yaw = r.range(0, TAU); q.yawRate = r.range(-3, 3);
      q.pitch = r.range(0, TAU); q.pitchRate = r.range(4, 8); q.seed = r.range(0, 100); spawn(q);
    }

  // Birds now and then lift off a tree and cross the sky (crows circle the rift in the dark world).
  if (!dark && r.chance(dt * 0.06f) && !m.props.empty()) {
    const Prop& pr = m.props[r.rangei(0, (int)m.props.size() - 1)];
    if (pr.el == Element::Tree) { float yaw = r.range(0, TAU); for (int i = 0; i < r.rangei(3, 6); i++) { P b{}; b.kind = Bird; b.p = { pr.pos.x + r.range(-10, 10), pr.pos.y + r.range(-5, 5), r.range(45, 60) }; b.yaw = yaw + r.range(-0.3f, 0.3f); b.max = b.life = r.range(5, 8); b.seed = r.range(0, 100); spawn(b); } }
  }
  if (dark) { int crows = 0; for (auto& q : ps) crows += q.kind == Crow; if (crows < 5) { P c{}; c.kind = Crow; c.yaw = r.range(0, TAU); c.p = { m.rift.x, m.rift.y, r.range(70, 110) }; c.seed = r.range(40, 90); c.max = c.life = 1e6f; spawn(c); } }
  // Gloam tendrils: crawlers creep out of the rift along the ground leaving ink, and wither in light.
  if (gloam) { int cr = 0; for (auto& q : ps) cr += q.kind == Crawler; if (cr < (dark ? 6 : 4) && r.chance(dt * 1.2f)) {
      P c{}; c.kind = Crawler; float a = r.range(0, TAU); auto RS = m.rifts(); Vector2 o = RS[r.rangei(0, (int)RS.size() - 1)]; c.p = { o.x + std::cos(a) * 30, o.y + std::sin(a) * 18, 0 }; c.yaw = a; c.max = c.life = r.range(8, 14); c.seed = r.range(0, 100); spawn(c); } }

  // ---- simulate (spawns during the loop append behind it: keep the storage from moving)
  if (ps.capacity() < (size_t)BUDGET) ps.reserve(BUDGET);
  const Vector2 rc = { m.rift.x, m.rift.y };
  trails = 0; for (auto& q : ps) trails += q.kind == Stain && q.sheet == 2;
  for (auto& q : ps) {
    q.life -= dt;
    float w = windAt(q.p.x, t, 0);                         // -1..1, the shared gusts
    float gust = 0.6f + 0.4f * std::sin(t * 0.21f + q.p.x * 0.0013f);
    switch (q.kind) {
      case Leaf: case Petal: case Needle: {
        if (q.landed) { q.v = { 0, 0, 0 }; break; }
        float fall = q.kind == Needle ? 26.0f : q.kind == Petal ? 7.0f : 10.0f;
        float drift = (q.kind == Petal ? 26.0f : 18.0f) * (0.4f + w * 0.6f) * gust;
        q.v.x = damp(q.v.x, drift + std::sin(t * 2.1f + q.seed) * 9, 2.5f, dt);
        q.v.y = damp(q.v.y, std::cos(t * 1.7f + q.seed) * 5, 2.5f, dt);
        q.v.z = damp(q.v.z, -fall + std::sin(t * 3.3f + q.seed) * fall * 0.7f, 3.0f, dt);   // flutter
        q.pitch += q.pitchRate * dt * (1 + std::abs(w)); q.yaw += q.yawRate * dt;
        if (q.p.z + q.v.z * dt <= 0) { q.landed = true; q.p.z = 0; q.life = std::min(q.life, r.range(3, 6)); q.pitch = 0; }
        break; }
      case Crumb: {
        bool over = q.p.y >= m.H;
        q.v.z -= (over ? 140.0f : 0) * dt;
        q.pitch += q.pitchRate * dt; q.yaw += q.yawRate * dt;
        if (!over) q.v.y = 10;
        if (q.p.z < -320) q.life = 0;
        break; }
      case Shard: {
        Vector2 d = { rc.x - q.p.x, (rc.y - q.p.y) / 0.6f };
        float dist = std::max(4.0f, std::hypot(d.x, d.y));
        Vector2 n = { d.x / dist, d.y / dist }, tan = { -n.y, n.x };
        float pull = 30 + 1800 / dist;
        q.v.x = damp(q.v.x, n.x * pull + tan.x * 55, 3, dt); q.v.y = damp(q.v.y, (n.y * pull + tan.y * 55) * 0.6f, 3, dt);
        q.v.z = damp(q.v.z, 6 * std::sin(t * 4 + q.seed), 2, dt);
        q.pitch += q.pitchRate * dt; q.yaw += q.yawRate * dt;
        if (dist < 10) q.life = 0;
        break; }
      case Firefly: {
        q.v.x = damp(q.v.x, curl(q.p.x, q.p.y, t, q.seed) * 14 + w * 4, 1.5f, dt);
        q.v.y = damp(q.v.y, curl(q.p.y, q.p.x, t, q.seed + 3) * 9, 1.5f, dt);
        q.v.z = damp(q.v.z, std::sin(t * 1.3f + q.seed) * 6, 1.5f, dt);
        q.p.z = std::max(q.p.z, 4.0f);
        break; }
      case Ember: case Spark: {
        q.v.z -= 16 * dt;                                   // buoyancy fades
        q.v.x = damp(q.v.x, w * 22 * gust + curl(q.p.x, q.p.z, t, q.seed) * 6, 1.2f, dt);
        break; }
      case Spore: case Pollen: {
        q.v.x = damp(q.v.x, (8 + w * 16) * gust + curl(q.p.x, q.p.y, t, q.seed) * 4, 1.0f, dt);
        q.v.y = damp(q.v.y, curl(q.p.y, q.p.x, t, q.seed) * 3, 1.0f, dt);
        q.v.z = damp(q.v.z, q.kind == Spore ? 7.0f : 2.5f + std::sin(t + q.seed) * 2, 1.0f, dt);
        if (q.kind == Spore && isLit(v.sources, { q.p.x, q.p.y })) q.life = std::min(q.life, 0.25f);   // spores pop at the light's edge
        break; }
      case Critter: {
        q.yaw += std::sin(t * 0.9f + q.seed) * 1.6f * dt + curl(q.p.x, q.p.y, t * 0.5f, q.seed) * 0.6f * dt;
        float speed = 22 + std::sin(t * 2 + q.seed) * 6;
        q.v = { std::cos(q.yaw) * speed, std::sin(q.yaw) * speed * 0.7f, std::sin(t * 5 + q.seed) * 10 };
        if (q.p.x < 20 || q.p.x > m.W - 20 || q.p.y < 20 || q.p.y > m.H - 20) q.yaw += PIF * dt * 2;
        q.p.z = std::clamp(q.p.z, 8.0f, 40.0f);
        break; }
      case Rain: {
        if (q.p.z <= 0) {
          q.life = 0;
          if (m.pondDist({ q.p.x, q.p.y }) < 1) { if (r.chance(0.5f)) ripple({ q.p.x, q.p.y }, 0.5f); }
          else if (r.chance(0.35f)) splash({ q.p.x, q.p.y });
        }
        break; }
      case Snow: case Ash: {
        if (q.landed) { q.v = { 0, 0, 0 }; break; }
        float windy = q.kind == Snow ? 10.0f : 14.0f;
        q.v.x = damp(q.v.x, (4 + w * windy) * gust + std::sin(t * 1.3f + q.seed) * 6, 1.5f, dt);
        q.v.y = damp(q.v.y, std::cos(t * 1.1f + q.seed) * 3, 1.5f, dt);
        q.v.z = damp(q.v.z, q.kind == Snow ? -16.0f : -12.0f, 2, dt);
        q.pitch += q.pitchRate * dt; q.yaw += q.yawRate * dt;
        if (q.p.z + q.v.z * dt <= 0) { q.landed = true; q.p.z = 0; q.life = std::min(q.life, r.range(1.5f, 3.5f)); }
        break; }
      case Fish: {
        q.v.z -= 150 * dt;
        if (q.p.z + q.v.z * dt < 0 && q.v.z < 0) { q.life = 0; splash({ q.p.x, q.p.y }); ripple({ q.p.x, q.p.y }); }
        break; }
      case Bubble: {
        q.v.z = 4;
        if (q.p.z > 3) { q.life = 0; ripple({ q.p.x, q.p.y }, 0.4f); }
        break; }
      case Lava: {
        q.v.z -= (q.sheet == 1 ? 240.0f : 120.0f) * dt;
        if (q.p.z < 0) { if (q.sheet == 1 && q.life > 0) { P k{}; k.kind = Ink; k.p = { q.p.x, q.p.y, 0 }; k.max = k.life = 2.5f; spawn(k); } q.life = 0; }
        break; }
      case Mist: {
        q.v.x = damp(q.v.x, (4 + w * 6) * gust, 0.5f, dt); q.v.y = 0; q.v.z = 0;
        break; }
      case Streak: break;
      case Bird: {
        float speed = 70, up = q.life > q.max - 1.0f ? 40.0f : 8.0f;
        q.v = { std::cos(q.yaw) * speed, std::sin(q.yaw) * speed * 0.7f, up };
        q.yaw += std::sin(t * 2 + q.seed) * 0.4f * dt;
        break; }
      case Crow: {
        float ang = t * 0.35f + q.seed, rad = q.seed;
        Vector2 c = { m.rift.x, m.rift.y };
        Vector2 tgt = { c.x + std::cos(ang) * rad * 2.0f, c.y + std::sin(ang) * rad };
        q.v = { (tgt.x - q.p.x) * 1.5f, (tgt.y - q.p.y) * 1.5f, std::sin(t + q.seed) * 4 };
        q.yaw = std::atan2(q.v.y, q.v.x);
        break; }
      case Bloom: { q.v.x = damp(q.v.x, 0, 3, dt); q.v.y = damp(q.v.y, 0, 3, dt); q.v.z = damp(q.v.z, 4, 2, dt); break; }
      case Crawler: {
        q.yaw += curl(q.p.x, q.p.y, t * 0.3f, q.seed) * 1.4f * dt;
        q.v = { std::cos(q.yaw) * 16, std::sin(q.yaw) * 10, 0 };
        if (isLit(v.sources, { q.p.x, q.p.y })) q.life = std::min(q.life, 0.4f);   // withers in the light
        if (r.chance(dt * 14)) { P k{}; k.kind = Ink; k.p = { q.p.x, q.p.y, 0 }; k.max = k.life = r.range(2.5f, 4.5f); k.seed = r.range(0, 100); spawn(k); }
        break; }
      case Ink: break;
      case Drop: {   // fluid droplet (pitch = weight, yawRate = stain seconds): thick ones drag; lands as a stain
        q.v.z -= 260.0f * q.pitch * dt;
        float drag = 1 - std::min(0.9f, q.visc * 1.6f * dt);
        q.v.x *= drag; q.v.y *= drag;
        if (q.p.z < 0) {
          if (q.yawRate > 0) { P k{}; k.kind = Stain; k.p = { q.p.x, q.p.y, 0 }; k.max = k.life = q.yawRate * r.range(0.8f, 1.2f); k.tint = q.tint; k.visc = q.visc * (q.yaw > 0.5f ? 0.35f : 0.6f); k.seed = r.range(0, 100); k.sheet = q.yaw > 0.5f ? 2 : 0; spawn(k); }   // yaw 1: a trail drop (small stain)
          q.life = 0;
        }
        break; }
      case Dust: { q.v.z -= 30.0f * dt; q.v.x *= 1 - 1.5f * dt; q.v.y *= 1 - 1.5f * dt; q.v.x += w * gust * 6 * dt; break; }
      case Flash: break;
      case Smoke: { q.v.z = damp(q.v.z, 26.0f, 0.6f, dt); q.v.x = damp(q.v.x, (6 + w * 10) * gust, 0.8f, dt); q.v.y *= 1 - dt; break; }
      case Stain: break;
      case Swipe: break;
      case Coal: {   // a coal chunk. visc = its weight (0.6 light .. 1.4 heavy)
        const float mass = std::max(0.4f, q.visc);
        auto kick = [&]() {   // a foot strikes it: it skids away (light ones further), hopping a little
          for (const Vector3& f : walkers) {
            float dx = q.p.x - f.x, dy = (q.p.y - f.y) / 0.69f, d = std::sqrt(dx * dx + dy * dy);
            if (d < f.z + 3 && d > 0.01f) { float s2 = r.range(50, 90) / mass; q.v.x = dx / d * s2; q.v.y = dy / d * s2 * 0.69f; q.v.z = r.range(20, 50) / mass; q.landed = false; q.pitch = 1; return true; }
          }
          return false;
        };
        if (!q.landed) {
          if (q.max > 5 && r.chance(dt * 22)) {                             // a hot coal in flight trails a thin wisp of smoke
            P w2{}; w2.kind = Puff; w2.p = q.p; w2.v = { 0, 0, 6 }; w2.max = w2.life = r.range(0.3f, 0.5f); w2.visc = 0.22f;
            w2.tint = { 62, 56, 54, 255 }; w2.seed = r.range(0, 100); spawn(w2);
          }
          q.v.z -= 430.0f * dt;                                             // gravity
          const float drag = 0.5f / mass;                                    // light chunks slow in the air
          q.v.x *= 1 - drag * dt; q.v.y *= 1 - drag * dt;
          if (q.p.z + q.v.z * dt <= 0 && q.v.z < 0) {                        // it meets the ground
            q.p.z = 0;
            const float impact = -q.v.z;
            if (impact > 60) {                                               // bounce: lighter ones bounce higher
              q.v.z = impact * (0.34f / mass); q.v.x *= 0.62f; q.v.y *= 0.62f; q.pitch += 1;
              if (impact > 110) { P k{}; k.kind = Dust; k.tint = { 120, 104, 84, 255 }; k.p = { q.p.x, q.p.y, 1 }; k.v = { r.range(-12, 12), r.range(-6, 6), r.range(10, 24) }; k.max = k.life = 0.35f; k.seed = r.range(0, 100); spawn(k); }   // a puff of dirt where it hits
            } else {                                                         // it stays down and slides to rest
              q.v.z = 0; q.landed = true;
              if (q.max > 5) { q.max = q.life = r.range(2.6f, 4.4f) * mass; P k{}; k.kind = Stain; k.p = { q.p.x, q.p.y, 0 }; k.max = k.life = q.life + 1; k.tint = { 40, 32, 30, 255 }; k.visc = 0.05f; k.seed = r.range(0, 100); spawn(k); }   // a sooty mark under it
            }
          }
        } else {
          q.p.z = 0; q.v.z = 0;
          const float fr = 7.0f * mass;                                      // ground friction: heavy ones stop sooner
          q.v.x *= std::exp(-fr * dt); q.v.y *= std::exp(-fr * dt);
          if (std::abs(q.v.x) + std::abs(q.v.y) < 2) { q.v.x = q.v.y = 0; }
          const float age = 1 - q.life / q.max;
          if (age < 0.45f && r.chance(dt * 1.4f)) {                          // a hot coal spits the odd spark
            P f{}; f.kind = Fleck; f.p = { q.p.x, q.p.y, 2 }; f.v = { r.range(-14, 14), r.range(-7, 7), r.range(40, 80) }; f.max = f.life = r.range(0.3f, 0.55f); f.pitch = 0; f.visc = 0.2f; f.seed = r.range(0, 100); spawn(f);
          }
          kick();
        }
        break; }
      case Fleck: {  // a spark. light: strong air drag, bounces a little, skitters, winks out
        q.v.z -= 300.0f * dt; q.v.x *= 1 - 1.8f * dt; q.v.y *= 1 - 1.8f * dt;
        if (q.p.z + q.v.z * dt <= 0 && q.v.z < 0) {
          q.p.z = 0;
          if (q.pitch < 2 && q.v.z < -35) { q.v.z *= -0.42f; q.v.x *= 0.75f; q.v.y *= 0.75f; q.pitch += 1; }
          else { q.v.z = 0; q.v.x *= 0.5f; q.v.y *= 0.5f; q.life = std::min(q.life, 0.18f); }   // it skids a little and dies on the ground
        }
        break; }
      case Flame: {   // a tongue of flame: shoots up, sways, slows as it burns out
        q.v.z = damp(q.v.z, 26.0f, 3.0f, dt);
        q.v.x = damp(q.v.x, std::sin(t * 9 + q.seed) * 10 + w * 8, 6.0f, dt);
        break; }
      case SlagDrop: {   // molten slag: heavy, lands flat, splats into a small pool
        q.v.z -= 520.0f * dt; q.v.x *= 1 - 0.3f * dt; q.v.y *= 1 - 0.3f * dt;
        if (q.p.z + q.v.z * dt <= 0 && q.v.z < 0) {
          P k{}; k.kind = Slag; k.p = { q.p.x, q.p.y, 0 }; k.max = k.life = q.max * r.range(0.6f, 0.9f); k.visc = q.visc; k.seed = r.range(0, 100); spawn(k);
          for (int i = 0; i < 2; i++) { P f{}; f.kind = Fleck; f.p = { q.p.x, q.p.y, 1 }; f.v = { r.range(-30, 30), r.range(-15, 15), r.range(30, 60) }; f.max = f.life = r.range(0.2f, 0.4f); f.seed = r.range(0, 100); spawn(f); }
          q.life = 0;
        }
        break; }
      case Slag: {   // a pool of slag: it bubbles while it is molten
        const float age = 1 - q.life / q.max;
        if (age < 0.7f && r.chance(dt * (0.6f + q.visc * 1.4f))) {
          float a2 = r.range(0, TAU), d2 = r.range(0, q.visc * 6);
          P f{}; f.kind = Fleck; f.p = { q.p.x + std::cos(a2) * d2, q.p.y + std::sin(a2) * d2 * 0.69f, 1 }; f.v = { r.range(-8, 8), r.range(-4, 4), r.range(30, 60) }; f.max = f.life = r.range(0.25f, 0.45f); f.seed = r.range(0, 100); spawn(f);   // a bubble pops
          if (r.chance(0.3f)) { P m2{}; m2.kind = Puff; m2.p = { f.p.x, f.p.y, 3 }; m2.v = { 0, 0, 14 }; m2.max = m2.life = 0.7f; m2.visc = 0.5f; m2.tint = { 70, 60, 56, 255 }; m2.seed = r.range(0, 100); spawn(m2); }
        }
        break; }
      case Puff: { q.v.x *= 1 - 2.5f * dt; q.v.y *= 1 - 2.5f * dt; q.v.z = damp(q.v.z, 10.0f, 1.5f, dt); q.v.x += w * gust * 4 * dt; break; }
      default: break;
    }
    q.p.x += q.v.x * dt; q.p.y += q.v.y * dt; q.p.z += q.v.z * dt;
    if (q.kind == Bird && (q.p.x < -600 || q.p.x > m.W + 600 || q.p.y < -500 || q.p.y > m.H + 500)) q.life = 0;
    if (q.kind != Crumb && q.kind != Bird && q.kind != Crow && q.kind != Rain && q.kind != Snow && q.kind != Ash && q.kind != Streak && (q.p.x < -40 || q.p.x > m.W + 40 || q.p.y < -40 || q.p.y > m.H + 30)) q.life = 0;
  }
  ps.erase(std::remove_if(ps.begin(), ps.end(), [](const P& q) { return q.life <= 0; }), ps.end());
}


void Particles::bleed(Vector2 at, float alt, Vector2 dir, const Fluid& f, float amount) {
  float len = std::sqrt(dir.x * dir.x + dir.y * dir.y); if (len < 1e-3f) { dir = { 0, 1 }; len = 1; }
  dir = { dir.x / len, dir.y / len };
  const bool dusty = f.weight < 0.5f;
  int n = (int)std::clamp(amount * (dusty ? 1.6f : 1.2f - f.viscosity * 0.7f), 2.0f, 16.0f);
  for (int i = 0; i < n; i++) {
    float spread = 0.9f - f.viscosity * 0.4f, a = std::atan2(dir.y, dir.x) + r.range(-spread, spread);
    float sp = r.range(30, 90) * (1.1f - f.viscosity * 0.6f);
    P q{}; q.kind = dusty ? Dust : Drop; q.tint = f.wet; q.visc = f.viscosity; q.pitch = f.weight; q.yawRate = f.stain * 0.6f;
    q.p = { at.x, at.y, alt + r.range(-3, 3) }; q.v = { std::cos(a) * sp, std::sin(a) * sp * 0.6f, r.range(20, 70) * (dusty ? 0.3f : 1.0f) };
    q.max = q.life = dusty ? r.range(0.6f, 1.1f) : 2.5f; q.seed = r.range(0, 100); q.sheet = f.glow; spawn(q);
  }
}

void Particles::spray(Vector2 at, float alt, float ang, float spread, int n, float spMin, float spMax, float upMin, float upMax, const Fluid& f, float stainK) {
  const bool dusty = f.weight < 0.5f;
  for (int i = 0; i < n; i++) {
    const float a = ang + r.range(-spread, spread), sp = r.range(spMin, spMax) * (1.1f - f.viscosity * 0.6f);
    P q{}; q.kind = dusty ? Dust : Drop; q.tint = f.wet; q.visc = f.viscosity; q.pitch = f.weight; q.yawRate = f.stain * stainK;
    q.p = { at.x, at.y, alt + r.range(-3, 3) }; q.v = { std::cos(a) * sp, std::sin(a) * sp * 0.6f, r.range(upMin, upMax) * (dusty ? 0.3f : 1.0f) };
    q.max = q.life = dusty ? r.range(0.6f, 1.1f) : 2.5f; q.seed = r.range(0, 100); q.sheet = f.glow; spawn(q);
  }
}

void Particles::impact(Hit h, Vector2 at, float alt, Vector2 dir, const Fluid& f, float amount, float radius, float height) {
  float len = std::sqrt(dir.x * dir.x + dir.y * dir.y); if (len < 1e-3f) { dir = { 0, 1 }; len = 1; }
  dir = { dir.x / len, dir.y / len };
  const float ang = std::atan2(dir.y, dir.x);
  const bool dusty = f.weight < 0.5f;
  const int n = (int)std::clamp(amount * (dusty ? 1.6f : 1.2f - f.viscosity * 0.7f), 2.0f, 16.0f);
  switch (h) {
    case Hit::Pierce:   // a thin spurt out the far side, a drop or two falling
      spray(at, alt, ang, 0.35f, n, 60, 120, 10, 50, f, 0.6f);
      spray(at, alt, ang + PIF, 0.6f, 1, 10, 25, 0, 20, f, 0.6f);
      break;
    case Hit::Slash: {  // a pale streak across the body, then a wide fan of drops
      const float side = r.chance(0.5f) ? 1.0f : -1.0f, R0 = radius * 1.2f + 4;
      for (int k = 0; k < 12; k++) {
        const float u = k / 11.0f, a = (-0.75f + 1.5f * u) * side;   // an arc across the front of the body
        P q{}; q.kind = Swipe; q.p = { at.x + std::sin(a) * R0, at.y + 1, alt + std::cos(a * 0.9f) * height * 0.12f + (u - 0.5f) * height * 0.35f * side };
        q.max = q.life = 0.11f + 0.03f * u; q.tint = { 255, 250, 236, 230 }; spawn(q);
      }
      spray(at, alt, ang, 1.3f, n + n / 2, 40, 100, 20, 70, f, 0.6f);
      break; }
    case Hit::Blunt:    // short heavy drops, dust kicked up at the feet
      spray(at, alt, ang, 1.0f, n, 15, 40, -10, 25, f, 0.6f);
      if (alt < 30) for (int k = 0; k < 2; k++) { P q{}; q.kind = Puff; q.p = { at.x + r.range(-radius, radius) * 0.7f, at.y + r.range(-2, 2), 1 }; q.v = { r.range(-12, 12), r.range(-4, 4), r.range(3, 8) }; q.max = q.life = r.range(0.3f, 0.5f); q.seed = r.range(0, 100); q.visc = 0.35f; q.tint = { 150, 134, 112, 150 }; spawn(q); }   // walkers only: a little dust at the feet
      break;
    case Hit::Blast:    // thrown up and out all round
      spray(at, alt, ang, PIF, n + 2, 30, 80, 60, 120, f, 0.6f);
      break;
    case Hit::Fire:     // cinders and a puff of smoke instead of fluid
      for (int k = 0; k < 6; k++) { P q{}; q.kind = Ember; q.p = { at.x + r.range(-radius * 0.5f, radius * 0.5f), at.y + r.range(-2, 2), alt + r.range(-4, 4) }; q.v = { r.range(-18, 18), r.range(-8, 8), r.range(30, 70) }; q.max = q.life = r.range(0.4f, 0.8f); q.seed = r.range(0, 100); spawn(q); }
      smoke(at, alt + height * 0.2f, 1, 3);
      break;
    case Hit::Shock: {  // blue sparks off the body; the fluid misted, not sprayed
      zap(at, alt);
      Fluid mist = f; mist.weight = 0.12f; mist.stain = 0;
      spray(at, alt, ang, PIF, std::max(2, n / 2), 10, 30, 10, 30, mist, 0);
      break; }
  }
  (void)dusty;
}

void Particles::drip(Vector2 at, float alt, const Fluid& f, bool trail) {
  P q{};
  if (f.weight < 0.5f) {   // dust: a mote sifts off it
    q.kind = Dust; q.tint = f.wet; q.p = { at.x, at.y, alt }; q.v = { r.range(-6, 6), r.range(-3, 3), r.range(-6, 4) };
    q.max = q.life = r.range(0.6f, 1.0f); q.sheet = f.glow; spawn(q); return;
  }
  q.kind = Drop; q.tint = f.wet; q.visc = f.viscosity; q.pitch = f.weight;
  const bool lay = trail && f.stain > 0 && trails < TRAILS;
  q.yawRate = lay ? std::clamp(f.stain * 0.7f, 4.0f, 8.0f) : 0; q.yaw = lay ? 1.0f : 0;
  if (lay) trails++;
  q.p = { at.x, at.y, alt }; q.v = { r.range(-4, 4), r.range(-2, 2), r.range(-10, 5) };
  q.max = q.life = 2.0f; q.seed = r.range(0, 100); q.sheet = f.glow; spawn(q);
}

void Particles::footDust(Vector2 at) {
  P q{}; q.kind = Puff; q.p = { at.x + r.range(-3, 3), at.y + r.range(-1, 1), 1 }; q.v = { r.range(-8, 8), r.range(-3, 3), r.range(3, 7) };
  q.max = q.life = r.range(0.35f, 0.55f); q.seed = r.range(0, 100); q.visc = 0.3f; q.tint = { 168, 150, 124, 150 }; spawn(q);
}

void Particles::gush(Vector2 at, float alt, const Fluid& f, float size) {
  const bool dusty = f.weight < 0.5f;
  int n = (int)std::clamp(size * (dusty ? 1.8f : 1.3f - f.viscosity * 0.6f), 6.0f, 36.0f);
  for (int i = 0; i < n; i++) {
    float a = r.range(0, TAU), sp = r.range(20, 70) * (0.6f + size * 0.025f) * (1.1f - f.viscosity * 0.5f);
    P q{}; q.kind = dusty ? Dust : Drop; q.tint = f.wet; q.visc = f.viscosity; q.pitch = f.weight; q.yawRate = f.stain;
    q.p = { at.x, at.y, alt + r.range(4, 12) }; q.v = { std::cos(a) * sp, std::sin(a) * sp * 0.6f, r.range(30, 90) * (dusty ? 0.35f : 1.0f) };
    q.max = q.life = dusty ? r.range(0.9f, 1.6f) : 2.5f; q.seed = r.range(0, 100); q.sheet = f.glow; spawn(q);
  }
  if (f.stain > 0)   // the pool: thick fluids pool wider and stay longer
    for (int i = 0; i < (int)(n * 0.7f); i++) {
      float a = r.range(0, TAU), d = std::sqrt(r.f()) * size * (0.7f + f.viscosity * 0.5f);
      P k{}; k.kind = Stain; k.p = { at.x + std::cos(a) * d, at.y + std::sin(a) * d * (44.0f / 64.0f), 0 }; k.max = k.life = f.stain * r.range(0.8f, 1.2f);
      k.tint = f.dry; k.visc = f.viscosity; k.seed = r.range(0, 100); spawn(k);
    }
  for (int i = 0; i < 4; i++) { P w{}; w.kind = Bloom; w.p = { at.x, at.y, alt + 8 }; w.v = { r.range(-8, 8), r.range(-4, 4), r.range(20, 34) }; w.max = w.life = 1.0f; spawn(w); }   // freed light
}

void Particles::flare(Vector2 at, float alt, int kind, float size) {
  if (kind == 1) {          // fire: embers leap off the target
    for (int i = 0; i < 8; i++) { P q{}; q.kind = Ember; q.p = { at.x + r.range(-4, 4), at.y + r.range(-2, 2), alt }; q.v = { r.range(-20, 20), r.range(-10, 10), r.range(30, 70) }; q.max = q.life = r.range(0.4f, 0.8f); spawn(q); }
  } else if (kind == 2) {   // poison: green droplets
    Fluid venom{ { 140, 220, 80, 255 }, { 70, 120, 40, 255 }, 0.4f, 1.0f, true, 1.5f };
    bleed(at, alt, { 0, 1 }, venom, 6);
  } else if (kind == 3) {   // blast: a flash, a ring of sparks, a scorch
    P fl{}; fl.kind = Flash; fl.p = { at.x, at.y, alt }; fl.max = fl.life = 0.25f; fl.visc = size; spawn(fl);
    for (int i = 0; i < 18; i++) { float a = i / 18.0f * TAU; P q{}; q.kind = Spark; q.p = { at.x, at.y, alt }; q.v = { std::cos(a) * size * 3, std::sin(a) * size * 2, r.range(10, 50) }; q.max = q.life = r.range(0.3f, 0.6f); spawn(q); }
    for (int i = 0; i < 6; i++) { float a = r.range(0, TAU), d = r.range(0, size * 0.6f); P k{}; k.kind = Stain; k.p = { at.x + std::cos(a) * d, at.y + std::sin(a) * d * 0.69f, 0 }; k.max = k.life = 4; k.tint = { 40, 32, 30, 255 }; k.visc = 0.6f; spawn(k); }
  } else if (kind == 4) {   // magic (Pip's wand): a soft flash and sparks spiralling up, no scorch
    P fl{}; fl.kind = Flash; fl.p = { at.x, at.y, alt }; fl.max = fl.life = 0.3f; fl.visc = size * 0.7f; spawn(fl);
    for (int i = 0; i < 16; i++) { float a = i / 16.0f * TAU; P q{}; q.kind = Spark; q.p = { at.x + std::cos(a) * size * 0.5f, at.y + std::sin(a) * size * 0.35f, alt * 0.5f + i * 0.8f };
      q.v = { -std::sin(a) * size * 2.2f, std::cos(a) * size * 1.5f, r.range(25, 60) }; q.max = q.life = r.range(0.4f, 0.75f); spawn(q); }
  }
}

void Particles::zap(Vector2 at, float z) {
  for (int i = 0; i < 6; i++) {
    const float a = r.range(0, TAU), sp = r.range(30, 80);
    P q{}; q.kind = Spark; q.p = { at.x, at.y, z }; q.v = { std::cos(a) * sp, std::sin(a) * sp * 0.69f, r.range(10, 60) };
    q.max = q.life = r.range(0.15f, 0.35f); q.tint = { 200, 236, 255, 255 }; spawn(q);
  }
}

void Particles::scorch(Vector2 at, float size, float secs, bool slag) {
  const int n = slag ? 7 : 2;
  for (int i = 0; i < n; i++) {   // a glowing patch (orange: it reads as heat on the ground), then a dark scorch it leaves
    float a = r.range(0, TAU), d = i ? r.range(0, size * 0.5f) : 0;
    P k{}; k.kind = Stain; k.p = { at.x + std::cos(a) * d, at.y + std::sin(a) * d * 0.69f, 0 }; k.max = k.life = secs * r.range(0.85f, 1.1f);
    k.tint = slag ? Color{ 255, 96, 30, 255 } : Color{ 255, 130, 50, 255 }; k.visc = slag ? 0.9f : 0.35f; k.seed = r.range(0, 100); spawn(k);
  }
  P s{}; s.kind = Stain; s.p = { at.x, at.y, 0 }; s.max = s.life = secs + 3; s.tint = { 46, 36, 32, 255 }; s.visc = slag ? 1.0f : 0.45f; s.seed = r.range(0, 100); spawn(s);
}

void Particles::coalBurst(Vector2 at, float radius, float k) {
  { P fl{}; fl.kind = Flash; fl.p = { at.x, at.y, 6 }; fl.max = fl.life = 0.1f; fl.visc = radius * 0.12f * k; spawn(fl); }   // a brief, small flash
  const int chunks = 4 + (int)(10 * k);
  for (int i = 0; i < chunks; i++) {                     // coal chunks, thrown out and up
    float a = r.range(0, TAU), sp = r.range(20, 70) * (0.6f + 0.4f * k);
    P c{}; c.kind = Coal; c.p = { at.x + std::cos(a) * 3, at.y + std::sin(a) * 2, 5 };
    c.v = { std::cos(a) * sp, std::sin(a) * sp * 0.69f, r.range(70, 140) * (0.6f + 0.4f * k) };
    c.max = c.life = 6; c.pitch = 0; c.visc = r.range(0.6f, 1.4f); c.seed = r.range(0, 100); spawn(c);
  }
  const int flecks = 6 + (int)(18 * k);
  for (int i = 0; i < flecks; i++) {                     // sparks: fast, falling
    float a = r.range(0, TAU), sp = r.range(60, 190) * k;
    P f{}; f.kind = Fleck; f.p = { at.x, at.y, r.range(3, 10) };
    f.v = { std::cos(a) * sp, std::sin(a) * sp * 0.69f, r.range(40, 210) * k };
    f.max = f.life = r.range(0.45f, 0.9f); f.pitch = 0; f.seed = r.range(0, 100); spawn(f);
  }
  const int puffs = 3 + (int)(5 * k);
  for (int i = 0; i < puffs; i++) {                      // soot: a few small puffs round the blast
    float a = i / (float)puffs * TAU + r.range(-0.3f, 0.3f), d = r.range(2, radius * 0.35f);
    P s{}; s.kind = Puff; s.p = { at.x + std::cos(a) * d, at.y + std::sin(a) * d * 0.69f, r.range(4, 10) };
    s.v = { std::cos(a) * r.range(12, 30), std::sin(a) * r.range(8, 20), r.range(8, 22) };
    s.max = s.life = r.range(0.6f, 1.05f); s.visc = r.range(0.8f, 1.2f) * (0.6f + 0.4f * k);
    unsigned char g = (unsigned char)r.rangei(40, 62); s.tint = { g, (unsigned char)(g * 0.94f), (unsigned char)(g * 0.92f), 255 };
    s.seed = r.range(0, 100); spawn(s);
  }
  for (int i = 0; i < 4 + (int)(6 * k); i++) {           // dirt kicked up low
    float a = r.range(0, TAU);
    P q{}; q.kind = Dust; q.tint = { 150, 128, 96, 255 }; q.p = { at.x, at.y, 2 };
    q.v = { std::cos(a) * r.range(40, 80) * k, std::sin(a) * r.range(26, 50) * k, r.range(10, 40) };
    q.max = q.life = r.range(0.4f, 0.7f); q.seed = r.range(0, 100); spawn(q);
  }
  const int ring = 10 + (int)(10 * k);
  for (int i = 0; i < ring; i++) {                       // a shock ring: dust racing out low along the ground
    float a = (i + r.range(-0.3f, 0.3f)) / ring * TAU, sp = r.range(110, 150) * (0.5f + 0.5f * k);
    P q{}; q.kind = Dust; q.tint = { 168, 150, 120, 255 }; q.p = { at.x + std::cos(a) * 4, at.y + std::sin(a) * 3, 1.5f };
    q.v = { std::cos(a) * sp, std::sin(a) * sp * 0.69f, r.range(4, 14) };
    q.max = q.life = r.range(0.28f, 0.4f); q.seed = r.range(0, 100); spawn(q);
  }
  scorch(at, radius * 0.6f * (0.5f + 0.5f * k), 1.4f, false);
}

void Particles::slagSplash(Vector2 at, float radius, float secs) {
  { P fl{}; fl.kind = Flash; fl.p = { at.x, at.y, 6 }; fl.max = fl.life = 0.1f; fl.visc = radius * 0.1f; spawn(fl); }
  for (int i = 0; i < 9; i++) {   // the main pool: a cluster of overlapping blobs, the middle ones biggest
    float a = i ? r.range(0, TAU) : 0, d = i ? r.range(radius * 0.15f, radius * 0.55f) : 0;
    P k{}; k.kind = Slag; k.p = { at.x + std::cos(a) * d, at.y + std::sin(a) * d * 0.69f, 0 };
    k.max = k.life = secs * r.range(0.85f, 1.05f); k.visc = (i ? r.range(1.6f, 2.6f) : 3.4f) * radius / 46; k.seed = r.range(0, 100); spawn(k);
  }
  for (int i = 0; i < 14; i++) {  // molten drops thrown out low: they splat into little pools
    float a = r.range(0, TAU), sp = r.range(40, 110);
    P q{}; q.kind = SlagDrop; q.p = { at.x, at.y, 4 }; q.v = { std::cos(a) * sp, std::sin(a) * sp * 0.69f, r.range(60, 120) };
    q.max = q.life = secs * 0.6f; q.visc = r.range(0.5f, 1.0f); q.seed = r.range(0, 100); spawn(q);
  }
  for (int i = 0; i < 4; i++) { P s2{}; s2.kind = Puff; s2.p = { at.x + r.range(-8, 8), at.y + r.range(-4, 4), 6 }; s2.v = { r.range(-10, 10), r.range(-5, 5), r.range(12, 24) }; s2.max = s2.life = r.range(0.8f, 1.2f); s2.visc = 1.0f; s2.tint = { 52, 46, 44, 255 }; s2.seed = r.range(0, 100); spawn(s2); }
}

void Particles::flameLick(Vector2 at, float z, bool withSmoke) {
  P f{}; f.kind = Flame; f.p = { at.x, at.y, z }; f.v = { r.range(-6, 6), r.range(-2, 2), r.range(50, 90) };
  f.max = f.life = r.range(0.22f, 0.42f); f.seed = r.range(0, 100); spawn(f);
  if (withSmoke) { P s{}; s.kind = Puff; s.p = { at.x, at.y, z + 6 }; s.v = { r.range(-4, 4), r.range(-2, 2), r.range(18, 30) }; s.max = s.life = r.range(0.7f, 1.1f); s.visc = 0.45f; s.tint = { 54, 48, 46, 255 }; s.seed = r.range(0, 100); spawn(s); }
}

void Particles::muzzle(Vector2 at, float z) {
  for (int i = 0; i < 3; i++) {
    P s{}; s.kind = Puff; s.p = { at.x + r.range(-3, 3), at.y + r.range(-2, 2), z + r.range(0, 4) };
    s.v = { r.range(-10, 10), r.range(-5, 5), r.range(14, 30) }; s.max = s.life = r.range(0.5f, 0.85f);
    s.visc = r.range(0.6f, 0.9f); unsigned char g = (unsigned char)r.rangei(96, 128); s.tint = { g, (unsigned char)(g * 0.96f), (unsigned char)(g * 0.94f), 255 }; s.seed = r.range(0, 100); spawn(s);
  }
  for (int i = 0; i < 5; i++) {
    P f{}; f.kind = Fleck; f.p = { at.x, at.y, z }; f.v = { r.range(-40, 40), r.range(-20, 20), r.range(30, 90) };
    f.max = f.life = r.range(0.4f, 0.8f); f.pitch = 0; f.seed = r.range(0, 100); spawn(f);
  }
}

void Particles::cinder(Vector2 at, bool slag) {
  P q{}; q.kind = Ember; q.p = { at.x + r.range(-6, 6), at.y + r.range(-3, 3), 2 }; q.v = { r.range(-8, 8), r.range(-4, 4), r.range(26, 56) };
  q.max = q.life = r.range(0.5f, 1.1f); q.seed = r.range(0, 100); spawn(q);
  if (slag && r.chance(0.06f)) {   // now and then a wisp of smoke off the slag
    P m{}; m.kind = Smoke; m.p = { at.x + r.range(-4, 4), at.y, 4 }; m.v = { r.range(-4, 4), r.range(-2, 2), r.range(14, 26) };
    m.max = m.life = r.range(1.2f, 2.0f); m.seed = r.range(0, 100); m.tint = { 70, 62, 60, 255 }; spawn(m);
  }
}

void Particles::smoke(Vector2 at, float z, int n, float spread) {
  for (int i = 0; i < n; i++) {
    P q{}; q.kind = Smoke; q.p = { at.x + r.range(-spread, spread), at.y + r.range(-spread, spread) * 0.5f, z + r.range(0, 10) };
    q.v = { r.range(-12, 12), r.range(-5, 5), r.range(20, 50) }; q.max = q.life = r.range(3.0f, 5.5f); q.seed = r.range(0, 100);
    unsigned char g = (unsigned char)r.rangei(96, 150); q.tint = { g, (unsigned char)(g * 0.96f), (unsigned char)(g * 0.95f), 255 };
    spawn(q);
  }
}

void Particles::dustRing(Vector2 at, float radius, bool motes) {
  for (int i = 0; i < 26; i++) {
    float a = i / 26.0f * TAU + r.range(-0.1f, 0.1f);
    P q{}; q.kind = Dust; q.tint = { 200, 184, 150, 255 }; q.visc = 0; q.pitch = 0.1f;
    q.p = { at.x + std::cos(a) * radius * 0.6f, at.y + std::sin(a) * radius * 0.42f, 3 }; q.v = { std::cos(a) * r.range(40, 80), std::sin(a) * r.range(26, 50), r.range(6, 26) };
    q.max = q.life = r.range(0.7f, 1.3f); q.seed = r.range(0, 100); spawn(q);
  }
  if (motes) for (int i = 0; i < 12; i++) { P w{}; w.kind = Bloom; w.p = { at.x + r.range(-radius, radius) * 0.6f, at.y + r.range(-6, 6), 6 }; w.v = { r.range(-6, 6), r.range(-3, 3), r.range(30, 60) }; w.max = w.life = r.range(0.9f, 1.5f); spawn(w); }
}

void Particles::bloom(Vector2 at, const Map& m) {
  for (int i = 0; i < 28; i++) {   // a ring of light and petals bursting outward
    float a = i / 28.0f * TAU + r.range(-0.1f, 0.1f);
    P q{}; q.kind = Bloom; q.p = { at.x, at.y, 6 }; q.v = { std::cos(a) * r.range(40, 70), std::sin(a) * r.range(26, 44), r.range(10, 30) };
    q.max = q.life = r.range(1.2f, 1.8f); q.seed = a; spawn(q);
    if (i % 2 == 0) { P f{}; f.kind = Petal; f.p = { at.x, at.y, 10 }; f.v = q.v; f.max = f.life = r.range(4, 6); f.yaw = a; f.yawRate = r.range(-3, 3); f.pitch = 0; f.pitchRate = r.range(3, 6); f.seed = r.range(0, 100); spawn(f); }
  }
  // birds in the nearest trees take off
  const Prop* tree = nullptr; float best = 1e9f;
  for (auto& p : m.props) if (p.el == Element::Tree || p.el == Element::Conifer) { float d = groundDist(p.pos, at); if (d < best) { best = d; tree = &p; } }
  if (tree && best < 260) {
    float away = std::atan2(tree->pos.y - at.y, tree->pos.x - at.x);
    for (int i = 0; i < r.rangei(4, 8); i++) {
      P b{}; b.kind = Bird; b.p = { tree->pos.x + r.range(-12, 12), tree->pos.y + r.range(-6, 6), r.range(40, 60) };
      b.yaw = away + r.range(-0.6f, 0.6f); b.max = b.life = r.range(4, 6); b.seed = r.range(0, 100); spawn(b);
    }
  }
}

int Particles::pushers(Vector4* out, int max) const {
  int n = 0;
  for (auto& q : ps) {
    if (n >= max) break;
    if (q.kind == Bloom && q.life > q.max - 0.6f) out[n++] = { q.p.x, q.p.y, 26, 1.0f };
    else if (q.kind == Crawler) out[n++] = { q.p.x, q.p.y, 16, 0.8f };
  }
  return n;
}

void Particles::ripple(Vector2 at, float size) {
  P q{}; q.kind = Ripple; q.p = { at.x, at.y, 0 }; q.max = q.life = 0.9f * (0.6f + size * 0.4f); q.seed = size; spawn(q);
}
void Particles::splash(Vector2 at) {
  P q{}; q.kind = Splash; q.p = { at.x, at.y, 0 }; q.max = q.life = 0.32f; spawn(q);
}

// Ponds come alive by style: clear water glints in the sun and ripples, fish leap from the clear,
// lily and lotus ponds, springs / toxic / tar / boiling ink bubble, the ember lake spits fire,
// frozen water sparkles with frost, mist drifts low over the rest.
void Particles::water(float dt, float t, const Map& m, const std::function<int(float)>& chance) {
  const bool dark = m.world == World::Dark;
  darkWorld = dark;
  auto inside = [&](const PondShape& pd, float k) { float a = r.range(0, TAU), d = std::sqrt(r.f()) * k; return Vector2{ pd.c.x + std::cos(a) * pd.rx * d, pd.c.y + std::sin(a) * pd.ry * d }; };
  for (const auto& pd : m.ponds) {
    const int s = pd.style;
    const float area = pd.rx * pd.ry / 2800.0f;   // ~1 for a 70 x 40 pond
    const bool frozen = (!dark && s == 7) || (dark && s == 4);
    const bool lava = dark && s == 3;
    const bool bubbly = (!dark && s == 9) || (dark && (s == 2 || s == 5 || s == 8));
    const bool fishy = (!dark && (s == 0 || s == 1 || s == 8 || s == 5)) || (dark && s == 6);
    if (frozen) {
      for (int k = chance(area * 9); k > 0; k--) { Vector2 p = inside(pd, 0.9f); P q{}; q.kind = Frost; q.p = { p.x, p.y, 0.5f }; q.max = q.life = r.range(0.4f, 0.9f); q.seed = r.range(0, 100); spawn(q); }
      continue;
    }
    if (lava) {
      for (int k = chance(area * 5); k > 0; k--) { Vector2 p = inside(pd, 0.8f); P q{}; q.kind = Lava; q.p = { p.x, p.y, 0 };
        q.v = { r.range(-10, 10), r.range(-5, 5), r.range(30, 60) }; q.max = q.life = 2; q.seed = r.range(0, 100); spawn(q); }
      continue;
    }
    for (int k = chance(area * (dark ? 2.5f : 6.0f)); k > 0; k--) { Vector2 p = inside(pd, 0.85f); P q{}; q.kind = Glint; q.p = { p.x, p.y, 0.5f }; q.max = q.life = r.range(0.25f, 0.6f); q.seed = r.range(0, 100); spawn(q); }
    for (int k = chance(area * 1.2f); k > 0; k--) ripple(inside(pd, 0.8f), r.range(0.5f, 1.0f));
    if (bubbly) for (int k = chance(area * 5); k > 0; k--) { Vector2 p = inside(pd, 0.7f); P q{}; q.kind = Bubble; q.p = { p.x, p.y, 0 }; q.max = q.life = 2; spawn(q); }
    if (fishy && r.chance(dt * 0.35f * std::min(2.0f, area))) {
      Vector2 p = inside(pd, 0.5f); float yaw = r.range(0, TAU);
      P q{}; q.kind = Fish; q.p = { p.x, p.y, 0 }; q.yaw = yaw; q.v = { std::cos(yaw) * 26, std::sin(yaw) * 18, 62 }; q.max = q.life = 2; q.seed = r.range(0, 100);
      spawn(q); splash(p); ripple(p);
    }
    for (int k = chance(area * (dark ? 0.9f : 0.45f)); k > 0; k--) { Vector2 p = inside(pd, 0.6f); P q{}; q.kind = Mist; q.p = { p.x - 20, p.y, 2 }; q.max = q.life = r.range(5, 8); q.seed = r.range(0, 100); spawn(q); }
  }
}

// Weather over the whole island (spawned in a band around the visible map, falling from high up).
void Particles::weather(float dt, float t, const Map& m, const Rectangle& vis, const std::function<int(float)>& chance) {
  (void)t;
  // Spawn over what the camera sees (+ a margin for drift and the fall's slant), at a steady
  // on-screen density, capped so a zoomed-out view never floods the budget.
  Rectangle a = { std::max(-60.0f, vis.x - 60), std::max(-20.0f, vis.y - 20), std::min(vis.width + 120, m.W + 80), std::min(vis.height + 220, m.H + 40) };
  const float area = a.width * a.height;
  auto rx = [&]() { return r.range(a.x, a.x + a.width); };
  auto ry = [&]() { return r.range(a.y, a.y + a.height); };
  switch (m.weather) {
    case Weather::Rain:
      for (int k = chance(std::min(area / 110.0f, 1300.0f) / 0.35f); k > 0; k--) {
        P q{}; q.kind = Rain; q.p = { rx(), ry(), r.range(120, 260) };
        q.v = { 70, 0, -560 }; q.max = q.life = 1.2f; q.seed = r.range(0, 100); spawn(q);
      }
      break;
    case Weather::Snow:
      for (int k = chance(std::min(area / 900.0f, 700.0f) / 8.0f); k > 0; k--) {
        P q{}; q.kind = Snow; q.p = { rx(), ry(), r.range(60, 180) }; q.max = q.life = 14; q.seed = r.range(0, 100); spawn(q);
      }
      break;
    case Weather::Ash:
      for (int k = chance(std::min(area / 1400.0f, 500.0f) / 8.0f); k > 0; k--) {
        P q{}; q.kind = r.chance(0.18f) ? Ember : Ash; q.p = { rx(), ry(), r.range(60, 180) };
        q.max = q.life = q.kind == Ember ? r.range(3, 5) : 14; q.yaw = r.range(0, TAU); q.yawRate = r.range(-2, 2); q.pitch = r.range(0, TAU); q.pitchRate = r.range(2, 5); q.seed = r.range(0, 100);
        if (q.kind == Ember) q.v = { 10, 0, -8 };
        spawn(q);
      }
      break;
    case Weather::Windy:
      for (int k = chance(10); k > 0; k--) {
        P q{}; q.kind = Streak; q.p = { rx() - 80, ry(), r.range(10, 50) }; q.v = { 230, 0, 0 }; q.max = q.life = r.range(0.6f, 1.1f); spawn(q);
      }
      break;
    default: break;
  }
  (void)dt;
}

void Particles::submit(Renderer& R, const ArtSet& a, float t) const {
  const auto& fx = a.fx;
  if (!fx.ok) return;
  auto headingDir = [](float yaw) { int d = (int)std::lround(yaw / TAU * 16) % 16; return d < 0 ? d + 16 : d; };
  for (const auto& q : ps) {
    DrawItem d;
    d.pos = { q.p.x, q.p.y - q.p.z };
    d.depth = depthAt(q.p.y) + 0.3f;
    d.lift = q.p.z;
    float fade = std::clamp(q.life / 1.2f, 0.0f, 1.0f);
    int tumble = ((int)std::floor(q.pitch / (PIF / 4)) % 4 + 4) % 4;
    switch (q.kind) {
      case Leaf: case Petal: case Needle: case Crumb: case Shard: {
        int sheet = q.kind == Leaf ? fx.leaf[q.sheet % 3] : q.kind == Petal ? fx.petal : q.kind == Needle ? fx.needle : q.kind == Crumb ? fx.crumb : fx.shard;
        d.sprite = sheet + headingDir(q.yaw) * 4 + (q.landed ? 0 : tumble);
        d.shadow = q.landed ? 0 : 0.8f;
        d.tint.a = (unsigned char)(255 * (q.landed ? fade : 1.0f));
        if (q.kind == Crumb && q.p.z < 0) d.depth = depthAt(q.p.y) + 12;   // falling past the rim: in front of the island's face
        break; }
      case Critter: {
        int flap = (int)(t * 14 + q.seed) % 4;
        d.sprite = fx.critter + headingDir(q.yaw + PIF / 2) * 4 + flap;
        d.shadow = 0.8f;
        break; }
      // ---- the fine specks: drawn finer than an art pixel (Renderer::dot), never as blocks
      case Firefly: {
        float blink = std::sin(t * 3.1f + q.seed * 1.7f) * 0.5f + 0.5f;
        if (blink < 0.25f) continue;
        Color c = darkWorld ? Color{ 127, 240, 230, 255 } : Color{ 232, 255, 138, 255 };
        c.a = (unsigned char)(255 * std::min(1.0f, blink * 1.4f) * std::min(1.0f, fade * 2));
        R.dot(d.pos, c, 1.2f, true);
        continue; }
      case Ember: {
        float age = 1 - q.life / q.max;
        Color c = heartHp < 0.25f ? (age < 0.3f ? Color{ 255, 192, 96, 255 } : Color{ 190, 70, 48, 255 })
                : heartHp < 0.5f ? Color{ 255, 192, 96, 255 } : (age < 0.5f ? Color{ 255, 246, 216, 255 } : Color{ 255, 192, 96, 255 });   // redder as the flame weakens
        c.a = (unsigned char)(255 * std::min(1.0f, q.life * 2));
        R.dot(d.pos, c, 1.0f, true);
        continue; }
      case Spark: { const Color sc = q.tint.a ? q.tint : Color{ 255, 244, 208, 255 }; R.dot(d.pos, { sc.r, sc.g, sc.b, (unsigned char)(255 * std::min(1.0f, q.life * 3)) }, 1.0f, true); continue; }
      case Spore: R.dot(d.pos, { 184, 138, 255, (unsigned char)(255 * std::min(1.0f, std::min(q.life, (q.max - q.life) * 2))) }, 1.0f, true); continue;
      case Pollen: { const unsigned char a = (unsigned char)(230 * std::min(1.0f, std::min(q.life, (q.max - q.life) * 2)));
        R.dot(d.pos, darkWorld ? Color{ 138, 132, 168, a } : Color{ 255, 248, 224, a }, 1.0f, false); continue; }
      case Rain: {
        float slant = std::clamp((q.v.x / 560.0f) / 0.22f, 0.0f, 3.0f);
        d.sprite = fx.rain + (int)std::lround(slant);
        d.tint.a = 150;
        break; }
      case Snow: R.dot(d.pos, { 244, 248, 255, (unsigned char)(235 * (q.landed ? fade : 1.0f)) }, 1.6f, false); continue;
      case Ash: d.sprite = fx.ash + headingDir(q.yaw) * 4 + (q.landed ? 0 : tumble); d.shadow = q.landed ? 0 : 0.6f; d.tint.a = (unsigned char)(255 * (q.landed ? fade : 1.0f)); break;
      case Splash: d.sprite = fx.splash + std::clamp((int)((1 - q.life / q.max) * 4), 0, 3); break;
      case Ripple: { d.sprite = fx.ripple + std::clamp((int)((1 - q.life / q.max) * 6), 0, 5); d.layer = LAYER_DECAL; d.tint.a = (unsigned char)(220 * std::min(1.0f, q.life * 2.5f));
        d.scale = 0.6f + q.seed * 0.5f; break; }
      case Glint: case Frost: { float tw = std::sin((1 - q.life / q.max) * PIF);
        R.dot(d.pos, q.kind == Glint ? (darkWorld ? Color{ 200, 216, 255, (unsigned char)(255 * tw) } : Color{ 255, 255, 255, (unsigned char)(255 * tw) }) : Color{ 216, 240, 255, (unsigned char)(255 * tw) }, 1.0f, true); continue; }
      case Fish: d.sprite = fx.fish + headingDir(q.yaw + PIF / 2) * 4 + (int)(t * 10 + q.seed) % 4; d.shadow = 0.7f; break;
      case Bubble: d.sprite = fx.bubble; break;
      case Lava: {
        if (q.sheet == 1) { d.sprite = fx.blob[pix3::FX_INK]; d.scale = 0.7f; break; }   // ink droplet
        float age = 1 - q.life / q.max; d.sprite = fx.blob[age < 0.4f ? pix3::FX_EMBER_HOT : pix3::FX_EMBER_MID]; break; }
      case Mist: { float in = std::min(1.0f, std::min(q.max - q.life, q.life) / 1.5f); d.sprite = fx.mist; d.tint.a = (unsigned char)(70 * in); break; }
      case Bird: case Crow: d.sprite = fx.bird + headingDir(q.yaw + PIF / 2) * 4 + (int)(t * (q.kind == Crow ? 7 : 12) + q.seed) % 4; d.shadow = 0.6f; break;
      case Bloom: { float k2 = q.life / q.max; d.sprite = fx.blob[pix3::FX_WISP]; d.tint.a = (unsigned char)(255 * std::min(1.0f, k2 * 1.5f)); break; }
      case Crawler: d.sprite = fx.blob[pix3::FX_INK]; d.layer = LAYER_DECAL; d.tint.a = 230; break;
      case Drop: {
        d.sprite = fx.blob[q.sheet ? pix3::FX_DROP_GLOW : pix3::FX_DROP]; d.tint = q.tint;
        d.scale = (0.35f + q.visc * 0.8f) * 0.6f;   // thin ink: specks; thick sap: small globs
        d.stretchY = 1 + std::min(1.2f, std::abs(q.v.z) * 0.006f * (0.4f + q.visc));   // thick globs stretch as they fall
        d.shadow = 0.4f; break; }
      case Dust: { Color c = q.tint; c.a = (unsigned char)(220 * std::min(1.0f, q.life / q.max * 1.6f)); R.dot(d.pos, c, 1.0f, true); continue; }
      case Swipe: { const float k = q.life / q.max; Color c = q.tint; c.a = (unsigned char)(c.a * k); R.dot(d.pos, c, 1.0f, true); continue; }   // a blade's streak: still, fading fast
      case Stain: { d.sprite = fx.blob[pix3::FX_STAIN]; d.layer = LAYER_DECAL; d.tint = q.tint; d.tint.a = (unsigned char)(220 * std::min(1.0f, q.life / 1.5f)); d.scale = (0.3f + q.visc * 0.9f + std::fmod(q.seed, 1.0f) * 0.2f) * 0.65f; break; }
      case Smoke: {   // swells, rises, thins
        float age = 1 - q.life / q.max;
        d.sprite = fx.blob[pix3::FX_STAIN]; d.tint = q.tint; d.tint.a = (unsigned char)(225 * std::min(1.0f, age * 6) * (1 - age * age));
        d.scale = 1.6f + age * 6.0f + std::fmod(q.seed, 1.0f) * 1.5f; d.shadow = 0.2f * (1 - age); break; }
      case Coal: {   // a coal lump: hot in the air; on the ground it cools: glowing, then dull red, then a black lump that fades
        d.shadow = q.landed ? 0 : 0.4f;
        // its shape: tumbling through four orientations in the air, lying still in one on the ground
        const int shape = q.landed ? (int)q.seed % 4 : (int)(q.seed + (6.0f - q.life) * (14 + std::fmod(q.seed, 7.0f) * 2)) % 4;
        if (!q.landed && q.max > 5) { d.sprite = fx.coal[0][shape]; d.flip = std::fmod(q.seed, 2.0f) < 1; break; }   // still on its first flight
        const float age = 1 - q.life / q.max;
        d.sprite = fx.coal[age < 0.3f ? 0 : age < 0.65f ? 1 : 2][shape]; d.flip = std::fmod(q.seed, 2.0f) < 1;
        if (age >= 0.65f) d.tint.a = (unsigned char)(255 * std::min(1.0f, q.life * 1.4f));
        break; }
      case SlagDrop: d.sprite = fx.coal[0][(int)(q.seed + q.life * 18) % 4]; d.shadow = 0.5f; break;
      case Flame: {
        const float age = 1 - q.life / q.max;
        d.sprite = fx.blob[age < 0.3f ? pix3::FX_MOTE_HOT : age < 0.65f ? pix3::FX_EMBER_MID : pix3::FX_EMBER_COOL];
        d.tint = age < 0.3f ? Color{ 255, 236, 150, 255 } : age < 0.65f ? Color{ 255, 140, 50, 255 } : Color{ 200, 60, 30, 255 };
        d.glowTint = d.tint; d.tint.a = (unsigned char)(255 * std::min(1.0f, q.life / q.max * 3));
        break; }
      case Slag: {   // spreads out fast, then cools: bright orange, deep red, a dark crust that fades
        const float age = 1 - q.life / q.max, grow = std::min(1.0f, age / 0.08f);
        d.sprite = fx.blob[pix3::FX_STAIN]; d.layer = LAYER_DECAL;
        d.scale = q.visc * (0.35f + 0.65f * grow) * (1 + 0.04f * std::sin(t * 6 + q.seed));
        Color hot = { 255, 140, 46, 255 }, red = { 196, 58, 26, 255 }, crust = { 58, 40, 36, 255 };
        auto mixc = [](Color x, Color y, float k) { return Color{ (unsigned char)(x.r + (y.r - x.r) * k), (unsigned char)(x.g + (y.g - x.g) * k), (unsigned char)(x.b + (y.b - x.b) * k), 255 }; };
        d.tint = age < 0.35f ? mixc(hot, red, age / 0.35f) : mixc(red, crust, std::min(1.0f, (age - 0.35f) / 0.4f));
        d.tint.a = (unsigned char)(235 * std::min(1.0f, q.life / 1.2f));
        break; }
      case Fleck: {   // a thrown spark: orange, cooling to red as it falls
        const float a = q.life / q.max;
        Color c = a > 0.45f ? Color{ 255, 196, 110, 255 } : Color{ 255, 120, 60, 255 };
        c.a = (unsigned char)(255 * std::min(1.0f, a * 2.5f));
        R.dot(d.pos, c, 1.0f, true); continue; }
      case Puff: {   // a small soot puff: swells and thins quickly
        const float age = 1 - q.life / q.max;
        d.sprite = fx.blob[pix3::FX_STAIN]; d.tint = q.tint; d.tint.a = (unsigned char)(225 * std::min(1.0f, age * 7) * (1 - age) * (1 - age));
        d.scale = q.visc * (0.45f + age * 1.3f); d.shadow = 0; break; }
      case Flash: { d.sprite = fx.blob[pix3::FX_STAIN]; d.tint = { 255, 226, 150, (unsigned char)(230 * q.life / q.max) }; d.scale = 0.6f + q.visc * 0.05f * (1.5f - q.life / q.max); break; }   // a round flash, no halo
      case Ink: { d.sprite = fx.blob[pix3::FX_INK]; d.layer = LAYER_DECAL; d.tint.a = (unsigned char)(200 * std::min(1.0f, q.life / 1.5f)); d.scale = 0.8f; break; }
      case Streak: d.sprite = fx.streak; d.tint.a = (unsigned char)(110 * std::sin((1 - q.life / q.max) * PIF)); break;
      default: d.sprite = fx.blob[pix3::FX_WISP]; break;
    }
    R.draw(d);
  }
}

} // namespace ew
