#pragma once
// Turns the level (+ light sources) into draw items, lights and territory for one frame.
#include "game/art/art.h"
#include "game/world/map.h"
#include "game/world/bridge_art.h"
#include <vector>

namespace ew {

/** The live build (a level assembling itself as it loads): seconds into the reveal at which each layer
 *  starts. The land unveils, the road draws itself, grass sprouts, trees pop up outward from the
 *  Heartflame, stones and buildings drop in, the lights kindle, then the interface. */
constexpr float RV_PATH = 1.0f, RV_GRASS = 2.5f, RV_TREES = 3.4f, RV_THINGS = 4.9f, RV_LIGHT = 6.1f, RV_UI = 6.7f, RV_END = 7.3f;

struct LightSource { Vector2 pos; float radius; bool heart; };   // radius: ground world px

struct ViewState {
  float time = 0;
  Vector2 camTarget{};
  std::vector<LightSource> sources;     // Heartflame first, then lanterns
  bool hoverValid = false, hoverOn = false;
  Vector2 hover{};
  bool showHeartRing = true;
  Rectangle visible{ 0, 0, 1280, 528 };   // world rect on screen (weather spawns there)
  std::vector<Prop> outer;                // the land around the play area (generated, not saved)
  float lightK = 1;                       // lamp / Heartflame strength (swells at night)
  float heartHp = 1;                      // Heartflame health 0..1, eased (its colour follows gradually)
  float heartFlash = 0;                   // 0..1 a flare when it is struck
  float heartOut = 0;                     // 0..1 going out (0 burning, 1 extinguished)
  std::vector<float> riftOpen;            // per rift 0..1: the mandala forming (absent = closed)
  std::vector<BridgeSprite> bridges;      // the near railings of the bridges (repainted with the level)
  int loadStage = 7;                      // (unused: the live build uses `reveal`)
  float reveal = 1e9f;                    // the live build: seconds into it (-1: the land not painted yet; huge: done)
};

/** Wind displacement (-1..1-ish) at a world x for time t: two travelling waves + slow gusts. */
float windAt(float x, float t, float phase = 0);

void submitWorld(class Renderer& R, const Map& m, const ArtSet& a, const ViewState& v);
void submitProp(class Renderer& R, const ArtSet& a, const Prop& p, float t, unsigned char alpha = 255, float grow = 1, float drop = 0);
/** Heartflame / rift / lantern at a world base position (shared with the gallery). */
/** hp: the Heartflame's health 0..1. Healthy it burns gold; below half it turns ember-orange, below a
 *  quarter a deep, guttering crimson that dims and flickers. */
void submitHeart(class Renderer& R, const HeartArt& h, Vector2 base, float depth, float t, float flick, float lightK = 1, int face = -1, float hp = 1, float flash = 0, float out = 0);
void submitRift(class Renderer& R, const RiftArt& ra, Vector2 c, float depth, float t, float lightK = 1, int face = -1, Vector2 ahead = { -1e9f, -1e9f }, float open = 1);
void submitLantern(class Renderer& R, const LanternArt& la, Vector2 base, float depth, float t, float flick, float phase, float lightK = 1);

bool isLit(const std::vector<LightSource>& src, Vector2 p);
/** Painter's depth for something standing at world y. */
inline float depthAt(float y) { return y / TH * 10 + 5; }

} // namespace ew
