// The level editor (Edit mode, Tab): a wooden workbench round the level.
//
//  - the top board: back to play, undo / redo, the level's name and whether it is saved, the
//    validation overlay, reset to the design;
//  - the tool palette (left): nine tools in three groups, each a carved tile with its own icon and
//    number key: Build (Move, Path, Plots), Land (Terrain, Water, Grass), Dress (Place, Erase) and
//    the Level's own settings;
//  - the inspector (right): everything the chosen tool can change, with live pictures of the
//    styles;
//  - the hint strip (bottom): what the mouse does with this tool, in plain words.
//
// On the map every tool shows what it will touch before it touches it: handles that swell under
// the mouse, the brush ring, a ghost of what will be placed, the outline of the raised ground while
// it is sculpted, and a puff of dust where something lands or goes.
#include "game/scene/world_scene.h"
#include "game/art/pix3d.h"
#include "game/ui/theme.h"
#include "engine/core/rng.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <functional>

namespace ew {

namespace {
using T = WorldScene::Tool;
constexpr float TOP_H = 44, LEFT_W = 92, RIGHT_W = 300, STATUS_H = 34;
struct ToolDef { T tool; const char* name; const char* blurb; int group; };
const ToolDef TOOLS[] = {
  { T::Select, "Move", "Pick up, turn and remove what stands on the land", 0 },
  { T::Road, "Path", "Bend the road, add entrances and exits", 0 },
  { T::Plot, "Plots", "Where towers can be raised", 0 },
  { T::Terrain, "Terrain", "Raise plateaus and lower them again", 1 },
  { T::Water, "Water", "Rivers, lakes, ponds and the sea coast", 1 },
  { T::Grass, "Grass", "Paint the meadow's grasses", 1 },
  { T::Place, "Place", "Trees, rocks, ruins, houses and more", 2 },
  { T::Erase, "Erase", "Sweep objects away with a brush", 2 },
  { T::Level, "Level", "World, biome, weather, the land's look", 3 },
};
constexpr int NTOOLS = 9;
const Element PLACEABLE[] = { Element::Tree, Element::Conifer, Element::Bush, Element::Plant, Element::Rock, Element::Feature, Element::Relic, Element::Structure, Element::Decor, Element::Wild, Element::COUNT };   // COUNT = particle emitter
const char* PLACE_NAMES[] = { "Tree", "Conifer", "Bush", "Plant", "Rock", "Feature", "Relic", "House", "Decor", "Emitter" };
const Color HANDLE = { 255, 226, 160, 255 }, HANDLE_DARK = { 34, 26, 40, 230 }, WATER_C = { 150, 214, 255, 255 }, BAD = { 255, 120, 110, 255 };

// Hint text on the inspector's wood: dark ink on the light oak, pale on the dark world's ebony.
Color hintInk() { return ui::dark() > 0.5f ? ui::DIM : Color{ 92, 56, 32, 255 }; }
const ToolDef& defOf(T t) { for (auto& d : TOOLS) if (d.tool == t) return d; return TOOLS[0]; }

// The tool icons: small drawings in strokes and fills (centred at c, about 2s across).
void toolIcon(T t, Vector2 c, float s, Color col) {
  const Color dk = { 30, 18, 10, 200 };
  auto line = [&](Vector2 a, Vector2 b, float w) { DrawLineEx({ c.x + a.x * s, c.y + a.y * s + 1 }, { c.x + b.x * s, c.y + b.y * s + 1 }, w + 1, dk); DrawLineEx({ c.x + a.x * s, c.y + a.y * s }, { c.x + b.x * s, c.y + b.y * s }, w, col); };
  auto disc = [&](Vector2 a, float r) { DrawCircleV({ c.x + a.x * s, c.y + a.y * s + 1 }, r * s + 0.5f, dk); DrawCircleV({ c.x + a.x * s, c.y + a.y * s }, r * s, col); };
  auto tri = [&](Vector2 a, Vector2 b, Vector2 d) {
    Vector2 A = { c.x + a.x * s, c.y + a.y * s }, B = { c.x + b.x * s, c.y + b.y * s }, D = { c.x + d.x * s, c.y + d.y * s };
    DrawTriangle({ A.x, A.y + 1 }, { D.x, D.y + 1 }, { B.x, B.y + 1 }, dk); DrawTriangle(A, D, B, col); DrawTriangle(A, B, D, col);
  };
  switch (t) {
    case T::Select:   // a hand-drawn arrow
      tri({ -0.55f, -0.8f }, { 0.45f, 0.15f }, { -0.55f, 0.55f });
      line({ -0.05f, 0.2f }, { 0.35f, 0.85f }, 0.22f * s);
      break;
    case T::Road: {   // a winding path with its control points
      Vector2 pts[] = { { -0.8f, 0.7f }, { -0.3f, 0.6f }, { 0.0f, 0.0f }, { 0.3f, -0.5f }, { 0.8f, -0.7f } };
      for (int i = 0; i < 4; i++) line(pts[i], pts[i + 1], 0.2f * s);
      disc(pts[0], 0.16f); disc(pts[2], 0.16f); disc(pts[4], 0.16f);
      break;
    }
    case T::Plot:   // a little keep on its ring
      DrawEllipseLines((int)c.x, (int)(c.y + 0.6f * s), 0.8f * s, 0.32f * s, col);
      DrawRectangleV({ c.x - 0.35f * s, c.y - 0.45f * s }, { 0.7f * s, 1.0f * s }, col);
      for (int k = 0; k < 3; k++) DrawRectangleV({ c.x - 0.45f * s + k * 0.35f * s, c.y - 0.75f * s }, { 0.2f * s, 0.32f * s }, col);
      DrawRectangleV({ c.x - 0.1f * s, c.y + 0.1f * s }, { 0.2f * s, 0.45f * s }, dk);
      break;
    case T::Terrain:   // two hills, the near one with its cliff
      tri({ -0.95f, 0.7f }, { -0.25f, -0.55f }, { 0.4f, 0.7f });
      tri({ -0.1f, 0.7f }, { 0.45f, -0.2f }, { 0.95f, 0.7f });
      line({ -0.25f, -0.55f }, { -0.05f, -0.2f }, 0.12f * s);
      break;
    case T::Water:   // a drop and a ripple
      DrawCircleV({ c.x, c.y + 0.15f * s }, 0.48f * s, col);
      tri({ -0.42f, -0.05f }, { 0.0f, -0.85f }, { 0.42f, -0.05f });
      DrawCircleV({ c.x - 0.15f * s, c.y + 0.05f * s }, 0.12f * s, { 255, 255, 255, 170 });
      line({ -0.9f, 0.85f }, { -0.45f, 0.85f }, 0.12f * s); line({ 0.45f, 0.85f }, { 0.9f, 0.85f }, 0.12f * s);
      break;
    case T::Grass:   // three blades
      line({ -0.5f, 0.8f }, { -0.7f, -0.3f }, 0.18f * s); line({ 0.0f, 0.8f }, { 0.05f, -0.8f }, 0.2f * s); line({ 0.5f, 0.8f }, { 0.75f, -0.2f }, 0.18f * s);
      line({ -0.9f, 0.82f }, { 0.9f, 0.82f }, 0.14f * s);
      break;
    case T::Place:   // a round tree
      line({ 0, 0.85f }, { 0, 0.1f }, 0.22f * s);
      disc({ 0, -0.25f }, 0.55f); disc({ -0.35f, 0.0f }, 0.35f); disc({ 0.35f, 0.0f }, 0.35f);
      break;
    case T::Erase: {   // an eraser block, tilted
      Rectangle r = { c.x, c.y, 1.3f * s, 0.7f * s };
      DrawRectanglePro({ r.x, r.y + 1, r.width, r.height }, { r.width / 2, r.height / 2 }, -30, dk);
      DrawRectanglePro(r, { r.width / 2, r.height / 2 }, -30, col);
      DrawRectanglePro({ c.x - 0.38f * s, c.y + 0.22f * s, 0.5f * s, 0.7f * s }, { 0.25f * s, 0.35f * s }, -30, { 230, 140, 120, 255 });
      line({ -0.9f, 0.85f }, { 0.4f, 0.85f }, 0.1f * s);
      break;
    }
    case T::Level:   // a sun over a hill: the land's mood
      disc({ 0.25f, -0.3f }, 0.32f);
      for (int k = 0; k < 8; k++) { float a = k * PI / 4; line({ 0.25f + std::cos(a) * 0.48f, -0.3f + std::sin(a) * 0.48f }, { 0.25f + std::cos(a) * 0.68f, -0.3f + std::sin(a) * 0.68f }, 0.1f * s); }
      tri({ -0.95f, 0.8f }, { -0.3f, 0.15f }, { 0.6f, 0.8f });
      break;
    default: break;
  }
}

const char* hintFor(T t, int waterMode, int terrainMode, bool scatter) {
  switch (t) {
    case T::Select: return "Drag an object to move it  -  Q / E turn it  -  right-click or Delete removes it  -  Ctrl+C / Ctrl+V copy the brush";
    case T::Road: return "Drag a point to bend the road  -  click the road for a new point  -  drag a portal to move it  -  right-click removes";
    case T::Plot: return "Click to add a tower plot  -  drag one to move it  -  right-click removes it";
    case T::Terrain: return terrainMode == 0 ? "Paint to raise the ground into plateaus  -  [ ] brush size  -  hold Shift to lower"
                          : terrainMode == 1 ? "Paint to lower the ground  -  [ ] brush size  -  hold Shift to raise"
                                             : "Paint to smooth your sculpting back to the land's own shape  -  [ ] brush size";
    case T::Water:
      switch (waterMode) {
        case 0: return "Click to start a river, keep clicking to lay its course, Enter or right-click ends it  -  drag a point to bend it";
        case 1: return "Drag on open ground for a new lake  -  drag a lake to move it  -  drag its rim to resize  -  right-click removes";
        case 2: return "Drag on open ground for a new pond  -  drag a pond to move it  -  right-click removes it";
        default: return "Pick the sea's side in the panel, then drag the shoreline up or down";
      }
    case T::Grass: return "Drag to paint the grass  -  Shift+click fills a whole zone  -  [ ] brush size";
    case T::Place: return scatter ? "Hold to scatter  -  [ ] brush size  -  right-click removes the nearest" : "Click to place  -  Q / E turn  -  right-click removes the nearest  -  Ctrl+C / Ctrl+V copy";
    case T::Erase: return "Hold and drag to sweep objects away  -  [ ] brush size";
    case T::Level: return "The whole level: its world, biome, weather, hills, coast and the look of its landmarks";
    default: return "";
  }
}

// A slider carved into the wood: a groove with an ember fill and a peg. Returns true while dragged.
bool slider(Rectangle r, const char* label, float& v, float lo, float hi, const char* valueText) {
  ui::text(label, r.x, r.y, 10, ui::CREAM);
  ui::text(valueText, r.x + r.width, r.y, 10, ui::GILT, 2);
  Rectangle g = { r.x, r.y + 18, r.width, 8 };
  DrawRectangleRec(g, { 60, 32, 16, 255 });
  DrawRectangle((int)g.x, (int)(g.y + g.height), (int)g.width, 2, { 196, 150, 104, 120 });
  const float k = std::clamp((v - lo) / (hi - lo), 0.0f, 1.0f);
  DrawRectangle((int)g.x + 2, (int)g.y + 2, (int)((g.width - 4) * k), (int)g.height - 4, { 220, 110, 40, 255 });
  DrawRectangle((int)g.x + 2, (int)g.y + 2, (int)((g.width - 4) * k), 2, { 255, 180, 90, 255 });
  const Vector2 m = GetMousePosition();
  static const float* active = nullptr;
  const Rectangle hit = { g.x - 6, g.y - 8, g.width + 12, g.height + 16 };
  if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(m, hit)) active = &v;
  if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT) && active == &v) active = nullptr;
  bool moved = false;
  if (active == &v) { float nk = std::clamp((m.x - g.x) / g.width, 0.0f, 1.0f); float nv = lo + nk * (hi - lo); moved = nv != v; v = nv; ui::markConsumed(); }
  if (CheckCollisionPointRec(m, hit)) ui::markConsumed();
  const float px = g.x + g.width * std::clamp((v - lo) / (hi - lo), 0.0f, 1.0f);
  DrawRectangle((int)px - 5, (int)g.y - 5, 10, (int)g.height + 10, { 30, 18, 10, 255 });
  DrawRectangle((int)px - 4, (int)g.y - 4, 8, (int)g.height + 8, active == &v || CheckCollisionPointRec(m, hit) ? Color{ 255, 220, 160, 255 } : Color{ 214, 170, 120, 255 });
  DrawRectangle((int)px - 4, (int)g.y - 4, 8, 2, { 255, 240, 210, 255 });
  return moved;
}

