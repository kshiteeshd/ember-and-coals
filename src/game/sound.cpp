// All audio is synthesized at runtime: SFX are rendered once into small PCM buffers, the music is
// generated live on the audio thread. No asset files, no extra libraries.
#include "game/sound.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace ew::sound {
namespace {

constexpr int SR = 44100;
constexpr int MAX_VOICES = 24;
constexpr float TAU = 6.28318530718f;
constexpr float INV_SR = 1.0f / SR;
constexpr size_t CUES = size_t(Cue::COUNT);

// ---------------------------------------------------------------- helpers

struct Rng {
  uint32_t s = 0x9e3779b9u;
  float next() {   // xorshift32, uniform -1..1
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    return (s >> 8) * (1.0f / 8388608.0f) - 1.0f;
  }
};

inline float clamp01(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }
inline float midiHz(float note) { return 440.0f * std::pow(2.0f, (note - 69.0f) / 12.0f); }

inline float envAt(float t, float dur, float attack, float curve) {
  const float a = attack > 0.0f ? std::min(1.0f, t / attack) : 1.0f;
  const float tail = std::min(1.0f, (dur - t) * 100.0f);
  return a * std::exp(-curve * t) * tail;
}

using Buf = std::vector<float>;

void resize(Buf& b, float seconds) { b.assign(std::max(16, int(seconds * SR)), 0.0f); }

// wave: 0 sine, 1 triangle, 2 saw, 3 square, 4 warm (sine + octave)
void tone(Buf& b, float at, float dur, float f0, float f1, float amp, int wave = 0,
          float attack = 0.003f, float curve = 6.0f, float vib = 0.0f, float vibHz = 5.0f) {
  const int n = int(dur * SR);
  const int i0 = int(at * SR);
  const float ratio = f1 > 1.0f ? f1 / f0 : 1.0f;
  float ph = 0.0f;
  for (int i = 0; i < n; i++) {
    const size_t k = size_t(i0 + i);
    if (k >= b.size()) break;
    const float t = i * INV_SR;
    float f = f0 * std::pow(ratio, t / dur);
    if (vib > 0.0f) f *= 1.0f + vib * std::sin(TAU * vibHz * t);
    ph += TAU * f * INV_SR;
    const float saw = 2.0f * (ph / TAU - std::floor(ph / TAU + 0.5f));
    float v = std::sin(ph);
    if (wave == 1) v = 1.0f - 4.0f * std::fabs(ph / TAU - std::floor(ph / TAU + 0.5f));
    else if (wave == 2) v = saw;
    else if (wave == 3) v = v >= 0.0f ? 1.0f : -1.0f;
    else if (wave == 4) v = std::sin(ph) + 0.35f * std::sin(ph * 2.0f);
    b[k] += amp * envAt(t, dur, attack, curve) * v;
  }
}

// Two cascaded one-pole filters; lowpass by default, highpass when asked.
void noise(Buf& b, float at, float dur, float amp, float cut0, float cut1, bool highpass,
           float attack, float curve, Rng& rng) {
  const int n = int(dur * SR);
  const int i0 = int(at * SR);
  float lp = 0.0f, lp2 = 0.0f;
  for (int i = 0; i < n; i++) {
    const size_t k = size_t(i0 + i);
    if (k >= b.size()) break;
    const float t = i * INV_SR;
    const float cut = cut0 * std::pow(cut1 / cut0, t / dur);
    const float a = 1.0f - std::exp(-TAU * cut * INV_SR);
    const float x = rng.next();
    lp += a * (x - lp);
    lp2 += a * (lp - lp2);
    const float v = highpass ? x - lp : lp2;
    b[k] += amp * envAt(t, dur, attack, curve) * v;
  }
}

void bell(Buf& b, float at, float dur, float f, float amp, float curve = 4.0f,
          float index = 2.0f, float ratio = 2.01f) {
  const int n = int(dur * SR);
  const int i0 = int(at * SR);
  float pc = 0.0f, pm = 0.0f, p2 = 0.0f;
  for (int i = 0; i < n; i++) {
    const size_t k = size_t(i0 + i);
    if (k >= b.size()) break;
    const float t = i * INV_SR;
    const float env = envAt(t, dur, 0.002f, curve);
    pm += TAU * f * ratio * INV_SR;
    pc += TAU * f * INV_SR;
    p2 += TAU * f * 2.76f * INV_SR;
    const float mod = std::sin(pm) * index * env;
    const float v = std::sin(pc + mod) + 0.22f * std::sin(p2 + mod * 0.5f);
    b[k] += amp * env * v;
  }
}

// Karplus-Strong string; bright 0..1, decay 0..1 (closer to 1 rings longer).
void pluck(Buf& b, float at, float dur, float f, float amp, float bright, float decay, Rng& rng) {
  const int len = std::clamp(int(SR / std::max(30.0f, f)), 24, 4000);
  std::array<float, 4001> line{};
  float lp = 0.0f;
  for (int i = 0; i < len; i++) {
    const float x = rng.next();
    lp += bright * (x - lp);
    line[size_t(i)] = lp;
  }
  const int i0 = int(at * SR);
  const int n = int(dur * SR);
  int pos = 0;
  for (int i = 0; i < n; i++) {
    const size_t k = size_t(i0 + i);
    if (k >= b.size()) break;
    const float s = line[size_t(pos)];
    const float nx = line[size_t((pos + 1) % len)];
    line[size_t(pos)] = (s + nx) * 0.5f * decay;
    pos = (pos + 1) % len;
    b[k] += amp * envAt(i * INV_SR, dur, 0.0015f, 1.1f) * s;
  }
}

void finish(Buf& b, float peak = 0.82f) {
  float mx = 0.0f;
  for (float s : b) mx = std::max(mx, std::fabs(s));
  if (mx < 1e-4f) { b.assign(64, 0.0f); return; }
  const float g = peak / mx;
  for (float& s : b) s *= g;
  const int fade = std::min<int>(64, int(b.size() / 4));
  for (int i = 0; i < fade; i++) {
    const float k = float(i) / float(fade);
    b[size_t(i)] *= k;
    b[b.size() - 1 - size_t(i)] *= k;
  }
}

// ---------------------------------------------------------------- cue pack

struct CueInfo { const char* name; float gain; uint8_t priority; uint8_t flags; };
constexpr uint8_t DUCK = 1, MUSICAL = 2;

constexpr std::array<CueInfo, CUES> kCue = {{
  {"Hover", 0.25f, 0, 0},
  {"Click", 0.50f, 0, 0},
  {"Confirm", 0.60f, 0, 0},
  {"Back", 0.55f, 0, 0},
  {"Error", 0.75f, 1, 0},
  {"Level begin", 1.00f, 2, 0},
  {"Pause", 0.75f, 1, 0},
  {"Resume", 0.75f, 1, 0},
  {"Wave warning", 1.00f, 2, DUCK},
  {"Wave start", 1.00f, 2, 0},
  {"Wave clear", 1.00f, 2, 0},
  {"Early call", 0.90f, 1, 0},
  {"Boss", 1.00f, 3, DUCK},
  {"Victory", 1.00f, 3, 0},
  {"Defeat", 1.00f, 3, 0},
  {"Tower build", 0.90f, 1, 0},
  {"Tower upgrade", 0.90f, 2, 0},
  {"Tower spec", 0.90f, 2, 0},
  {"Tower sell", 0.80f, 1, 0},
  {"Bow draw", 0.55f, 1, 0},
  {"Bow release", 0.80f, 1, MUSICAL},
  {"Arrow hit", 0.70f, 1, MUSICAL},
  {"Enemy hit", 0.80f, 1, MUSICAL},
  {"Enemy kill", 0.85f, 1, MUSICAL},
  {"Heavy kill", 0.95f, 2, MUSICAL},
  {"Mortar fire", 0.90f, 1, 0},
  {"Mortar impact", 1.00f, 2, MUSICAL},
  {"Mortar roll", 0.60f, 1, 0},
  {"Mortar slag", 0.70f, 1, 0},
  {"Heart hit", 1.00f, 3, DUCK},
  {"Heart low", 0.90f, 3, DUCK},
  {"Heart critical", 1.00f, 3, DUCK},
  {"Leak", 1.00f, 3, DUCK},
  {"Rift form", 1.00f, 2, DUCK},
  {"Enemy charge", 0.70f, 1, 0},
  {"Enemy revive", 0.80f, 2, 0},
  {"Enemy phase", 0.80f, 2, 0},
  {"Enemy split", 0.80f, 1, 0},
  {"Enemy hop", 0.40f, 0, 0},
}};

void buildCue(Cue c, Buf& b, Rng& rng) {
  switch (c) {
    case Cue::UiHover:
      resize(b, 0.08f);
      tone(b, 0, 0.06f, 1800, 1500, 0.22f, 0, 0.002f, 40);
      noise(b, 0, 0.015f, 0.08f, 4000, 2000, false, 0.001f, 80, rng);
      break;
    case Cue::UiClick:
      resize(b, 0.12f);
      noise(b, 0, 0.035f, 0.45f, 3200, 900, false, 0.0008f, 70, rng);
      tone(b, 0, 0.07f, 820, 520, 0.40f, 1, 0.001f, 45);
      break;
    case Cue::UiConfirm:
      resize(b, 0.4f);
      pluck(b, 0, 0.25f, midiHz(74), 0.50f, 0.55f, 0.997f, rng);
      pluck(b, 0.09f, 0.30f, midiHz(81), 0.50f, 0.55f, 0.997f, rng);
      bell(b, 0.09f, 0.30f, midiHz(81) * 2.0f, 0.07f, 5.0f, 1.2f);
      break;
    case Cue::UiBack:
      resize(b, 0.4f);
      pluck(b, 0, 0.25f, midiHz(81), 0.50f, 0.55f, 0.997f, rng);
      pluck(b, 0.09f, 0.30f, midiHz(74), 0.50f, 0.55f, 0.997f, rng);
      break;
    case Cue::UiError:
      resize(b, 0.35f);
      tone(b, 0, 0.10f, 190, 150, 0.34f, 4, 0.002f, 20);
      tone(b, 0.13f, 0.12f, 160, 120, 0.30f, 4, 0.002f, 18);
      noise(b, 0, 0.20f, 0.10f, 500, 150, false, 0.002f, 10, rng);
      break;
    case Cue::LevelBegin:
      resize(b, 2.0f);
      tone(b, 0, 2.0f, midiHz(38), midiHz(38), 0.50f, 0, 0.02f, 0.9f);
      tone(b, 0, 1.6f, midiHz(45), midiHz(45), 0.22f, 0, 0.01f, 1.4f);
      bell(b, 0, 2.0f, midiHz(62), 0.25f, 1.0f, 1.5f);
      noise(b, 0, 1.2f, 0.10f, 300, 5000, false, 0.60f, 1.0f, rng);
      for (int i = 0; i < 4; i++) {
        const int note[4] = {62, 69, 74, 78};
        pluck(b, 0.25f + 0.18f * i, 0.8f, midiHz(float(note[i])), 0.40f, 0.55f, 0.997f, rng);
      }
      break;
    case Cue::Pause:
      resize(b, 0.6f);
      tone(b, 0, 0.45f, midiHz(67), midiHz(64), 0.30f, 0, 0.01f, 4.0f);
      tone(b, 0, 0.45f, midiHz(62), midiHz(59), 0.22f, 0, 0.01f, 4.0f);
      noise(b, 0, 0.35f, 0.08f, 1800, 400, false, 0.005f, 5.0f, rng);
      break;
    case Cue::Resume:
      resize(b, 0.6f);
      tone(b, 0, 0.45f, midiHz(59), midiHz(62), 0.30f, 0, 0.01f, 4.0f);
      tone(b, 0, 0.45f, midiHz(64), midiHz(67), 0.22f, 0, 0.01f, 4.0f);
      noise(b, 0, 0.35f, 0.07f, 400, 1800, false, 0.01f, 5.0f, rng);
      break;
    case Cue::WaveWarn:
      resize(b, 1.6f);
      for (int k = 0; k < 2; k++) {
        const float t = 0.55f * k;
        tone(b, t, 0.45f, midiHz(45), midiHz(45), 0.28f, 4, 0.04f, 1.5f, 0.008f, 5.0f);
        tone(b, t, 0.45f, midiHz(52), midiHz(52), 0.18f, 4, 0.04f, 1.5f, 0.008f, 5.0f);
        noise(b, t, 0.18f, 0.20f, 500, 150, false, 0.002f, 14.0f, rng);
      }
      break;
    case Cue::WaveStart:
      resize(b, 1.3f);
      tone(b, 0, 0.50f, 95, 45, 0.55f, 0, 0.002f, 8.0f);
      noise(b, 0, 0.50f, 0.25f, 4000, 300, false, 0.002f, 6.0f, rng);
      tone(b, 0.02f, 0.60f, midiHz(45), midiHz(45), 0.25f, 4, 0.02f, 2.4f, 0.010f, 6.0f);
      tone(b, 0.02f, 0.60f, midiHz(52), midiHz(52), 0.18f, 4, 0.02f, 2.4f, 0.010f, 6.0f);
      for (int i = 0; i < 3; i++) {
        const int note[3] = {62, 69, 74};
        pluck(b, 0.15f + 0.15f * i, 0.5f, midiHz(float(note[i])), 0.25f, 0.55f, 0.997f, rng);
      }
      break;
    case Cue::WaveClear:
      resize(b, 2.0f);
      for (int i = 0; i < 4; i++) {
        const int note[4] = {74, 78, 81, 86};
        bell(b, 0.13f * i, 1.4f, midiHz(float(note[i])), 0.28f, 2.0f, 1.5f);
        bell(b, 0.35f + 0.13f * i, 0.8f, midiHz(float(note[i])), 0.07f, 3.0f, 1.2f);
      }
      tone(b, 0, 1.5f, midiHz(62), midiHz(62), 0.06f, 0, 0.20f, 1.0f);
      tone(b, 0, 1.5f, midiHz(66), midiHz(66), 0.05f, 0, 0.20f, 1.0f);
      tone(b, 0, 1.5f, midiHz(69), midiHz(69), 0.05f, 0, 0.20f, 1.0f);
      break;
    case Cue::EarlyCall:
      resize(b, 0.9f);
      bell(b, 0, 0.5f, midiHz(86), 0.20f, 4.0f, 1.2f);
      bell(b, 0.10f, 0.6f, midiHz(93), 0.16f, 4.0f, 1.2f);
      tone(b, 0.12f, 0.45f, midiHz(57), midiHz(64), 0.22f, 4, 0.03f, 3.0f, 0.008f, 6.0f);
      break;
    case Cue::Boss:
      resize(b, 2.8f);
      tone(b, 0, 2.8f, 55, 55, 0.22f, 2, 0.40f, 0.35f, 0.010f, 3.0f);
      tone(b, 0, 2.8f, 58.3f, 58.3f, 0.22f, 2, 0.40f, 0.35f, 0.010f, 3.0f);
      for (int i = 0; i < 3; i++) tone(b, 0.5f * i, 0.5f, 100, 42, 0.50f, 0, 0.002f, 7.0f);
      noise(b, 0, 2.2f, 0.18f, 80, 900, false, 0.30f, 0.8f, rng);
      bell(b, 1.1f, 1.6f, 55, 0.25f, 1.5f, 4.0f, 1.41f);
      tone(b, 1.0f, 1.5f, 220, 110, 0.12f, 2, 0.05f, 1.2f, 0.030f, 4.0f);
      break;
    case Cue::Victory:
      resize(b, 3.0f);
      tone(b, 0, 2.8f, midiHz(62), midiHz(62), 0.07f, 0, 0.05f, 0.8f);
      tone(b, 0, 2.8f, midiHz(66), midiHz(66), 0.06f, 0, 0.05f, 0.8f);
      tone(b, 0, 2.8f, midiHz(69), midiHz(69), 0.06f, 0, 0.05f, 0.8f);
      tone(b, 0, 2.8f, midiHz(74), midiHz(74), 0.05f, 0, 0.05f, 0.8f);
      for (int i = 0; i < 4; i++) {
        const int note[4] = {62, 66, 69, 74};
        pluck(b, 0.10f * i, 0.9f, midiHz(float(note[i])), 0.42f, 0.55f, 0.997f, rng);
      }
      for (int i = 0; i < 4; i++) {
        const int note[4] = {74, 78, 81, 86};
        bell(b, 0.30f + 0.15f * i, 1.5f, midiHz(float(note[i])), 0.20f, 2.0f, 1.5f);
      }
      noise(b, 0.2f, 1.6f, 0.06f, 3000, 7000, true, 0.4f, 1.5f, rng);
      break;
    case Cue::Defeat:
      resize(b, 3.0f);
      tone(b, 0, 3.0f, midiHz(38), midiHz(38), 0.30f, 0, 0.03f, 0.5f);
      tone(b, 0, 2.4f, midiHz(110), midiHz(55), 0.10f, 4, 0.30f, 0.8f);
      for (int i = 0; i < 4; i++) {
        const int note[4] = {62, 57, 53, 50};
        bell(b, 0.5f * i, 1.4f, midiHz(float(note[i])), 0.24f, 1.8f, 2.0f);
      }
      noise(b, 0, 2.4f, 0.05f, 700, 150, false, 0.4f, 1.0f, rng);
      break;
    case Cue::TowerBuild:
      resize(b, 0.7f);
      tone(b, 0, 0.25f, 120, 60, 0.55f, 0, 0.001f, 12.0f);
      noise(b, 0, 0.18f, 0.35f, 1200, 300, false, 0.001f, 22.0f, rng);
      tone(b, 0.02f, 0.10f, 900, 600, 0.12f, 1, 0.001f, 30.0f);
      pluck(b, 0.10f, 0.5f, midiHz(74), 0.22f, 0.55f, 0.997f, rng);
      break;
    case Cue::TowerUpgrade:
      resize(b, 1.0f);
      for (int i = 0; i < 3; i++) {
        const int note[3] = {74, 81, 86};
        pluck(b, 0.11f * i, 0.6f, midiHz(float(note[i])), 0.35f, 0.6f, 0.998f, rng);
        bell(b, 0.11f * i, 0.5f, midiHz(float(note[i])) * 2.0f, 0.06f, 4.0f, 1.3f);
      }
      noise(b, 0.1f, 0.6f, 0.05f, 4000, 8000, true, 0.2f, 3.0f, rng);
      break;
    case Cue::TowerSpec:
      resize(b, 1.2f);
      for (int i = 0; i < 3; i++) {
        const int note[3] = {86, 90, 93};
        bell(b, 0.10f * i, 1.0f, midiHz(float(note[i])), 0.20f, 3.0f, 2.2f);
      }
      noise(b, 0, 0.9f, 0.06f, 5000, 9000, true, 0.05f, 2.0f, rng);
      break;
    case Cue::TowerSell:
      resize(b, 0.5f);
      tone(b, 0, 0.28f, 1250, 520, 0.22f, 0, 0.002f, 10.0f);
      bell(b, 0.02f, 0.25f, midiHz(86), 0.10f, 6.0f, 1.2f);
      noise(b, 0.10f, 0.16f, 0.20f, 2600, 800, false, 0.002f, 25.0f, rng);
      break;
    case Cue::BowDraw:
      resize(b, 0.45f);
      noise(b, 0, 0.35f, 0.14f, 500, 1200, false, 0.12f, 2.0f, rng);
      tone(b, 0, 0.35f, 120, 180, 0.05f, 2, 0.15f, 1.5f);
      break;
    case Cue::BowRelease:
      resize(b, 0.5f);
      pluck(b, 0, 0.40f, midiHz(55), 0.45f, 0.6f, 0.995f, rng);
      noise(b, 0, 0.30f, 0.18f, 6000, 800, true, 0.002f, 10.0f, rng);
      tone(b, 0, 0.25f, 160, 80, 0.18f, 0, 0.002f, 12.0f);
      break;
    case Cue::ArrowHit:
      resize(b, 0.20f);
      noise(b, 0, 0.06f, 0.50f, 5000, 1200, true, 0.0005f, 60.0f, rng);
      tone(b, 0, 0.10f, 700, 380, 0.30f, 1, 0.001f, 35.0f);
      break;
    case Cue::EnemyHit:
      resize(b, 0.22f);
      tone(b, 0, 0.14f, 150, 80, 0.50f, 0, 0.002f, 14.0f);
      noise(b, 0, 0.16f, 0.30f, 900, 250, false, 0.001f, 16.0f, rng);
      break;
    case Cue::EnemyKill:
      resize(b, 0.55f);
      noise(b, 0, 0.45f, 0.40f, 3500, 200, false, 0.002f, 5.0f, rng);
      tone(b, 0, 0.40f, 180, 60, 0.40f, 0, 0.002f, 7.0f);
      noise(b, 0.10f, 0.30f, 0.15f, 1200, 300, false, 0.005f, 8.0f, rng);
      break;
    case Cue::HeavyKill:
      resize(b, 0.8f);
      noise(b, 0, 0.70f, 0.50f, 3000, 120, false, 0.002f, 4.0f, rng);
      tone(b, 0, 0.60f, 140, 45, 0.55f, 0, 0.002f, 6.0f);
      bell(b, 0, 0.8f, 73, 0.25f, 3.0f, 2.5f);
      noise(b, 0.20f, 0.40f, 0.15f, 900, 200, false, 0.005f, 6.0f, rng);
      break;
    case Cue::MortarFire:
      resize(b, 0.9f);
      tone(b, 0, 0.50f, 90, 40, 0.60f, 0, 0.002f, 8.0f);
      noise(b, 0, 0.50f, 0.35f, 900, 200, false, 0.001f, 6.0f, rng);
      tone(b, 0.05f, 0.50f, 1100, 350, 0.08f, 0, 0.01f, 3.0f);
      break;
    case Cue::MortarImpact:
      resize(b, 1.1f);
      tone(b, 0, 0.60f, 75, 35, 0.70f, 0, 0.002f, 7.0f);
      noise(b, 0, 0.80f, 0.50f, 3000, 150, false, 0.001f, 4.0f, rng);
      for (int i = 0; i < 4; i++)
        noise(b, 0.10f + 0.12f * i, 0.05f, 0.12f, 3000, 800, true, 0.001f, 30.0f, rng);
      break;
    case Cue::MortarRoll:
      resize(b, 0.75f);
      noise(b, 0, 0.65f, 0.30f, 350, 180, false, 0.005f, 3.0f, rng);
      tone(b, 0, 0.65f, 55, 45, 0.25f, 0, 0.01f, 4.0f);
      noise(b, 0.10f, 0.50f, 0.12f, 900, 400, false, 0.01f, 4.0f, rng);
      break;
    case Cue::MortarSlag:
      resize(b, 0.9f);
      for (int i = 0; i < 10; i++)
        noise(b, 0.06f * i, 0.04f, 0.10f, 5000, 2000, true, 0.001f, 30.0f, rng);
      noise(b, 0, 0.80f, 0.12f, 6000, 1500, true, 0.005f, 4.0f, rng);
      break;
    case Cue::HeartHit:
      resize(b, 1.0f);
      tone(b, 0, 0.90f, 73, 60, 0.55f, 0, 0.002f, 4.5f);
      tone(b, 0, 0.70f, 110, 100, 0.22f, 0, 0.002f, 6.0f);
      tone(b, 0, 0.50f, 77, 74, 0.18f, 1, 0.002f, 8.0f);
      noise(b, 0, 0.18f, 0.30f, 900, 200, false, 0.001f, 18.0f, rng);
      bell(b, 0.05f, 0.8f, 146.8f, 0.18f, 2.5f, 2.0f);
      break;
    case Cue::HeartLow:
      resize(b, 1.3f);
      for (int k = 0; k < 2; k++) {
        tone(b, 0.28f * k, 0.35f, 58, 40, 0.55f, 0, 0.002f, 9.0f);
        noise(b, 0.28f * k, 0.12f, 0.10f, 400, 150, false, 0.001f, 20.0f, rng);
      }
      tone(b, 0.56f, 0.30f, 52, 38, 0.25f, 0, 0.002f, 10.0f);
      break;
    case Cue::HeartCritical:
      resize(b, 1.5f);
      for (int k = 0; k < 3; k++) {
        tone(b, 0.22f * k, 0.28f, 60, 40, 0.55f, 0, 0.002f, 10.0f);
        noise(b, 0.22f * k, 0.10f, 0.12f, 500, 150, false, 0.001f, 22.0f, rng);
      }
      bell(b, 0.10f, 1.0f, 932, 0.10f, 2.0f, 2.0f);
      bell(b, 0.10f, 1.0f, 880, 0.08f, 2.0f, 2.0f);
      break;
    case Cue::Leak:
      resize(b, 1.1f);
      noise(b, 0, 0.80f, 0.45f, 3000, 150, false, 0.002f, 4.0f, rng);
      tone(b, 0, 0.70f, 420, 90, 0.25f, 0, 0.005f, 3.0f);
      tone(b, 0, 0.40f, 90, 50, 0.45f, 0, 0.002f, 8.0f);
      break;
    case Cue::RiftForm:
      resize(b, 2.4f);
      tone(b, 0, 2.2f, 41, 55, 0.25f, 2, 0.60f, 0.5f);
      tone(b, 0, 2.2f, 82.4f, 110, 0.12f, 4, 0.80f, 0.5f);
      noise(b, 0, 2.2f, 0.25f, 120, 3500, false, 0.80f, 1.2f, rng);
      bell(b, 0.60f, 1.6f, 220, 0.18f, 1.5f, 3.5f);
      tone(b, 1.40f, 1.0f, 55, 41, 0.30f, 0, 0.01f, 2.0f);
      break;
    case Cue::EnemyCharge:
      resize(b, 0.45f);
      noise(b, 0, 0.35f, 0.30f, 300, 2500, true, 0.05f, 3.0f, rng);
      tone(b, 0, 0.35f, 180, 380, 0.08f, 2, 0.05f, 3.0f);
      break;
    case Cue::EnemyRevive:
      resize(b, 1.0f);
      tone(b, 0, 0.80f, 140, 280, 0.25f, 0, 0.05f, 2.0f, 0.02f, 7.0f);
      bell(b, 0.10f, 0.70f, 220, 0.12f, 2.0f, 2.5f);
      noise(b, 0, 0.70f, 0.10f, 300, 1200, false, 0.10f, 3.0f, rng);
      break;
    case Cue::EnemyPhase:
      resize(b, 0.9f);
      bell(b, 0, 0.80f, 440, 0.20f, 2.0f, 3.5f);
      bell(b, 0.12f, 0.70f, 466, 0.16f, 2.5f, 3.5f);
      noise(b, 0, 0.70f, 0.12f, 2000, 6000, true, 0.10f, 3.0f, rng);
      break;
    case Cue::EnemySplit:
      resize(b, 0.5f);
      for (int k = 0; k < 2; k++) {
        tone(b, 0.07f * k, 0.15f, 300, 120, 0.35f, 1, 0.001f, 20.0f);
        noise(b, 0.07f * k, 0.10f, 0.25f, 700, 200, false, 0.001f, 22.0f, rng);
      }
      break;
    case Cue::EnemyHop:
      resize(b, 0.16f);
      tone(b, 0, 0.10f, 420, 650, 0.30f, 0, 0.002f, 25.0f);
      noise(b, 0, 0.03f, 0.08f, 2000, 800, false, 0.001f, 40.0f, rng);
      break;
    default:
      resize(b, 0.1f);
      break;
  }
  finish(b);
}

std::array<Buf, CUES> gCues;
bool gCuesBuilt = false;

void buildCues() {
  if (gCuesBuilt) return;
  Rng rng{0xc0ffeeu};
  for (size_t i = 0; i < CUES; i++) buildCue(Cue(i), gCues[i], rng);
  gCuesBuilt = true;
}

// ---------------------------------------------------------------- music

const int kMajor[7] = {0, 2, 4, 5, 7, 9, 11};
const int kMinor[7] = {0, 2, 3, 5, 7, 8, 10};

struct MusicCfg {
  float bpm = 80.0f;
  int root = 50;   // D3
  bool minorKey = false;
  std::array<int, 4> prog = {0, 4, 5, 3};
  std::array<uint8_t, 4> minor = {0, 0, 1, 0};
  float pad = 0.0f, bass = 0.0f, pluck = 0.0f, perc = 0.0f;
  uint16_t arp = 0;
};

MusicCfg configFor(MusicState s, bool dark) {
  MusicCfg c;
  switch (s) {
    case MusicState::Home:
      c.bpm = 72; c.prog = {0, 4, 5, 3}; c.minor = {0, 0, 1, 0};
      c.pad = 0.20f; c.bass = 0.05f; c.pluck = 0.075f; c.perc = 0.00f; c.arp = 0x0909; break;
    case MusicState::Map:
      c.bpm = 84; c.prog = {0, 4, 5, 3}; c.minor = {0, 0, 1, 0};
      c.pad = 0.18f; c.bass = 0.07f; c.pluck = 0.085f; c.perc = 0.03f; c.arp = 0x1111; break;
    case MusicState::Calm:
      c.bpm = 80; c.prog = {0, 5, 3, 4}; c.minor = {0, 1, 0, 0};
      c.pad = 0.21f; c.bass = 0.09f; c.pluck = 0.070f; c.perc = 0.02f; c.arp = 0x0909; break;
    case MusicState::Build:
      c.bpm = 96; c.prog = {5, 3, 0, 4}; c.minor = {1, 0, 0, 0};
      c.pad = 0.19f; c.bass = 0.13f; c.pluck = 0.090f; c.perc = 0.10f; c.arp = 0x2222; break;
    case MusicState::Peak:
      c.bpm = 112; c.prog = {0, 4, 5, 3}; c.minor = {0, 0, 1, 0};
      c.pad = 0.20f; c.bass = 0.16f; c.pluck = 0.100f; c.perc = 0.18f; c.arp = 0xAAAA; break;
    case MusicState::Boss:
      c.bpm = 128; c.minorKey = true; c.prog = {0, 5, 6, 0}; c.minor = {1, 0, 0, 1};
      c.pad = 0.23f; c.bass = 0.20f; c.pluck = 0.045f; c.perc = 0.20f; c.arp = 0x2222; break;
    case MusicState::Pause:
      c.bpm = 60; c.prog = {0, 0, 0, 0}; c.minor = {0, 0, 0, 0};
      c.pad = 0.075f; c.bass = 0.0f; c.pluck = 0.015f; c.perc = 0.0f; c.arp = 0; break;
    case MusicState::Victory:
      c.bpm = 100; c.prog = {3, 4, 0, 0}; c.minor = {0, 0, 0, 0};
      c.pad = 0.21f; c.bass = 0.09f; c.pluck = 0.130f; c.perc = 0.04f; c.arp = 0x3333; break;
    case MusicState::Defeat:
      c.bpm = 56; c.minorKey = true; c.prog = {0, 5, 3, 4}; c.minor = {1, 0, 1, 0};
      c.pad = 0.18f; c.bass = 0.05f; c.pluck = 0.040f; c.perc = 0.0f; c.arp = 0x0909; break;
    case MusicState::Studio:
      c.bpm = 92; c.prog = {0, 5, 3, 4}; c.minor = {0, 1, 0, 0};
      c.pad = 0.18f; c.bass = 0.08f; c.pluck = 0.085f; c.perc = 0.05f; c.arp = 0x1111; break;
    case MusicState::Silent:
    default:
      break;
  }
  if (dark && s != MusicState::Silent) {
    c.bpm *= 0.82f;
    c.root = 49;
    c.minorKey = true;
    if (s != MusicState::Boss && s != MusicState::Victory && s != MusicState::Defeat) {
      c.prog = {0, 5, 3, 4};
      c.minor = {1, 0, 1, 0};
      c.pluck *= 0.6f;
      c.perc *= 0.75f;
    }
    c.pad += 0.025f;
  }
  return c;
}

struct PadBank {
  std::array<float, 6> phase{};
  std::array<float, 6> freq{};
  float amp = 0.0f;
  float target = 0.0f;
};

struct KPluck {
  std::array<float, 4096> line{};
  int len = 0, pos = 0;
  float amp = 0.0f;
  float gl = 0.707f, gr = 0.707f;
};

struct Music {
  MusicCfg cfg;
  MusicState state = MusicState::Silent;
  bool dark = false;

