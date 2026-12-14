// The world map editor: hover anything to see what it is; drag to move it; right-click (or Delete)
// to remove it. Tools: Move (road points, stones, trees, rocks, ponds), Road (add bends), Stones
// (add / toggle level stones), Realms (move / add realm anchors to reshape the borders), Place
// (trees, pines, bushes, rocks, ponds). The map repaints when you let go; Save writes worldmap.txt.
#include "game/overworld/overworld.h"
#include "game/ui/theme.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <ctime>

namespace ew {

namespace {
const Color REALM[] = { { 134, 180, 92, 255 }, { 206, 190, 96, 255 }, { 60, 104, 58, 255 }, { 150, 190, 150, 255 }, { 150, 150, 176, 255 },
                        { 112, 114, 106, 255 }, { 128, 118, 90, 255 }, { 70, 60, 104, 255 }, { 64, 92, 106, 255 }, { 110, 64, 70, 255 } };
const char* KIND_NAME[] = { "Tree", "Pine", "Bush", "Rock", "Pond" };
float distToSeg(Vector2 p, Vector2 a, Vector2 b) {
  Vector2 ab = Vector2Subtract(b, a); float l2 = Vector2LengthSqr(ab);
  float t = l2 > 0 ? std::clamp(Vector2DotProduct(Vector2Subtract(p, a), ab) / l2, 0.0f, 1.0f) : 0;
  return Vector2Distance(p, Vector2Add(a, Vector2Scale(ab, t)));
}
} // namespace

Vector2 Overworld::mouseArt() const {
  Vector2 m = GetMousePosition();
  return { m.x / scale + scrollX, (m.y - offY) / scale };
}

Overworld::Hit Overworld::hitTest(Vector2 a) const {
  Hit h; float best = 1e9f;
  auto consider = [&](int type, int i, float d, float rad) { if (d < rad && d < best) { best = d; h = { type, i }; } };
  if (tool == T_REGION) {
    for (int i = 0; i < (int)anchors.size(); i++) consider(2, i, Vector2Distance(a, anchors[i].p), 6);
    return h;
  }
  for (int i = 0; i < (int)path.size(); i++) consider(1, i, Vector2Distance(a, path[i].p) * 0.8f, path[i].stone ? 9.0f : 6.0f);
  if (h.type) return h;   // road points win over what stands beside them
  if (tool == T_MOVE || tool == T_PLACE)
    for (int i = 0; i < (int)feats.size(); i++) {
      const Feature& f = feats[i];
      float d;
      if (f.kind == F_POND) { float u = (a.x - f.p.x) / f.r, v = (a.y - f.p.y) / (f.r * 0.62f); d = std::sqrt(u * u + v * v) * 6; }
      else if (f.kind == F_TREE || f.kind == F_PINE) d = std::min(Vector2Distance(a, f.p), Vector2Distance(a, { f.p.x, f.p.y - f.r * (f.kind == F_PINE ? 1.6f : 0.95f) })) / std::max(3.0f, f.r) * 6;
      else d = Vector2Distance(a, f.p) / std::max(3.0f, f.r) * 6;
      consider(3, i, d, 6.5f);
    }
  return h;
}

void Overworld::editFrame() {
  Vector2 m = GetMousePosition(), a = mouseArt();
  const bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
  if (noteT > 0) noteT -= GetFrameTime();
  if (ctrl && IsKeyPressed(KEY_Z) && !undo.empty()) { path = undo.back().path; anchors = undo.back().anchors; feats = undo.back().feats; undo.pop_back(); dirty = true; held = {}; }
  if (ctrl && IsKeyPressed(KEY_S)) { note = save(file) ? "Saved " + file : "Save failed"; noteT = 2.5f; }
  for (int k = 0; k < 5; k++) if (!ctrl && IsKeyPressed(KEY_ONE + k)) { if (tool == T_REGION && hot.type == 2) { pushUndo(); anchors[hot.index].region = k; dirty = true; } else tool = (Tool)k; }

  if (held.type) {   // dragging something
    Vector2 p = Vector2Add(a, heldOff);
    p.x = std::clamp(p.x, held.type == 1 && (held.index == 0 || held.index == (int)path.size() - 1) ? -40.0f : 0.0f, MAP_W + (held.type == 1 ? 40.0f : 0.0f));
    p.y = std::clamp(p.y, 4.0f, MAP_H - 4.0f);
    if (held.type == 1) path[held.index].p = p; else if (held.type == 2) anchors[held.index].p = p; else feats[held.index].p = p;
    dirty = true;
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) held = {};
  } else if (dragging) {   // panning
    scrollX = dragScroll - (m.x - dragFrom) / scale;
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) dragging = false;
  } else {
    hot = hitTest(a);
    // resize what is under the cursor
    if (hot.type == 3 && (IsKeyPressed(KEY_LEFT_BRACKET) || IsKeyPressed(KEY_RIGHT_BRACKET))) {
      pushUndo(); Feature& f = feats[hot.index];
      float k = IsKeyPressed(KEY_RIGHT_BRACKET) ? 1.15f : 1 / 1.15f;
      f.r = std::clamp(f.r * k, 1.5f, f.kind == F_POND ? 40.0f : 12.0f); dirty = true;
    }
    // delete
    if (hot.type && (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) || IsKeyPressed(KEY_DELETE) || IsKeyPressed(KEY_BACKSPACE))) {
      bool ok = true;
      if (hot.type == 1 && (hot.index == 0 || hot.index == (int)path.size() - 1 || path.size() <= 3)) ok = false;   // the road's ends stay
      if (hot.type == 2 && anchors.size() <= 1) ok = false;
      if (ok) {
        pushUndo();
        if (hot.type == 1) path.erase(path.begin() + hot.index);
        else if (hot.type == 2) anchors.erase(anchors.begin() + hot.index);
        else feats.erase(feats.begin() + hot.index);
        hot = {}; dirty = true;
      } else { note = "The road's two ends stay (move them instead)"; noteT = 2.5f; }
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
      // nearest road segment (for inserting points)
      int seg = -1; float segD = 1e9f;
      for (int i = 0; i + 1 < (int)path.size(); i++) {
        // sample this segment's curve
        Vector2 p0 = path[i ? i - 1 : 0].p, p1 = path[i].p, p2 = path[i + 1].p, p3 = path[std::min(i + 2, (int)path.size() - 1)].p, prev = p1;
        for (int s = 1; s <= 16; s++) {
          float t = s / 16.0f, t2 = t * t, t3 = t2 * t;
          Vector2 q = { 0.5f * (2 * p1.x + (-p0.x + p2.x) * t + (2 * p0.x - 5 * p1.x + 4 * p2.x - p3.x) * t2 + (-p0.x + 3 * p1.x - 3 * p2.x + p3.x) * t3),
                        0.5f * (2 * p1.y + (-p0.y + p2.y) * t + (2 * p0.y - 5 * p1.y + 4 * p2.y - p3.y) * t2 + (-p0.y + 3 * p1.y - 3 * p2.y + p3.y) * t3) };
          float d = distToSeg(a, prev, q); if (d < segD) { segD = d; seg = i; }
          prev = q;
        }
      }
      if (tool == T_STONE && hot.type == 1 && hot.index > 0 && hot.index < (int)path.size() - 1) {   // toggle a level stone
        pushUndo(); path[hot.index].stone = !path[hot.index].stone; dirty = true;
      } else if (hot.type) {   // pick it up
        pushUndo(); held = hot;
        Vector2 at = hot.type == 1 ? path[hot.index].p : hot.type == 2 ? anchors[hot.index].p : feats[hot.index].p;
        heldOff = Vector2Subtract(at, a);
      } else if ((tool == T_ROAD || tool == T_STONE) && seg >= 0 && segD < 10) {   // a new point on the road
        pushUndo(); path.insert(path.begin() + seg + 1, { a, tool == T_STONE }); held = { 1, seg + 1 }; heldOff = {}; dirty = true;
      } else if (tool == T_REGION) {
        pushUndo(); anchors.push_back({ a, regionPick }); held = { 2, (int)anchors.size() - 1 }; heldOff = {}; dirty = true;
      } else if (tool == T_PLACE) {
        pushUndo();
        float r = placeKind == F_POND ? 18 : placeKind == F_TREE ? 6 : placeKind == F_PINE ? 5 : placeKind == F_BUSH ? 3 : 3.5f;
        feats.push_back({ placeKind, a, r }); dirty = true;
      } else { dragging = true; dragFrom = m.x; dragScroll = scrollX; vel = 0; }
    }
  }
  if (dirty && !held.type && !IsMouseButtonDown(MOUSE_BUTTON_LEFT)) paint();   // repaint once you let go
}