// A picture tile: a sunken square on the wood with a sprite in it (or a colour swatch), gilt rim when
// chosen, warm when hovered. Returns true when clicked.
bool tile(Rectangle r, bool sel, const char* caption, const std::function<void(Rectangle)>& pic) {
  const Vector2 m = GetMousePosition();
  const bool hot = CheckCollisionPointRec(m, r);
  if (hot) ui::markConsumed();
  DrawRectangleRec({ r.x, r.y + 2, r.width, r.height }, { 0, 0, 0, 70 });
  DrawRectangleRec(r, hot ? Color{ 64, 40, 26, 255 } : Color{ 46, 28, 18, 255 });
  DrawRectangle((int)r.x, (int)r.y, (int)r.width, 2, { 20, 10, 4, 160 });
  Rectangle in = { r.x + 3, r.y + 3, r.width - 6, r.height - (caption ? 18 : 6) };
  pic(in);
  if (caption) ui::text(caption, r.x + r.width / 2, r.y + r.height - 15, 10, sel ? ui::GILT : hot ? ui::CREAM : ui::DIM, 1, false);
  if (sel) { DrawRectangleLinesEx(r, 2, ui::GILT); DrawRectangleLinesEx({ r.x - 2, r.y - 2, r.width + 4, r.height + 4 }, 1, { 255, 200, 120, 90 }); }
  else if (hot) DrawRectangleLinesEx(r, 1, { 255, 220, 170, 140 });
  return hot && IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
}

void spritePic(Renderer& R, int spriteId, Rectangle in) {
  if (spriteId <= 0) return;
  const Sprite& sp = R.atlas[spriteId];
  const float k = std::min(in.height / sp.src.height, in.width / sp.src.width);
  const float w = sp.src.width * k, h = sp.src.height * k;
  DrawTexturePro(R.atlas.albedoOf(sp.page), sp.src, { in.x + (in.width - w) / 2, in.y + in.height - h, w, h }, { 0, 0 }, 0, WHITE);
}
} // namespace