  float stepSamples = 60.0f / 80.0f * SR * 0.25f;   // quarter of a beat in samples
  float stepClock = 0.0f;
  int step16 = 15;
  int bar = -1;
  int chordRoot = 50;
  bool chordMinor = false;
  int pluckStep = 0;

  PadBank padA, padB;
  float gPad = 0, gBass = 0, gPluck = 0, gPerc = 0;
  float tPad = 0, tBass = 0, tPluck = 0, tPerc = 0;

  float bassPhase = 0, bassFreq = 0, bassEnv = 0;
  float kickPhase = 0, kickEnv = 0;
  float hatEnv = 0, hatLp = 0;
  float snareEnv = 0, snarePhase = 0, snareLp = 0;

  std::array<KPluck, 4> plucks{};
  Rng rng{0x5eed1234u};

  static constexpr int DL = SR * 2;
  std::array<float, DL> delayL{}, delayR{};
  int delayPos = 0;

  void newChord() {
    const int deg = cfg.prog[size_t(bar & 3)] & 7;
    const int* scale = cfg.minorKey ? kMinor : kMajor;
    const int root = cfg.root + scale[deg];
    chordRoot = root;
    chordMinor = cfg.minor[size_t(bar & 3)] != 0;
    const int third = root + (chordMinor ? 3 : 4);
    const int fifth = root + 7;
    const int notes[3] = {root + 12, third + 12, fifth + 12};
    padB = padA;
    padB.target = 0.0f;
    for (int n = 0; n < 3; n++) {
      const float f = midiHz(float(notes[n]));
      padA.freq[size_t(n * 2)] = f * 0.997f;
      padA.freq[size_t(n * 2 + 1)] = f * 1.003f;
    }
    padA.target = 1.0f;
  }

