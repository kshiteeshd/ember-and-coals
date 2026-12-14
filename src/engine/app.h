#pragma once
// Application shell: window, main loop and the scene stack.
//
// Simulation runs at a fixed 60 Hz (deterministic, independent of frame rate). Rendering runs as
// fast as vsync allows and receives `alpha` (0..1, how far we are between two sim steps) so it can
// interpolate positions: smooth at 144 Hz, stable at 30 Hz. `timeScale` implements game speed
// (pause / 1x / 2x / 3x) by running more or fewer fixed steps, never by stretching dt.

namespace ew {

class Scene {
public:
  virtual ~Scene() = default;
  virtual void onEnter() {}
  /** Fixed-step simulation. dt is always App::SIM_DT. */
  virtual void update(float dt) = 0;
  /** Per-frame, variable rate: input, camera, UI animation. realDt is unscaled wall time. */
  virtual void frame(float realDt) {}
  /** Draw; alpha = interpolation factor between the previous and current sim state. */
  virtual void render(float alpha) = 0;
};

class App {
public:
  static constexpr float SIM_HZ = 60.0f;
  static constexpr float SIM_DT = 1.0f / SIM_HZ;
  int maxSteps = 8;   // spiral-of-death guard after a long hitch (the balance bot raises it)

  /** quiet: a dev run (--shot): the window opens behind every other window and never takes focus.
   *  hidden: an export tool: no window shows at all. */
  App(int width, int height, const char* title, bool quiet = false, bool hidden = false);
  ~App();
  void run(Scene& scene);
  /** Borderless fullscreen on the current monitor (on) or the window it came from (off). */
  void setFullscreen(bool on);
  bool fullscreen() const { return fs; }

  float timeScale = 1.0f;
  /** Turbo (the bots): simulate flat out, ~40 ms of ticks per frame, and draw only twice a second. */
  bool turbo = false;
  bool showDebug = false;
  bool quit = false;    // set by a scene to close the game
  double simTime = 0;   // seconds of simulated (scaled) time

  // Automated capture (dev tool): `--shot=file.png --frames=N` saves frame N and exits.
  // `--frames=a,b,c` with "%d" in the path saves each of those frames (path with the frame number).
  // Capture runs step the simulation exactly one tick per frame, so frame N is always the same moment.
  const char* capturePath = nullptr;
  int captureFrame = 0;
  int captureMore[16] = {}; int captureMoreN = 0;   // earlier frames to save too (ascending)
  /** Drawn over everything, last in each frame (the game's own mouse cursor). */
  void (*overlay)() = nullptr;

private:
  double accumulator = 0;
  bool fs = false;
};

} // namespace ew