// ---------------------------------------------------------------- input
void WorldScene::editInput(float dt) {
  editT += dt;
  view.hoverOn = false;
  hoverProp = -1;
  if (placePop > 0) placePop -= dt;
  const bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
  const bool ctl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
  for (int k = 0; k < NTOOLS; k++) if (IsKeyPressed(KEY_ONE + k) && !ctl) { tool = TOOLS[k].tool; armPortal = 0; drawRiver = -1; }
  if (IsKeyPressed(KEY_LEFT_BRACKET)) brush = std::max(10.0f, brush - 6);
  if (IsKeyPressed(KEY_RIGHT_BRACKET)) brush = std::min(240.0f, brush + 6);
  if (ctl && IsKeyPressed(KEY_C)) {   // copy everything in the brush (positions relative to the cursor)
    clipboard.clear();
    for (auto& pr : map.props) if (groundDist(pr.pos, mouseW) < brush) { Prop c = pr; c.pos = Vector2Subtract(pr.pos, mouseW); clipboard.push_back(c); }
    status = TextFormat("Copied %d objects", (int)clipboard.size()); statusT = 2;
  }
  if (ctl && IsKeyPressed(KEY_V) && !clipboard.empty()) {
    commit();
    for (auto c : clipboard) { c.pos = Vector2Add(c.pos, mouseW); if (c.pos.x > 4 && c.pos.x < map.W - 4 && c.pos.y > 8 && c.pos.y < map.H - 4) map.props.push_back(c); }
    fx.dustRing(mouseW, brush * 0.6f, true);
    rebuild(true);
  }
  if (!ctl && IsKeyPressed(KEY_V)) showCheck = !showCheck;
  if (tool == T::Place && (IsKeyPressed(KEY_Q) || IsKeyPressed(KEY_E))) placeDir = ((placeDir < 0 ? 0 : placeDir) + (IsKeyPressed(KEY_E) ? 1 : 15)) % 16;
  if (drawRiver >= 0 && (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_ESCAPE) || tool != T::Water || waterMode != 0)) {   // finish the river being laid
    if (drawRiver < (int)map.rivers.size() && map.rivers[drawRiver].ctrl.size() < 2) map.rivers.erase(map.rivers.begin() + drawRiver);
    drawRiver = -1; rebuild(true);
  }
  auto endDrags = [&]() {
    if (sculpting) { sculpting = false; rebuild(true); }
    dragPoint = dragPond = dragProp = dragRiver = dragRiverPt = dragLake = -1; sizingLake = dragShore = false; makingPond = painting = false;
  };
  if (uiHot) { if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) endDrags(); return; }
  const bool lPress = IsMouseButtonPressed(MOUSE_BUTTON_LEFT), lDown = IsMouseButtonDown(MOUSE_BUTTON_LEFT), lUp = IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
  const bool rPress = IsMouseButtonPressed(MOUSE_BUTTON_RIGHT);
  const float pick = 12 / cam.zoom;   // handle radius in world px
  auto clampIn = [&](Vector2 p) { return Vector2{ std::clamp(p.x, 4.0f, map.W - 4), std::clamp(p.y, 8.0f, map.H - 4) }; };
  auto nearestProp = [&](Vector2 p, float maxD) {
    int best = -1; float bd = maxD;
    for (size_t i = 0; i < map.props.size(); i++) { float d = groundDist(map.props[i].pos, p); if (d < bd) { bd = d; best = (int)i; } }
    return best;
  };
  auto addProp = [&](Vector2 p) {
    static Rng r(99);
    Prop pr;
    pr.el = placeEl; pr.style = (uint8_t)placeStyle; pr.variant = (uint8_t)r.rangei(0, 255); pr.pos = clampIn(p);
    pr.scale = pr.el == Element::Rock ? r.range(0.95f, 1.25f) : r.range(0.85f, 1.12f); pr.flip = r.chance(0.5f); pr.phase = r.range(0, TAU);
    pr.dir = (int8_t)(placeDir >= 0 ? placeDir : -1);
    if (placeDir < 0 && fronted(pr.el, pr.style, world) && map.roadDist(pr.pos) < 240) pr.dir = (int8_t)dirToward(Vector2Subtract(map.nearestRoad(pr.pos), pr.pos));
    if (placeEl == Element::COUNT) { map.emitters.push_back({ clampIn(p), (uint8_t)emitterKind }); return; }
    map.props.push_back(pr);
  };
  if (tool == T::Select || tool == T::Place) hoverProp = nearestProp(mouseW, tool == T::Select ? 30 : std::max(brush * 0.5f, 24.0f));

  switch (tool) {
    case T::Plot: {   // tower plots: where keeps can be raised
      auto nearestSite = [&](float maxD) { int b = -1; float bd = maxD; for (size_t i = 0; i < map.sites.size(); i++) { float d = groundDist(map.sites[i], mouseW); if (d < bd) { bd = d; b = (int)i; } } return b; };
      if (lPress) {
        commit(); towers.clear(); selTower = menuSite = -1;
        dragSite = nearestSite(26);
        if (dragSite < 0) { map.sites.push_back(clampIn(mouseW)); dragSite = (int)map.sites.size() - 1; fx.dustRing(mouseW, 20, false); }
      }
      if (lDown && dragSite >= 0 && dragSite < (int)map.sites.size()) map.sites[dragSite] = clampIn(mouseW);
      if (lUp && dragSite >= 0) { dragSite = -1; rebuild(true); }
      if (rPress) { int i = nearestSite(26); if (i >= 0) { commit(); towers.clear(); selTower = menuSite = -1; fx.dustRing(map.sites[i], 20, false); map.sites.erase(map.sites.begin() + i); rebuild(true); } }
      break;
    }
    case T::Road: {
      // portals: the Heartflames and rifts move with the Path tool; the panel's buttons add new ones
      {
        auto nearestPortal = [&](int& kind, int& idx) {
          float bd = 30; bool found = false;
          auto test = [&](Vector2 p, int k, int i) { float d = groundDist(p, mouseW); if (d < bd) { bd = d; kind = k; idx = i; found = true; } };
          test(map.heart, 0, -1); test(map.rift, 2, -1);
          for (size_t k = 0; k < map.branches.size(); k++) {
            const Branch& b = map.branches[k];
            if (b.entry) test(map.extraRifts[b.portal], 3, (int)k); else test(map.extraHearts[b.portal], 1, (int)k);
          }
          return found;
        };
        auto movePortal = [&](int kind, int k, Vector2 p) {
          if (kind == 0) { map.heart = p; map.roadCtrl.back() = p; map.roadCtrl[map.roadCtrl.size() - 2] = { p.x - 70, p.y }; }
          else if (kind == 1) { Branch& b = map.branches[k]; map.extraHearts[b.portal] = p; b.ctrl.back() = p; b.ctrl[b.ctrl.size() - 2] = { p.x - 60, p.y }; }
          else if (kind == 2) { map.rift = p; map.roadCtrl[0] = p; map.roadCtrl[1] = { p.x + 60, p.y }; }
          else { Branch& b = map.branches[k]; map.extraRifts[b.portal] = p; b.ctrl[0] = p; b.ctrl[1] = { p.x + 60, p.y }; }
          map.smoothRoad();
        };
        if (armPortal && lPress) { commit(); map.addPortal(clampIn(mouseW), armPortal == 1); armPortal = 0; map.smoothRoad(); resetLights(); fx.dustRing(mouseW, 30, true); rebuild(true); break; }
        if (lPress) { int kd, ix; if (nearestPortal(kd, ix)) { commit(); dragPortal = kd; dragPortalIdx = ix; } }
        if (dragPortal >= 0) {
          if (lDown) movePortal(dragPortal, dragPortalIdx, clampIn(mouseW));
          if (lUp || !lDown) { dragPortal = -1; resetLights(); rebuild(true); }
          break;
        }
        if (rPress) { int kd, ix; if (nearestPortal(kd, ix) && (kd == 1 || kd == 3)) { commit(); map.removePortal(ix); map.smoothRoad(); resetLights(); rebuild(true); break; } }
      }
      std::vector<std::vector<Vector2>*> paths = { &map.roadCtrl };
      for (auto& b : map.branches) paths.push_back(&b.ctrl);
      auto movable = [&](size_t pi, size_t k) { size_t n = paths[pi]->size(); if (pi == 0) return k >= 2 && k + 2 < n; return k >= 1 && k + 1 < n && !(map.branches[pi - 1].entry && k == 1) && !(!map.branches[pi - 1].entry && k + 2 == n); };
      if (lPress) {
        commit();
        dragPoint = -1; dragPath = 0;
        for (size_t pi = 0; pi < paths.size(); pi++) for (size_t k = 0; k < paths[pi]->size(); k++) if (movable(pi, k) && Vector2Distance((*paths[pi])[k], mouseW) < pick) { dragPoint = (int)k; dragPath = (int)pi; }
        if (dragPoint < 0) {   // insert a new control point on the nearest segment of the nearest path
          int seg = -1; float bd = 1e9f;
          for (size_t pi = 0; pi < paths.size(); pi++)
            for (size_t k = 1; k + 2 < paths[pi]->size(); k++) {
              Vector2 a = (*paths[pi])[k], b = (*paths[pi])[k + 1], ab = Vector2Subtract(b, a);
              float t = clamp01(Vector2DotProduct(Vector2Subtract(mouseW, a), ab) / std::max(1e-4f, Vector2DotProduct(ab, ab)));
              float d = Vector2Distance(mouseW, Vector2Add(a, Vector2Scale(ab, t)));
              if (d < bd) { bd = d; seg = (int)k; dragPath = (int)pi; }
            }
          if (seg >= 0) { paths[dragPath]->insert(paths[dragPath]->begin() + seg + 1, clampIn(mouseW)); dragPoint = seg + 1; }
        }
      }
      if (lDown && dragPoint > 0 && dragPath < (int)paths.size()) { (*paths[dragPath])[dragPoint] = clampIn(mouseW); map.smoothRoad(); }
      if (lUp && dragPoint > 0) { dragPoint = -1; rebuild(true); }
      if (rPress)
        for (size_t pi = 0; pi < paths.size(); pi++)
          for (size_t k = 0; k < paths[pi]->size(); k++)
            if (movable(pi, k) && paths[pi]->size() > 4 && Vector2Distance((*paths[pi])[k], mouseW) < pick) { commit(); paths[pi]->erase(paths[pi]->begin() + k); map.smoothRoad(); rebuild(true); pi = paths.size(); break; }
      break;
    }
    case T::Terrain: {
      // the field follows the brush live (its outline is drawn over the map); the ground is
      // repainted when the stroke ends
      if (lPress) { commit(); sculpting = true; }
      if (lDown && sculpting) {
        const float k = terrainStrength * dt * 3.0f;
        if (terrainMode == 2) {   // smooth: ease the hand sculpting back toward zero
          if (map.sculpt.size()) {
            const int R = (int)(brush / Map::FCELL) + 1;
            const int cx = (int)((mouseW.x - map.forg.x) / Map::FCELL), cy = (int)((mouseW.y - map.forg.y) / Map::FCELL);
            for (int y = cy - R * 2; y <= cy + R * 2; y++) for (int x = cx - R; x <= cx + R; x++) {
              if (x < 0 || y < 0 || x >= map.fgw || y >= map.fgh) continue;
              const Vector2 c = { map.forg.x + (x + 0.5f) * Map::FCELL, map.forg.y + (y + 0.5f) * Map::FCELL };
              const float d = groundDist(c, mouseW) / brush;
              if (d >= 1) continue;
              int8_t& v = map.sculpt[(size_t)y * map.fgw + x];
              v = (int8_t)std::lround(v * (1 - std::min(1.0f, k * 2 * (1 - d))));
            }
          }
        } else map.sculptAt(mouseW, brush, (terrainMode == 0) != shift ? k : -k);
        map.deriveTerrain();
      }
      if (lUp && sculpting) { sculpting = false; rebuild(true); }
      break;
    }
    case T::Water: {
      if (waterMode == 0) {   // rivers: lay a course point by point, drag points, right-click removes / ends
        auto nearestPt = [&](int& ri, int& pi) {
          float bd = pick * 1.2f; bool f = false;
          for (size_t r = 0; r < map.rivers.size(); r++) for (size_t k = 0; k < map.rivers[r].ctrl.size(); k++) { float d = Vector2Distance(map.rivers[r].ctrl[k], mouseW); if (d < bd) { bd = d; ri = (int)r; pi = (int)k; f = true; } }
          return f;
        };
        if (lPress) {
          int ri, pi;
          if (drawRiver < 0 && nearestPt(ri, pi)) { commit(); dragRiver = ri; dragRiverPt = pi; }
          else if (drawRiver >= 0) { map.rivers[drawRiver].ctrl.push_back(mouseW); map.deriveTerrain(); }
          else {   // a new river, starting here (it may start beyond the edge, off the play area)
            commit();
            River rv; rv.half = 22; rv.ctrl.push_back(mouseW);
            map.rivers.push_back(rv); drawRiver = (int)map.rivers.size() - 1;
          }
        }
        if (lDown && dragRiver >= 0 && dragRiver < (int)map.rivers.size()) { map.rivers[dragRiver].ctrl[dragRiverPt] = mouseW; map.deriveTerrain(); }
        if (lUp && dragRiver >= 0) { dragRiver = dragRiverPt = -1; rebuild(true); }
        if (rPress) {
          if (drawRiver >= 0) {
            if (map.rivers[drawRiver].ctrl.size() < 2) map.rivers.erase(map.rivers.begin() + drawRiver);
            drawRiver = -1; rebuild(true);
          } else {
            int ri, pi;
            if (nearestPt(ri, pi)) {
              commit();
              auto& c = map.rivers[ri].ctrl;
              if (c.size() <= 2) map.rivers.erase(map.rivers.begin() + ri); else c.erase(c.begin() + pi);
              rebuild(true);
            }
          }
        }
      } else if (waterMode == 1) {   // lakes
        auto lakeAt = [&](bool rim) {
          for (size_t i = 0; i < map.lakes.size(); i++) {
            const Lake& l = map.lakes[i];
            const float gx = mouseW.x - l.c.x, gy = (mouseW.y - l.c.y) * (TW / TH);
            const float d = std::sqrt(gx * gx + gy * gy) - map.lakeRadius(l, std::atan2(gy, gx));
            if (rim ? std::fabs(d) < 14 / cam.zoom + 4 : d < 0) return (int)i;
          }
          return -1;
        };
        if (lPress) {
          commit();
          const int rim = lakeAt(true);
          if (rim >= 0) { dragLake = rim; sizingLake = true; }
          else if ((dragLake = lakeAt(false)) < 0) { makingPond = true; pondStart = mouseW; }
          dragStart = mouseW;
        }
        if (lDown && dragLake >= 0) {
          Lake& l = map.lakes[dragLake];
          if (sizingLake) l.r = std::clamp(groundDist(l.c, mouseW) / (map.lakeRadius(l, std::atan2((mouseW.y - l.c.y) * (TW / TH), mouseW.x - l.c.x)) / l.r), 50.0f, 420.0f);
          else { l.c = Vector2Add(l.c, Vector2Subtract(mouseW, dragStart)); dragStart = mouseW; }
          map.deriveTerrain();
        }
        if (lUp) {
          if (makingPond) {
            const float r = groundDist(pondStart, mouseW);
            if (r > 40) { static Rng lr(5); Lake l; l.c = pondStart; l.r = std::min(r, 420.0f); l.shape = (uint32_t)lr.rangei(1, 1 << 30); map.lakes.push_back(l); fx.dustRing(pondStart, r * 0.6f, false); }
            else if (!undoStack.empty()) undoStack.pop_back();
          }
          if (makingPond || dragLake >= 0) rebuild(true);
          makingPond = sizingLake = false; dragLake = -1;
        }
        if (rPress) { int i = lakeAt(false); if (i < 0) i = lakeAt(true); if (i >= 0) { commit(); map.lakes.erase(map.lakes.begin() + i); rebuild(true); } }
      } else if (waterMode == 2) {   // ponds
        auto pondAt = [&]() { for (size_t i = 0; i < map.ponds.size(); i++) { float qx = (mouseW.x - map.ponds[i].c.x) / map.ponds[i].rx, qy = (mouseW.y - map.ponds[i].c.y) / map.ponds[i].ry; if (qx * qx + qy * qy < 1) return (int)i; } return -1; };
        if (lPress) { commit(); dragPond = pondAt(); if (dragPond < 0) { makingPond = true; pondStart = mouseW; } }
        if (lDown && dragPond >= 0) map.ponds[dragPond].c = clampIn(mouseW);
        if (lUp) {
          if (makingPond) {
            float rx = std::abs(mouseW.x - pondStart.x), ry = std::abs(mouseW.y - pondStart.y);
            if (rx > 20) { map.ponds.push_back({ pondStart, rx, ovalRY(rx, ry), (uint8_t)pondStyle }); fx.dustRing(pondStart, rx * 0.6f, false); }   // the ellipse rule: never thin slivers or tall ovals
            else if (!undoStack.empty()) undoStack.pop_back();
          }
          if (makingPond || dragPond >= 0) rebuild(true);
          makingPond = false; dragPond = -1;
        }
        if (rPress) { int i = pondAt(); if (i >= 0) { commit(); map.ponds.erase(map.ponds.begin() + i); rebuild(true); } }
      } else if (map.coast.side) {   // coast: drag the shore
        if (lPress && std::fabs(mouseW.y - map.coast.shore) < 40 / cam.zoom + 10) { commit(); dragShore = true; }
        if (lDown && dragShore) {
          const float lo = map.coast.side == 1 ? -300.0f : map.H - 120, hi = map.coast.side == 1 ? 120.0f : map.H + 300;
          map.coast.shore = std::clamp(mouseW.y, lo, hi); map.deriveTerrain();
        }
        if (lUp && dragShore) { dragShore = false; rebuild(true); }
      }
      break;
    }
    case T::Grass: {
      if (lPress && shift) { commit(); map.fillZone(mouseW, (uint8_t)grassStyle); rebuild(true); break; }
      if (lPress) { commit(); painting = true; }
      if (lDown && painting) { map.paintZone(mouseW, brush, (uint8_t)grassStyle); dirtyGround = true; }
      if (lUp && painting) { painting = false; rebuild(true); }
      break;
    }
    case T::Place: {
      if (lPress) {
        commit();
        if (!scatter) { addProp(mouseW); placePop = 0.35f; placePopAt = mouseW; fx.dustRing(mouseW, 16, placeEl != Element::Rock); rebuild(true); }
        else { painting = true; scatterT = 0; }
      }
      if (lDown && painting && scatter) {
        scatterT -= dt;
        if (scatterT <= 0) {
          scatterT = 0.05f;
          static Rng sr(7);
          float a = sr.range(0, TAU), d = std::sqrt(sr.f()) * brush;
          Vector2 p = { mouseW.x + std::cos(a) * d, mouseW.y + std::sin(a) * d * (TH / TW) };
          float spacing = placeEl == Element::Bush ? 18.0f : placeEl == Element::Rock ? 30.0f : 26.0f;
          bool ok = map.roadDist(p) > map.roadHalf + 12 && map.pondDist(p) > 1.1f && map.wetDist(p) > 6;
          for (auto& pr : map.props) if (groundDist(pr.pos, p) < spacing) { ok = false; break; }
          if (ok) { addProp(p); fx.dustRing(p, 8, false); }
        }
      }
      if (lUp && painting) { painting = false; rebuild(true); }
      if (rPress && hoverProp >= 0) { commit(); fx.dustRing(map.props[hoverProp].pos, 18, true); map.props.erase(map.props.begin() + hoverProp); hoverProp = -1; rebuild(true); }
      break;
    }
    case T::Erase: {
      if (lPress) { commit(); painting = true; }
      if (lDown && painting) {
        size_t before = map.props.size();
        map.props.erase(std::remove_if(map.props.begin(), map.props.end(), [&](const Prop& p) { if (groundDist(p.pos, mouseW) < brush) { fx.dustRing(p.pos, 14, true); return true; } return false; }), map.props.end());
        map.emitters.erase(std::remove_if(map.emitters.begin(), map.emitters.end(), [&](const Emitter& e) { return groundDist(e.pos, mouseW) < brush; }), map.emitters.end());
        if (map.props.size() != before) dirtyGround = true;
      }
      if (lUp && painting) { painting = false; if (dirtyGround) rebuild(true); dirtyGround = false; }
      break;
    }
    case T::Select: {
      if (IsKeyPressed(KEY_Q) || IsKeyPressed(KEY_E)) {   // turn the object under the cursor through its 16 directions
        if (hoverProp >= 0) { commit(); Prop& pr = map.props[hoverProp]; int d = pr.dir >= 0 ? pr.dir : 0; pr.dir = (int8_t)((d + (IsKeyPressed(KEY_E) ? 1 : 15)) % 16); }
      }
      if (rPress) for (size_t i = 0; i < map.emitters.size(); i++) if (groundDist(map.emitters[i].pos, mouseW) < 16) { commit(); map.emitters.erase(map.emitters.begin() + i); break; }
      if (lPress) { dragProp = hoverProp; if (dragProp >= 0) commit(); }
      if (lDown && dragProp >= 0) map.props[dragProp].pos = clampIn(mouseW);
      if (lUp && dragProp >= 0) { fx.dustRing(map.props[dragProp].pos, 14, false); dragProp = -1; rebuild(true); }
      if ((rPress || (dragProp < 0 && IsKeyPressed(KEY_DELETE))) && hoverProp >= 0) { commit(); fx.dustRing(map.props[hoverProp].pos, 18, true); map.props.erase(map.props.begin() + hoverProp); hoverProp = -1; rebuild(true); }
      break;
    }
    default: break;
  }
}

