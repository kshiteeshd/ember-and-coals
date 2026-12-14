#include "engine/render/tufts.h"
#include "engine/render/atlas.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace ew {

// Attributes: position = quad corner (world), texcoord = uv of frame 0, normal = (root.x, root.y,
// u step per frame), colour = tint (rgb) + frame count (alpha byte).
static const char* VS_HEAD = R"(
#version 330
in vec3 vertexPosition; in vec2 vertexTexCoord; in vec3 vertexNormal; in vec4 vertexColor;
uniform mat4 mvp; uniform float time; uniform float wind; uniform vec4 depthMap;
uniform vec4 push[16]; uniform int pushCount;   // things pressing the grass: (x, y, radius, strength)
out vec2 fragTexCoord; out vec4 fragColor;
float hash12(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * 0.1031); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.x + p3.y) * p3.z); }
float vnoise(vec2 p) {
  vec2 i = floor(p), f = fract(p); vec2 u = f * f * (3.0 - 2.0 * f);
  return mix(mix(hash12(i), hash12(i + vec2(1, 0)), u.x), mix(hash12(i + vec2(0, 1)), hash12(i + vec2(1, 1)), u.x), u.y) * 2.0 - 1.0;
}
float depthOf(float y) { return clamp((y * depthMap.x + depthMap.y - depthMap.z) / depthMap.w, 0.0005, 0.9995) - 1.0; }
vec2 frameUV(vec2 root) {
  // Same wind field as the blade grass: noise + diagonal gust fronts.
  float front = sin(dot(root, vec2(0.011, 0.005)) - time * 1.6) * 0.5 + 0.5;
  front = front * front * front;
  float n = vnoise(root * 0.018 + vec2(time * 0.55, time * 0.21)) * 0.5 + vnoise(root * 0.05 - vec2(time * 1.3, 0.0)) * 0.25;
  float bend = (0.2 + n + front * 1.0) * wind;
  float lean = clamp(bend * 1.1 - 0.55, -1.0, 1.0);
  for (int k = 0; k < 16; k++) {            // part around anything pressing through: lean away from it
    if (k >= pushCount) break;
    vec2 d = root - push[k].xy; d.y *= 1.45;
    float f = (1.0 - smoothstep(push[k].z * 0.3, push[k].z, length(d))) * push[k].w;
    lean = clamp(lean + sign(d.x + 0.01) * f * 2.0, -1.0, 1.0);
  }
  float nf = floor(vertexColor.a * 255.0 + 0.5);
  float fr = floor((lean * 0.5 + 0.5) * (nf - 1.0) + 0.5);
  return vertexTexCoord + vec2(fr * vertexNormal.z, 0.0);
}
)";

static const char* VS_MAIN = R"(
void main() {
  vec2 root = vertexNormal.xy;
  fragTexCoord = frameUV(root); fragColor = vec4(vertexColor.rgb, 1.0);
  gl_Position = mvp * vec4(vertexPosition.xy, depthOf(root.y), 1.0);
}
)";

// Shadow: the part above the root is laid on the ground along the sun's shadow vector; each
// pixel carries the ground depth it lands on (+ tolerance), like the sprite shadows.
static const char* VS_SHADOW = R"(
uniform vec2 sunShadow; uniform float tol;
void main() {
  vec2 root = vertexNormal.xy;
  fragTexCoord = frameUV(root); fragColor = vec4(1.0);
  float above = root.y - vertexPosition.y;
  vec2 p = vec2(vertexPosition.x + sunShadow.x * above, root.y + sunShadow.y * above);
  gl_Position = mvp * vec4(p, min(depthOf(p.y + tol), 0.0), 1.0);
}
)";

static const char* FS_ALBEDO = R"(
#version 330
in vec2 fragTexCoord; in vec4 fragColor;
uniform sampler2D texture0;
out vec4 finalColor;
void main() { vec4 c = texture(texture0, fragTexCoord); if (c.a < 0.5) discard; finalColor = vec4(c.rgb * fragColor.rgb, 1.0); }
)";
static const char* FS_NORMAL = R"(
#version 330
in vec2 fragTexCoord; in vec4 fragColor;
uniform sampler2D texture0;
out vec4 finalColor;
void main() { vec4 c = texture(texture0, fragTexCoord); if (c.a < 0.5) discard; finalColor = vec4(c.rgb, 1.0); }
)";
static const char* FS_SHADOW = R"(
#version 330
in vec2 fragTexCoord; in vec4 fragColor;
uniform sampler2D texture0; uniform float alpha;
out vec4 finalColor;
void main() { if (texture(texture0, fragTexCoord).a < 0.5) discard; finalColor = vec4(vec3(1.0 - alpha), 1.0); }
)";

void TuftField::init() {
  std::string head = VS_HEAD;
  shA = LoadShaderFromMemory((head + VS_MAIN).c_str(), FS_ALBEDO);
  shN = LoadShaderFromMemory((head + VS_MAIN).c_str(), FS_NORMAL);
  shS = LoadShaderFromMemory((head + VS_SHADOW).c_str(), FS_SHADOW);
}

void TuftField::unload() {
  for (auto& m : chunks) UnloadMesh(m);
  chunks.clear();
  count = 0;
}

void TuftField::shutdown() { unload(); UnloadShader(shA); UnloadShader(shN); UnloadShader(shS); }

