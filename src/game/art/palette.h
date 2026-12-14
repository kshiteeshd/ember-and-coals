#pragma once
// Realm palettes: every painted colour and the lighting mood come from here, so a realm (or the
// dark-world mirror of one) is a palette swap plus rules.
#include "engine/core/mathx.h"
#include "engine/render/renderer.h"

namespace ew {

struct Palette {
  const char* name;
  Col grass[4], grassHi, flowers[4];
  Col dirt[3], pebble[2];
  Col earth[3], rock[3], moss;
  Col waterDeep, waterShallow, foam, sand;
  Col foliage[6], trunk, pine[2];
  Col cloud, cloudShade;
  Lighting light;
};

inline Palette emberwood() {
  Palette p{};
  p.name = "Emberwood";
  // Serene palette: greens close in value and hue; flowers soft pastels; autumn tones muted.
  p.grass[0] = rgb(0x6e9a48); p.grass[1] = rgb(0x78a452); p.grass[2] = rgb(0x66924a); p.grass[3] = rgb(0x86b05c);
  p.grassHi = rgb(0xa8c47c);
  p.flowers[0] = rgb(0xd8d2be); p.flowers[1] = rgb(0xd4bc7c); p.flowers[2] = rgb(0xc49aa2); p.flowers[3] = rgb(0xaea6c8);
  p.dirt[0] = rgb(0xc9a06c); p.dirt[1] = rgb(0xb08657); p.dirt[2] = rgb(0xdcbc88);
  p.pebble[0] = rgb(0xd9ccb2); p.pebble[1] = rgb(0x9d9282);
  p.earth[0] = rgb(0x9a6a46); p.earth[1] = rgb(0x7c5236); p.earth[2] = rgb(0xb4875a);
  p.rock[0] = rgb(0x948c82); p.rock[1] = rgb(0x7e7670); p.rock[2] = rgb(0xa69e92);
  p.moss = rgb(0x7f9e52);
  p.waterDeep = rgb(0x2a7a8c); p.waterShallow = rgb(0x5cb8b2); p.foam = rgb(0xe4f6ee); p.sand = rgb(0xe3cf9e);
  p.foliage[0] = rgb(0xc6a060); p.foliage[1] = rgb(0xd0bc6c); p.foliage[2] = rgb(0xb88a62);
  p.foliage[3] = rgb(0x8cae52); p.foliage[4] = rgb(0x6a9650); p.foliage[5] = rgb(0xd4c480);
  p.trunk = rgb(0x6b4a3a); p.pine[0] = rgb(0x3f7048); p.pine[1] = rgb(0x5e8f52);
  p.cloud = rgb(0xfff8f0); p.cloudShade = rgb(0xc9bfe2);

  Lighting& L = p.light;
  L.sun = { 0.92f, 0.82f, 0.66f, 1 };
  L.skyAmb = { 0.42f, 0.48f, 0.62f, 1 };
  L.groundAmb = { 0.30f, 0.25f, 0.20f, 1 };
  L.skyTop = rgb(0x7fb7e6); L.skyBottom = rgb(0xf7dcb6);
  L.gloamTint = { 0.40f, 0.30f, 0.62f, 1 }; L.gloamInk = { 0.045f, 0.025f, 0.085f, 1 };
  L.rim = { 1.0f, 0.6f, 0.22f, 1 };
  // Sun from the upper left, high and slightly behind the viewer (camera space).
  L.sunDir = { -0.42f, 0.20f, 0.88f };
  L.sunShadowAlpha = 0.42f;                     // light levels: soft, airy shadows
  return p;
}

/** Snow on the ground (level 0..3): grass, soil, stone and moss whiten (light world) or turn a
 *  cold blue (dark world); the 3D elements get their snow from pix3::snow. */
inline void applySnow(Palette& p, int level, bool dark) {
  if (level <= 0) return;
  static const float K[4] = { 0, 0.3f, 0.6f, 0.85f };
  const float k = K[level > 3 ? 3 : level];
  const Col s = dark ? rgb(0x4a5c98) : rgb(0xe8eef6), sh = dark ? rgb(0x34406e) : rgb(0xc4d0e0);
  for (Col& c : p.grass) c = mix(c, s, k);
  p.grassHi = mix(p.grassHi, s, k);
  for (Col& c : p.dirt) c = mix(c, sh, k * 0.7f);
  for (Col& c : p.earth) c = mix(c, sh, k * 0.6f);
  for (Col& c : p.pebble) c = mix(c, s, k * 0.5f);
  p.moss = mix(p.moss, s, k);
  for (Col& c : p.flowers) c = mix(c, s, k * 0.8f);
}

/** Dark world (Inkwood): Emberwood's mirror under the Gloam. Moonlit, violet-teal, ink skies. */
inline Palette inkwood() {
  Palette p{};
  p.name = "Inkwood";
  p.grass[0] = rgb(0x2e4752); p.grass[1] = rgb(0x3b5c69); p.grass[2] = rgb(0x203440); p.grass[3] = rgb(0x4f7686);
  p.grassHi = rgb(0x8fc8d8);
  p.flowers[0] = rgb(0xd8c8ff); p.flowers[1] = rgb(0x7ff0e6); p.flowers[2] = rgb(0xff7ab0); p.flowers[3] = rgb(0xb08aff);
  p.dirt[0] = rgb(0x4a4656); p.dirt[1] = rgb(0x34303e); p.dirt[2] = rgb(0x5e596c);
  p.pebble[0] = rgb(0x8a8798); p.pebble[1] = rgb(0x5a5668);
  p.earth[0] = rgb(0x3e3446); p.earth[1] = rgb(0x2a2232); p.earth[2] = rgb(0x544660);
  p.rock[0] = rgb(0x4e4a5c); p.rock[1] = rgb(0x2e2a38); p.rock[2] = rgb(0x6e6a80);
  p.moss = rgb(0x3a6a6a);
  p.waterDeep = rgb(0x0c0a20); p.waterShallow = rgb(0x24305a); p.foam = rgb(0x9aa8e8); p.sand = rgb(0x5a5468);
  p.foliage[0] = rgb(0x5a2a7a); p.foliage[1] = rgb(0x8a4ab0); p.foliage[2] = rgb(0x3a1a52);
  p.foliage[3] = rgb(0x24585a); p.foliage[4] = rgb(0x1a3c44); p.foliage[5] = rgb(0xb08ae0);
  p.trunk = rgb(0x2a2030); p.pine[0] = rgb(0x1a2c38); p.pine[1] = rgb(0x2a4656);
  p.cloud = rgb(0x4a4268); p.cloudShade = rgb(0x231c3a);

  Lighting& L = p.light;
  L.sun = { 0.55f, 0.62f, 0.95f, 1 };          // moonlight
  L.skyAmb = { 0.30f, 0.28f, 0.48f, 1 };
  L.groundAmb = { 0.12f, 0.10f, 0.18f, 1 };
  L.skyTop = rgb(0x0b0a1c); L.skyBottom = rgb(0x3a2850);
  L.gloamTint = { 0.30f, 0.22f, 0.50f, 1 }; L.gloamInk = { 0.02f, 0.01f, 0.05f, 1 };
  L.rim = { 0.7f, 0.5f, 1.0f, 1 };
  L.sunDir = { 0.35f, 0.30f, 0.88f };          // moon from the upper right
  L.sunShadow = { -0.42f, 0.30f };              // shadows fall to the lower left
  L.exposure = 1.15f;
  L.bloom = 0.3f; L.bloomThreshold = 0.7f;
  return p;
}

} // namespace ew
