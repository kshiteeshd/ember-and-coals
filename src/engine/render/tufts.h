#pragma once
// Pixel-art grass tufts on the GPU: thousands of small sprite quads in a few static meshes. Each
// tuft's sprite is a horizontal sheet of wind-lean frames; the vertex shader evaluates the same
// wind field as the blade grass at the tuft's root and picks the frame, so gusts roll across the
// meadow as pixel animation. Tufts carry their root depth (layering with sprites) and cast real
// shadows: their silhouettes are projected onto the ground away from the sun, frame by frame.
#include "raylib.h"
#include <vector>

namespace ew {

class Atlas;

struct TuftInst {
  Vector2 root;     // world position of the tuft's foot
  int sprite;       // atlas sprite: the frame sheet (frames side by side)
  bool flip;
  Color tint;       // per-tuft colour variation
};

class TuftField {
public:
  void init();
  void build(const std::vector<TuftInst>& tufts, const Atlas& atlas, int frames);
  void draw(bool normalPass, float time, float wind, Vector4 depthMap, Texture2D tex) const;
  /** Projected silhouettes into the shadow target (MIN blend set by the caller). */
  void drawShadow(float time, float wind, Vector4 depthMap, Vector2 sunShadow, float alpha, float tol, Texture2D tex) const;
  void unload();
  void shutdown();
  int count = 0;
  mutable Vector4 push[16]{};   // set each frame: things pressing through the grass
  mutable int pushCount = 0;

private:
  std::vector<Mesh> chunks;
  Shader shA{}, shN{}, shS{};
};

} // namespace ew
