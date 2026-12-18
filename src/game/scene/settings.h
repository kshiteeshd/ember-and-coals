#pragma once
#include <algorithm>
// Graphics settings: Low / Medium / High presets plus per-effect toggles (any change makes the
// preset "Custom"). Saved to settings.cfg next to the game.
#include <cstdio>
#include <string>

namespace ew {

struct GfxSettings {
  enum Preset { Low, Medium, High, Custom };
  int preset = High;
  int detail = 2;             // art detail (test): 1 standard, 2 high
  bool pixel = false;         // old shared pixel grid (off: the world renders at screen resolution; sprites keep their own crisp pixels)
  bool shadows = true;        // projected sun shadows
  bool contact = true;        // contact ellipses under objects
  bool bloom = true;
  bool tilt = true;           // tilt-shift blur
  bool reflections = true;    // water / puddle reflections
  bool weather = true;        // weather particles and moods
  bool timeOfDay = true;      // dawn / day / dusk / night cycle
  bool cel = false;           // banded lighting
  int particles = 2;          // 0 off, 1 reduced, 2 full
  int grass = 2;              // tuft density: 0 sparse, 1 medium, 2 full (rebuilds the ground)
  bool fullscreen = false;    // borderless fullscreen (F11 / Alt+Enter)
  int surroundings = 2;       // land beyond the play area: 0 plain, 1 some trees, 2 full forests
  int uiFont = 9;             // UI type: -1 pixel, 0..9 the smooth faces (ui::faceName)
  int musicVol = 2, fxVol = 3, sfxVol = 3; // music, nature, effects: 0 off, 1 soft, 2 medium, 3 full
  bool stagedLoad = true;         // level loading: false = traditional hearth card, true = the live build
  int fps = 2;                    // frame rate: 0 30, 1 60, 2 the screen's refresh, 3 no cap
  bool vsync = true;
  bool shake = true;              // screen shake (abilities' kicks)
  int bars = 1;                   // foes' health bars: 0 off, 1 when hurt, 2 always
  int fastMax = 2;                // fast-forward's top speed: 0 2x, 1 3x, 2 4x
  bool awayPause = true;          // pause a level when the window loses focus
  bool awayQuiet = true;          // hush the sound while the window is in the background
  bool emberCursor = false;       // a trail of embers behind the cursor (for fun)
  static float level(int v) { static const float L[] = { 0, 0.35f, 0.65f, 1 }; return L[std::clamp(v, 0, 3)]; }

  void applyPreset(int p) {
    preset = p;
    cel = false; pixel = (p == Low);   // Low renders into the art-pixel buffer (quarter the pixels)
    switch (p) {
      case Low:    shadows = false; contact = false; bloom = false; tilt = false; reflections = false; weather = false; timeOfDay = true; particles = 1; grass = 0; surroundings = 0; break;
      case Medium: shadows = true; contact = true; bloom = true; tilt = false; reflections = true; weather = true; timeOfDay = true; particles = 1; grass = 1; surroundings = 1; break;
      case High:   shadows = true; contact = true; bloom = true; tilt = true; reflections = true; weather = true; timeOfDay = true; particles = 2; grass = 2; surroundings = 2; break;
      default: break;
    }
  }
  float particleScale() const { return particles == 0 ? 0.0f : particles == 1 ? 0.45f : 1.0f; }
  float grassScale() const { return grass == 0 ? 0.35f : grass == 1 ? 0.65f : 1.0f; }

  bool save(const char* path) const {
    FILE* f = std::fopen(path, "w");
    if (!f) return false;
    std::fprintf(f, "preset %d\ndetail %d\npixel %d\nshadows %d\ncontact %d\nbloom %d\ntilt %d\nreflections %d\nweather %d\ntimeofday %d\ncel %d\nparticles %d\ngrass %d\nsurroundings %d\nfullscreen %d\nuifont %d\nmusicvol %d\nfxvol %d\nsfxvol %d\n",
                 preset, detail, pixel, shadows, contact, bloom, tilt, reflections, weather, timeOfDay, cel, particles, grass, surroundings, fullscreen, uiFont, musicVol, fxVol, sfxVol);
    std::fprintf(f, "loadreveal %d\nfps %d\nvsync %d\nshake %d\nbars %d\nfastmax %d\nawaypause %d\nawayquiet %d\nembercursor %d\n", stagedLoad, fps, vsync, shake, bars, fastMax, awayPause, awayQuiet, emberCursor);
    std::fclose(f);
    return true;
  }
  bool load(const char* path) {
    FILE* f = std::fopen(path, "r");
    if (!f) return false;
    char key[32]; int v;
    while (std::fscanf(f, "%31s %d", key, &v) == 2) {
      std::string k = key;
      if (k == "preset") preset = v; else if (k == "detail") detail = std::clamp(v, 1, 2); else if (k == "pixel") pixel = v; else if (k == "shadows") shadows = v; else if (k == "contact") contact = v;
      else if (k == "bloom") bloom = v; else if (k == "tilt") tilt = v; else if (k == "reflections") reflections = v; else if (k == "weather") weather = v;
      else if (k == "timeofday") timeOfDay = v; else if (k == "cel") cel = v; else if (k == "particles") particles = v; else if (k == "grass") grass = v;
      else if (k == "surroundings") surroundings = v;
      else if (k == "fullscreen") fullscreen = v;
      else if (k == "uifont") uiFont = v; else if (k == "musicvol") musicVol = std::clamp(v, 0, 3); else if (k == "fxvol") fxVol = std::clamp(v, 0, 3); else if (k == "sfxvol") sfxVol = std::clamp(v, 0, 3); else if (k == "loadreveal") stagedLoad = v != 0;
      else if (k == "fps") fps = std::clamp(v, 0, 3); else if (k == "vsync") vsync = v != 0; else if (k == "shake") shake = v != 0; else if (k == "bars") bars = std::clamp(v, 0, 2);
      else if (k == "fastmax") fastMax = std::clamp(v, 0, 2); else if (k == "awaypause") awayPause = v != 0; else if (k == "awayquiet") awayQuiet = v != 0; else if (k == "embercursor") emberCursor = v != 0;
    }
    std::fclose(f);
    return true;
  }
};

} // namespace ew
