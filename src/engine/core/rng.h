#pragma once
// PCG32: small, fast, statistically solid, and fully reproducible from a seed (procedural worlds,
// campaign levels with fixed seeds, the daily seed). Never use rand() anywhere in the game.
#include <cstdint>

namespace ew {

class Rng {
public:
  explicit Rng(uint64_t seed = 0x853c49e6748fea9bULL, uint64_t stream = 0xda3e39cb94b95bdbULL) { reseed(seed, stream); }
  void reseed(uint64_t seed, uint64_t stream = 0xda3e39cb94b95bdbULL) {
    state = 0; inc = (stream << 1u) | 1u; next(); state += seed; next();
  }
  uint32_t next() {
    uint64_t old = state;
    state = old * 6364136223846793005ULL + inc;
    uint32_t xs = (uint32_t)(((old >> 18u) ^ old) >> 27u), rot = (uint32_t)(old >> 59u);
    return (xs >> rot) | (xs << ((-rot) & 31));
  }
  /** Uniform float in [0, 1). */
  float f() { return (next() >> 8) * (1.0f / 16777216.0f); }
  float range(float a, float b) { return a + (b - a) * f(); }
  /** Uniform int in [a, b] inclusive. */
  int rangei(int a, int b) { return a + (int)(next() % (uint32_t)(b - a + 1)); }
  bool chance(float p) { return f() < p; }
  /** Roughly normal (sum of 3 uniforms), mean 0, sd ~0.5. */
  float gauss() { return (f() + f() + f()) - 1.5f; }
  template <class T, size_t N> const T& pick(const T (&a)[N]) { return a[next() % N]; }

private:
  uint64_t state = 0, inc = 0;
};

/** Stable 64-bit hash for deriving sub-seeds ("seed for level 12, decoration pass"). */
inline uint64_t hash64(uint64_t x) {
  x ^= x >> 33; x *= 0xff51afd7ed558ccdULL; x ^= x >> 33; x *= 0xc4ceb9fe1a85ec53ULL; x ^= x >> 33;
  return x;
}
inline uint64_t subSeed(uint64_t seed, uint64_t salt) { return hash64(seed ^ hash64(salt + 0x9E3779B97F4A7C15ULL)); }

} // namespace ew
