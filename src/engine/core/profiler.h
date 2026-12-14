#pragma once
// Lightweight CPU profiler: named scopes accumulate per frame; a ring buffer of frame times
// feeds the debug overlay graph. Cheap enough to leave on in release builds.
#include <array>
#include <cstdint>

namespace ew {

class Profiler {
public:
  static constexpr int HISTORY = 240;
  static constexpr int MAX_SCOPES = 16;

  static Profiler& get();
  void beginFrame();
  void endFrame();
  /** Scope ids are small constants (see PROFILE_* below) so there is no string hashing per call. */
  void add(int id, const char* name, double ms) { scopes[id].name = name; scopes[id].acc += ms; }
  double now() const;

  struct Scope { const char* name = nullptr; double acc = 0, last = 0, avg = 0; };
  std::array<Scope, MAX_SCOPES> scopes{};
  std::array<float, HISTORY> frameMs{};
  int head = 0;
  double frameStart = 0, avgFrameMs = 16.7;
  int simSteps = 0;      // fixed steps run this frame
  int drawCalls = 0;     // sprites submitted this frame
};

struct ProfileScope {
  ProfileScope(int id, const char* name) : id(id), name(name), t0(Profiler::get().now()) {}
  ~ProfileScope() { Profiler::get().add(id, name, Profiler::get().now() - t0); }
  int id; const char* name; double t0;
};

enum ProfileId { P_SIM, P_SORT, P_DRAW, P_LIGHT, P_POST, P_UI, P_GEN };
#define EW_PROFILE(id, name) ::ew::ProfileScope _ew_prof_##id(id, name)

} // namespace ew
