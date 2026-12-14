#include "engine/core/gpu_timer.h"
#include <cstdlib>

extern "C" void* glfwGetProcAddress(const char* name);   // raylib links GLFW

namespace ew::gpu {

namespace {
using GenQ = void (*)(int, unsigned*);
using BeginQ = void (*)(unsigned, unsigned);
using EndQ = void (*)(unsigned);
using GetQiv = void (*)(unsigned, unsigned, int*);
using GetQ64 = void (*)(unsigned, unsigned, uint64_t*);
constexpr unsigned TIME_ELAPSED = 0x88BF, RESULT = 0x8866, RESULT_AVAILABLE = 0x8867;
constexpr int SLOTS = 8, RING = 4;

struct State {
  bool tried = false, ok = false;
  GenQ gen = nullptr; BeginQ beginQ = nullptr; EndQ endQ = nullptr; GetQiv getiv = nullptr; GetQ64 get64 = nullptr;
  unsigned q[SLOTS][RING]{};
  bool live[SLOTS][RING]{};
  int at[SLOTS]{};
  double sum[SLOTS]{}; int n[SLOTS]{}; float avg[SLOTS]{};
} S;

bool load() {
  if (S.tried) return S.ok;
  S.tried = true;
  if (!std::getenv("EW_PROF")) return false;
  S.gen = (GenQ)glfwGetProcAddress("glGenQueries");
  S.beginQ = (BeginQ)glfwGetProcAddress("glBeginQuery");
  S.endQ = (EndQ)glfwGetProcAddress("glEndQuery");
  S.getiv = (GetQiv)glfwGetProcAddress("glGetQueryObjectiv");
  S.get64 = (GetQ64)glfwGetProcAddress("glGetQueryObjectui64v");
  S.ok = S.gen && S.beginQ && S.endQ && S.getiv && S.get64;
  if (S.ok) for (int s = 0; s < SLOTS; s++) S.gen(RING, S.q[s]);
  return S.ok;
}
} // namespace

bool enabled() { return load(); }

void begin(int s) {
  if (!load()) return;
  int k = S.at[s];
  if (S.live[s][k]) {   // the oldest query in the ring: collect it (it's had RING frames to finish)
    int avail = 0;
    S.getiv(S.q[s][k], RESULT_AVAILABLE, &avail);
    if (avail) {
      uint64_t ns = 0;
      S.get64(S.q[s][k], RESULT, &ns);
      S.sum[s] += ns / 1e6; S.n[s]++;
      if (S.n[s] >= 60) { S.avg[s] = (float)(S.sum[s] / S.n[s]); S.sum[s] = 0; S.n[s] = 0; }
    }
  }
  S.beginQ(TIME_ELAPSED, S.q[s][k]);
}

void end(int s) {
  if (!load()) return;
  S.endQ(TIME_ELAPSED);
  S.live[s][S.at[s]] = true;
  S.at[s] = (S.at[s] + 1) % RING;
}

float ms(int s) { return S.avg[s]; }

} // namespace ew::gpu
