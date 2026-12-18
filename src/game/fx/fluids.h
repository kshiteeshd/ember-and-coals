#pragma once
// What each creature bleeds when hit and spills when it dies. A fluid has a colour (and a darker
// colour it dries to on the ground), a viscosity and a weight:
//   thin  (ink):   many small, fast droplets that fly wide and leave small specks;
//   thick (sap):   few large, slow globs that stretch as they fall and leave big, lasting stains;
//   dust (moths):  light, glowing powder that drifts and fades, leaving nothing.
// Particles::bleed (hits: a spray along the hit direction) and Particles::gush (death: a burst and
// a pool) take a Fluid; Fluids for each enemy kind come from fluidOf().
#include "engine/core/mathx.h"
#include "raylib.h"

namespace ew {

struct Fluid {
  Color wet;          // in the air
  Color dry;          // on the ground
  float viscosity;    // 0 thin .. 1 thick
  float weight;       // gravity scale (dust: ~0.1)
  bool glow;          // shines (luminous dust, ichor)
  float stain;        // seconds a ground stain lasts (0: none)
};

/** What struck a foe: each kind looks different on impact (docs/archive/PLAN_HEROES_AND_HITS_2026-12-18.md, 1a). */
enum class Hit : uint8_t {
  Pierce,   // arrows: a thin spurt along the shot (the arrow is gone the moment it strikes)
  Slash,    // blades: a pale streak across the body, a wide fan of drops
  Blunt,    // mauls, shield bashes: a squash and push, dust at the feet, short heavy drops
  Blast,    // shells, bursts: drops thrown up all round, a jolt
  Fire,     // embers, flame: cinders and smoke, the body darkens
  Shock     // lightning: blue sparks, a bright outline, the fluid misted
};

namespace fluids {
inline Fluid ink()   { return { { 104, 52, 150, 255 }, { 58, 30, 86, 255 }, 0.15f, 1.0f, false, 1.8f }; }   // Gloamlings: thin violet ink
inline Fluid sap()   { return { { 214, 150, 52, 255 }, { 132, 84, 30, 255 }, 0.85f, 1.0f, false, 6.0f }; }  // Husks: thick amber sap
inline Fluid dust()  { return { { 214, 180, 255, 255 }, { 0, 0, 0, 0 }, 0.0f, 0.12f, true, 0.0f }; }       // Duskmoths: glowing wing-dust
inline Fluid ichor() { return { { 86, 138, 54, 255 }, { 46, 74, 30, 255 }, 0.7f, 1.0f, false, 8.0f }; }    // Elder Bramblehorn: dark green ichor
inline Fluid blood() { return { { 150, 30, 34, 255 }, { 84, 22, 24, 255 }, 0.35f, 1.0f, false, 7.0f }; }     // beasts: red blood, red-brown stains
inline Fluid darkBlood() { return { { 112, 24, 30, 255 }, { 60, 18, 22, 255 }, 0.45f, 1.0f, false, 7.0f }; } // goblins: darker
inline Fluid elfSap() { return { { 196, 232, 206, 255 }, { 120, 150, 128, 255 }, 0.3f, 1.0f, true, 2.5f }; } // elves: pale luminous sap, fading stains
inline Fluid bone()  { return { { 214, 206, 188, 255 }, { 0, 0, 0, 0 }, 0.0f, 0.18f, false, 0.0f }; }      // Bonewalkers: bone dust, no stains
}

} // namespace ew
