#include <cstring>
#include "engine/app.h"
#include "engine/core/profiler.h"
#include "raylib.h"
#include "rlgl.h"
#include <cstdio>
#include <cstdlib>

namespace ew {

#ifdef _WIN32
extern "C" __declspec(dllimport) int __stdcall SetWindowPos(void* hwnd, void* after, int x, int y, int cx, int cy, unsigned flags);
#endif

App::App(int width, int height, const char* title, bool quiet, bool hidden) {
  unsigned flags = FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT;
  if (quiet || hidden) flags |= FLAG_WINDOW_UNFOCUSED | FLAG_WINDOW_HIDDEN;   // created unseen; shown below
  SetConfigFlags(flags);
  SetTraceLogLevel(LOG_WARNING);
  InitWindow(width, height, title);
  if (quiet && !hidden) {   // behind everything, without stealing focus, then shown there
#ifdef _WIN32
    SetWindowPos(GetWindowHandle(), (void*)1 /* HWND_BOTTOM */, 0, 0, 0, 0, 0x0001 | 0x0002 | 0x0010 /* NOSIZE NOMOVE NOACTIVATE */);
#endif
    ClearWindowState(FLAG_WINDOW_HIDDEN);
#ifdef _WIN32
    SetWindowPos(GetWindowHandle(), (void*)1, 0, 0, 0, 0, 0x0001 | 0x0002 | 0x0010);
#endif
  }
  SetWindowMinSize(960, 540);
  SetExitKey(KEY_NULL);   // Esc is a game key (menus), not "quit"
  // Drivers may ignore the vsync hint (forced off in the NVIDIA panel): cap to the refresh rate.
  int hz = GetMonitorRefreshRate(GetCurrentMonitor());
  SetTargetFPS(hz > 0 ? hz : 60);
}

App::~App() { CloseWindow(); }

void App::setFullscreen(bool on) {
  if (on == fs) return;
  ToggleBorderlessWindowed();   // borderless: instant alt-tab, no mode switch
  fs = on;
}

void App::run(Scene& scene) {
  scene.onEnter();
  auto& prof = Profiler::get();
  int frames = 0;
  // EW_FPS=1: uncapped, prints the average frame time every 2 s (benchmarking).
  const bool fpsLog = std::getenv("EW_FPS") != nullptr;
  if (fpsLog || turbo) { SetTargetFPS(0); ClearWindowState(FLAG_VSYNC_HINT); }
  double drawnT = -1;
  double fpsT = GetTime(); int fpsN = 0;
  while (!WindowShouldClose() && !quit) {
    prof.beginFrame();
    float realDt = GetFrameTime();
    if (realDt > 0.25f) realDt = 0.25f;   // debugger pause / window drag

    scene.frame(realDt);

    accumulator += (capturePath ? (float)SIM_DT : realDt) * timeScale;   // capture: one tick a frame (repeatable)
    int steps = 0;
    {
      EW_PROFILE(P_SIM, "sim");
      if (turbo) {   // as many ticks as fit in ~40 ms
        const double until = GetTime() + 0.04;
        do { scene.update(SIM_DT); simTime += SIM_DT; steps++; } while ((steps & 15) || GetTime() < until);
        accumulator = 0;
      } else {
        while (accumulator >= SIM_DT && steps < maxSteps) {
          scene.update(SIM_DT);
          simTime += SIM_DT; accumulator -= SIM_DT; steps++;
        }
        if (steps == maxSteps) accumulator = 0;   // drop the backlog instead of spiralling
      }
    }
    prof.simSteps = steps;

    BeginDrawing();
    if (turbo && GetTime() - drawnT < 0.5) { EndDrawing(); prof.endFrame(); continue; }   // turbo: the window only stays alive
    drawnT = GetTime();
    scene.render((float)(accumulator / SIM_DT));
    if (overlay) overlay();
    frames++;
    int more = -1;
    for (int k = 0; k < captureMoreN; k++) if (captureMore[k] == frames) more = k;
    if (capturePath && more >= 0) {   // an earlier frame of a series: saved, and on
      rlDrawRenderBatchActive();
      int w = GetRenderWidth(), h = GetRenderHeight();
      Image img = { rlReadScreenPixels(w, h), w, h, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
      ExportImage(img, TextFormat(capturePath, frames));
      UnloadImage(img);
    }
    if (capturePath && frames >= captureFrame) {
      // Read the real framebuffer (LoadImageFromScreen assumes DPI-scaled size and over-reads).
      rlDrawRenderBatchActive();
      int w = GetRenderWidth(), h = GetRenderHeight();
      Image img = { rlReadScreenPixels(w, h), w, h, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
      ExportImage(img, std::strstr(capturePath, "%d") ? TextFormat(capturePath, frames) : capturePath);
      UnloadImage(img);
      EndDrawing();
      break;
    }
    EndDrawing();
    prof.endFrame();
    if (fpsLog) fpsN++;
    if (fpsLog && GetTime() - fpsT > 2) { std::printf("fps %.0f  (%.2f ms)\n", fpsN / (GetTime() - fpsT), (GetTime() - fpsT) * 1000 / fpsN); std::fflush(stdout); fpsT = GetTime(); fpsN = 0; }
  }
}

} // namespace ew