  void triggerPluck(float f, float amp, float pan) {
    int slot = 0;
    float lowest = 2.0f;
    for (int i = 0; i < 4; i++)
      if (plucks[size_t(i)].amp < lowest) { lowest = plucks[size_t(i)].amp; slot = i; }
    KPluck& p = plucks[size_t(slot)];
    p.len = std::clamp(int(SR / std::max(40.0f, f)), 24, 4000);
    float lp = 0.0f;
    for (int i = 0; i < p.len; i++) {
      const float x = rng.next();
      lp += 0.55f * (x - lp);
      p.line[size_t(i)] = lp;
    }
    p.pos = 0;
    p.amp = amp;
    const float a = (std::clamp(pan, -1.0f, 1.0f) + 1.0f) * 0.25f * 3.14159265f;
    p.gl = std::cos(a);
    p.gr = std::sin(a);
  }

  float renderPluck(KPluck& p) {
    if (p.amp < 0.0005f) return 0.0f;
    const float s = p.line[size_t(p.pos)];
    const float nx = p.line[size_t((p.pos + 1) % p.len)];
    p.line[size_t(p.pos)] = (s + nx) * 0.5f * 0.9965f;
    p.pos = (p.pos + 1) % p.len;
    p.amp *= 0.99985f;
    return s * p.amp;
  }