void TuftField::build(const std::vector<TuftInst>& in, const Atlas& atlas, int frames) {
  unload();
  std::vector<TuftInst> tufts = in;
  std::sort(tufts.begin(), tufts.end(), [](const TuftInst& a, const TuftInst& b) { return a.root.y < b.root.y; });
  count = (int)tufts.size();
  constexpr int PER_CHUNK = 65535 / 4;
  for (int start = 0; start < count; start += PER_CHUNK) {
    int n = std::min(PER_CHUNK, count - start);
    Mesh m{};
    m.vertexCount = n * 4;
    m.triangleCount = n * 2;
    m.vertices = (float*)MemAlloc(m.vertexCount * 3 * sizeof(float));
    m.texcoords = (float*)MemAlloc(m.vertexCount * 2 * sizeof(float));
    m.normals = (float*)MemAlloc(m.vertexCount * 3 * sizeof(float));
    m.colors = (unsigned char*)MemAlloc(m.vertexCount * 4);
    m.indices = (unsigned short*)MemAlloc(n * 6 * sizeof(unsigned short));
    for (int i = 0; i < n; i++) {
      const TuftInst& t = tufts[start + i];
      const Sprite& s = atlas[t.sprite];
      float fw = s.src.width / frames, fh = s.src.height, tx = s.texel;
      // Snap to the texel grid so the pixels line up with the art-pixel buffer.
      float x0 = std::round((t.root.x - s.pivot.x * tx) / tx) * tx, y0 = std::round((t.root.y - s.pivot.y * tx) / tx) * tx;
      float x1 = x0 + fw * tx, y1 = y0 + fh * tx;
      float u0 = s.src.x / Atlas::SIZE, u1 = (s.src.x + fw) / Atlas::SIZE, v0 = s.src.y / Atlas::SIZE, v1 = (s.src.y + fh) / Atlas::SIZE;
      if (t.flip) std::swap(u0, u1);
      float step = fw / Atlas::SIZE;
      const float P[4][4] = { { x0, y0, u0, v0 }, { x0, y1, u0, v1 }, { x1, y1, u1, v1 }, { x1, y0, u1, v0 } };
      for (int k = 0; k < 4; k++) {
        int v = i * 4 + k;
        m.vertices[v * 3] = P[k][0]; m.vertices[v * 3 + 1] = P[k][1]; m.vertices[v * 3 + 2] = 0;
        m.texcoords[v * 2] = P[k][2]; m.texcoords[v * 2 + 1] = P[k][3];
        m.normals[v * 3] = t.root.x; m.normals[v * 3 + 1] = t.root.y; m.normals[v * 3 + 2] = step;
        m.colors[v * 4] = t.tint.r; m.colors[v * 4 + 1] = t.tint.g; m.colors[v * 4 + 2] = t.tint.b; m.colors[v * 4 + 3] = (unsigned char)frames;
      }
      const unsigned short idx[6] = { 0, 1, 2, 0, 2, 3 };
      for (int k = 0; k < 6; k++) m.indices[i * 6 + k] = (unsigned short)(i * 4 + idx[k]);
    }
    UploadMesh(&m, false);
    chunks.push_back(m);
  }
}

static void drawWith(const std::vector<Mesh>& chunks, Shader sh, Texture2D tex) {
  Material mat = LoadMaterialDefault();
  mat.shader = sh;
  mat.maps[MATERIAL_MAP_DIFFUSE].texture = tex;
  rlDrawRenderBatchActive();
  rlDisableBackfaceCulling();
  for (const Mesh& m : chunks) DrawMesh(m, mat, MatrixIdentity());
  rlEnableBackfaceCulling();
  MemFree(mat.maps);
}

void TuftField::draw(bool normalPass, float time, float wind, Vector4 depthMap, Texture2D tex) const {
  if (chunks.empty()) return;
  Shader sh = normalPass ? shN : shA;
  SetShaderValue(sh, GetShaderLocation(sh, "pushCount"), &pushCount, SHADER_UNIFORM_INT);
  if (pushCount > 0) SetShaderValueV(sh, GetShaderLocation(sh, "push"), push, SHADER_UNIFORM_VEC4, pushCount);
  SetShaderValue(sh, GetShaderLocation(sh, "time"), &time, SHADER_UNIFORM_FLOAT);
  SetShaderValue(sh, GetShaderLocation(sh, "wind"), &wind, SHADER_UNIFORM_FLOAT);
  SetShaderValue(sh, GetShaderLocation(sh, "depthMap"), &depthMap, SHADER_UNIFORM_VEC4);
  drawWith(chunks, sh, tex);
}

void TuftField::drawShadow(float time, float wind, Vector4 depthMap, Vector2 sunShadow, float alpha, float tol, Texture2D tex) const {
  if (chunks.empty()) return;
  Shader sh = shS;
  SetShaderValue(sh, GetShaderLocation(sh, "pushCount"), &pushCount, SHADER_UNIFORM_INT);
  if (pushCount > 0) SetShaderValueV(sh, GetShaderLocation(sh, "push"), push, SHADER_UNIFORM_VEC4, pushCount);
  SetShaderValue(sh, GetShaderLocation(sh, "time"), &time, SHADER_UNIFORM_FLOAT);
  SetShaderValue(sh, GetShaderLocation(sh, "wind"), &wind, SHADER_UNIFORM_FLOAT);
  SetShaderValue(sh, GetShaderLocation(sh, "depthMap"), &depthMap, SHADER_UNIFORM_VEC4);
  SetShaderValue(sh, GetShaderLocation(sh, "sunShadow"), &sunShadow, SHADER_UNIFORM_VEC2);
  SetShaderValue(sh, GetShaderLocation(sh, "alpha"), &alpha, SHADER_UNIFORM_FLOAT);
  SetShaderValue(sh, GetShaderLocation(sh, "tol"), &tol, SHADER_UNIFORM_FLOAT);
  drawWith(chunks, sh, tex);
}

} // namespace ew
