// Towers in the level: picking plots and towers with the mouse, the build wheel on a free plot, the
// ring of action tokens round a selected tower (upgrade / specialise, targeting, sell), its range
// ring and name board, and paying for it all.
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include "game/towers/roster.h"
#include "game/scene/world_scene.h"
#include "game/ui/theme.h"
#include "game/ui/notify.h"
#include "game/ui/icons.h"
#include "game/ui/font.h"
#include "game/sound.h"
#include <string>
#include <vector>
#include "rlgl.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>

namespace ew {

struct BuildOpt { const char* name; int cost; bool real; };
const std::vector<BuildOpt>& buildOpts();

void WorldScene::autoBuild() {
  if (startBuildMenu && !map.sites.empty()) {   // test: open the build wheel on the plot nearest the view's middle
    float bd = 1e9f;
    for (int i = 0; i < (int)map.sites.size(); i++) { float d = Vector2Distance(map.sites[i], camGoal); if (d < bd) { bd = d; menuSite = i; } }
  }
  if (startAutoBuild <= 0) return;
  for (int i = 0; i < (int)map.sites.size(); i++) {
    // test: EW_BUILD=mortar | spire raises those (mix: keeps and mortars in turn; all: keep, mortar, spire)
    const char* kind = std::getenv("EW_BUILD");
    int type = kind && (!std::strcmp(kind, "mortar") || (!std::strcmp(kind, "mix") && i % 2)) ? TW_MORTAR : TW_KEEP;
    if (kind && !std::strcmp(kind, "spire")) type = TW_STORM;
    if (kind && !std::strcmp(kind, "bigtop")) type = TW_BIGTOP;
    if (kind && !std::strcmp(kind, "firefly")) type = TW_FIREFLY;
    if (kind && !std::strcmp(kind, "mixfly")) type = i % 2 ? TW_FIREFLY : TW_KEEP;
    if (kind && !std::strcmp(kind, "mixtop")) type = i % 2 ? TW_BIGTOP : TW_KEEP;
    if (kind && !std::strcmp(kind, "all")) type = i % 3 == 0 ? TW_KEEP : i % 3 == 1 ? TW_MORTAR : TW_STORM;
    towers.build(i, map.sites[i], 0, towerBuildCost(type), fx, type);   // every tower faces the camera: its banner shows
    Tower& t = towers.list.back();
    t.level = std::min(3, startAutoBuild); t.spec = startAutoBuild >= 4 ? 1 + i % towerSpecCount(type) : 0;
  }
  if (startSelect && !towers.list.empty()) {   // test: select the tower nearest the view's middle (EW_SELECT=n picks one)
    const char* e = std::getenv("EW_SELECT");
    selTower = 0; float bd = 1e9f;
    if (e) selTower = std::clamp(std::atoi(e), 0, (int)towers.list.size() - 1);
    else for (int i = 0; i < (int)towers.list.size(); i++) { float d = Vector2Distance(towers.list[i].pos, camGoal); if (d < bd) { bd = d; selTower = i; } }
  }
}

bool WorldScene::pay(int cost) {
  if (infiniteCoins) return true;
  if (enemies.embers >= cost) { enemies.embers -= cost; return true; }
  notify::push(notify::NoEmbers, TextFormat("Need %d embers", cost), TextFormat("You have %d", enemies.embers), "noembers");
  return false;
}

int WorldScene::siteAt(Vector2 w) const {
  int best = -1; float bd = 34;
  for (int i = 0; i < (int)map.sites.size(); i++) { float d = groundDist(map.sites[i], w); if (d < bd) { bd = d; best = i; } }
  return best;
}

namespace {
// Whole-sprite click box for a tower: its atlas sprite's world size at its foot (the crew/Pip
// standing on top get headroom via extraTop). Forgiving margins: clicking near the tower counts.
bool spriteBox(Vector2 foot, const Sprite& s, float extraTop, Vector2 w) {
  if (s.worldW <= 0 || s.worldH <= 0) return false;
  return std::abs(w.x - foot.x) < s.worldW * 0.5f + 8 && w.y > foot.y - s.worldH - extraTop && w.y < foot.y + 10;
}
int towerBodySprite(const Tower& t, const TowerArt& a) {   // first-frame body sprite id (-1: none)
  const int lv = std::clamp(t.level, 1, 3) - 1;
  if (t.type == TW_FIREFLY) return a.firefly[lv];
  if (t.type == TW_BIGTOP) return a.perch[lv];
  if (t.type == TW_STORM) return a.spire[lv];
  const int body = t.spec ? 2 + t.spec : t.level - 1;
  return t.type == TW_MORTAR ? a.mortar[std::min(body, 4)] : a.keep[std::min(body, 5)];
}
bool towerHit(const Tower& t, const TowerArt& a, const Atlas& at, Vector2 w) {
  auto ok = [&](int id) { return id >= 0 && id < at.count(); };
  if (t.type == TW_BIGTOP && ok(a.tent) && spriteBox(t.tentPos, at[a.tent], 0, w)) return true;   // the tent beside it
  const int id = towerBodySprite(t, a);
  return ok(id) && spriteBox(t.pos, at[id], 30, w);
}
} // namespace

// Left click: a free site opens the build card, a tower selects it; elsewhere closes both.
void WorldScene::towerInput() {
  hoverSite = uiHot || ui::mouseConsumed() ? -1 : siteAt(mouseW);
  hoverTower = -1;
  if (selTower >= (int)towers.list.size()) selTower = -1;
  { static int was = -1;   // the cursor finds a free plot
    if (hoverSite >= 0 && hoverSite != was && menuSite < 0 && towers.onSite(hoverSite) < 0) sound::play("tui_plot_hover", 0.5f, 0, 1, 0.08f);
    was = hoverSite; }
  if (ui::mouseConsumed() || uiHot) return;
  for (int i = (int)towers.list.size() - 1; i >= 0; i--)   // whole tower, not just its base plot
    if (towerHit(towers.list[i], art.towers, R.atlas, mouseW)) { hoverTower = i; break; }
  // the hero (H), its assistant (J) and its companion (K): click one to select it, then click the
  // ground to send it (the companion holds that spot; sent onto its hero, it follows again)
  Heroes* units[2] = { &hero, &aide };
  auto none = [&] { hero.selected = aide.selected = hero.pet.selected = false; menuSite = selTower = -1; selEnemy = 0; };
  for (int u = 0; u < 2; u++) if (!units[u]->active || units[u]->down()) units[u]->selected = false;
  if (!hero.petReady()) hero.pet.selected = false;
  for (int u = 0; u < 2; u++) {
    Heroes& h = *units[u];
    if (!h.active || h.down()) continue;
    if (IsKeyPressed(u ? KEY_J : KEY_H)) { const bool was = h.selected; none(); h.selected = !was; if (!was) h.sfx("select", 1, 0.7f); }
  }
  if (hero.petReady() && IsKeyPressed(KEY_K)) { const bool was = hero.pet.selected; none(); hero.pet.selected = !was; }
  if (hero.pet.selected) {
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
      none();
      if (!hero.petHit(mouseW) && mouseW.x > 0 && mouseW.y > 0 && mouseW.x < map.W && mouseW.y < map.H) hero.petOrder(mouseW);
      return;
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) { hero.pet.selected = false; return; }
  }
  for (int u = 0; u < 2; u++) {
    Heroes& h = *units[u];
    if (!h.active || h.down()) continue;
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && h.selected) {
      h.selected = false; menuSite = selTower = -1;
      if (!h.hit(mouseW) && mouseW.x > 0 && mouseW.y > 0 && mouseW.x < map.W && mouseW.y < map.H) { h.order(mouseW); h.sfx("order", 1, 0.75f); }
      return;
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) && h.selected) { h.selected = false; return; }
  }
  for (int u = 0; u < 2; u++) {
    Heroes& h = *units[u];
    if (h.active && !h.down() && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && h.hit(mouseW)) { none(); h.selected = true; h.sfx("select", 1, 0.7f); return; }
  }
  if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && hero.petHit(mouseW)) { none(); hero.pet.selected = true; return; }
  if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && hoverTower >= 0) { none(); selTower = hoverTower; return; }
  if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {   // a foe under the hand: select it (its name shows at the bottom)
    uint32_t best = 0; float bd = 1e9f;
    for (const Enemy& e : enemies.all()) {
      if (e.hp <= 0 || e.hidden) continue;
      const float top = e.pos.y - e.alt - enemyDef(e.kind).height - 4, dx = std::fabs(mouseW.x - e.pos.x);
      if (dx < 14 && mouseW.y > top && mouseW.y < e.pos.y + 6 && dx < bd) { bd = dx; best = e.id; }
    }
    if (best) { none(); selEnemy = best; return; }
    selEnemy = 0;
  }
  if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
    if (hoverSite >= 0) {
      int t = towers.onSite(hoverSite);
      if (t >= 0) { selTower = t; menuSite = -1; }
      else { menuSite = hoverSite; selTower = -1; }
    } else { menuSite = -1; selTower = -1; }
  }
  if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) { menuSite = -1; selTower = -1; }
}

