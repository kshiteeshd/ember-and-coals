#include "engine/render/grass.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>

namespace ew {

// Attributes: position = resting vertex, texcoord.x = t along the blade (0 root .. 1 tip),
// normal = (root.x, root.y, blade height), colour = gradient colour at that height.
static const char* VS = R"(
#version 330
in vec3 vertexPosition; in vec2 vertexTexCoord; in vec3 vertexNormal; in vec4 vertexColor;
uniform mat4 mvp; uniform float time; uniform float wind; uniform vec4 depthMap;
flat out vec4 fragColor; out float vT;   // flat: each blade segment is one tone (pixel-art banding)
float hash12(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * 0.1031); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.x + p3.y) * p3.z); }
float vnoise(vec2 p) {
  vec2 i = floor(p), f = fract(p); vec2 u = f * f * (3.0 - 2.0 * f);
  return mix(mix(hash12(i), hash12(i + vec2(1, 0)), u.x), mix(hash12(i + vec2(0, 1)), hash12(i + vec2(1, 1)), u.x), u.y) * 2.0 - 1.0;
}
void main() {
  float t = vertexTexCoord.x;
  vec2 root = vertexNormal.xy; float h = vertexNormal.z;
  // Gust fronts sweep diagonally across the field; noise breaks them into living ripples.
  float front = sin(dot(root, vec2(0.011, 0.005)) - time * 1.6) * 0.5 + 0.5;
  front = front * front * front;
  float n = vnoise(root * 0.018 + vec2(time * 0.55, time * 0.21)) * 0.5 + vnoise(root * 0.05 - vec2(time * 1.3, 0.0)) * 0.25;
  float bend = (0.2 + n + front * 1.0) * wind;
  vec3 p = vertexPosition;
  float k = t * t;
  p.x += bend * h * 0.5 * k;
  p.y += abs(bend) * h * 0.2 * k;        // bending shortens the blade
  // Sheen: tips catch the light as a gust front bends them (visible waves running through the field).
  fragColor = vec4(vertexColor.rgb * (1.0 + front * 0.28 * t * wind), vertexColor.a); vT = t;
  float dn = clamp((root.y * depthMap.x + depthMap.y - depthMap.z) / depthMap.w, 0.0005, 0.9995);
  gl_Position = mvp * vec4(p.xy, dn - 1.0, 1.0);
}
)";

static const char* FS_ALBEDO = R"(
#version 330
flat in vec4 fragColor; in float vT;
out vec4 finalColor;
void main() { finalColor = fragColor; }
)";

// Blades face the sky like the ground, tilting up toward the tip; low painted height so they
// never draw ink outlines (only real objects do).
static const char* FS_NORMAL = R"(
#version 330
flat in vec4 fragColor; in float vT;
out vec4 finalColor;
void main() {
  vec3 n = normalize(vec3(0.0, 0.62 + vT * 0.3, 0.78 - vT * 0.2));
  finalColor = vec4(n.xy * 0.5 + 0.5, (2.0 + vT * 5.0) / 255.0, 1.0);
}
)";

void GrassField::init() {
  shA = LoadShaderFromMemory(VS, FS_ALBEDO);
  shN = LoadShaderFromMemory(VS, FS_NORMAL);
}

void GrassField::unload() {
  for (auto& m : chunks) UnloadMesh(m);
  chunks.clear();
  count = 0;
}

void GrassField::shutdown() { unload(); UnloadShader(shA); UnloadShader(shN); }

static Color lerpC(Color a, Color b, float t, float k = 1) {
  auto L = [&](unsigned char x, unsigned char y) { return (unsigned char)std::clamp((x + (y - x) * t) * k, 0.0f, 255.0f); };
  return { L(a.r, b.r), L(a.g, b.g), L(a.b, b.b), 255 };
}

