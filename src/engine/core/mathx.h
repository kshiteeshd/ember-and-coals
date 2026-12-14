#pragma once
// Small math layer on top of raylib's Vector types: scalar helpers, easing, colour utilities.
#include "raylib.h"
#include "raymath.h"
#include <cmath>
#include <cstdint>

namespace ew {

constexpr float PIF = 3.14159265358979f;
constexpr float TAU = 6.28318530717959f;

inline float clamp01(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float smooth(float e0, float e1, float x) { float t = clamp01((x - e0) / (e1 - e0)); return t * t * (3 - 2 * t); }
inline float remap(float x, float a, float b, float c, float d) { return c + (d - c) * ((x - a) / (b - a)); }
/** Frame-rate independent exponential approach: `rate` ~ 1/seconds to close most of the gap. */
inline float damp(float a, float b, float rate, float dt) { return lerpf(a, b, 1 - std::exp(-rate * dt)); }
inline Vector2 damp(Vector2 a, Vector2 b, float rate, float dt) { float k = 1 - std::exp(-rate * dt); return { a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k }; }

// Easing (t in 0..1)
inline float easeOutCubic(float t) { t = 1 - t; return 1 - t * t * t; }
inline float easeInOutSine(float t) { return -(std::cos(PIF * t) - 1) / 2; }
inline float easeOutBack(float t, float s = 1.70158f) { t -= 1; return t * t * ((s + 1) * t + s) + 1; }
inline float easeOutElastic(float t) {
  if (t <= 0 || t >= 1) return t;
  return std::pow(2.f, -10 * t) * std::sin((t * 10 - 0.75f) * (TAU / 3)) + 1;
}

/** Linear-space colour (0..1 floats) for painting and blending; converted to sRGB bytes at the end. */
struct Col { float r = 0, g = 0, b = 0, a = 1; };
inline Col rgb(uint32_t hex, float a = 1) {
  auto s2l = [](float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); };
  return { s2l(((hex >> 16) & 255) / 255.f), s2l(((hex >> 8) & 255) / 255.f), s2l((hex & 255) / 255.f), a };
}
inline Col mix(Col a, Col b, float t) { return { lerpf(a.r, b.r, t), lerpf(a.g, b.g, t), lerpf(a.b, b.b, t), lerpf(a.a, b.a, t) }; }
inline Col scale(Col c, float k) { return { c.r * k, c.g * k, c.b * k, c.a }; }
inline uint8_t toSrgb8(float l) {
  l = clamp01(l);
  float s = l <= 0.0031308f ? l * 12.92f : 1.055f * std::pow(l, 1 / 2.4f) - 0.055f;
  return (uint8_t)std::lround(s * 255);
}
inline Color toColor(Col c) { return { toSrgb8(c.r), toSrgb8(c.g), toSrgb8(c.b), (uint8_t)std::lround(clamp01(c.a) * 255) }; }
inline Vector3 toVec3(Col c) { return { c.r, c.g, c.b }; }

} // namespace ew