namespace {
// A pixel ring on the ground (ellipse rule) in screen space: a tower's reach.
void rangeRing(Vector2 c, float r, const Camera2D& cam, Color col) {
  Vector2 s = GetWorldToScreen2D(c, cam);
  const float rx = r * cam.zoom, ry = rx * (44.0f / 64.0f);
  DrawEllipse((int)s.x, (int)s.y, rx, ry, { col.r, col.g, col.b, (unsigned char)(col.a * 0.16f) });
  const int n = std::max(96, (int)(rx * 1.4f));
  for (int pass = 0; pass < 2; pass++)   // a dark shadow under bright dashes: readable on any ground
    for (int k = 0; k < n; k++) {
      if (k % 6 >= 4) continue;   // dashed
      float a = k / (float)n * TAU;
      int x = (int)std::round(s.x + std::cos(a) * rx) - 2, y = (int)std::round(s.y + std::sin(a) * ry) - 2;
      if (pass == 0) DrawRectangle(x + 1, y + 2, 4, 4, { 30, 20, 14, (unsigned char)(col.a * 0.6f) });
      else DrawRectangle(x, y, 4, 4, col);
    }
}
Color lerpColor(Color a, Color b, float t) { return { (unsigned char)(a.r + (b.r - a.r) * t), (unsigned char)(a.g + (b.g - a.g) * t), (unsigned char)(a.b + (b.b - a.b) * t), (unsigned char)(a.a + (b.a - a.a) * t) }; }
const char* roman(int n) { static const char* R[] = { "", "I", "II", "III" }; return R[std::clamp(n, 0, 3)]; }
Color specColor(int s) { static const Color C[] = { { 240, 194, 122, 255 }, { 255, 130, 60, 255 }, { 150, 220, 90, 255 }, { 255, 214, 110, 255 } }; return C[s % 4]; }
} // namespace