// Switch the level's world (light / dark) and keep the level as it is.
void WorldScene::editKeepWorld(World w) {
  if (w == world) return;
  commit();
  Map keep = map;
  setWorld(w, false);
  map = keep; map.world = w;
  rebuild(true); resetLights();
}

// ---------------------------------------------------------------- the map overlay
void WorldScene::drawEditorOverlay() {
  auto S = [&](Vector2 w) { return GetWorldToScreen2D(w, cam); };
  const float pulse = 0.5f + 0.5f * std::sin(editT * 5);
  auto handle = [&](Vector2 w, float r, Color c, bool hot, bool active) {
    const Vector2 p = S(w);
    const float rr = r + (hot ? 2.5f : 0) + (active ? 1.5f : 0);
    DrawCircleV({ p.x, p.y + 2 }, rr + 1, { 0, 0, 0, 90 });
    DrawCircleV(p, rr, active ? c : HANDLE_DARK);
    DrawCircleLinesV(p, rr, c);
    if (hot) DrawCircleLinesV(p, rr + 3 + pulse * 2, { c.r, c.g, c.b, 110 });
  };
  auto spline = [&](const std::vector<Vector2>& L, float w, Color c) { for (size_t i = 0; i + 1 < L.size(); i++) DrawLineEx(S(L[i]), S(L[i + 1]), w, c); };
  auto ring = [&](Vector2 w, float r, Color c, float th = 1.5f) { const Vector2 p = S(w); DrawEllipseLines((int)p.x, (int)p.y, r * cam.zoom, r * cam.zoom * (TH / TW), c); if (th > 1.6f) DrawEllipseLines((int)p.x, (int)p.y, r * cam.zoom + 1, r * cam.zoom * (TH / TW) + 1, c); };

  // the road's line, faint unless the Path tool is out
  const unsigned char ra = tool == T::Road ? 200 : 50;
  spline(map.roadLine, 1.5f, { 255, 220, 140, ra });
  for (auto& b : map.branches) spline(b.line, 1.5f, { 255, 220, 140, ra });
  if (tool == T::Road) {
    std::vector<const std::vector<Vector2>*> paths = { &map.roadCtrl };
    for (auto& b : map.branches) paths.push_back(&b.ctrl);
    for (size_t pi = 0; pi < paths.size(); pi++)
      for (size_t i = 1; i + 1 < paths[pi]->size(); i++) {
        const Vector2 w = (*paths[pi])[i];
        handle(w, 5.5f, HANDLE, Vector2Distance(w, mouseW) < 12 / cam.zoom, (int)i == dragPoint && (int)pi == dragPath);
      }
    for (auto& h : map.hearts()) { ring(h, 26, { 255, 200, 110, 230 }, 2); ui::text("exit", S(h).x, S(h).y + 16, 10, ui::GILT, 1); }
    for (auto& h : map.rifts()) { ring(h, 26, { 200, 160, 255, 230 }, 2); ui::text("entrance", S(h).x, S(h).y + 16, 10, { 210, 180, 255, 255 }, 1); }
    if (armPortal && !uiHot) ring(mouseW, 26 + pulse * 4, armPortal == 1 ? Color{ 200, 160, 255, 255 } : ui::GILT, 2);
  }
  // water
  if (tool == T::Water) {
    for (size_t r = 0; r < map.rivers.size(); r++) {
      const River& rv = map.rivers[r];
      const bool drawing = (int)r == drawRiver;
      spline(rv.line, 2, { WATER_C.r, WATER_C.g, WATER_C.b, (unsigned char)(waterMode == 0 ? 200 : 70) });
      if (waterMode == 0) for (size_t k = 0; k < rv.ctrl.size(); k++) handle(rv.ctrl[k], 5, WATER_C, Vector2Distance(rv.ctrl[k], mouseW) < 14 / cam.zoom, ((int)r == dragRiver && (int)k == dragRiverPt) || (drawing && k + 1 == rv.ctrl.size()));
      if (drawing && !uiHot && !rv.ctrl.empty()) {   // the next stretch, following the mouse
        Vector2 a = S(rv.ctrl.back()), b = mouse;
        for (int k = 0; k < 12; k += 2) DrawLineEx(Vector2Lerp(a, b, k / 12.0f), Vector2Lerp(a, b, (k + 1) / 12.0f), 2, { WATER_C.r, WATER_C.g, WATER_C.b, 200 });
      }
    }
    for (size_t i = 0; i < map.lakes.size(); i++) {
      const Lake& l = map.lakes[i];
      const float gx = mouseW.x - l.c.x, gy = (mouseW.y - l.c.y) * (TW / TH);
      const float d = std::sqrt(gx * gx + gy * gy) - map.lakeRadius(l, std::atan2(gy, gx));
      const bool rimHot = waterMode == 1 && std::fabs(d) < 14 / cam.zoom + 4, inHot = waterMode == 1 && d < 0;
      Vector2 prev{};
      for (int k = 0; k <= 64; k++) {
        const float a = k / 64.0f * TAU, rr = map.lakeRadius(l, a);
        const Vector2 p = S({ l.c.x + std::cos(a) * rr, l.c.y + std::sin(a) * rr * (TH / TW) });
        if (k) DrawLineEx(prev, p, rimHot ? 3.0f : 1.5f, { WATER_C.r, WATER_C.g, WATER_C.b, (unsigned char)(waterMode == 1 ? (inHot || rimHot ? 255 : 170) : 60) });
        prev = p;
      }
      if (waterMode == 1) handle(l.c, 4, WATER_C, inHot, (int)i == dragLake);
    }
    for (auto& pd : map.ponds) DrawEllipseLines((int)S(pd.c).x, (int)S(pd.c).y, pd.rx * cam.zoom, pd.ry * cam.zoom, { WATER_C.r, WATER_C.g, WATER_C.b, (unsigned char)(waterMode == 2 ? 200 : 60) });
    if (makingPond && waterMode == 2) { float rx = std::abs(mouseW.x - pondStart.x); DrawEllipseLines((int)S(pondStart).x, (int)S(pondStart).y, rx * cam.zoom, ovalRY(rx, std::abs(mouseW.y - pondStart.y)) * cam.zoom, ui::GILT); }
    if (makingPond && waterMode == 1) ring(pondStart, groundDist(pondStart, mouseW), ui::GILT, 2);
    if (waterMode == 3 && map.coast.side) {   // the shoreline as a draggable rope
      const float sy = S({ 0, map.coast.shore }).y;
      const bool hot = std::fabs(mouseW.y - map.coast.shore) < 40 / cam.zoom + 10 || dragShore;
      for (float x = 0; x < GetScreenWidth(); x += 14) DrawLineEx({ x, sy }, { x + 8, sy }, hot ? 3.0f : 2.0f, { WATER_C.r, WATER_C.g, WATER_C.b, (unsigned char)(hot ? 255 : 170) });
      ui::text(map.coast.side == 1 ? "sea to the north - drag the shore" : "sea to the south - drag the shore", (float)GetScreenWidth() / 2, sy + (map.coast.side == 1 ? 8.0f : -24.0f), 10, WATER_C, 1);
    }
  }
  // terrain: the raised ground's outline (tier 1 gold, tier 2 cream) over the map, live while sculpting
  if (tool == T::Terrain && map.fgw > 0) {
    const Rectangle vr = view.visible;
    const float st = std::max(Map::FCELL, 6 / cam.zoom);
    for (float y = std::max(vr.y, 0.0f); y < std::min(vr.y + vr.height, map.H); y += st)
      for (float x = std::max(vr.x, 0.0f); x < std::min(vr.x + vr.width, map.W); x += st) {
        const int t = map.tierAt({ x, y });
        const int tr = map.tierAt({ x + st, y }), td = map.tierAt({ x, y + st });
        if (t != tr) { Vector2 a = S({ x + st, y }), b = S({ x + st, y + st }); DrawLineEx(a, b, 2, std::max(t, tr) == 2 ? Color{ 255, 240, 210, 220 } : Color{ 255, 200, 110, 220 }); }
        if (t != td) { Vector2 a = S({ x, y + st }), b = S({ x + st, y + st }); DrawLineEx(a, b, 2, std::max(t, td) == 2 ? Color{ 255, 240, 210, 220 } : Color{ 255, 200, 110, 220 }); }
      }
  }
  // brush ring for every brush tool
  if (!uiHot && (tool == T::Grass || tool == T::Erase || tool == T::Terrain || (tool == T::Place && scatter))) {
    const bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    Color c = tool == T::Erase ? BAD : tool == T::Terrain ? (terrainMode == 2 ? Color{ 180, 230, 160, 255 } : ((terrainMode == 0) != shift ? ui::GILT : Color{ 150, 190, 255, 255 })) : ui::GILT;
    ring(mouseW, brush, c, 2);
    ring(mouseW, brush * (0.92f + 0.04f * pulse), { c.r, c.g, c.b, 90 });
    if (tool == T::Terrain) ui::text(terrainMode == 2 ? "smooth" : (terrainMode == 0) != shift ? "raise" : "lower", mouse.x, mouse.y + brush * cam.zoom * (TH / TW) + 6, 10, c, 1);
    if (tool == T::Erase) for (auto& p : map.props) if (groundDist(p.pos, mouseW) < brush) ring(p.pos, 10, { 255, 120, 110, 200 });
  }
  // the object under the mouse (Move / Place)
  if (hoverProp >= 0 && hoverProp < (int)map.props.size() && !uiHot) {
    const Prop& p = map.props[hoverProp];
    ring(p.pos, 16 + pulse * 2, tool == T::Select ? HANDLE : BAD, 2);
    ui::text(styleName(p.el, p.style, world), S(p.pos).x, S(p.pos).y + 14, 10, ui::CREAM, 1);
  }
  if (placePop > 0) ring(placePopAt, 10 + (0.35f - placePop) * 120, { 255, 230, 170, (unsigned char)(placePop / 0.35f * 255) });
  if (tool == T::Plot)
    for (size_t i = 0; i < map.sites.size(); i++) {
      const Vector2 c = S(map.sites[i]);
      const bool ok = map.buildable(map.sites[i], 14) || (map.roadDist(map.sites[i]) > map.roadHalf + 14 && map.wetDist(map.sites[i]) > 10);
      const bool hot = groundDist(map.sites[i], mouseW) < 26;
      const Color col = ok ? ui::GILT : BAD;
      ring(map.sites[i], 22 + (hot ? 3 : 0), col, 2);
      ui::text(TextFormat("%d", (int)i + 1), c.x, c.y - 6, 10, col, 1);
    }
  for (auto& e : map.emitters) { Vector2 c = S(e.pos); DrawCircleLinesV(c, 9, { 160, 220, 255, 220 }); ui::text(emitterName(e.kind), c.x + 12, c.y - 6, 10, { 160, 220, 255, 220 }); }
  if (showCheck) {   // validation: buildable ground, the Heartflame's light, path length
    int ok = 0, all = 0;
    for (float y = 12; y < map.H - 6; y += 16)
      for (float x = 12; x < map.W - 6; x += 22) {
        all++;
        if (!map.buildable({ x, y }, 12)) continue;
        ok++;
        bool lit = isLit(view.sources, { x, y });
        DrawRectangleV(Vector2Subtract(S({ x, y }), { 1.5f, 1.5f }), { 3, 3 }, lit ? Color{ 255, 214, 120, 230 } : Color{ 120, 230, 140, 200 });
      }
    for (auto& s : view.sources) { Vector2 c = S(s.pos); DrawEllipseLines((int)c.x, (int)c.y, s.radius * cam.zoom, s.radius * cam.zoom * (TH / TW), { 255, 200, 110, 200 }); }
    const Rectangle card = { LEFT_W + 24, TOP_H + 12, 330, 84 };
    ui::board(card);
    ui::text(TextFormat("Path length  %.0f", map.stats.roadLen > 0 ? map.stats.roadLen : 0.0f), card.x + 12, card.y + 10, 10, ui::CREAM);
    ui::text(TextFormat("Buildable ground  %d%%  (gold = lit)", all ? ok * 100 / all : 0), card.x + 12, card.y + 30, 10, ui::CREAM);
    ui::text(TextFormat("Plots %d  objects %d  water %d", (int)map.sites.size(), (int)map.props.size(), (int)(map.ponds.size() + map.lakes.size() + map.rivers.size())), card.x + 12, card.y + 50, 10, ui::DIM);
  }
  if (ground.busy()) ui::text("repainting the ground...", (float)GetScreenWidth() / 2, TOP_H + 14, 10, ui::GILT, 1);
}

