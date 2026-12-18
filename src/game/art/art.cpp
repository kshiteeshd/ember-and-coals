#include "game/enemies/death_sheets.h"
#include "game/art/art.h"
#include "game/art/paint.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include "game/art/pix_art.h"
#include "game/art/pix3d_art.h"
#include "game/enemies/waves.h"

namespace ew {
using namespace paint;

/** The canopy sky-borne enemies drift down under: a patched cloth dome, strings to a point (the pivot,
 *  placed at the enemy's shoulders). Muted cloth: undyed linen with faded madder gores. */
static int paintParachute(Atlas& at) {
  constexpr int W = 72, H = 70;
  Canvas c(W, H);
  const float cx = W / 2.f, top = 6, rx = 32, ry = 20, rim = top + ry;
  const Col linen{ 0.86f, 0.80f, 0.68f, 1 }, madder{ 0.66f, 0.40f, 0.34f, 1 }, shade{ 0.52f, 0.46f, 0.42f, 1 }, cord{ 0.42f, 0.36f, 0.30f, 0.9f };
  // strings first (behind the cloth), from the rim to the point
  for (int k = 0; k <= 6; k++) { float x = cx - rx * 0.92f + k * rx * 1.84f / 6; c.stroke({ { x, rim }, { cx, H - 3.f } }, 0.55f, 0.45f, B(cord, 0.9f)); }
  // the dome: gores alternating linen / madder, darker toward the underside rim
  const int G = 8;
  for (int g = 0; g < G; g++) {
    std::vector<Vector2> pts;
    const float a0 = PIF + g * PIF / G, a1 = PIF + (g + 1) * PIF / G;
    pts.push_back({ cx, rim + 2 });
    for (int s = 0; s <= 6; s++) { float a = a0 + (a1 - a0) * s / 6; pts.push_back({ cx + std::cos(a) * rx, rim + std::sin(a) * ry }); }
    c.poly(pts, B(g % 2 ? madder : linen, 0.95f, HeightMode::Dome, 6, 0));
  }
  c.dab(cx, rim, rx, 4, B(shade, 0.5f));                 // the scalloped underside
  c.dab(cx - rx * 0.35f, top + ry * 0.35f, rx * 0.35f, ry * 0.25f, B({ 1, 0.97f, 0.9f, 0.35f }, 0.2f));   // light on the crown
  return at.add(c, { cx, H - 3.f }, SPR_LIT);
}

/** Footprint ring for free placement (an ellipse on the ground). */
static int paintFootprint(Atlas& at, Col col, uint8_t flags = SPR_EMISSIVE) {
  constexpr int W = 96, H = 66;
  Canvas c(W, H);
  for (int i = 0; i < 140; i++) { float t = i / 140.f * TAU; c.dab(W / 2.f + std::cos(t) * 40, H / 2.f + std::sin(t) * 27, 1.8f, B(col, 0.5f)); }
  c.dab(W / 2.f, H / 2.f, 40, 27, B(withA(col, 0.16f), 0.1f));
  return at.add(c, { W / 2.f, H / 2.f }, flags);
}

bool ArtSet::ensureEnemy(EnemyKind k, int tier) {
  tier = folkKind(k) ? 0 : std::clamp(tier, 0, (int)ENHANCED);   // the crowned wear the enhanced sheet (drawn bigger); the folk have only their own
  if (!atlas || enemies.first[tier][(int)k]) return false;
  enemies.first[tier][(int)k] = pix3::addSheet(*atlas, enemySheet(k, world, pal, sun, tier));
  return true;
}

bool ArtSet::ensureDeaths(EnemyKind k, int tier) {
  tier = folkKind(k) ? 0 : std::clamp(tier, 0, (int)ENHANCED);
  const int first = enemies.first[tier][(int)k];
  if (!atlas || !first || enemies.death[DS_FALL][tier][(int)k]) return false;
  const double t0 = GetTime();
  for (int s = 0; s < DEATH_SHEETS; s++) enemies.death[s][tier][(int)k] = bakeDeathSheet(*atlas, first, enemyFrames(k), (DeathSheet)s);
  if (std::getenv("EW_TIME")) std::printf("deaths %s: %.1f ms\n", kindKey(k), (GetTime() - t0) * 1000);
  return true;
}

bool ArtSet::ensure(Element e, int style) {
  style %= VARIANTS;
  if (!atlas) return false;
  const int ei = (int)e;
  const uint64_t salt = (uint64_t)ei * 1000 + style * 10 + (world == World::Dark ? 500000 : 0);
  if (e == Element::Plant || e == Element::Relic || e == Element::Structure || e == Element::Decor || e == Element::Wild) {
    if (!lib[ei][style].empty()) return false;
    pix3::Sheet sh = e == Element::Plant ? pix3::plant(world, style, pal, subSeed(seed, salt), sun)
                   : e == Element::Relic ? pix3::relic(world, style, pal, subSeed(seed, salt), sun)
                   : e == Element::Structure ? pix3::structure(world, style, pal, subSeed(seed, salt), sun)
                   : e == Element::Wild ? pix3::wild(world, style, pal, subSeed(seed, salt), sun)
                   : pix3::decor(world, style, pal, subSeed(seed, salt), sun);
    lib[ei][style].push_back(pix3::addSheet(*atlas, sh));
    frames[ei][style] = sh.frames; dirs[ei][style] = (int)sh.dirs.size();
    return true;
  }
  if (e == Element::Tree || e == Element::Conifer || e == Element::Bush || e == Element::Rock || e == Element::Feature) {
    if (!lib[ei][style].empty()) return false;
    const bool flora = e == Element::Tree || e == Element::Conifer || e == Element::Bush;
    for (int k = 0; k < 1; k++) {   // one model per style: its 16 facings already make every instance look different
      pix3::Sheet sh = flora ? pix3::flora(e, world, style, pal, subSeed(seed, salt + k), sun) : pix3::stone(e, world, style, pal, subSeed(seed, salt + k), sun);
      lib[ei][style].push_back(pix3::addSheet(*atlas, sh));
      frames[ei][style] = sh.frames;
      dirs[ei][style] = (int)sh.dirs.size();
    }
    return true;
  }
  const uint64_t sd = subSeed(seed, 900000 + style + (world == World::Dark ? 100 : 0));
  auto lights = [](const pix3::Sheet& sh, Vector2* out) { for (int d = 0; d < (int)sh.dirs.size() && d < 16; d++) out[d] = { sh.light[d].x * pix::TEXEL, -sh.light[d].y * pix::TEXEL }; };
  if (e == Element::Heart) {
    if (hearts[style].dirs) return false;
    pix3::Sheet sh = pix3::heart(world, style, pal, sd, sun);
    HeartArt& h = hearts[style];
    h.base = pix3::addSheet(*atlas, sh); h.frames = sh.frames; h.dirs = (int)sh.dirs.size(); h.ring = heartRing; lights(sh, h.light);
    return true;
  }
  if (e == Element::Lantern) {
    if (lanterns[style].dirs) return false;
    pix3::Sheet sh = pix3::lantern(world, style, pal, sd + 1, sun);
    LanternArt& l = lanterns[style];
    l.post = pix3::addSheet(*atlas, sh); l.frames = sh.frames; l.dirs = (int)sh.dirs.size(); lights(sh, l.light);
    return true;
  }
  if (e == Element::Rift) {
    if (rifts[style].dirs) return false;
    bool flat = false;
    const bool warm = world == World::Light;   // the light world has no spawn structure: a mandala or nothing (they walk in)
    RiftArt& rf = rifts[style];
    if (!warm) {
      pix3::Sheet sh = pix3::rift(world, style, pal, sd + 2, sun, flat);
      rf.stain = pix3::addSheet(*atlas, sh); rf.frames = sh.frames; rf.dirs = (int)sh.dirs.size(); rf.flat = flat; lights(sh, rf.light);
    } else rf.dirs = -1;   // made (nothing to draw but the mandala)
    rf.warm = warm;
    if (mandala < 0) mandala = pix3::makeMandala(*atlas, warm ? rgb(0xffcf7a) : rgb(0xb88aff), mandalaFrames);
    rf.mandala = mandala; rf.mandalaFrames = mandalaFrames;
    return true;
  }
  return false;
}

static std::atomic<float> gArtProgress{ 0 };
float artProgress() { return gArtProgress.load(); }

ArtSet paintArt(Atlas& at, const Palette& p, uint64_t seed, World w, const Selection& picks, bool upload) {
  double t0 = GetTime();
  static const bool T = std::getenv("EW_TIME") != nullptr; double tq = t0;
  auto lap = [&](const char* w) { if (T) { const double n = GetTime(); std::printf("  art %-10s %6.0f ms\n", w, (n - tq) * 1000); tq = n; } };
  gArtProgress = 0;
  ArtSet a;
  a.world = w;
  at.clear();
  a.atlas = &at; a.pal = p; a.seed = seed;
  a.sun = pix3::sunFromShadow(p.light.sunShadow);
  Rng r(subSeed(seed, 1));
  a.heartRing = paintFootprint(at, { 1.0f, 0.78f, 0.42f, 0.7f }, SPR_LIT);   // a lit ground marking: structures cover it (glows would draw over them)
  for (int st = 0; st < GRASS_STYLES; st++)
    for (int k = 0; k < pix::TUFT_VARIANTS; k++) {
      pix::Strip t = pix::tuft(w, st, p, subSeed(seed, 700000 + st * 10 + k + (w == World::Dark ? 1000 : 0)));
      a.tufts[st][k] = pix::addSheet(at, t, pix::TEXEL / pix::TUFT_Q);   // finer grass
      a.tuftFrames = (int)t.frames.size();
    }
  gArtProgress = 0.08f; lap("tufts");
  a.fx = pix3::makeFxArt(at, p, w, subSeed(seed, 31337), a.sun);
  gArtProgress = 0.15f; lap("fx");
  at.usePage(1);   // enemies get their own atlas page (world art stays on page 0: grass tufts need it there)
  for (int k = 0; k < ENEMY_KINDS; k++) { const double q0 = GetTime(); pix3::Sheet es = enemySheet((EnemyKind)k, w, p, a.sun, 0); const double q1 = GetTime();
    a.enemies.first[0][k] = pix3::addSheet(at, es);   // the base forms; the enhanced ones per level (ensureEnemy)
    if (T) std::printf("    enemy %-14s paint %5.0f  pack %5.0f ms\n", kindKey((EnemyKind)k), (q1 - q0) * 1000, (GetTime() - q1) * 1000);
    gArtProgress = 0.15f + 0.3f * (k + 1) / ENEMY_KINDS; }
  a.enemies.ok = true;
  a.enemies.parachute = paintParachute(at); lap("enemies");
  at.usePage(2);   // towers and their crews: a page of their own
  a.towers = makeTowerArt(at, p, a.sun); lap("towers");
  a.heroes = makeHeroArt(at, a.sun); lap("heroes");
  gArtProgress = 0.6f;
  at.usePage(1);
  a.hover = paintFootprint(at, { 1.0f, 0.82f, 0.45f, 0.95f });
  a.hoverBad = paintFootprint(at, { 0.85f, 0.3f, 0.35f, 0.9f });
  // 3D sheets (16 directions) for the picked styles; anything else is generated on first use.
  for (int e = 0; e < ELEMENTS; e++) {
    if (e != (int)Element::Wild) for (int st : picks.list((Element)e)) a.ensure((Element)e, st);   // wild plants: painted when a level uses them
    gArtProgress = 0.6f + 0.4f * (e + 1) / ELEMENTS; lap(TextFormat("element %d", e));
  }
  std::printf("art: atlas %.0f%% full, %.0f ms\n", at.fill() * 100, (GetTime() - t0) * 1000);
  (void)r;
  if (upload) at.upload();
  a.paintMs = (GetTime() - t0) * 1000;
  return a;
}

} // namespace ew
