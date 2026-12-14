#pragma once
// Flying notifications: each line rises out of the middle of the screen, settles, drifts up and fades
// (at most three at a time; the rest wait). Formerly cards at the screen edge, which slid in, waited,
// then slide back out. Each kind has an accent colour, a small pixel icon and a default duration;
// urgent kinds (boss, Heartflame critical, defeat) stay longer and pulse. Repeated messages of the
// same key merge (e.g. several leaks in a row become one "Heartflame -5" card, its timer refreshed).
// The full list of what the game reports is in docs/NOTIFICATIONS.md.
#include "raylib.h"
#include <string>
#include <vector>

namespace ew::notify {

enum Kind {
  WaveIncoming,   // next wave in Ns: what is coming
  WaveStarted,    // wave N of M has begun
  WaveCleared,    // wave cleared (+ bonus)
  NewEnemy,       // first sighting of a kind: name + how it behaves
  Boss,           // a boss approaches
  HeartHurt,      // enemies reached the Heartflame (merged)
  HeartLow,       // below half
  HeartCritical,  // below a quarter
  Victory,        // level complete
  Defeat,         // the Heartflame went out
  Embers,         // ember income: early-call bonus, wave bonus
  TowerBuilt,     // tower placed / upgraded / specialised
  NoEmbers,       // can't afford
  Tip,            // a hint (first levels)
  KINDS
};

void push(Kind k, const std::string& title, const std::string& body = "", const std::string& key = "");
/** Merge into the card with this key if it is on screen (adds `amount` to its counter). */
void pushCount(Kind k, const std::string& key, int amount, const char* titleFmt, const std::string& body = "");
void update(float dt);
void draw(float topY);
void clear();

} // namespace ew::notify