// ---------------------------------------------------------------- the top board
void WorldScene::drawEditBar() {
  const float SW = (float)GetScreenWidth();
  ui::board({ 0, 0, SW, TOP_H });
  float x = 8;
  auto top = [&](const char* label, float w, ui::Kind k = ui::Normal, bool en = true) { Rectangle r = { x, 6, w, TOP_H - 12 }; x += w + 6; return ui::button(r, label, k, en, 10); };
  if (top("Play  Tab", 104, ui::Primary)) editMode = false;
  if (top(TextFormat("Undo %d", (int)undoStack.size()), 84, ui::Normal, !undoStack.empty())) undo();
  if (top(TextFormat("Redo %d", (int)redoStack.size()), 84, ui::Normal, !redoStack.empty())) redo();
  x += 14;
  const char* name = campaignLevel > 0 ? TextFormat("Level %d   %s", campaignLevel, design ? design->name : "") : "Sandbox";
  ui::text(name, x, 13, 20, ui::GILT);
  x += ui::measure(name, 20).x + 16;
  const char* state = savedFlash > 0 ? "Saved" : levelEdited ? "your edits save themselves" : "the built-in design  -  edits save themselves";
  ui::text(state, x, 18, 10, savedFlash > 0 ? Color{ 170, 236, 150, 255 } : ui::DIM);
  float rx = SW - 8;
  auto right = [&](const char* label, float w, ui::Kind k = ui::Normal) { rx -= w; Rectangle r = { rx, 6, w, TOP_H - 12 }; rx -= 6; return ui::button(r, label, k, true, 10); };
  if (levelEdited && right(resetArm > 0 ? "Sure? Click again" : "Reset to design", 156, resetArm > 0 ? ui::Primary : ui::Normal)) { if (resetArm > 0) { resetArm = 0; resetLevel(); } else resetArm = 3; }
  if (right(showCheck ? "Check  V  (on)" : "Check  V", 120, showCheck ? ui::Primary : ui::Normal)) showCheck = !showCheck;
}

