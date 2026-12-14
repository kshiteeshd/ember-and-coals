#pragma once
// GPU grass: ~100k curved blades in a few static indexed meshes (chunks of <= 65k vertices).
// Each blade is a 3-segment tapered strip with a smooth dark-root-to-bright-tip gradient and a
// darker fold on one side (reads as a rounded blade). The vertex shader bends blades with a
// noise wind field plus gust fronts. Drawn into the albedo and normal targets.
#include "raylib.h"
#include <vector>

namespace ew {

struct Blade {
  Vector2 root;        // world position on the ground
  float height;        // world px
  float width;         // world px at the base
  float lean;          // resting lean, world px at the tip (+ right); the blade curves into it
  Color base, tip;     // root and tip colours (smooth gradient between)
};

class GrassField {
public:
  void init();                                // shaders (call once with a GL context)
  void build(std::vector<Blade>& blades);     // sorts by depth, uploads chunked meshes
  /** depthMap = (depth per ground y, depth bias, depth range start, depth range length): blades get
   *  the depth of their root, so they layer per pixel with the ground and standing sprites. */
  void draw(bool normalPass, float time, float wind, Vector4 depthMap) const;
  void unload();
  void shutdown();
  int count = 0;

private:
  std::vector<Mesh> chunks;
  Shader shA{}, shN{};
};

} // namespace ew
