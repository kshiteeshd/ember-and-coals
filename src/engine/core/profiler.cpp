#include "engine/core/profiler.h"
#include "raylib.h"

namespace ew {

Profiler& Profiler::get() { static Profiler p; return p; }
double Profiler::now() const { return GetTime() * 1000.0; }

void Profiler::beginFrame() {
  frameStart = now();
  simSteps = 0; drawCalls = 0;
  for (auto& s : scopes) s.acc = 0;
}

void Profiler::endFrame() {
  double ms = now() - frameStart;
  frameMs[head] = (float)ms; head = (head + 1) % HISTORY;
  avgFrameMs = avgFrameMs * 0.95 + ms * 0.05;
  for (auto& s : scopes) { s.last = s.acc; s.avg = s.avg * 0.95 + s.acc * 0.05; }
}

} // namespace ew