void Overworld::editOverlay() {
  const float sx = std::round(scrollX * scale) / scale;
  auto S = [&](Vector2 a) { return Vector2{ std::round((a.x - sx) * scale), std::round(a.y * scale + offY) }; };
  // the road as it will be (live while dragging)
  if (dirty) {
    auto c = curve();
    for (size_t i = 0; i + 1 < c.size(); i += 2) DrawLineEx(S(c[i]), S(c[std::min(i + 2, c.size() - 1)]), 2 * scale, { 222, 196, 140, 200 });
  }
  if (tool == T_REGION) {   // realm anchors
    for (int i = 0; i < (int)anchors.size(); i++) {
      Vector2 p = S(anchors[i].p); float r = (hot.type == 2 && hot.index == i) || (held.type == 2 && held.index == i) ? 9.0f : 7.0f;
      DrawPoly(p, 4, r + 2, 45, { 20, 16, 26, 230 });
      DrawPoly(p, 4, r, 45, REALM[anchors[i].region % 10]);
    }
  }
  // road points and stones
  for (int i = 0; i < (int)path.size(); i++) {
    Vector2 p = S(path[i].p);
    bool h = (hot.type == 1 && hot.index == i) || (held.type == 1 && held.index == i);
    if (path[i].stone) DrawRing(p, 8 * scale - 2, 8 * scale, 0, 360, 24, h ? ui::GILT : Color{ 246, 236, 214, 170 });
    else { float r = h ? 7.0f : 5.0f; DrawRectangle((int)(p.x - r), (int)(p.y - r), (int)(2 * r), (int)(2 * r), { 20, 16, 26, 220 }); DrawRectangle((int)(p.x - r + 2), (int)(p.y - r + 2), (int)(2 * r - 4), (int)(2 * r - 4), h ? ui::GILT : Color{ 222, 196, 140, 255 }); }
  }
  // the feature under the cursor
  if (hot.type == 3 && !held.type) {
    const Feature& f = feats[hot.index];
    Vector2 p = S(f.kind == F_TREE || f.kind == F_PINE ? Vector2{ f.p.x, f.p.y - f.r * (f.kind == F_PINE ? 1.3f : 0.9f) } : f.p);
    float rx = (f.kind == F_POND ? f.r + 2 : f.r + 3) * scale;
    DrawEllipseLines((int)p.x, (int)p.y, rx, f.kind == F_POND ? rx * 0.62f : rx, ui::GILT);
  }
  // what the cursor is over
  const char* tip = nullptr;
  if (hot.type == 1) {
    int lvl = 0; for (int i = 0; i <= hot.index && i < (int)path.size(); i++) if (path[i].stone) lvl++;
    bool end = hot.index == 0 || hot.index == (int)path.size() - 1;
    tip = path[hot.index].stone ? TextFormat("Level stone %d  -  drag to move, right-click to delete%s", lvl, tool == T_STONE ? ", click: make a bend" : "")
        : end ? "Road end  -  drag to move" : TextFormat("Road bend  -  drag to move, right-click to delete%s", tool == T_STONE ? ", click: make a stone" : "");
  } else if (hot.type == 2) tip = TextFormat("%s anchor  -  drag to reshape, 1-5 to change realm, right-click to delete", regs[anchors[hot.index].region].name);
  else if (hot.type == 3) tip = TextFormat("%s  -  drag to move, [ ] to resize, right-click to delete", KIND_NAME[feats[hot.index].kind % F_KINDS]);
  if (tip && !held.type) {
    Vector2 m = GetMousePosition();
    float w = ui::measure(tip, 10).x + 20;
    float x = std::clamp(m.x + 16, 8.0f, GetScreenWidth() - w - 8), y = m.y + 22;
    DrawRectangle((int)x, (int)y, (int)w, 22, { 18, 15, 24, 225 });
    ui::text(tip, x + 10, y + 6, 10, ui::CREAM);
  }
}

