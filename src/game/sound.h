#pragma once
// Sound: the game's music and the land's own nature sounds, composed in tools/audio (music.py,
// nature.py) and streamed from audio/*.ogg.

namespace ew::sound {

enum class Music { None, Home, Map, Level };

void init(bool audible = true);   // audible false: everything runs at zero volume (background test runs)
void shutdown();
void update(float dt);            // once a frame: streams and fades

void setMusic(Music m);
/** The land under the camera: biome (-1: none), night 0..1, weather (Weather: clear, rain, snow, ash, windy). */
void setNature(int biome, float night, int weather);
void setDuck(float k);            // 0..1: held down (pause, settings, the level's end)
void setVolumes(float music, float nature, float sfx = -1.0f);   // 0..1 each (sfx<0: follows nature)

/** One-shot SFX from audio/sfx/<cue>.ogg (lazy-loaded, pooled voices). pan -1..1 (screen x),
 *  pitch 1 = as rendered (engine adds ±2% humanisation), minGap throttles repeats per group. */
void play(const char* cue, float vol = 1.0f, float pan = 0.0f, float pitch = 1.0f, float minGap = 0.03f,
          const char* group = nullptr);
void playVar(const char* base, int variants, float vol = 1.0f, float pan = 0.0f, float minGap = 0.045f);  // rotates base_1..base_n
/** playVar with a pitch (an enhanced foe: its family's voice, deeper) and a throttle group. */
void playVarEx(const char* base, int variants, float vol, float pan, float pitch, float minGap, const char* group);
/** World x to stereo pan (the field is panned gently, never hard to one ear). */
inline float panOf(float wx) { float p = (wx - 1000.0f) / 1400.0f; return p < -0.6f ? -0.6f : p > 0.6f ? 0.6f : p; }
void playDelayed(const char* cue, float delay, float vol = 1.0f);   // sequenced stingers (victory braziers)
/** Looped SFX channels (audio/sfx/<cue>.ogg streamed): set the target gain each frame
 *  (0 stops with a fade). Gains are smoothed in update(); the SFX bus + duck apply. */
void loopSet(const char* cue, float vol);

} // namespace ew::sound