  void schedule(int step) {
    if (step % 8 == 0) {
      bassEnv = 1.0f;
      bassFreq = midiHz(float(chordRoot - 12 + (step == 8 ? 7 : 0)));
    }
    if (step == 0 || step == 8 || (step == 14 && cfg.perc > 0.15f)) kickEnv = 1.0f;
    if (cfg.perc > 0.02f && (step & 1) == 0) hatEnv = 1.0f;
    if (cfg.perc > 0.08f && (step == 4 || step == 12)) snareEnv = 1.0f;
    if ((cfg.arp >> step) & 1) {
      const int* scale = cfg.minorKey ? kMinor : kMajor;
      static const int pentMajor[5] = {0, 1, 2, 4, 5};
      static const int pentMinor[5] = {0, 2, 3, 4, 6};
      const int* pent = cfg.minorKey ? pentMinor : pentMajor;
      const int n = cfg.root + 24 + scale[pent[size_t((pluckStep * 2 + bar) % 5)]];
      triggerPluck(midiHz(float(n)), 0.30f + cfg.pluck * 0.5f, (pluckStep & 1) ? 0.42f : -0.42f);
      pluckStep++;
    }
  }

  void applyAtStep(const std::atomic<int>& wantState, const std::atomic<bool>& wantDark) {
    if ((step16 & 3) != 0) return;
    const int ws = wantState.load(std::memory_order_relaxed);
    const bool wd = wantDark.load(std::memory_order_relaxed);
    const bool changed = ws != int(state) || wd != dark;
    if (changed) {
      state = MusicState(ws);
      dark = wd;
      cfg = configFor(state, dark);
      stepSamples = std::max(80.0f, 60.0f / std::max(30.0f, cfg.bpm) * SR * 0.25f);
      newChord();
    }
    tPad = cfg.pad; tBass = cfg.bass; tPluck = cfg.pluck; tPerc = cfg.perc;
  }

