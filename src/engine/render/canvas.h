#pragma once
// Procedural painter. A Canvas is a small CPU raster with three layers:
//   colour  (linear RGB + straight alpha)
//   height  (in canvas pixels, "how far this paint stands out of the picture")
//   base normal (the surface orientation the paint sits on: ground tops face the sky, cliff faces
//                face the viewer, foliage domes face outward)
// Brush primitives (soft dabs, polygons, strokes) write all three. At the end the canvas bakes
// to two images: albedo (sRGB) and normal+height, so the deferred lighting can shade painted
// sprites as if they were 3D.
//
// Normal space: x = right, y = up (screen), z = toward the viewer.
#include "engine/core/mathx.h"
#include <vector>

namespace ew {

constexpr int PAINT_SCALE = 2;   // sprites are painted at 2x world resolution (crisp when zoomed in)

/** Orientation presets for base normals. */
namespace N {
inline Vector3 top() { return Vector3Normalize({ 0.0f, 0.62f, 0.78f }); }    // ground seen from 3/4 above
inline Vector3 face() { return Vector3Normalize({ 0.0f, -0.55f, 0.83f }); }  // south-facing wall (tilted toward the viewer)
inline Vector3 up() { return { 0, 0, 1 }; }
}

enum class HeightMode { Keep, Flat, Dome, Add };

struct Brush {
  Col color;
  float hardness = 0.6f;            // 0 = airbrush, 1 = hard edge
  HeightMode hmode = HeightMode::Keep;
  float height = 0;                 // Flat: absolute; Dome: peak above `heightBase`; Add: added
  float heightBase = 0;
  bool setNormal = false;
  Vector3 normal = { 0, 0, 1 };
};

class Canvas {
public:
  Canvas(int w, int h);
  int w, h;

  /** Soft elliptical dab centred at (x, y), radii rx, ry, optional rotation. */
  void dab(float x, float y, float rx, float ry, const Brush& b, float angle = 0);
  void dab(float x, float y, float r, const Brush& b) { dab(x, y, r, r, b); }
  /** Filled polygon with a soft edge of `feather` pixels; height follows the brush mode
   *  (Dome = ridge rising toward the polygon's interior). */
  void poly(const std::vector<Vector2>& pts, const Brush& b, float feather = 1.2f);
  /** Dabs along a polyline, radius interpolated r0 -> r1 (stems, roots, cracks, grass blades). */
  void stroke(const std::vector<Vector2>& pts, float r0, float r1, const Brush& b, float spacing = 0.35f);
  void rect(float x, float y, float rw, float rh, const Brush& b, float feather = 0.8f);
  /** Multiply colour (keeps alpha): shading passes, ambient occlusion at the base of objects. */
  void tint(float x, float y, float rx, float ry, Col mul, float strength, float hardness = 0.2f);
  /** Erase alpha softly (chips, holes, irregular silhouettes). */
  void erase(float x, float y, float r, float strength = 1, float hardness = 0.5f);

  /** Bake: albedo (sRGB, straight alpha) and normal (RG = normal.xy, B = height/256, A = coverage). */
  Image albedoImage() const;
  Image normalImage(float bumpStrength = 1.0f) const;

  // Raw access for special effects
  std::vector<Col> col;
  std::vector<float> hgt;
  std::vector<Vector3> nrm;

private:
  void plot(int x, int y, float a, const Brush& b, float domeT);
};

} // namespace ew