void GrassField::build(std::vector<Blade>& blades) {
  unload();
  std::sort(blades.begin(), blades.end(), [](const Blade& a, const Blade& b) { return a.root.y < b.root.y; });
  count = (int)blades.size();
  constexpr int VPB = 7, IPB = 15, PER_CHUNK = 65535 / VPB;
  for (int start = 0; start < count; start += PER_CHUNK) {
    int n = std::min(PER_CHUNK, count - start);
    Mesh m{};
    m.vertexCount = n * VPB;
    m.triangleCount = n * 5;
    m.vertices = (float*)MemAlloc(m.vertexCount * 3 * sizeof(float));
    m.texcoords = (float*)MemAlloc(m.vertexCount * 2 * sizeof(float));
    m.normals = (float*)MemAlloc(m.vertexCount * 3 * sizeof(float));
    m.colors = (unsigned char*)MemAlloc(m.vertexCount * 4);
    m.indices = (unsigned short*)MemAlloc(n * IPB * sizeof(unsigned short));
    for (int i = 0; i < n; i++) {
      const Blade& b = blades[start + i];
      int v0 = i * VPB;
      auto put = [&](int k, float x, float y, float t, Color c) {
        int v = v0 + k;
        m.vertices[v * 3] = x; m.vertices[v * 3 + 1] = y; m.vertices[v * 3 + 2] = 0;
        m.texcoords[v * 2] = t; m.texcoords[v * 2 + 1] = 0;
        m.normals[v * 3] = b.root.x; m.normals[v * 3 + 1] = b.root.y; m.normals[v * 3 + 2] = b.height;
        m.colors[v * 4] = c.r; m.colors[v * 4 + 1] = c.g; m.colors[v * 4 + 2] = c.b; m.colors[v * 4 + 3] = 255;
      };
      // Curved spine: x drifts into the lean with t^1.6, the width tapers to a point.
      const float ts[3] = { 0.0f, 0.38f, 0.72f };
      const float fold = b.lean >= 0 ? 0.82f : 1.0f, foldL = b.lean >= 0 ? 1.0f : 0.82f;   // shaded side
      for (int L = 0; L < 3; L++) {
        float t = ts[L], x = b.root.x + b.lean * std::pow(t, 1.6f), y = b.root.y - b.height * t;
        float hw = b.width * 0.5f * (1 - t * 0.82f);
        Color c = lerpC(b.base, b.tip, std::pow(t, 0.85f));
        put(L * 2, x - hw, y, t, lerpC(c, c, 0, foldL));
        put(L * 2 + 1, x + hw, y, t, lerpC(c, c, 0, fold));
      }
      put(6, b.root.x + b.lean, b.root.y - b.height, 1, b.tip);
      const unsigned short idx[IPB] = { 0, 1, 3, 0, 3, 2, 2, 3, 5, 2, 5, 4, 4, 5, 6 };
      for (int k = 0; k < IPB; k++) m.indices[i * IPB + k] = (unsigned short)(v0 + idx[k]);
    }
    UploadMesh(&m, false);
    chunks.push_back(m);
  }
}

void GrassField::draw(bool normalPass, float time, float wind, Vector4 depthMap) const {
  if (chunks.empty()) return;
  Shader sh = normalPass ? shN : shA;
  SetShaderValue(sh, GetShaderLocation(sh, "time"), &time, SHADER_UNIFORM_FLOAT);
  SetShaderValue(sh, GetShaderLocation(sh, "wind"), &wind, SHADER_UNIFORM_FLOAT);
  SetShaderValue(sh, GetShaderLocation(sh, "depthMap"), &depthMap, SHADER_UNIFORM_VEC4);
  Material mat = LoadMaterialDefault();
  mat.shader = sh;
  rlDrawRenderBatchActive();
  rlDisableBackfaceCulling();
  for (const Mesh& m : chunks) DrawMesh(m, mat, MatrixIdentity());
  rlEnableBackfaceCulling();
  MemFree(mat.maps);
}

} // namespace ew
