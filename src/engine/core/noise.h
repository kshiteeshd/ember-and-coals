#pragma once
// Seeded 2D gradient noise, fBm and domain warping for terrain, decoration and painting.
#include <cstdint>

namespace ew {

class Noise {
public:
  explicit Noise(uint64_t seed = 1);
  /** Gradient (Perlin-style) noise, roughly in [-1, 1]. */
  float perlin(float x, float y) const;
  /** Fractal sum, normalised to roughly [-1, 1]. */
  float fbm(float x, float y, int octaves = 4, float lacunarity = 2.0f, float gain = 0.5f) const;
  /** fBm sampled at a position displaced by another fBm: organic, flowing shapes. */
  float warped(float x, float y, float warp = 1.5f, int octaves = 4) const;

private:
  uint8_t perm[512];
};

} // namespace ew
