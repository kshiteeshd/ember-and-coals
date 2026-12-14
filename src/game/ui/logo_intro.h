#pragma once
// The game's own intro, after the studio's: "EMBER & COALS" (about 10 s), in pixel art at the
// title logo's own pixel size.
//   0-10 s   coals tumble down the dark and pile into a smouldering heap; embers drift
//   1.4 s    E-M-B-E-R shoot up out of the heap on fiery arcs, overshoot and settle, each catching
//            light with a flash and a puff of sparks
//   2.7 s    the & flips in like a tossed coin and lands with a gold shine
//   3.6 s    C-O-A-L-S drop like coal blocks: a thump, a squash, a shake, soot and sparks
//   6.3 s    a glint runs across the logo; "KEEPERS OF THE HEARTFLAME" types in
//   7.9 s    the logo glides up from mid-screen to the title's place
//   8.6 s    the title screen fades in round the logo, which is already where the title draws it
// Any key or click skips to that hand-off.
#include "raylib.h"
#include <vector>

namespace ew {

class LogoIntro {
public:
  void start();
  void update(float dt, bool allowSkip = true);
  /** Everything but the title screen: during the hand-off (handoff() > 0) the caller draws the
   *  title screen first and this draws over it, its background fading away. */
  void draw() const;
  float handoff() const;            // 0 before the hand-off, rising to 1 at the end
  bool finished() const { return t >= LENGTH; }
  void unload();
  static constexpr float LENGTH = 10.0f, HANDOFF = 8.6f;
  /** Where the title screen draws the logo: its centre across (fraction of the width) and its top
   *  (fraction of the height). The intro ends with the logo exactly there. */
  static constexpr float TITLE_CX = 0.5f, TITLE_Y = 0.13f;
  float t = 0;

private:
  struct Letter { Texture2D tex{}; int x0 = 0, y0 = 0, w = 0, h = 0; int kind = 0; float land = 0; bool landed = false; };
  struct Coal { float x, y, vx, vy; int sprite, rot; float spin; bool bounced; };
  struct Spark { float x, y, vx, vy, life, max; Color c; bool grav; };
  void landCoal(const Coal& c);
  float rnd();
  std::vector<Letter> letters;
  std::vector<Image> coalImg;
  std::vector<Texture2D> coalTex;
  std::vector<Coal> coals;
  std::vector<Spark> sparks;
  std::vector<int> heap;            // the heap's height per column (art px)
  Image heapImg{};                  // landed coals, painted into the heap
  Texture2D heapTex{};
  bool heapDirty = false;
  RenderTexture2D canvas{};
  int S = 2, CW = 0, CH = 0, oy = 0;   // art scale, canvas size, sub-pixel offset of the canvas
  int lx = 0, ly = 0;                  // the logo's top-left on the canvas
  int logoH = 0;                       // the logo's height (art px)
  int lyMid = 0, lxMid = 0;            // where the logo assembles (mid-screen), before it glides to the title's place
  int logoW = 0;
  float logoY() const;
  float logoX() const;
  float spawnAcc = 0, shake = 0;
  unsigned seed = 0xC0A15;
};

} // namespace ew