// ================================================================ the build wheel
// A ring of segments lying on the ground round the plot (the same ellipse as the range ring: height
// = width x 44/64), one per tower: its picture and cost. The hovered segment lights up and the hub
// names it; what you can't afford is greyed with a red cost. Returns the picked option (-1 none).
// The wheel offers every tower unlocked by this level (all of them in the sandbox).
static std::vector<BuildOpt> wheelOpts;
static std::vector<int> wheelType;
const std::vector<BuildOpt>& buildOpts() { return wheelOpts; }

// The keep's picture (direction 0, first frame) fitted into a box, bottom-centred; greyed when off.
void WorldScene::towerPortrait(Rectangle box, bool enabled) {
  if (!art.towers.ok) return;
  const Sprite& s = R.atlas[art.towers.keep[0]];
  const float k = std::min(box.width / s.src.width, box.height / s.src.height);
  const float w = s.src.width * k, h = s.src.height * k;
  Rectangle dst = { std::round(box.x + (box.width - w) / 2), std::round(box.y + box.height - h), std::round(w), std::round(h) };
  DrawTexturePro(R.atlas.albedoOf(s.page), s.src, dst, { 0, 0 }, 0, enabled ? WHITE : Color{ 120, 112, 108, 255 });
  if (!enabled) DrawTexturePro(R.atlas.albedoOf(s.page), s.src, dst, { 0, 0 }, 0, { 60, 50, 60, 90 });
}

