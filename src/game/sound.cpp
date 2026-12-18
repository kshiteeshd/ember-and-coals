// Sound: music and nature, streamed. Music crossfades between the three themes; the land's sounds
// are a day bed per biome that gives way to the night bed as the light goes, with the weather's own
// layer (rain, snow's hush, a windy day's gusts) over them. Snow muffles the land under it.
#include "game/sound.h"

#include "raylib.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <random>
#include <unordered_map>
#include <string>

namespace ew::sound {
namespace {

constexpr int BIOMES = 5;   // meadow, grassland, forest, downs, heights (world/biome.h)

struct Track {
  ::Music music{};
  bool ok = false, playing = false;
  float vol = 0, target = 0;
  const char* stem = nullptr;   // streams load lazily on first use (boot stays instant)
  bool tried = false;
};

struct Bank {                       // one cue file: a base sound plus voice-pool aliases
  Sound base{};
  std::vector<Sound> pool;          // pool[0] is the base; the rest are LoadSoundAlias clones
  int next = 0;
  bool tried = false, ok = false;
};

struct State {
  bool on = false, audible = true;
  std::string dir;
  float musicVol = 0.65f, natureVol = 1, sfxVol = -1, duck = 0, duckNow = 0;
  double nowT = 0;
  std::unordered_map<std::string, Bank> banks;
  struct LoopItem { Track t; bool tried = false; };
  std::unordered_map<std::string, LoopItem> loops;
  std::unordered_map<std::string, double> lastPlay;
  std::unordered_map<std::string, int> varIdx;
  struct Delayed { double at; std::string cue; float vol; };
  std::vector<Delayed> delayed;
  std::mt19937 rng{ 1234 };
  Music wanted = Music::None;
  int biome = -1, weather = 0;
  float night = 0;
  Track home, map, level, day[BIOMES], nightBed, rain, snow, wind;
} g;

std::string audioDir() {
#ifdef EW_SOURCE_DIR
  if (std::filesystem::exists(EW_SOURCE_DIR "/src")) return std::string(EW_SOURCE_DIR) + "/audio";   // development: in the project
#endif
  return "audio";
}

void open(Track& t, const char* stem) { t.stem = stem; }   // register only; loadTrack() opens on first play

void loadTrack(Track& t) {
  if (!t.stem) return;
  const std::string path = g.dir + "/" + t.stem + ".ogg";
  if (!std::filesystem::exists(path)) { std::fprintf(stderr, "sound: no %s\n", path.c_str()); return; }
  t.music = LoadMusicStream(path.c_str());
  t.ok = IsMusicValid(t.music);
  if (t.ok) t.music.looping = true;
}

void close(Track& t) {
  if (t.ok) { StopMusicStream(t.music); UnloadMusicStream(t.music); }
  t = {};
}

/** Fade toward the target (fadeS: seconds for most of the way); starts from the top when it is
 *  wanted again, stops once silent. */
void step(Track& t, float dt, float gain, float fadeS) {
  if (!t.tried) { t.tried = true; loadTrack(t); }
  if (!t.ok) return;
  if (t.target > 0 && !t.playing) {
    SeekMusicStream(t.music, 0); SetMusicVolume(t.music, 0); PlayMusicStream(t.music);
    t.playing = true; t.vol = 0;
    if (std::getenv("EW_SNDLOG")) std::printf("sound: starts %u frames\n", t.music.frameCount);
  }
  if (!t.playing) return;
  t.vol += (t.target - t.vol) * std::min(1.0f, dt / fadeS);
  if (std::fabs(t.target - t.vol) < 0.002f) t.vol = t.target;
  if (t.target == 0 && t.vol < 0.003f) { StopMusicStream(t.music); t.playing = false; t.vol = 0; return; }
  SetMusicVolume(t.music, std::clamp(t.vol * gain, 0.0f, 1.0f));
  UpdateMusicStream(t.music);
}

template <class F> void each(F f) {
  for (Track* t : { &g.home, &g.map, &g.level, &g.nightBed, &g.rain, &g.snow, &g.wind }) f(*t);
  for (Track& t : g.day) f(t);
}

} // namespace

void init(bool audible) {
  if (g.on) return;
  if (!IsAudioDeviceReady()) InitAudioDevice();
  if (!IsAudioDeviceReady()) { std::fprintf(stderr, "sound: no audio device\n"); return; }
  SetMasterVolume(audible ? 1.0f : 0.0f);
  g.audible = audible;
  g.dir = audioDir();
  open(g.home, "music_home"); open(g.map, "music_map"); open(g.level, "music_level");
  static const char* DAY[BIOMES] = { "nature_meadow", "nature_grassland", "nature_forest", "nature_downs", "nature_heights" };
  for (int b = 0; b < BIOMES; b++) open(g.day[b], DAY[b]);
  open(g.nightBed, "nature_night"); open(g.rain, "nature_rain"); open(g.snow, "nature_snow"); open(g.wind, "nature_wind");
  g.on = true;
}

void shutdown() {
  if (!g.on) return;
  each([](Track& t) { close(t); });
  for (auto& [name, b] : g.banks) {
    for (size_t i = 1; i < b.pool.size(); i++) UnloadSoundAlias(b.pool[i]);
    if (b.ok) UnloadSound(b.base);
  }
  for (auto& [name, li] : g.loops) close(li.t);
  g.loops.clear();
  g.banks.clear(); g.lastPlay.clear(); g.varIdx.clear(); g.delayed.clear();
  CloseAudioDevice();
  g.on = false;
}

void setMusic(Music m) { g.wanted = m; }
void setNature(int biome, float night, int weather) { g.biome = biome; g.night = std::clamp(night, 0.0f, 1.0f); g.weather = weather; }
void setDuck(float k) { g.duck = std::clamp(k, 0.0f, 1.0f); }
void setVolumes(float music, float nature, float sfx) {
  g.musicVol = std::clamp(music, 0.0f, 1.0f); g.natureVol = std::clamp(nature, 0.0f, 1.0f);
  if (sfx >= 0) g.sfxVol = std::clamp(sfx, 0.0f, 1.0f);
}

namespace {

Bank& bankFor(const std::string& cue) {
  Bank& b = g.banks[cue];
  if (b.tried) return b;
  b.tried = true;
  const std::string path = g.dir + "/sfx/" + cue + ".ogg";
  if (!std::filesystem::exists(path)) { std::fprintf(stderr, "sound: no %s\n", path.c_str()); return b; }
  b.base = LoadSound(path.c_str());
  if (!IsSoundValid(b.base)) { std::fprintf(stderr, "sound: invalid %s\n", path.c_str()); return b; }
  b.ok = true;
  b.pool.push_back(b.base);
  for (int i = 0; i < 3; i++) {                     // voice pool: overlapping copies of busy cues
    Sound alias = LoadSoundAlias(b.base);
    if (IsSoundValid(alias)) b.pool.push_back(alias);
  }
  return b;
}

} // namespace

void play(const char* cue, float vol, float pan, float pitch, float minGap, const char* group) {
  if (!g.on || !g.audible || g.sfxVol == 0) return;
  const std::string key = group ? group : cue;
  auto it = g.lastPlay.find(key);
  if (it != g.lastPlay.end() && g.nowT - it->second < minGap) return;
  Bank& b = bankFor(cue);
  if (!b.ok || b.pool.empty()) return;
  g.lastPlay[key] = g.nowT;
  Sound s = b.pool[0];
  for (auto& cand : b.pool) if (!IsSoundPlaying(cand)) { s = cand; break; }
  if (IsSoundPlaying(s)) s = b.pool[b.next++ % (int)b.pool.size()];   // all busy: steal round-robin
  const float gain = g.sfxVol < 0 ? g.natureVol : g.sfxVol;          // -1: follow the nature bus until set
  SetSoundVolume(s, std::clamp(vol * gain, 0.0f, 1.0f));
  SetSoundPan(s, std::clamp(0.5f + pan * 0.5f, 0.0f, 1.0f));         // raylib pan: 0.5 = centre
  std::uniform_real_distribution<float> jitter(0.98f, 1.02f);
  SetSoundPitch(s, pitch * jitter(g.rng));
  PlaySound(s);
}

void playVar(const char* base, int variants, float vol, float pan, float minGap) {
  if (variants <= 1) { play(base, vol, pan, 1.0f, minGap); return; }
  int& i = g.varIdx[base];
  char buf[96];
  std::snprintf(buf, sizeof(buf), "%s_%d", base, i % variants + 1);
  i++;
  play(buf, vol, pan, 1.0f, minGap, base);
}

void playVarEx(const char* base, int variants, float vol, float pan, float pitch, float minGap, const char* group) {
  int& i = g.varIdx[base];
  char buf[96];
  if (variants <= 1) std::snprintf(buf, sizeof(buf), "%s", base);
  else std::snprintf(buf, sizeof(buf), "%s_%d", base, i % variants + 1);
  i++;
  play(buf, vol, pan, pitch, minGap, group ? group : base);
}

void playDelayed(const char* cue, float delay, float vol) {
  if (g.on) g.delayed.push_back({ g.nowT + delay, cue, vol });
}

void loopSet(const char* cue, float vol) {
  if (!g.on || !g.audible) return;
  State::LoopItem& li = g.loops[cue];
  if (!li.tried) {
    li.tried = true;
    const std::string path = g.dir + "/sfx/" + cue + ".ogg";
    if (!std::filesystem::exists(path)) { std::fprintf(stderr, "sound: no loop %s\n", path.c_str()); return; }
    li.t.music = LoadMusicStream(path.c_str());
    li.t.ok = IsMusicValid(li.t.music);
    if (li.t.ok) li.t.music.looping = true;
    else std::fprintf(stderr, "sound: invalid loop %s\n", path.c_str());
  }
  if (li.t.ok) li.t.target = std::clamp(vol, 0.0f, 1.0f);
}

void update(float dt) {
  if (!g.on) return;
  g.nowT += dt;
  for (size_t i = 0; i < g.delayed.size();) {
    if (g.delayed[i].at <= g.nowT) { play(g.delayed[i].cue.c_str(), g.delayed[i].vol, 0, 1.0f, 0.0f); g.delayed.erase(g.delayed.begin() + i); }
    else i++;
  }
  g.duckNow += (g.duck - g.duckNow) * std::min(1.0f, dt * 3);
  const float mv = g.musicVol * (1 - 0.65f * g.duckNow);
  g.home.target = g.wanted == Music::Home;
  g.map.target = g.wanted == Music::Map;
  g.level.target = g.wanted == Music::Level;
  for (Track* t : { &g.home, &g.map, &g.level }) step(*t, dt, mv, 1.6f);
  {   // looped SFX channels ride the effects bus, ducked like the music
    const float sg = (g.sfxVol < 0 ? g.natureVol : g.sfxVol) * (1 - 0.6f * g.duckNow);
    for (auto& [name, li] : g.loops) {
      if (g.wanted != Music::Level) li.t.target = 0;   // the level's loops end with the level (only gameUpdate sets them)
      if (li.t.ok) step(li.t, dt, sg, 0.45f);
    }
  }
  // the land: day and night share the bed by the light; snow muffles both; rain and wind lie over them
  const bool land = g.biome >= 0 && g.biome < BIOMES;
  const bool rain = land && g.weather == 1, snow = land && g.weather == 2, windy = land && g.weather == 4;
  const float hush = snow ? 0.45f : rain ? 0.7f : 1.0f;
  for (int b = 0; b < BIOMES; b++) g.day[b].target = land && b == g.biome ? (1 - g.night) * hush : 0;
  g.nightBed.target = land ? g.night * hush : 0;
  g.rain.target = rain; g.snow.target = snow; g.wind.target = windy;
  const float nv = g.natureVol * (1 - 0.5f * g.duckNow);
  for (Track& t : g.day) step(t, dt, nv, 2.5f);
  for (Track* t : { &g.nightBed, &g.rain, &g.snow, &g.wind }) step(*t, dt, nv, 2.5f);
}

} // namespace ew::sound
