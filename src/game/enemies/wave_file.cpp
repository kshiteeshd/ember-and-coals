// Wave files: every campaign level's waves and tuning, written and curated by hand
// (levels/waves/level_NN.waves). Plain text, one statement per line, # starts a comment:
//
//   lives 20            Heartflame health on Normal (0 or absent: the mode's)
//   purse 160           starting embers on Normal (0: the economy's default)
//   crowd 1.0           group counts times this, on top of the campaign's (econ.cfg crowd, 1.6)
//   pace 1.0            gaps and pauses times this, on top of the campaign's (econ.cfg pace, 0.7)
//   build 30            seconds to build before wave 1 (the player may call it sooner)
//   breather 16         seconds between a wave clearing and the next
//
// Enemies and spacing follow docs/BALANCE.md and docs/CAMPAIGN.md.
//   wave "Name"         a new wave; optional: breather 20 (after this wave)
//     group gloamling 6 entry 0             a pack: kind, count, which entrance; spaced by the kind's
//                                           class (WAVES.md section 2) unless it says:
//     group gloamling 6 space 30            px of road between two of them (or: gap 1.2, in seconds)
//     pause reach                           before the next group: reach (the last group's tail ~280 px
//                                           on), half (~140 px: they overlap), long (~500 px), or seconds
//     group husk 2 entry alt                entry alt: the pack alternates the entrances
//     group husk 2 enhanced                 the enhanced form (a folk kind: its painted variant)
//     group gloamling 8 with husk 1         strong ones walking among the pack (spread evenly through it;
//                                           with husk 2 enhanced: their enhanced form). Their count is exact.
//     group skitterling 4 from sky          how they arrive: road (the level's spawn), sky (they
//                                           parachute onto the road), lake (they crawl out of the
//                                           water nearest the road and climb onto it)
//
// The game reads the file whenever the level starts, so a level can be tuned between runs.
#include "game/enemies/waves.h"
#include "game/economy/economy.h"
#include <cmath>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace ew {