void WorldScene::towerPicture(int type, Rectangle box, bool enabled) {
  const TowerInfo& ti = towerInfo(type);
  if (ti.built && art.towers.ok && type == TW_MORTAR) {   // the mortar: its body, and its gun on the deck
    const Sprite& sb = R.atlas[art.towers.mortar[0]];
    const Sprite& sg = R.atlas[art.towers.gun[0]];
    const float k = std::min(box.width / sb.src.width, box.height / sb.src.height);
    const float w = sb.src.width * k, h = sb.src.height * k;
    Rectangle dst = { std::round(box.x + (box.width - w) / 2), std::round(box.y + box.height - h), std::round(w), std::round(h) };
    const Color tint = enabled ? WHITE : Color{ 120, 112, 108, 255 };
    DrawTexturePro(R.atlas.albedoOf(sb.page), sb.src, dst, { 0, 0 }, 0, tint);
    // the gun stands on the deck: its pivot sits at the mount height above the body's pivot
    const float footX = dst.x + sb.pivot.x * k, footY = dst.y + sb.pivot.y * k;
    const float deck = mortarMount(1).at[0].z * MORTAR_DETAIL * k;   // texels in the body frame
    DrawTexturePro(R.atlas.albedoOf(sg.page), sg.src, { std::round(footX - sg.pivot.x * k), std::round(footY - deck - sg.pivot.y * k), std::round(sg.src.width * k), std::round(sg.src.height * k) }, { 0, 0 }, 0, tint);
    return;
  }
  if (art.towers.ok && type == TW_BIGTOP && art.towers.card >= 0) {   // the Big Top: tent, perch and Pip together
    const Sprite& s = R.atlas[art.towers.card];
    const float k = std::min(box.width / s.src.width, box.height / s.src.height) * 1.1f;
    const float w = s.src.width * k, h = s.src.height * k;
    Rectangle dst = { std::round(box.x + (box.width - w) / 2), std::round(box.y + box.height - h), std::round(w), std::round(h) };
    DrawTexturePro(R.atlas.albedoOf(s.page), s.src, dst, { 0, 0 }, 0, enabled ? WHITE : Color{ 120, 112, 108, 255 });
    return;
  }
  if (ti.built && art.towers.ok && type == TW_FIREFLY && art.towers.firefly[0] >= 0) {   // the Firefly Jar on its stump
    const Sprite& s = R.atlas[art.towers.firefly[0]];
    const float k = std::min(box.width / s.src.width, box.height / s.src.height);
    const float w = s.src.width * k, h = s.src.height * k;
    Rectangle dst = { std::round(box.x + (box.width - w) / 2), std::round(box.y + box.height - h), std::round(w), std::round(h) };
    DrawTexturePro(R.atlas.albedoOf(s.page), s.src, dst, { 0, 0 }, 0, enabled ? WHITE : Color{ 120, 112, 108, 255 });
    return;
  }
  if (ti.built && art.towers.ok && type == TW_STORM && art.towers.spire[0] >= 0) {   // the Crystal Spire: its first level, orb and all
    const Sprite& s = R.atlas[art.towers.spire[0]];
    const float k = std::min(box.width / s.src.width, box.height / s.src.height);
    const float w = s.src.width * k, h = s.src.height * k;
    Rectangle dst = { std::round(box.x + (box.width - w) / 2), std::round(box.y + box.height - h), std::round(w), std::round(h) };
    DrawTexturePro(R.atlas.albedoOf(s.page), s.src, dst, { 0, 0 }, 0, enabled ? WHITE : Color{ 120, 112, 108, 255 });
    return;
  }
  if (ti.built && art.towers.ok && type == TW_KEEP) { towerPortrait(box, enabled); return; }
  if (art.towers.ok) {   // placeholder: the base tower as a silhouette tinted with this tower's colour
    const Sprite& sp = R.atlas[art.towers.keep[0]];
    const float k = std::min(box.width / sp.src.width, box.height / sp.src.height);
    const float w = sp.src.width * k, h = sp.src.height * k;
    Rectangle dst = { std::round(box.x + (box.width - w) / 2), std::round(box.y + box.height - h), std::round(w), std::round(h) };
    const float d = enabled ? 0.6f : 0.38f;
    DrawTexturePro(R.atlas.albedoOf(sp.page), sp.src, dst, { 0, 0 }, 0, { (unsigned char)(ti.tint.r * d), (unsigned char)(ti.tint.g * d), (unsigned char)(ti.tint.b * d), 230 });
  }
  const float px = std::max(2.0f, std::floor(std::min(box.width, box.height) / 26));   // the emblem as a badge, low on the silhouette
  drawTowerEmblem(type, std::round(box.x + box.width / 2 - 6 * px), std::round(box.y + box.height - 12 * px - 2), px, enabled);
}