// ---------------------------------------------------------------- palette + inspector
void WorldScene::drawEditPanels() {
  const float SW = (float)GetScreenWidth(), SH = (float)GetScreenHeight();
  const float dt = GetFrameTime();
  const Vector2 m = GetMousePosition();
  const World W = world;

  // ---- the tool palette
  const float tileS = 64, gap = 6, groupGap = 14;
  float ph = 16;
  for (int i = 0; i < NTOOLS; i++) ph += tileS + gap + (i > 0 && TOOLS[i].group != TOOLS[i - 1].group ? groupGap : 0);
  const Rectangle pal = { 6, TOP_H + 8, LEFT_W, ph + 4 };
  ui::panel(pal);
  float ty = pal.y + 12;
  int hotTool = -1;
  for (int i = 0; i < NTOOLS; i++) {
    if (i > 0 && TOOLS[i].group != TOOLS[i - 1].group) { ui::divider(pal.x + 14, ty + groupGap / 2 - 4, pal.width - 28); ty += groupGap; }
    const Rectangle r = { pal.x + (pal.width - tileS) / 2, ty, tileS, tileS };
    const bool sel = tool == TOOLS[i].tool, hot = CheckCollisionPointRec(m, r);
    if (hot) { hotTool = i; ui::markConsumed(); }
    float& a = toolAnim[i];
    a = std::clamp(a + (hot ? dt : -dt) * 6, 0.0f, 1.0f);
    const float lift = sel ? 0 : -a * 2;
    Rectangle b = { r.x, r.y + lift, r.width, r.height };
    DrawRectangleRec({ b.x, b.y + 3, b.width, b.height }, { 0, 0, 0, 80 });
    const Color face = sel ? Color{ 96, 52, 30, 255 } : Color{ (unsigned char)(70 + 30 * a), (unsigned char)(44 + 18 * a), (unsigned char)(28 + 10 * a), 255 };
    DrawRectangleRec(b, face);
    DrawRectangle((int)b.x, (int)b.y, (int)b.width, 2, sel ? Color{ 30, 12, 4, 200 } : Color{ 255, 220, 170, 50 });
    DrawRectangle((int)b.x, (int)(b.y + b.height - 2), (int)b.width, 2, { 20, 8, 2, 150 });
    if (sel) {   // pressed in, its carving glowing
      DrawRectangleLinesEx(b, 2, ui::GILT);
      DrawRectangleLinesEx({ b.x - 3, b.y - 3, b.width + 6, b.height + 6 }, 1, { 255, 190, 110, (unsigned char)(80 + 60 * std::sin(editT * 3)) });
    } else DrawRectangleLinesEx(b, 2, { 30, 14, 6, 255 });
    const Color ic = sel ? ui::GILT : a > 0.3f ? Color{ 255, 236, 200, 255 } : ui::CREAM;
    toolIcon(TOOLS[i].tool, { b.x + b.width / 2, b.y + b.height / 2 - 6 }, 15, ic);
    ui::text(TOOLS[i].name, b.x + b.width / 2, b.y + b.height - 15, 10, sel ? ui::GILT : Color{ 236, 220, 196, 255 }, 1, true);
    ui::text(TextFormat("%d", i + 1), b.x + 5, b.y + 4, 10, { 200, 160, 120, 200 }, 0, false);
    if (hot && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) { tool = TOOLS[i].tool; armPortal = 0; drawRiver = -1; }
    ty += tileS + gap;
  }
  if (hotTool >= 0) {   // a tag beside the palette: the tool's name and what it is for
    const ToolDef& d = TOOLS[hotTool];
    const float w = std::max(ui::measure(d.name, 20).x, ui::measure(d.blurb, 10).x) + 28;
    float y = pal.y + 12;
    for (int i = 0; i < hotTool; i++) y += tileS + gap + (i + 1 < NTOOLS && TOOLS[i + 1].group != TOOLS[i].group ? groupGap : 0);
    const Rectangle tag = { pal.x + pal.width + 8, y + 6, w, 52 };
    ui::board(tag);
    ui::text(d.name, tag.x + 14, tag.y + 7, 20, ui::GILT);
    ui::text(d.blurb, tag.x + 14, tag.y + 31, 10, ui::CREAM);
  }

  // ---- the inspector
  const Rectangle box = { SW - RIGHT_W - 6, TOP_H + 8, RIGHT_W, SH - TOP_H - STATUS_H - 16 };
  ui::panel(box);
  const float x0 = box.x + 20, w = box.width - 40;
  float y = box.y + 18;
  const ToolDef& def = defOf(tool);
  toolIcon(tool, { x0 + 14, y + 14 }, 13, ui::GILT);
  ui::text(def.name, x0 + 38, y + 1, 20, ui::GILT);
  ui::text(def.blurb, x0, y + 32, 10, hintInk(), 0, false);
  y += 54;
  ui::divider(x0, y, w); y += 14;
  auto title = [&](const char* t) { ui::text(t, x0, y, 10, ui::GILT); y += 20; };
  auto brushRow = [&]() {
    slider({ x0, y, w, 30 }, "Brush size  [ ]", brush, 10, 240, TextFormat("%.0f", brush));
    y += 42;
  };
  auto levelStyle = [&](Element e, uint8_t& v, const char* name) {
    title(name);
    const float tw = (w - 4 * 4) / 5;
    for (int s = 0; s < VARIANTS; s++) {
      Rectangle r = { x0 + (s % 5) * (tw + 4), y + (s / 5) * (tw + 4), tw, tw };
      const int spr = e == Element::Heart ? art.hearts[s].base : e == Element::Rift ? art.rifts[s].stain : e == Element::Lantern ? art.lanterns[s].post : 0;
      if (tile(r, v == s, nullptr, [&](Rectangle in) { if (spr > 0) spritePic(R, spr, in); else ui::text(TextFormat("%d", s + 1), in.x + in.width / 2, in.y + in.height / 2 - 6, 10, ui::CREAM, 1, false); })) { commit(); v = (uint8_t)s; rebuild(true); }
    }
    y += 2 * (tw + 4) + 2;
    ui::text(styleName(e, v, W), x0, y, 10, hintInk(), 0, false);
    y += 22;
  };
  ui::plainText(true);
  switch (tool) {
    case T::Select: {
      title("On the map");
      ui::text(TextFormat("%d objects   %d emitters", (int)map.props.size(), (int)map.emitters.size()), x0, y, 10, ui::CREAM); y += 24;
      if (hoverProp >= 0 && hoverProp < (int)map.props.size()) {
        const Prop& p = map.props[hoverProp];
        title("Under the mouse");
        const Rectangle r = { x0, y, 96, 96 };
        tile(r, true, nullptr, [&](Rectangle in) { spritePic(R, art.sprite(p.el, p.style, p.variant, 0, p.dir < 0 ? 0 : p.dir), in); });
        ui::text(styleName(p.el, p.style, W), x0 + 108, y + 8, 10, ui::CREAM);
        ui::text(TextFormat("facing %s", p.dir < 0 ? "auto" : TextFormat("%d / 16", p.dir + 1)), x0 + 108, y + 28, 10, ui::DIM);
        ui::text(TextFormat("size %.2f", p.scale), x0 + 108, y + 48, 10, ui::DIM);
        y += 108;
      }
      title("Keys");
      ui::text("drag     move\nQ / E    turn (16 facings)\nRMB, Del remove\nCtrl+C   copy what is in the brush\nCtrl+V   paste it at the mouse", x0, y, 10, hintInk(), 0, false);
      break;
    }
    case T::Road: {
      title("Road materials, entrance to Heartflame");
      const int nRoad = W == World::Light ? ROAD_STYLES_LIGHT : VARIANTS;
      for (int s = 0; s < nRoad; s++) {
        auto it = std::find(map.roadStyles.begin(), map.roadStyles.end(), (uint8_t)s);
        const bool on = it != map.roadStyles.end();
        const Rectangle r = { x0 + (s % 2) * (w / 2 + 2), y + (s / 2) * 26.f, w / 2 - 2, 22 };
        if (ui::button(r, roadStyleName(s, W), on ? ui::Primary : ui::Normal, true, 10)) {
          commit();
          if (on && map.roadStyles.size() > 1) map.roadStyles.erase(it); else if (!on) map.roadStyles.push_back((uint8_t)s);
          rebuild(true);
        }
      }
      y += (nRoad + 1) / 2 * 26.f + 8;
      float half = map.roadHalf * 2;
      if (slider({ x0, y, w, 30 }, "Width", half, 18, 60, TextFormat("%.0f", half))) { if (!IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {} map.roadHalf = std::round(half / 2); map.smoothRoad(); }
      if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(m, { x0 - 6, y + 10, w + 12, 30 })) { commit(); rebuild(true); }
      y += 44;
      title("Entrances and exits");
      if (ui::button({ x0, y, w, 26 }, armPortal == 1 ? "Click the map to place it..." : "+  Entrance  (where foes come)", armPortal == 1 ? ui::Primary : ui::Normal, true, 10)) armPortal = armPortal == 1 ? 0 : 1;
      y += 30;
      if (ui::button({ x0, y, w, 26 }, armPortal == 2 ? "Click the map to place it..." : "+  Exit  (a Heartflame to defend)", armPortal == 2 ? ui::Primary : ui::Normal, true, 10)) armPortal = armPortal == 2 ? 0 : 2;
      y += 36;
      levelStyle(Element::Heart, map.heartStyle, "Heartflame");
      levelStyle(Element::Rift, map.riftStyle, "Rift");
      break;
    }
    case T::Plot: {
      title(TextFormat("Tower plots: %d", (int)map.sites.size()));
      ui::text("Keeps can only be raised on plots.\nPut them beside the road, where a\nkeep's reach covers it. A red ring\nmeans it sits on the road, on water\nor on a cliff.", x0, y, 10, hintInk(), 0, false);
      y += 96;
      if (ui::button({ x0, y, w, 26 }, "Remove every plot", ui::Normal, !map.sites.empty(), 10)) { commit(); towers.clear(); selTower = menuSite = -1; map.sites.clear(); rebuild(true); }
      break;
    }
    case T::Terrain: {
      static const char* MODES[] = { "Raise", "Lower", "Smooth" };
      terrainMode = ui::segmented({ x0, y, w, 30 }, MODES, 3, terrainMode, nullptr, 0, 10);
      y += 42;
      brushRow();
      slider({ x0, y, w, 30 }, "Strength", terrainStrength, 0.1f, 1.0f, TextFormat("%.0f%%", terrainStrength * 100));
      y += 44;
      ui::divider(x0, y, w); y += 14;
      title("The land's own hills");
      float hills = map.hills;
      if (slider({ x0, y, w, 30 }, "Hilliness", hills, 0, 1.2f, hills < 0.05f ? "flat" : hills < 0.5f ? "rolling" : hills < 0.85f ? "hilly" : "highland")) { map.hills = hills; map.deriveTerrain(); }
      if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(m, { x0 - 6, y + 10, w + 12, 30 })) { commit(); rebuild(true); }
      y += 44;
      ui::text("Plateaus never rise under the road,\nthe plots, the water or the portals:\nthe land is pressed flat round them.", x0, y, 10, hintInk(), 0, false);
      y += 60;
      if (ui::button({ x0, y, w, 26 }, "Clear my sculpting", ui::Normal, !map.sculpt.empty(), 10)) { commit(); map.clearSculpt(); rebuild(true); }
      break;
    }
    case T::Water: {
      static const char* MODES[] = { "River", "Lake", "Pond", "Coast" };
      const int nm = ui::segmented({ x0, y, w, 30 }, MODES, 4, waterMode, nullptr, 0, 10);
      if (nm != waterMode) { waterMode = nm; drawRiver = -1; }
      y += 42;
      if (waterMode == 0) {
        title(TextFormat("Rivers: %d   bridges: %d", (int)map.rivers.size(), (int)map.bridges.size()));
        if (drawRiver >= 0) { ui::text("Laying a river: click to add bends,\nEnter or right-click to finish.", x0, y, 10, ui::CREAM); y += 40; }
        int sel = drawRiver >= 0 ? drawRiver : (int)map.rivers.size() - 1;
        if (sel >= 0 && sel < (int)map.rivers.size()) {
          float hw = map.rivers[sel].half * 2;
          if (slider({ x0, y, w, 30 }, drawRiver >= 0 ? "Width of this river" : "Width of the last river", hw, 24, 90, TextFormat("%.0f", hw))) { map.rivers[sel].half = hw / 2; map.deriveTerrain(); }
          if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(m, { x0 - 6, y + 10, w + 12, 30 })) { commit(); rebuild(true); }
          y += 44;
        }
        ui::text("Where a river meets the road a\nbridge is built by itself: wood, or\nstone in the dark world. A river\nmay run through a lake.", x0, y, 10, hintInk(), 0, false);
        y += 80;
        if (ui::button({ x0, y, w, 26 }, "Remove every river", ui::Normal, !map.rivers.empty(), 10)) { commit(); map.rivers.clear(); drawRiver = -1; rebuild(true); }
      } else if (waterMode == 1) {
        title(TextFormat("Lakes: %d", (int)map.lakes.size()));
        if (!map.lakes.empty()) {
          Lake& l = map.lakes.back();
          if (slider({ x0, y, w, 30 }, "Size of the last lake", l.r, 50, 420, TextFormat("%.0f", l.r))) map.deriveTerrain();
          if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(m, { x0 - 6, y + 10, w + 12, 30 })) { commit(); rebuild(true); }
          y += 44;
          if (ui::button({ x0, y, w, 26 }, "New shoreline for it", ui::Normal, true, 10)) { commit(); l.shape = (uint32_t)hash64(l.shape + 77) & 0x3fffffff; rebuild(true); }
          y += 34;
        }
        ui::text("A lake is a wide still water with\nbays, reeds and lily pads. Drag its\nrim to resize, its middle to move.", x0, y, 10, hintInk(), 0, false);
      } else if (waterMode == 2) {
        title("New pond style");
        for (int s = 0; s < VARIANTS; s++) {
          const Rectangle r = { x0 + (s % 2) * (w / 2 + 2), y + (s / 2) * 26.f, w / 2 - 2, 22 };
          if (ui::button(r, styleName(Element::Pond, s, W), pondStyle == s ? ui::Primary : ui::Normal, true, 10)) pondStyle = s;
        }
        y += (VARIANTS + 1) / 2 * 26.f + 8;
        ui::text(TextFormat("Ponds: %d", (int)map.ponds.size()), x0, y, 10, hintInk(), 0, false);
      } else {
        static const char* SIDES[] = { "None", "North", "South" };
        const int side = ui::segmented({ x0, y, w, 28 }, SIDES, 3, map.coast.side, nullptr, 0, 10);
        if (side != map.coast.side) {
          commit();
          map.coast.side = side;
          if (side == 1) map.coast.shore = -60; else if (side == 2) map.coast.shore = map.H + 60;
          rebuild(true);
        }
        y += 40;
        ui::text("The sea lies along one edge of the\nland, past a beach and the surf.\nDrag the shoreline on the map; it\nmay come into the play area.", x0, y, 10, hintInk(), 0, false);
      }
      break;
    }
    case T::Grass: {
      brushRow();
      title("Grass style");
      for (int s = 0; s < GRASS_STYLES; s++) {
        const Rectangle r = { x0 + (s % 2) * (w / 2 + 2), y + (s / 2) * 24.f, w / 2 - 2, 21 };
        if (ui::button(r, styleName(Element::Grass, s, W), grassStyle == s ? ui::Primary : ui::Normal, true, 10)) grassStyle = s;
      }
      y += (GRASS_STYLES + 1) / 2 * 24.f + 8;
      ui::text("Shift+click fills a whole zone", x0, y, 10, hintInk(), 0, false);
      break;
    }
    case T::Place: {
      // element tiles: each shows its first style
      const float tw = (w - 4 * 4) / 5;
      for (int i = 0; i < 10; i++) {
        const Rectangle r = { x0 + (i % 5) * (tw + 4), y + (i / 5) * (tw + 18), tw, tw + 14 };
        const Element e = PLACEABLE[i];
        if (tile(r, placeEl == e, PLACE_NAMES[i], [&](Rectangle in) {
              if (e == Element::COUNT) { DrawCircleV({ in.x + in.width / 2, in.y + in.height / 2 }, 6, { 160, 220, 255, 255 }); for (int k = 0; k < 6; k++) DrawCircleV({ in.x + in.width / 2 + std::cos(k + editT) * 12, in.y + in.height / 2 + std::sin(k * 1.7f + editT) * 9 }, 1.5f, { 200, 240, 255, 200 }); }
              else { for (int st = 0; st < VARIANTS; st++) if (art.has(e, st)) { spritePic(R, art.sprite(e, st, 0, 0, 0), in); break; } }
            })) { placeEl = e; placeStyle = 0; }
      }
      y += 2 * (tw + 18) + 6;
      ui::divider(x0, y, w); y += 12;
      if (placeEl == Element::COUNT) {
        title("Particle emitter");
        for (int k = 0; k < (int)EmitterKind::COUNT; k++) if (ui::button({ x0, y + k * 26.f, w, 22 }, emitterName(k), emitterKind == k ? ui::Primary : ui::Normal, true, 10)) emitterKind = k;
        y += (int)EmitterKind::COUNT * 26.f + 8;
      } else {
        title(TextFormat("%s   facing: %s  (Q / E)", styleName(placeEl, placeStyle, W), placeDir < 0 ? "auto" : TextFormat("%d", placeDir + 1)));
        const float sw = (w - 3 * 4) / 4;
        for (int s = 0; s < VARIANTS; s++) {   // style tiles, seen from the chosen facing
          const Rectangle r = { x0 + (s % 4) * (sw + 4), y + (s / 4) * (sw + 4), sw, sw };
          if (tile(r, placeStyle == s, nullptr, [&](Rectangle in) { if (art.has(placeEl, s)) spritePic(R, art.sprite(placeEl, s, 0, 0, placeDir < 0 ? 0 : placeDir), in); ui::text(TextFormat("%d", s + 1), in.x + 1, in.y, 10, { 220, 190, 150, 200 }, 0, false); })) placeStyle = s;
        }
        y += (VARIANTS + 3) / 4 * (sw + 4) + 6;
      }
      static const char* BR[] = { "Single", "Scatter" };
      scatter = ui::segmented({ x0, y, w, 28 }, BR, 2, scatter ? 1 : 0, nullptr, 0, 10) == 1;
      y += 38;
      if (scatter) brushRow();
      break;
    }
    case T::Erase: brushRow(); ui::text("Sweeps away trees, rocks, ruins\nand emitters inside the ring.\nThe road, water and plots stay.", x0, y, 10, hintInk(), 0, false); break;
    case T::Level: {
      static const char* TABS[] = { "Land", "Look", "Tools" };
      levelTab = ui::segmented({ x0, y, w, 28 }, TABS, 3, levelTab, nullptr, 0, 10);
      y += 40;
      if (levelTab == 0) {
        static const char* WORLDS[] = { "Light", "Dark" };
        const int wsel = ui::segmented({ x0, y, w, 28 }, WORLDS, 2, world == World::Dark ? 1 : 0, nullptr, 0, 10);
        if (wsel != (world == World::Dark ? 1 : 0)) editKeepWorld(wsel ? World::Dark : World::Light);
        y += 38;
        title("Biome");
        for (int b = 0; b < BIOMES; b++) {
          const Rectangle r = { x0 + (b % 2) * (w / 2 + 2), y + (b / 2) * 26.f, w / 2 - 2, 22 };
          if (ui::button(r, biome((Biome)b).name.c_str(), (int)map.biome == b ? ui::Primary : ui::Normal, true, 10) && (int)map.biome != b) { commit(); map.biome = (Biome)b; rebuild(true); }
        }
        y += (BIOMES + 1) / 2 * 26.f + 8;
        title("Weather");
        static const char* WN[] = { "Clear", "Rain", "Snow", "Ash", "Wind" };
        const int ws = ui::segmented({ x0, y, w, 26 }, WN, 5, (int)map.weather, nullptr, 0, 10);
        if (ws != (int)map.weather) { commit(); map.weather = (Weather)ws; }
        y += 36;
        if (map.biome == Biome::Grassland) {
          title("Grassland");
          static const char* GL[] = { "Golden (dry)", "Green" };
          const int gl = ui::segmented({ x0, y, w, 26 }, GL, 2, map.lush ? 1 : 0, nullptr, 0, 10);
          if (gl != (map.lush ? 1 : 0)) { commit(); map.lush = gl == 1; }
          y += 36;
        }
        title("Foes come out of");
        static const char* SP[] = { "By seed", "Mandala", "Off screen" };
        static const int SK[] = { 0, 1, 3 };
        const int cur = map.spawnKind == 3 ? 2 : std::min(map.spawnKind, 1);
        const int sp = ui::segmented({ x0, y, w, 26 }, SP, 3, cur, nullptr, 0, 10);
        if (sp != cur) { commit(); map.spawnKind = SK[sp]; }
        y += 36;
        title("Snow cover");
        static const char* SN[] = { "None", "Dusting", "Snowy", "Deep" };
        const int sn = ui::segmented({ x0, y, w, 26 }, SN, 4, snowLevel, nullptr, 0, 10);
        if (sn != snowLevel) { snowLevel = sn; Map keep = map; setWorld(world, false); map = keep; rebuild(true); resetLights(); }
      } else if (levelTab == 1) {
        levelStyle(Element::Heart, map.heartStyle, "Heartflame");
        levelStyle(Element::Rift, map.riftStyle, "Rift");
        levelStyle(Element::Lantern, map.lanternStyle, "Lantern");
      } else {
        title("Decoration");
        if (ui::button({ x0, y, w, 26 }, "Grow the decoration afresh", ui::Normal, true, 10)) { commit(); map.redress(hash64(seed + (uint64_t)(editT * 1000)), world == World::Dark ? darkSel : lightSel); fx.dustRing(map.heart, 120, true); rebuild(true); }
        y += 30;
        if (ui::button({ x0, y, w, 26 }, "Clear every object", ui::Normal, !map.props.empty(), 10)) { commit(); map.props.clear(); map.emitters.clear(); rebuild(true); }
        y += 30;
        if (ui::button({ x0, y, w, 26 }, "Grass zones from the rules", ui::Normal, true, 10)) { commit(); map.autoZones(world == World::Dark ? darkSel : lightSel); rebuild(true); }
        y += 40;
        title("Start over");
        if (ui::button({ x0, y, w, 26 }, "A new generated level", ui::Normal, true, 10)) { commit(); newLevel(hash64(seed + 1)); }
        y += 30;
        if (ui::button({ x0, y, w, 26 }, "A blank meadow", ui::Normal, true, 10)) { commit(); map.blank(world, world == World::Dark ? darkSel : lightSel); rebuild(true); resetLights(); }
        y += 40;
        title("This level");
        int ok = 0, all = 0;
        for (float yy = 20; yy < map.H - 10; yy += 40) for (float xx = 20; xx < map.W - 10; xx += 50) { all++; if (map.buildable({ xx, yy }, 12)) ok++; }
        ui::text(TextFormat("path %.0f   buildable %d%%\nplots %d   objects %d\nrivers %d  lakes %d  ponds %d", map.stats.roadLen, all ? ok * 100 / all : 0, (int)map.sites.size(), (int)map.props.size(), (int)map.rivers.size(), (int)map.lakes.size(), (int)map.ponds.size()), x0, y, 10, ui::CREAM);
      }
      break;
    }
    default: break;
  }
  ui::plainText(false);
  if (CheckCollisionPointRec(m, box) || CheckCollisionPointRec(m, pal)) ui::markConsumed();
}

void WorldScene::drawEditStatus() {
  const float SW = (float)GetScreenWidth(), SH = (float)GetScreenHeight();
  ui::board({ 0, SH - STATUS_H, SW, STATUS_H });
  const char* h = armPortal ? "Click the map where the new portal goes  -  Esc cancels" : hintFor(tool, waterMode, terrainMode, scatter);
  ui::text(h, 14, SH - STATUS_H + 12, 10, ui::CREAM);
  const char* k = "Tab play   Ctrl+Z undo   wheel zoom   F fit";
  ui::text(k, SW - 14, SH - STATUS_H + 12, 10, ui::DIM, 2);
  if (armPortal && IsKeyPressed(KEY_ESCAPE)) armPortal = 0;
}

} // namespace ew
