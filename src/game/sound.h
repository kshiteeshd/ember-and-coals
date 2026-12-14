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
void setVolumes(float music, float nature);   // 0..1 each

} // namespace ew::sound