// The cost as a coin and a number (red when you can't pay; "Free" with infinite coins).
int WorldScene::drawBuildWheel(Vector2 c) {
  wheelOpts.clear(); wheelType.clear();
  for (int t = 0; t < TOWER_TYPES; t++) { const TowerInfo& ti = towerInfo(t); if (campaignLevel && ti.unlock > campaignLevel) continue; wheelOpts.push_back({ ti.name, ti.cost, ti.built }); wheelType.push_back(t); }
  if (wheelOpts.empty()) { wheelOpts.push_back({ towerInfo(TW_KEEP).name, towerInfo(TW_KEEP).cost, true }); wheelType.push_back(TW_KEEP); }
  const auto& O = buildOpts();
  const int n = (int)O.size();
  const Vector2 m = GetMousePosition();
  auto afford = [&](int i) { return infiniteCoins || enemies.embers >= O[i].cost; };
  // The towers you can raise, as round cards fanned out in an arc above the plot. They pop out one
  // after another; the hovered card lifts, glows, names its tower, and its reach is drawn on the
  // ground round the plot, so you see what you'd get before you pay.
  static int openSite = -1; static double openAt = 0;
  if (openSite != menuSite) { openSite = menuSite; openAt = GetTime(); }
  const float since = (float)(GetTime() - openAt);
  const float CR = 40, RAD = 104;                       // card radius, fan radius (screen px)
  const float spread = n <= 1 ? 0 : std::min(120.0f, 52.0f * (n - 1));
  std::vector<Vector2> at(n); std::vector<float> ap(n);
  int hov = -1;
  for (int i = 0; i < n; i++) {
    const float deg = -90 - spread / 2 + (n <= 1 ? 0 : spread * i / (n - 1));
    ap[i] = std::clamp((since - 0.04f * i) / 0.2f, 0.0f, 1.0f);
    const float e = 1 - (1 - ap[i]) * (1 - ap[i]) * (1 - ap[i]);
    at[i] = { c.x + std::cos(deg * PIF / 180) * RAD * e, c.y - 10 + std::sin(deg * PIF / 180) * RAD * 0.82f * e };
    if (ap[i] >= 1 && Vector2Distance(m, at[i]) <= CR) hov = i;
  }
  if (Vector2Distance(m, c) < RAD + CR) ui::markConsumed();   // clicks over the fan never reach the map
  { static int was = -1;   // pointing at a card: a tick, and the reach drawn round the plot
    if (hov >= 0 && hov != was) { sound::play("tui_option_hover", 0.55f, 0, 1, 0.05f); if (was < 0) sound::play("tui_range_show", 0.45f, 0, 1, 0.3f); }
    was = hov; }
  if (hov >= 0) {
    Tower probe; probe.type = wheelType[hov]; probe.level = 1;
    rangeRing(map.sites[menuSite], towerRange(probe), cam, afford(hov) ? Color{ 255, 226, 160, 220 } : Color{ 220, 130, 110, 200 });
  }
  // the plot: a soft glowing ring on the ground, and faint stems to each card
  {
    const float pulse = 0.5f + 0.5f * std::sin((float)GetTime() * 3);
    rlPushMatrix(); rlTranslatef(c.x, c.y, 0); rlScalef(1, 44.0f / 64.0f, 1);
    DrawRing({ 0, 0 }, 22, 26 + pulse * 2, 0, 360, 48, { 255, 220, 150, (unsigned char)(120 + 60 * pulse) });
    DrawRing({ 0, 0 }, 30, 31.5f, 0, 360, 48, { 255, 236, 200, 90 });
    rlPopMatrix();
    for (int i = 0; i < n; i++) if (ap[i] > 0.3f) {
      Vector2 a = Vector2Lerp(c, at[i], 0.28f), b = Vector2Lerp(c, at[i], 1 - CR / Vector2Distance(c, at[i]) - 0.02f);
      DrawLineEx(a, b, 2, { 255, 236, 200, (unsigned char)(i == hov ? 150 : 70) });
    }
  }
  static float lift[8] = {};
  const float dt = GetFrameTime();
  for (int i = 0; i < n && i < 8; i++) {
    lift[i] = std::clamp(lift[i] + (i == hov ? 1 : -1) * dt * 9, 0.0f, 1.0f);
    if (ap[i] <= 0) continue;
    const bool ok = afford(i), h = i == hov;
    const float pop = ap[i] < 1 ? std::min(1.0f, ap[i] * 1.15f) : 1;
    const float r = CR * pop + 3 * lift[i];
    const Vector2 p = { at[i].x, at[i].y - 4 * lift[i] };
    const int seg = 64;
    const unsigned char fa = (unsigned char)(255 * std::min(1.0f, ap[i] * 1.6f));
    auto A = [&](Color col) { col.a = (unsigned char)(col.a * fa / 255); return col; };
    DrawCircleSector({ p.x + 2, p.y + 5 + 3 * lift[i] }, r + 1, 0, 360, seg, A({ 0, 0, 0, 70 }));           // its shadow
    if (h) DrawCircleSector(p, r + 7, 0, 360, seg, A({ 255, 214, 120, ok ? (unsigned char)90 : (unsigned char)40 }));   // hover glow
    DrawCircleSector(p, r, 0, 360, seg, A({ 34, 30, 38, 255 }));
    const Color rimLo = ok ? Color{ 104, 70, 28, 255 } : Color{ 70, 66, 72, 255 }, rimHi = ok ? Color{ 240, 206, 128, 255 } : Color{ 150, 146, 152, 255 };
    DrawCircleSector(p, r - 1, 0, 360, seg, A(rimLo));
    const float fr = r - 4.5f;
    DrawRing(p, fr, r - 1, 150, 300, seg, A(rimHi));
    DrawCircleSector(p, fr + 0.8f, 0, 360, seg, A({ 70, 54, 40, 255 }));
    Color face = ok ? Color{ 238, 224, 196, 255 } : Color{ 180, 172, 166, 255 }, faceLo = ok ? Color{ 200, 178, 144, 255 } : Color{ 140, 132, 128, 255 };
    if (h) { face = lerpColor(face, { 255, 240, 210, 255 }, 0.4f); faceLo = lerpColor(faceLo, { 236, 210, 168, 255 }, 0.4f); }
    for (int k = 0; k <= 10; k++) {
      const float t = k / 10.0f, rad = fr * (1 - 0.8f * t), off = (fr - rad) * 0.42f;
      DrawCircleSector({ p.x - off * 0.62f, p.y - off * 0.78f }, rad, 0, 360, seg, A(lerpColor(faceLo, face, std::sqrt(t))));
    }
    if (ap[i] > 0.6f) {
      const float bw = 60;   // the tower, standing in the card
      towerPicture(wheelType[i], { std::round(p.x - bw / 2), std::round(p.y - bw / 2 - 4), bw, bw }, ok);
      if (!O[i].real) ui::drawIcon(ui::I_LOCK, p.x + 16, p.y - 20, 2, { 236, 226, 206, 255 }, true);
      // its cost on a little plank under the card
      if (infiniteCoins) ui::tag({ p.x, p.y + r - 3 }, "Free", ui::GILT);
      else ui::tag({ p.x, p.y + r - 3 }, TextFormat("%d", O[i].cost), ok ? ui::GILT : Color{ 230, 120, 100, 255 });
    }
  }
  if (hov >= 0) {   // the hovered tower's name over the fan
    const char* nm = O[hov].name;
    const Font& f = ui::cleanFont(18);
    Vector2 ms = MeasureTextEx(f, nm, 18, 0.5f);
    const float w = std::round(ms.x + 24), h = 28, x = std::round(at[hov].x - w / 2), y = std::round(at[hov].y - CR - h - 14);
    DrawRectangleRounded({ x + 1, y + 3, w, h }, 0.5f, 8, { 0, 0, 0, 70 });
    DrawRectangleRounded({ x, y, w, h }, 0.5f, 8, { 36, 26, 20, 235 });
    ui::cleanText(nm, x + w / 2, y + 5, 18, afford(hov) ? Color{ 255, 230, 180, 255 } : Color{ 220, 150, 136, 255 }, 1);
  }
  // a pick needs the press to start on a card too (not the click that opened the fan)
  static int pressedOn = -1;
  if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) pressedOn = hov;
  int pick = -1;
  if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
    if (hov >= 0 && hov == pressedOn) {
      if (afford(hov)) pick = hov;
      else notify::push(notify::NoEmbers, TextFormat("Need %d embers", O[hov].cost), TextFormat("You have %d", enemies.embers), "noembers");
    }
    pressedOn = -1;
  }
  return pick;
}

