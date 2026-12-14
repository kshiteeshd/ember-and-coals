#pragma once
// The near (camera) side of a bridge as a standing sprite (railing / parapet, the deck's side and
// what holds it up), so whatever walks the deck passes behind its railing.
#include "engine/render/atlas.h"
#include "game/art/palette.h"
#include "game/world/map.h"

namespace ew {

struct BridgeSprite { int sprite = -1; Vector2 pos{}; float depth = 0; };   // pos: the world point under the sprite's pivot

/** The deck's camera-side edge (false when the bridge runs toward the camera). */
bool bridgeNearEdge(const Bridge& br, Vector2& a, Vector2& b);
constexpr int BRIDGE_SLOTS = 8, BRIDGE_SLOT_W = 520, BRIDGE_SLOT_H = 340;   // reserved atlas slots (canvas px)
/** Paints the near side of a bridge into a reserved atlas slot. */
BridgeSprite paintBridgeSide(Atlas& atlas, int slot, const Bridge& br, World world, const Palette& p);

} // namespace ew