  void render(float& outL, float& outR, const std::atomic<int>& wantState,
              const std::atomic<bool>& wantDark) {
    stepClock -= 1.0f;
    if (stepClock <= 0.0f) {
      stepClock += stepSamples;
      step16 = (step16 + 1) & 15;
      if (step16 == 0) { bar++; newChord(); }
      applyAtStep(wantState, wantDark);
      schedule(step16);
    }

    const float k = 0.00019f;   // ~120 ms layer crossfade
    gPad += (tPad - gPad) * k;
    gBass += (tBass - gBass) * k;
    gPluck += (tPluck - gPluck) * k;
    gPerc += (tPerc - gPerc) * k;

    float pad = 0.0f;
    for (PadBank* bank : {&padA, &padB}) {
      bank->amp += (bank->target - bank->amp) * 0.00012f;
      if (bank->amp < 0.0002f) continue;
      float s = 0.0f;
      for (int i = 0; i < 6; i++) {
        bank->phase[size_t(i)] += TAU * bank->freq[size_t(i)] * INV_SR;
        s += std::sin(bank->phase[size_t(i)]);
      }
      pad += s * bank->amp;
    }
    pad *= 0.075f * gPad;

    float bass = 0.0f;
    if (bassEnv > 0.0002f) {
      bassPhase += TAU * bassFreq * INV_SR;
      bass = (std::sin(bassPhase) + 0.25f * std::sin(bassPhase * 2.0f)) * bassEnv * gBass;
      bassEnv *= 0.99993f;
    }

    float pluckL = 0.0f, pluckR = 0.0f;
    for (KPluck& p : plucks) {
      const float s = renderPluck(p);
      pluckL += s * p.gl;
      pluckR += s * p.gr;
    }
    pluckL *= gPluck;
    pluckR *= gPluck;

    float perc = 0.0f;
    if (kickEnv > 0.0002f) {
      kickPhase += TAU * (46.0f + 150.0f * kickEnv * kickEnv) * INV_SR;
      perc += std::sin(kickPhase) * kickEnv * 0.9f;
      kickEnv *= 0.99993f;
    }
    if (hatEnv > 0.0002f) {
      const float x = rng.next();
      hatLp += 0.55f * (x - hatLp);
      perc += (x - hatLp) * hatEnv * 0.30f;
      hatEnv *= 0.99925f;
    }
    if (snareEnv > 0.0002f) {
      const float x = rng.next();
      snareLp += 0.08f * (x - snareLp);
      snarePhase += TAU * 180.0f * INV_SR;
      perc += (snareLp * 0.6f + std::sin(snarePhase) * 0.12f) * snareEnv;
      snareEnv *= 0.99945f;
    }
    perc *= gPerc;

    float ml = pad * 0.9f + bass * 0.7f + pluckL + perc * 0.7f;
    float mr = pad * 0.9f + bass * 0.7f + pluckR + perc * 0.7f;

    const int read = (delayPos + DL - SR * 5 / 16) % DL;   // ~0.31 s
    const float dl = delayL[size_t(read)];
    const float dr = delayR[size_t(read)];
    delayL[size_t(delayPos)] = ml * 0.7f + dr * 0.30f;
    delayR[size_t(delayPos)] = mr * 0.7f + dl * 0.30f;
    delayPos = (delayPos + 1) % DL;
    ml += dl * 0.28f;
    mr += dr * 0.28f;

    outL = ml;
    outR = mr;
  }
};

// ---------------------------------------------------------------- voices / engine

struct Voice {
  int cue = -1;
  float pos = 0.0f, step = 1.0f, gain = 0.0f;
  float gl = 0.707f, gr = 0.707f;
  uint8_t prio = 0;
  uint64_t seq = 0;
};

struct Spin {
  std::atomic_flag flag{};
  void lock() { while (flag.test_and_set(std::memory_order_acquire)) {} }
  void unlock() { flag.clear(std::memory_order_release); }
  struct Guard {
    Spin& s;
    explicit Guard(Spin& v) : s(v) { s.lock(); }
    ~Guard() { s.unlock(); }
  };
};

struct Engine {
  std::atomic<bool> enabled{false};
  std::atomic<float> volMaster{0.85f}, volMusic{0.70f}, volFx{0.85f};
  std::atomic<int> wantState{int(MusicState::Silent)};
  std::atomic<bool> wantDark{false};
  std::atomic<uint32_t> duckCounter{0};

