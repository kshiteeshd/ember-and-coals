#include "engine/core/noise.h"
#include "engine/core/rng.h"
#include <cmath>

namespace ew {

Noise::Noise(uint64_t seed) {
  Rng r(seed, 77);
  for (int i = 0; i < 256; i++) perm[i] = (uint8_t)i;
  for (int i = 255; i > 0; i--) { int j = (int)(r.next() % (uint32_t)(i + 1)); uint8_t t = perm[i]; perm[i] = perm[j]; perm[j] = t; }
  for (int i = 0; i < 256; i++) perm[256 + i] = perm[i];
}

static inline float fade(float t) { return t * t * t * (t * (t * 6 - 15) + 10); }
static inline float grad(int h, float x, float y) {
  switch (h & 7) {
    case 0: return x + y; case 1: return -x + y; case 2: return x - y; case 3: return -x - y;
    case 4: return x; case 5: return -x; case 6: return y; default: return -y;
  }
}

float Noise::perlin(float x, float y) const {
  int xi = (int)std::floor(x), yi = (int)std::floor(y);
  float xf = x - xi, yf = y - yi;
  xi &= 255; yi &= 255;
  float u = fade(xf), v = fade(yf);
  int aa = perm[perm[xi] + yi], ab = perm[perm[xi] + yi + 1], ba = perm[perm[xi + 1] + yi], bb = perm[perm[xi + 1] + yi + 1];
  float x1 = grad(aa, xf, yf) + u * (grad(ba, xf - 1, yf) - grad(aa, xf, yf));
  float x2 = grad(ab, xf, yf - 1) + u * (grad(bb, xf - 1, yf - 1) - grad(ab, xf, yf - 1));
  return (x1 + v * (x2 - x1)) * 0.9f;
}

float Noise::fbm(float x, float y, int octaves, float lacunarity, float gain) const {
  float sum = 0, amp = 1, norm = 0;
  for (int i = 0; i < octaves; i++) {
    sum += perlin(x, y) * amp; norm += amp;
    x = x * lacunarity + 17.3f; y = y * lacunarity - 9.1f; amp *= gain;
  }
  return sum / norm;
}

float Noise::warped(float x, float y, float warp, int octaves) const {
  float qx = fbm(x + 5.2f, y + 1.3f, 3), qy = fbm(x - 3.7f, y + 8.1f, 3);
  return fbm(x + warp * qx, y + warp * qy, octaves);
}

} // namespace ew