namespace {
const char* KEYS[ENEMY_KINDS] = { "gloamling", "husk", "duskmoth", "elderbramble", "skitterling", "thornboar",
                                  "boghopper", "inkslime", "inklet", "bonewalker", "shade", "hollowhound", "voidray",
                                  "elf", "goblin", "wolf", "mongoose", "bat",
                                  "ifrit", "azureifrit", "magus", "umbralmagus", "shinobi", "crimsonshinobi",
                                  "rakshasa", "whiterakshasa", "nehebkau", "bloodnehebkau", "yogi", "emberyogi" };
std::string trim(const std::string& s) { size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r"); return a == std::string::npos ? "" : s.substr(a, b - a + 1); }
}

const char* kindKey(EnemyKind k) { return KEYS[(int)k % ENEMY_KINDS]; }
bool kindFromKey(const std::string& key, EnemyKind& out) {
  std::string k = key; std::transform(k.begin(), k.end(), k.begin(), ::tolower);
  for (int i = 0; i < ENEMY_KINDS; i++) if (k == KEYS[i]) { out = (EnemyKind)i; return true; }
  return false;
}

bool loadWaveFile(const std::string& path, LevelPlan& p) {
  std::ifstream f(path);
  if (!f) return false;
  LevelPlan out = p;
  out.written.clear(); out.roster.clear();
  float pause = 5.0f;
  float fileCrowd = 1, filePace = 1;   // the file's own density on top of the campaign's
  float pauseDist = 280;   // the pause before the next group, as road distance (or seconds, below)
  bool pauseSecs = false;
  EnemyKind prevKind = EnemyKind::Gloamling; int prevTier = 0;
  std::string line; int ln = 0;
  while (std::getline(f, line)) {
    ln++;
    if (size_t h = line.find('#'); h != std::string::npos) line = line.substr(0, h);
    line = trim(line);
    if (line.empty()) continue;
    std::istringstream s(line);
    std::string key; s >> key;
    if (key == "lives") s >> out.lives;
    else if (key == "purse") s >> out.purse;
    else if (key == "hp" || key == "speed") { float ignored; s >> ignored; }   // retired: enemy stats are fixed game-wide
    else if (key == "crowd") s >> fileCrowd;
    else if (key == "pace") s >> filePace;
    else if (key == "build") s >> out.build;
    else if (key == "breather" && out.written.empty()) s >> out.breather;
    else if (key == "breather") s >> out.written.back().breather;
    else if (key == "wave") {
      WaveSpec w;
      if (size_t q = line.find('"'); q != std::string::npos) { size_t e = line.find('"', q + 1); w.name = line.substr(q + 1, e == std::string::npos ? std::string::npos : e - q - 1); }
      out.written.push_back(w); pauseDist = 280; pauseSecs = false;
    } else if (key == "pause") {
      std::string v; s >> v;
      if (v == "reach") { pauseDist = 280; pauseSecs = false; }
      else if (v == "half") { pauseDist = 140; pauseSecs = false; }
      else if (v == "long") { pauseDist = 500; pauseSecs = false; }
      else { pause = (float)std::atof(v.c_str()); pauseSecs = true; }
    }
    else if (key == "group") {
      if (out.written.empty()) { std::fprintf(stderr, "%s:%d: group before any wave\n", path.c_str(), ln); continue; }
      std::string kind; WavePack pk; s >> kind >> pk.count;
      if (!kindFromKey(kind, pk.kind)) { std::fprintf(stderr, "%s:%d: unknown enemy '%s'\n", path.c_str(), ln, kind.c_str()); continue; }
      // the pause: seconds as written, or the road distance the last group's tail walks first
      const float prevV = enemyDef(prevKind).speed * tierDef(prevTier).speed;
      pk.pause = out.written.back().packs.empty() ? 0.0f : pauseSecs ? pause : pauseDist / prevV;
      pk.tier = BASE;
      float space = 0;
      std::string opt; EnemyKind withKind = pk.kind; int withN = 0, withTier = BASE;
      while (s >> opt) {
        if (opt == "gap") s >> pk.gap;
        else if (opt == "space") s >> space;
        else if (opt == "from") { std::string v; s >> v; pk.from = v == "lake" ? ARRIVE_LAKE : v == "sky" ? ARRIVE_SKY : ARRIVE_ROAD; if (v != "lake" && v != "sky" && v != "road") std::fprintf(stderr, "%s:%d: unknown arrival '%s' (road, lake, sky)\n", path.c_str(), ln, v.c_str()); }
        else if (opt == "enhanced" || opt == "base" || opt == "special") pk.tier = tierFromName(opt);
        else if (opt == "entry") { std::string v; s >> v; pk.entry = v == "alt" ? -1 : std::atoi(v.c_str()); }
        else if (opt == "with") { std::string k2; s >> k2 >> withN; if (!kindFromKey(k2, withKind)) { std::fprintf(stderr, "%s:%d: unknown enemy '%s'\n", path.c_str(), ln, k2.c_str()); withN = 0; }
          std::streampos at = s.tellg(); std::string t2; if (s >> t2 && t2 == "enhanced") withTier = ENHANCED; else { s.clear(); s.seekg(at); } }
        else std::fprintf(stderr, "%s:%d: unknown option '%s'\n", path.c_str(), ln, opt.c_str());
      }
      if (pk.tier == ENHANCED && folkKind(pk.kind)) {   // the folk's enhanced forms are painted kinds of their own
        if (!folkVariant(pk.kind)) pk.kind = (EnemyKind)((int)pk.kind + 1);
        pk.tier = BASE;
      }
      if (pk.tier == SPECIAL && folkKind(pk.kind) && !folkVariant(pk.kind)) pk.kind = (EnemyKind)((int)pk.kind + 1);   // the crowned folk: their variant, crowned
      if (space > 0) pk.gap = space / (enemyDef(pk.kind).speed * tierDef(pk.tier).speed);
      prevKind = pk.kind; prevTier = pk.tier;
      if (withN > 0 && pk.count > 0) {   // the strong ones among the pack: the pack in withN+1 parts, one of them in each gap
        if (withTier == ENHANCED && folkKind(withKind)) { if (!folkVariant(withKind)) withKind = (EnemyKind)((int)withKind + 1); withTier = BASE; }
        const float step = 60.0f / (enemyDef(pk.kind).speed * tierDef(pk.tier).speed);   // a short step behind the one in front
        int left = pk.count;
        for (int i = 0; i <= withN; i++) {
          WavePack part = pk; part.count = left / (withN + 1 - i) + 0; left -= part.count;
          if (i > 0) part.pause = step;
          if (part.count > 0) out.written.back().packs.push_back(part);
          if (i < withN) { WavePack st = pk; st.kind = withKind; st.tier = withTier; st.count = 1; st.gap = 0; st.fixed = true; st.pause = step; out.written.back().packs.push_back(st);
            if (std::find(out.roster.begin(), out.roster.end(), withKind) == out.roster.end()) out.roster.push_back(withKind); }
        }
      } else out.written.back().packs.push_back(pk);
      pause = 5.0f; pauseDist = 280; pauseSecs = false;
      if (std::find(out.roster.begin(), out.roster.end(), pk.kind) == out.roster.end()) out.roster.push_back(pk.kind);
    } else std::fprintf(stderr, "%s:%d: unknown line '%s'\n", path.c_str(), ln, key.c_str());
  }
  if (out.written.empty()) return false;
  {   // the campaign's density (econ crowd / pace) times the file's own: more foes, closer together
    const float c = econ().crowd * fileCrowd, g = econ().pace * filePace;
    for (auto& w : out.written)
      for (auto& pk : w.packs) {
        const bool boss = enemyDef(pk.kind).size >= 128;
        if (!boss && !pk.fixed) pk.count = std::max(1, (int)std::lround(pk.count * c));
        pk.gap *= g; pk.pause *= g;
      }
  }
  out.waves = (int)out.written.size();
  out.source = path;
  p = out;
  return true;
}

bool saveWaveFile(const std::string& path, const LevelPlan& p, const char* title) {
  std::ofstream f(path);
  if (!f) return false;
  f << "# " << title << "\n# Curated by hand: waves, packs, gaps and tuning. Format: src/game/enemies/wave_file.cpp\n\n";
  f << "lives " << p.lives << "\npurse " << p.purse << "\nbuild " << p.build << "\nbreather " << p.breather << "\n";
  for (size_t w = 0; w < p.written.size(); w++) {
    const WaveSpec& ws = p.written[w];
    f << "\nwave \"" << (ws.name.empty() ? "Wave " + std::to_string(w + 1) : ws.name) << "\"\n";
    if (ws.breather >= 0) f << "  breather " << ws.breather << "\n";
    for (size_t k = 0; k < ws.packs.size(); k++) {
      const WavePack& pk = ws.packs[k];
      if (k > 0) f << "  pause " << pk.pause << "\n";
      f << "  group " << kindKey(pk.kind) << " " << pk.count;
      if (pk.tier == ENHANCED) f << " enhanced";
      if (pk.gap > 0) f << " gap " << pk.gap;
      if (pk.entry != 0) f << " entry " << (pk.entry < 0 ? std::string("alt") : std::to_string(pk.entry));
      if (pk.from == ARRIVE_LAKE) f << " from lake"; else if (pk.from == ARRIVE_SKY) f << " from sky";
      f << "\n";
    }
  }
  return true;
}

} // namespace ew