  Spin spin;
  std::array<Voice, MAX_VOICES> voices{};
  Music music;
  Rng rng{0x1a2b3c4du};
  uint64_t seq = 0;
  int snap = 0;
  float duckEnv = 0.0f;
  uint32_t duckSeen = 0;

  AudioStream stream{};
  bool streamLoaded = false;
  bool started = false;
  bool ownsDevice = false;
};

Engine g;
const float kSnap[3] = {0.9439f, 1.0f, 1.0595f};

void mixCallback(void* data, unsigned int frames) {
  float* out = static_cast<float*>(data);
  if (!g.enabled.load(std::memory_order_relaxed)) {
    std::memset(out, 0, size_t(frames) * 2 * sizeof(float));
    return;
  }
  Spin::Guard lock(g.spin);

  const uint32_t duckReq = g.duckCounter.load(std::memory_order_relaxed);
  if (duckReq != g.duckSeen) { g.duckSeen = duckReq; g.duckEnv = 1.0f; }
  const float master = g.volMaster.load(std::memory_order_relaxed);
  const float musicVol = g.volMusic.load(std::memory_order_relaxed);
  const float fxVol = g.volFx.load(std::memory_order_relaxed);

  for (unsigned i = 0; i < frames; i++) {
    float l = 0.0f, r = 0.0f;
    for (Voice& v : g.voices) {
      if (v.cue < 0) continue;
      const Buf& pcm = gCues[size_t(v.cue)];
      const int idx = int(v.pos);
      if (idx + 1 >= int(pcm.size())) { v.cue = -1; continue; }
      const float frac = v.pos - float(idx);
      const float s = pcm[size_t(idx)] + (pcm[size_t(idx + 1)] - pcm[size_t(idx)]) * frac;
      l += s * v.gain * v.gl;
      r += s * v.gain * v.gr;
      v.pos += v.step;
    }

    float ml = 0.0f, mr = 0.0f;
    g.music.render(ml, mr, g.wantState, g.wantDark);

    g.duckEnv *= 0.99994f;
    const float duckGain = 1.0f - 0.55f * g.duckEnv;
    l = l * fxVol + ml * musicVol * duckGain;
    r = r * fxVol + mr * musicVol * duckGain;

    out[size_t(i) * 2] = std::tanh(l * master);
    out[size_t(i) * 2 + 1] = std::tanh(r * master);
  }
}

#if EW_DEBUG
void selfTest() {
  for (size_t i = 0; i < CUES; i++) {
    const Buf& b = gCues[i];
    bool ok = !b.empty();
    float peak = 0.0f;
    for (float s : b) {
      ok = ok && std::isfinite(s);
      peak = std::max(peak, std::fabs(s));
    }
    if (!ok || peak < 0.01f || peak > 1.001f) {
      TraceLog(LOG_ERROR, "sound: cue %zu bad (peak %.3f, %zu samples)", i, double(peak), b.size());
      assert(false);
    }
  }
  // Exercise the mixer offline with a loud combination.
  const float saveMaster = g.volMaster.load(), saveMusic = g.volMusic.load(), saveFx = g.volFx.load();
  setVolumes(1.0f, 1.0f, 1.0f);
  for (int i = 0; i < 10; i++) play(Cue(uint8_t((i * 3) % int(CUES))), 0.6f, 1.0f);
  g.wantState.store(int(MusicState::Peak));
  std::array<float, 1024> buf{};
  float peak = 0.0f;
  for (int blk = 0; blk < 200; blk++) {
    mixCallback(buf.data(), 512);
    for (float s : buf) {
      assert(std::isfinite(s));
      peak = std::max(peak, std::fabs(s));
    }
  }
  assert(peak > 0.02f && peak <= 1.001f);
  for (Voice& v : g.voices) v = Voice{};
  g.music = Music{};
  g.duckEnv = 0.0f;
  g.duckSeen = g.duckCounter.load();
  g.wantState.store(int(MusicState::Silent));
  g.wantDark.store(false);
  setVolumes(saveMaster, saveMusic, saveFx);
  TraceLog(LOG_INFO, "sound: self-test ok (peak %.2f)", double(peak));
}
#endif

} // namespace

