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
#include <string>

namespace ew::sound {
namespace {

constexpr int BIOMES = 5;   // meadow, grassland, forest, downs, heights (world/biome.h)

struct Track {
  ::Music music{};
  bool ok = false, playing = false;
  float vol = 0, target = 0;
};

struct State {
  bool on = false;
  std::string dir;
  float musicVol = 0.65f, natureVol = 1, duck = 0, duckNow = 0;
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

void open(Track& t, const char* stem) {
  const std::string path = g.dir + "/" + stem + ".ogg";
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
  CloseAudioDevice();
  g.on = false;
}

void setMusic(Music m) { g.wanted = m; }
void setNature(int biome, float night, int weather) { g.biome = biome; g.night = std::clamp(night, 0.0f, 1.0f); g.weather = weather; }
void setDuck(float k) { g.duck = std::clamp(k, 0.0f, 1.0f); }
void setVolumes(float music, float nature) { g.musicVol = std::clamp(music, 0.0f, 1.0f); g.natureVol = std::clamp(nature, 0.0f, 1.0f); }

void update(float dt) {
  if (!g.on) return;
  g.duckNow += (g.duck - g.duckNow) * std::min(1.0f, dt * 3);
  const float mv = g.musicVol * (1 - 0.65f * g.duckNow);
  g.home.target = g.wanted == Music::Home;
  g.map.target = g.wanted == Music::Map;
  g.level.target = g.wanted == Music::Level;
  for (Track* t : { &g.home, &g.map, &g.level }) step(*t, dt, mv, 1.6f);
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