void WorldScene::drawTowerUi() {
  {   // the build wheel opening and closing; a tower selected (its own signature; not the one just raised)
    static int wasSite = -1, wasSel = -1; static size_t wasCount = 0;
    if (menuSite >= 0 && wasSite < 0) sound::play("tui_menu_open", 0.7f, 0, 1, 0.1f);
    else if (menuSite < 0 && wasSite >= 0 && towers.list.size() == wasCount) sound::play("tui_menu_close", 0.6f, 0, 1, 0.1f);
    if (selTower >= 0 && selTower != wasSel && selTower < (int)towers.list.size() && towers.list.size() == wasCount) {
      static const char* SIG[] = { "tui_select_keep", "tui_select_mortar", "tui_select_storm", "tui_select_bigtop", "tui_select_firefly" };
      const int ty = towers.list[selTower].type;
      if (ty >= 0 && ty < 5) sound::play(SIG[ty], 0.7f, 0, 1, 0.1f);
    }
    wasSite = menuSite; wasSel = selTower; wasCount = towers.list.size();
  }
  static bool testPicked = false;   // test (--select / --buildmenu): once the camera is placed, the tower or plot nearest the middle
  if (!testPicked && (startSelect || startBuildMenu) && (selTower >= 0 || menuSite >= 0)) {
    testPicked = true;
    const Vector2 mid = GetScreenToWorld2D({ GetScreenWidth() / 2.0f, GetScreenHeight() / 2.0f }, cam);
    float bd = 1e9f;
    if (selTower >= 0 && !std::getenv("EW_SELECT")) for (int i = 0; i < (int)towers.list.size(); i++) { float d = Vector2Distance(towers.list[i].pos, mid); if (d < bd) { bd = d; selTower = i; } }
    if (menuSite >= 0) for (int i = 0; i < (int)map.sites.size(); i++) { float d = Vector2Distance(map.sites[i], mid); if (d < bd && towers.onSite(i) < 0) { bd = d; menuSite = i; } }
  }
  const float R = 86, T = 27;                  // ring radius, token radius (screen px)
  auto centreOf = [&](Vector2 w) { Vector2 s = GetWorldToScreen2D({ w.x, w.y + 6 }, cam); return Vector2{ std::round(s.x), std::round(s.y) }; };   // the tower's foot: tokens fan out below it
  auto at = [&](Vector2 c, float deg) { float a = deg * PIF / 180; return Vector2{ c.x + std::cos(a) * R, c.y + std::sin(a) * R * (44.0f / 64.0f) }; };   // the ground ellipse, like the range ring

  // ---- the build wheel on a free plot: the towers you can raise, each with its picture and cost
  if (menuSite >= 0 && menuSite < (int)map.sites.size() && towers.onSite(menuSite) < 0) {
    Vector2 c = centreOf(map.sites[menuSite]);
    int pick = drawBuildWheel(c);
    if (pick >= 0) {
      const BuildOpt& o = buildOpts()[pick];
      if (!o.real) notify::push(notify::Tip, TextFormat("%s: coming soon", o.name), "Designed, not built yet.", "soon");
      else if (pay(o.cost)) {
        Vector2 w = map.sites[menuSite];
        const int type = wheelType[pick];
        towers.build(menuSite, w, 0, o.cost, fx, type);
        notify::push(notify::TowerBuilt, TextFormat("%s raised", towerInfo(type).name), type == TW_MORTAR ? "It can't hit close in, or flyers" : type == TW_STORM ? "Its bolt leaps from foe to foe" : type == TW_BIGTOP ? "Pip's balloons slow what they splash" : type == TW_FIREFLY ? "Its fireflies light foes: every tower hits them harder" : "Click it to upgrade", "tower");
        selTower = towers.onSite(menuSite); menuSite = -1;
      }
    }
  }

  // ---- the ring round a selected tower
  if (selTower >= 0 && selTower < (int)towers.list.size()) {
    Tower& t = towers.list[selTower];
    const bool mortar = t.type == TW_MORTAR;
    auto tColor = [&](int s) { return mortar ? (s == 1 ? Color{ 255, 214, 110, 255 } : Color{ 255, 110, 50, 255 }) : specColor(s); };
    rangeRing(t.pos, towerRange(t), cam, t.spec ? tColor(t.spec) : Color{ 255, 226, 160, 220 });
    if (mortar) rangeRing(t.pos, mortarStats(t.level, t.spec).minRange, cam, { 200, 120, 100, 150 });   // its dead zone
    Vector2 c = centreOf(t.pos);
    // the tokens pop out one after another when the tower is selected; sell needs a second click
    static int shownFor = -1; static double shownAt = 0; static double sellArmedAt = -1;
    if (shownFor != selTower) { shownFor = selTower; shownAt = GetTime(); sellArmedAt = -1; }
    const float since = (float)(GetTime() - shownAt);
    auto appear = [&](int k) { return std::clamp((since - 0.05f * k) / 0.18f, 0.0f, 1.0f); };
    if (sellArmedAt >= 0 && GetTime() - sellArmedAt > 3.0) sellArmedAt = -1;      // the offer lapses
    if (sellArmedAt >= 0 && IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) sellArmedAt = -1;
    // the name board under the tower: plain wood, clean type, the name only
    {
      const char* name = t.spec ? towerSpecName(t.type, t.spec) : TextFormat("%s %s", mortar ? "Cinder Mortar" : t.type == TW_STORM ? "Crystal Spire" : t.type == TW_BIGTOP ? "Big Top" : t.type == TW_FIREFLY ? "Firefly Jar" : "Arrow Keep", roman(t.level));
      const float w = std::round(ui::cleanMeasure(name, 20).x + 36), h = 36;
      Vector2 pl = at(c, 90);
      const float x = std::round(pl.x - w / 2), y = std::round(pl.y + T + (infiniteCoins ? 12 : 28));
      ui::board({ x, y, w, h });
      ui::cleanText(name, x + w / 2, y + 7, 20, t.spec ? Color{ 150, 52, 24, 255 } : Color{ 70, 36, 16, 255 }, 1);
    }
    // upgrade (top) or the three specialisations (top arc)
    if (t.level < 3) {
      Vector2 p = at(c, 90);
      const int cost = towerUpgradeCost(t.type, t.level + 1);
      const bool afford = infiniteCoins || enemies.embers >= cost;
      if (ui::token(p, T, ui::I_UPGRADE, { 255, 214, 140, 255 }, true, afford, nullptr, TextFormat("Upgrade to %s", roman(t.level + 1)), false, appear(0)) && pay(cost)) {
        towers.upgrade(selTower, cost, fx);
        if (mortar) notify::push(notify::TowerBuilt, TextFormat("Cinder Mortar %s", roman(t.level)), t.level >= 3 ? "Two barrels: two shells a volley" : "A heavier shell, a wider burst", "tower");
        else if (t.type == TW_STORM) notify::push(notify::TowerBuilt, TextFormat("Crystal Spire %s", roman(t.level)), t.level >= 3 ? "The star: its bolt leaps to four foes" : "A copper coil: the bolt leaps to three foes", "tower");
        else if (t.type == TW_BIGTOP) notify::push(notify::TowerBuilt, TextFormat("Big Top %s", roman(t.level)), t.level >= 3 ? "Pip's wand sends a foe back down the road" : "Slime: a longer slow, and a sticky puddle", "tower");
        else if (t.type == TW_FIREFLY) notify::push(notify::TowerBuilt, TextFormat("Firefly Jar %s", roman(t.level)), t.level >= 3 ? "Two hanging jars: five fireflies out at once" : "A second jar: four fireflies out at once", "tower");
        else notify::push(notify::TowerBuilt, TextFormat("Arrow Keep %s", roman(t.level)), TextFormat("%d archers on the walls", t.level), "tower");
      }
      if (!infiniteCoins && appear(0) > 0.9f) ui::tag({ p.x, p.y + T + 4 }, TextFormat("%d", cost), afford ? ui::GILT : Color{ 220, 120, 100, 255 });
      if (!afford && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && Vector2Distance(GetMousePosition(), p) < T) sound::play("tui_cant_afford", 0.75f, 0, 1, 0.2f);
    } else if (t.spec == 0) {
      static const ui::Icon IC[4] = { ui::I_UPGRADE, ui::I_FIRE, ui::I_POISON, ui::I_BURST };
      static const ui::Icon MIC[3] = { ui::I_UPGRADE, ui::I_BURST, ui::I_FIRE };   // Cluster Shell, Slag Pit
      const float ang[4] = { 0, 138, 90, 42 }, mang[3] = { 0, 120, 60 };
      for (int s = 1; s <= towerSpecCount(t.type); s++) {
        Vector2 p = at(c, mortar ? mang[s] : ang[s]);
        const int cost = towerSpecCost(t.type, s);
        const bool afford = infiniteCoins || enemies.embers >= cost;
        if (ui::token(p, T, mortar ? MIC[s] : IC[s], tColor(s), true, afford, nullptr, towerSpecName(t.type, s), false, appear(s - 1)) && pay(cost)) {
          towers.specialise(selTower, s, cost, fx);
          notify::push(notify::TowerBuilt, towerSpecName(t.type, s), towerSpecBlurb(t.type, s), "tower");
        }
        if (!infiniteCoins && appear(s - 1) > 0.9f) ui::tag({ p.x, p.y + T + 4 }, TextFormat("%d", cost), afford ? ui::GILT : Color{ 220, 120, 100, 255 });
        if (!afford && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && Vector2Distance(GetMousePosition(), p) < T) sound::play("tui_cant_afford", 0.75f, 0, 1, 0.2f);
      }
    }
    // targeting (left): cycles First -> Strong -> Near
    {
      static const ui::Icon TI[3] = { ui::I_FIRST, ui::I_STRONG, ui::I_NEAR };
      Vector2 p = at(c, (t.level == 3 && t.spec == 0) ? 192 : 158);
      if (ui::token(p, T - 4, TI[(int)t.targeting], { 236, 226, 206, 255 }, false, true, nullptr, TextFormat("Target: %s", targetingName((int)t.targeting)), false, appear(3))) { t.targeting = (Targeting)(((int)t.targeting + 1) % 3); sound::play("tui_target_cycle", 0.7f); }
    }
    // sell (right)
    {
      Vector2 p = at(c, (t.level == 3 && t.spec == 0) ? -12 : 22);
      const bool armed = sellArmedAt >= 0;
      const int refund = towers.refundOf(selTower);
      const char* lab = armed ? TextFormat("Click again to sell  +%d", refund) : TextFormat("Sell  +%d", refund);
      const bool hit = ui::token(p, T - 4, ui::I_SELL, { 255, 200, 90, 255 }, false, true, nullptr, lab, armed, appear(4));
      const Vector2 mp = GetMousePosition();
      if (hit && !armed) sellArmedAt = GetTime();                                                            // first click: ask
      else if (armed && !hit && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && std::hypot(mp.x - p.x, mp.y - p.y) > T - 4) sellArmedAt = -1;   // clicked elsewhere: never mind
      if (hit && armed) {                                                                                     // second click: sold
        sellArmedAt = -1;
        int got = towers.sell(selTower, fx);
        if (!infiniteCoins) enemies.embers += got;
        notify::push(notify::Embers, TextFormat("+%d embers", got), "Tower sold", "sold");
        selTower = -1;
      }
    }
  }
}


} // namespace ew