// ---------------------------------------------------------------- public API

void init(bool enabled) {
  buildCues();
  if (g.started) { g.enabled.store(enabled); return; }
  if (!enabled) return;

  const bool opened = !IsAudioDeviceReady();
  if (opened) InitAudioDevice();
  if (!IsAudioDeviceReady()) {
    TraceLog(LOG_WARNING, "sound: no audio device, running silent");
    return;
  }
  g.ownsDevice = opened;

  SetAudioStreamBufferSizeDefault(512);
  g.stream = LoadAudioStream(SR, 16, 2);
  if (!IsAudioStreamValid(g.stream)) {
    TraceLog(LOG_WARNING, "sound: could not create the audio stream");
    if (g.ownsDevice) CloseAudioDevice();
    g.ownsDevice = false;
    return;
  }
  g.streamLoaded = true;
  SetAudioStreamCallback(g.stream, mixCallback);
  SetAudioStreamVolume(g.stream, 1.0f);
  g.enabled.store(true);
  g.started = true;
#if EW_DEBUG
  selfTest();
#endif
  PlayAudioStream(g.stream);
}

void shutdown() {
  if (g.streamLoaded) {
    StopAudioStream(g.stream);
    UnloadAudioStream(g.stream);
    g.streamLoaded = false;
  }
  g.enabled.store(false);
  g.started = false;
  if (g.ownsDevice) {
    CloseAudioDevice();
    g.ownsDevice = false;
  }
}