void Overworld::drawEditor() {
  const float SH = (float)GetScreenHeight();
  const float x = 24, w = 236, bh = 38, gap = 6;
  float y = 92;
  static const char* TOOLS[] = { "1  Move", "2  Road", "3  Stones", "4  Realms", "5  Place" };
  float h = 54 + 5 * (bh + gap) + 14;
  if (tool == T_REGION) h += 5 * 30 + 24;
  if (tool == T_PLACE) h += 5 * 30 + 24;
  h += 2 * (bh + gap) + 24 + 4 * 16 + 4;
  ui::panel({ x, y, w, h });
  ui::text("EDIT MAP", x + w / 2, y + 18, 20, ui::GILT, 1);
  float yy = y + 54;
  for (int i = 0; i < 5; i++) { if (ui::button({ x + 16, yy, w - 32, bh }, TOOLS[i], tool == i ? ui::Primary : ui::Normal)) tool = (Tool)i; yy += bh + gap; }
  yy += 10;
  auto chip = [&](const char* label, Color c, bool sel) {
    Rectangle r = { x + 16, yy, w - 32, 26 };
    bool over = CheckCollisionPointRec(GetMousePosition(), r);
    if (sel || over) DrawRectangleRec(r, sel ? Color{ 112, 56, 32, 220 } : Color{ 50, 38, 54, 200 });
    DrawRectangle((int)r.x + 6, (int)r.y + 7, 12, 12, c);
    ui::text(label, r.x + 28, r.y + 6, 10, sel ? ui::CREAM : Color{ 214, 204, 188, 255 });
    yy += 30;
    return over && IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
  };
  if (tool == T_REGION) {
    ui::text("NEW ANCHORS BELONG TO", x + 18, yy, 10, ui::GILT, 0, false); yy += 18;
    for (int i = 0; i < (int)regs.size(); i++) if (chip(regs[i].name, REALM[i], regionPick == i)) regionPick = i;
    yy += 6;
  }
  if (tool == T_PLACE) {
    ui::text("PLACE", x + 18, yy, 10, ui::GILT, 0, false); yy += 18;
    static const Color KC[] = { { 90, 150, 70, 255 }, { 50, 100, 70, 255 }, { 120, 160, 80, 255 }, { 150, 146, 140, 255 }, { 80, 140, 170, 255 } };
    for (int i = 0; i < F_KINDS; i++) if (chip(KIND_NAME[i], KC[i], placeKind == i)) placeKind = i;
    yy += 6;
  }
  ui::divider(x + 20, yy, w - 40); yy += 14;
  if (ui::button({ x + 16, yy, (w - 40) / 2, bh }, "Undo", ui::Normal, !undo.empty())) { path = undo.back().path; anchors = undo.back().anchors; feats = undo.back().feats; undo.pop_back(); paint(); }
  if (ui::button({ x + 24 + (w - 40) / 2, yy, (w - 40) / 2, bh }, "Save", ui::Primary)) { note = save(file) ? "Saved " + file : "Save failed"; noteT = 2.5f; }
  yy += bh + gap;
  if (ui::button({ x + 16, yy, (w - 40) / 2, bh }, "Revert")) { if (load(file)) { paint(); note = "Reloaded the saved map"; } else note = "No saved map yet"; noteT = 2.5f; }
  if (ui::button({ x + 24 + (w - 40) / 2, yy, (w - 40) / 2, bh }, "New")) { pushUndo(); auto keep = undo; generate((uint64_t)std::time(nullptr)); undo = keep; paint(); note = "A new layout (Undo brings the old one back)"; noteT = 3; }
  yy += bh + gap + 10;
  const char* help[] = { "Drag: move   Right-click: delete", "[ ]: resize   1-5: tools", "Ctrl+Z: undo   Ctrl+S: save", "Empty ground: drag to scroll" };
  for (const char* s : help) { ui::text(s, x + 18, yy, 10, ui::DIM, 0, false); yy += 16; }
  if (noteT > 0) {
    float nw = ui::measure(note.c_str(), 20).x + 40;
    ui::panel({ GetScreenWidth() / 2.0f - nw / 2, SH - 120, nw, 44 });
    ui::text(note.c_str(), GetScreenWidth() / 2.0f, SH - 108, 20, ui::CREAM, 1);
  }
}

} // namespace ew
