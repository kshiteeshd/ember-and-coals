#pragma once
#include "raylib.h"
#include <cstdint>

namespace ew::sound {

enum class Cue : uint8_t {
  UiHover, UiClick, UiConfirm, UiBack, UiError,
  LevelBegin, Pause, Resume, WaveWarn, WaveStart, WaveClear, EarlyCall, Boss,
  Victory, Defeat, TowerBuild, TowerUpgrade, TowerSpec, TowerSell,
  BowDraw, BowRelease, ArrowHit, EnemyHit, EnemyKill, HeavyKill,
  MortarFire, MortarImpact, MortarRoll, MortarSlag,
  HeartHit, HeartLow, HeartCritical, Leak, RiftForm,
  EnemyCharge, EnemyRevive, EnemyPhase, EnemySplit, EnemyHop, COUNT
};

enum class MusicState : uint8_t { Silent, Home, Map, Calm, Build, Peak, Boss, Pause, Victory, Defeat, Studio };

void init(bool enabled = true);
void shutdown();
void play(Cue cue, float pan = 0, float gain = 1);   // pan -1 left .. +1 right, gain 1 = cue default
void setMusic(MusicState state, bool dark = false);  // crossfades at the next beat
void setVolumes(float master, float music, float effects);   // each 0..1

} // namespace ew::sound