void play(Cue cue, float pan, float gain) {
  if (!g.enabled.load(std::memory_order_relaxed)) return;
  const int c = int(cue);
  if (c < 0 || c >= int(CUES)) return;
  const CueInfo& info = kCue[size_t(c)];
  const bool musical = (info.flags & MUSICAL) != 0;

  Spin::Guard lock(g.spin);
  for (const Voice& v : g.voices)
    if (v.cue == c && v.pos < 0.03f * SR) return;   // keyboard-mash guard

  int slot = -1;
  for (int i = 0; i < MAX_VOICES; i++)
    if (g.voices[size_t(i)].cue < 0) { slot = i; break; }
  if (slot < 0) {
    int worst = -1;
    int worstPrio = 256;
    uint64_t oldest = ~0ull;
    for (int i = 0; i < MAX_VOICES; i++) {
      const Voice& v = g.voices[size_t(i)];
      if (v.prio < worstPrio || (v.prio == worstPrio && v.seq < oldest)) {
        worst = i; worstPrio = v.prio; oldest = v.seq;
      }
    }
    if (worst < 0) return;
    if (worstPrio > info.priority && g.voices[size_t(worst)].pos < 0.02f * SR) return;
    slot = worst;
  }

  float pitch = 1.0f + g.rng.next() * 0.025f;
  if (musical) pitch *= kSnap[size_t(g.snap++ % 3)];
  float a = (std::clamp(pan, -1.0f, 1.0f) + 1.0f) * 0.25f * 3.14159265f;
  Voice& v = g.voices[size_t(slot)];
  v.cue = c;
  v.pos = 0.0f;
  v.step = pitch;
  v.gain = std::clamp(gain, 0.0f, 2.0f) * info.gain * (1.0f + g.rng.next() * 0.05f);
  v.gl = std::cos(a);
  v.gr = std::sin(a);
  v.prio = info.priority;
  v.seq = ++g.seq;
  if (info.flags & DUCK) g.duckCounter.fetch_add(1, std::memory_order_relaxed);
}

void setMusic(MusicState state, bool dark) {
  g.wantState.store(std::clamp(int(state), 0, int(MusicState::Studio)), std::memory_order_relaxed);
  g.wantDark.store(dark, std::memory_order_relaxed);
}

void setVolumes(float master, float music, float effects) {
  g.volMaster.store(clamp01(master), std::memory_order_relaxed);
  g.volMusic.store(clamp01(music), std::memory_order_relaxed);
  g.volFx.store(clamp01(effects), std::memory_order_relaxed);
}

} // namespace ew::sound
