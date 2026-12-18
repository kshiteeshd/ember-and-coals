#include "engine/render/meadow.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace ew {

namespace {

const char* VS = R"(
#version 330
in vec3 vertexPosition;
uniform mat4 mvp;
out vec2 wp;
void main() { wp = vertexPosition.xy; gl_Position = mvp * vec4(vertexPosition.xy, -0.5, 1.0); }
)";

// Shared by the clump pass and the volume pass.
const char* FS_COMMON = R"(
#version 330
in vec2 wp;
uniform float PX;                 // world px per art px
uniform vec4 sA[32];              // hMin, hMax, spread, lean   (art px)
uniform vec4 sB[32];              // bias (art px), spacing, flower chance, tip light
uniform vec4 sC[32];              // base rgb, custom colours?
uniform vec4 sD[32];              // tip rgb, base width (art px)
uniform vec4 sE[32];              // blades per clump (min, max)
uniform vec2 gridOff, gridSize;   // the clump grid: cell (i, j) is texel (i, j) + gridOff
vec4 h42(vec2 p) {
  vec4 p4 = fract(vec4(p.xyxy) * vec4(0.1031, 0.1030, 0.0973, 0.1099));
  p4 += dot(p4, p4.wzxy + 33.33);
  return fract((p4.xxyz + p4.yzzw) * p4.zywx);
}
float h12(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * 0.1031); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.x + p3.y) * p3.z); }
float vn(vec2 p) {
  vec2 i = floor(p), f = fract(p); vec2 u = f * f * (3.0 - 2.0 * f);
  return mix(mix(h12(i), h12(i + vec2(1, 0)), u.x), mix(h12(i + vec2(0, 1)), h12(i + vec2(1, 1)), u.x), u.y) * 2.0 - 1.0;
}
const float CX = 7.0, CY = 4.0;   // clump cell (art px)
const float MAXK = 26.0;          // the tallest blade (art px)
const float REACH = 14.0;         // furthest a blade's tip strays sideways from its clump
)";

// ---- Pass 1, once per clump per frame (a tiny float texture): where the clump stands, how tall,
// how far the wind and anything walking through sway it.
//   A = (root x, root y, height (<= 0: no clump), sway)     B = (style + 32 * blades, press, gust, shade)
const char* FS_CLUMP = R"(
uniform sampler2D field;          // art px: r = grass amount, g = style, b = meadow swell
uniform vec2 fieldSize;
uniform float time, wind, density, sizeK;
uniform vec4 push[16]; uniform int pushCount;
layout(location = 0) out vec4 oA;
layout(location = 1) out vec4 oB;
void main() {
  vec2 cell = floor(gl_FragCoord.xy) - gridOff;
  vec4 r = h42(cell + 17.0);
  vec2 root = (cell + vec2(0.1, 0.15) + r.xy * vec2(0.8, 0.7)) * vec2(CX, CY);
  oA = vec4(root, -1.0, 0.0); oB = vec4(0.0);
  if (root.x < 0.0 || root.y < 0.0 || root.x >= fieldSize.x || root.y >= fieldSize.y) return;
  vec4 f = texelFetch(field, ivec2(root), 0);
  int st = int(f.g * 255.0 + 0.5) % 32;   // (the tier of raised ground rides in the high bits)
  int crop = int(sE[st].z + 0.5);
  if (crop >= 6) {   // a farm field: planted in straight rows (furrows between), each plant on its row
    float every = crop == 8 ? 3.0 : crop == 7 ? 3.0 : 2.0;              // maize and cane: wide rows; wheat and rice: close
    if (mod(cell.y, every) > 0.5) return;
    if (crop == 9 && mod(cell.x, 2.0) > 0.5) return;                    // rice: hills in a grid
    root = (cell + vec2(0.5 + (r.x - 0.5) * 0.25, 0.5)) * vec2(CX, CY);
    f = texelFetch(field, ivec2(root), 0);
    if (int(f.g * 255.0 + 0.5) % 32 != st || f.r < 0.55) return;      // the field's edge: a clean margin (the bund, the headland)
  }
  if (r.z > f.r * density / max(sB[st].y, 1.0)) return;
  float H = (3.5 + mix(sA[st].x, sA[st].y, r.w) * sizeK) * (0.8 + 0.4 * f.b) * mix(0.55, 1.0, smoothstep(0.45, 0.95, f.r));   // even a lawn reads as tufts
  // wind, non-uniform: calm and windy patches drift over the land; gust fronts roll through at
  // irregular spacing and strength (each its own); small eddies swirl the grass both ways.
  vec2 rw = root * PX;
  float calm = smoothstep(-0.45, 0.55, vn(rw * 0.0032 + vec2(time * 0.045, -time * 0.028)));
  float ph = dot(rw, vec2(0.0095, 0.0042)) - time * 1.5 + vn(rw * 0.0045 + vec2(time * 0.07, 0.0)) * 2.4;   // the fronts' line wavers
  float gustId = floor(ph / 6.2832);
  float front = pow(sin(ph) * 0.5 + 0.5, 4.0) * (0.45 + 0.9 * (vn(vec2(gustId * 1.73, rw.y * 0.0035 + gustId)) * 0.5 + 0.5));
  float n = vn(rw * 0.018 + vec2(time * 0.55, time * 0.21)) * 0.5 + vn(rw * 0.05 - vec2(time * 1.3, 0.0)) * 0.25;
  float eddy = vn(rw * 0.03 + vec2(time * 0.9, -time * 0.45)) * 0.5 + vn(rw * 0.085 - vec2(time * 0.3, time * 1.6)) * 0.25;
  float bend = ((0.22 + n * 0.8) * (0.3 + 0.7 * calm) + front * 1.15 * (0.4 + 0.6 * calm) + eddy * (0.35 + 0.5 * calm)) * wind;
  // anything walking through parts the clump (and presses it lower)
  float pushX = 0.0, press = 0.0;
  for (int q = 0; q < 16; q++) {
    if (q >= pushCount) break;
    vec2 d = rw - push[q].xy; d.y *= 1.45;
    float pf = (1.0 - smoothstep(push[q].z * 0.3, push[q].z, length(d))) * push[q].w;
    pushX += sign(d.x + 0.01) * pf; press = max(press, pf);
  }
  pushX = clamp(pushX, -1.0, 1.0);
  float nb = floor(mix(sE[st].x, sE[st].y + 0.99, fract(r.z * 7.13 + r.w * 3.1)));
  oA = vec4(root, H * (1.0 - 0.45 * press), bend * 0.32 + pushX * 0.9);
  oB = vec4(float(st) + 32.0 * nb, press, front, r.w);
}
)";

// ---- Pass 2, per art pixel: the front-most blade reaching up through it.
const char* FS_VOLUME = R"(
uniform sampler2D clumpA, clumpB;
uniform sampler2D ground;         // the painted ground (mipmapped): the grass takes its colour
uniform sampler2D field;          // a = grove shade (1 open, darker under crowded canopies), g = style + 32 x tier
uniform vec3 tierLift;
uniform vec2 worldSize;
uniform vec3 hi; uniform vec3 fl[4];
uniform float wind, sunX;
layout(location = 0) out vec4 outCol;
layout(location = 1) out vec4 outInfo;
void main() {
  vec2 P = floor(wp / PX);
  vec2 pc = P + 0.5;
  int j0 = int(floor((pc.y - 3.0) / CY)), j1 = int(floor((pc.y + MAXK) / CY));
  int i0 = int(floor((pc.x - REACH) / CX)), i1 = int(floor((pc.x + REACH) / CX));
  ivec2 go = ivec2(gridOff), gs = ivec2(gridSize);
  bool hit = false;
  float bestKey = -1e9, bT = 0.0, bK = 0.0, bSide = 0.0;
  vec4 bA = vec4(0), bB = vec4(0); vec2 bCell = vec2(0); bool bCentre = false;
  float bHead = 0.0, bHeadY = 0.0, bSeed = 0.0;
  float ao = 0.0;
  // Rows nearest the camera first (a lower root stands in front): the first row with a hit wins.
  for (int j = j1; j >= j0; j--) {
    if (hit) break;
    for (int i = i0; i <= i1; i++) {
      ivec2 ct = ivec2(i, j) + go;
      if (ct.x < 0 || ct.y < 0 || ct.x >= gs.x || ct.y >= gs.y) continue;
      vec4 a = texelFetch(clumpA, ct, 0);
      if (a.z <= 0.0) continue;
      float k = a.y - pc.y, dx0 = pc.x - a.x;   // how far above the root, and beside it
      if (k < -3.0 || k > a.z + 2.2) continue;
      vec4 b = texelFetch(clumpB, ct, 0);
      int st = int(mod(b.x, 32.0));
      if (k < 1.5) {   // the ground darkens softly round the clump's foot
        vec2 d = vec2(dx0 / (sA[st].z + 3.0), k / 2.2);
        ao = max(ao, (1.0 - dot(d, d)) * min(1.0, a.z / 9.0));
      }
      if (k < 0.0) continue;
      // the clump's widest reach at this height (fan, lean, wind): most clumps stop here
      float reach = sA[st].z * 0.65 + 0.7 + sA[st].w * 1.2 + abs(sB[st].x) + sD[st].w + abs(a.w) * k * k / (0.55 * a.z) + 1.0;
      if (abs(dx0) > reach) continue;
      int nb = int(b.x / 32.0);
      vec2 cell = vec2(i, j);
      for (int q = 0; q < 9; q++) {
        if (q >= nb) break;
        vec4 bh = h42(cell * 13.7 + float(q) * 1.618);
        float fan = nb > 1 ? float(q) / float(nb - 1) * 2.0 - 1.0 : 0.0;   // -1..1 across the clump
        float bH = a.z * (1.0 - 0.3 * fan * fan) * (0.84 + 0.16 * bh.x);
        float t = k / bH;
        // a flower field: most blades carry a head (tulip cup, sunflower disc, poppy) round the tip
        int sp = int(sE[st].z + 0.5);
         bool bloom = ((sp > 0 && sp != 3 && sp < 6) || sp == 10 || sp == 12) && bh.x > (sp == 2 ? 0.0 : sp == 5 ? 0.88 : sp == 12 ? 0.72 : 0.3);   // prairie: a few seed heads; alpine: a scatter of flowers
         float hUp = sp == 2 ? 1.9 : sp == 1 ? 0.9 : sp >= 10 ? 0.6 : 0.8, hDown = sp == 2 ? 1.4 : sp == 1 ? 1.7 : sp == 10 ? 1.8 : 0.7, hR = sp == 2 ? 2.0 : sp == 1 ? 1.3 : sp == 10 ? 1.1 : sp == 12 ? 1.0 : 1.4;
        bool inHead = bloom && k > bH - hDown && k < bH + hUp;
        if (t > 1.0 && !inHead) continue;
        t = min(t, 1.0);
        float ox = fan * sA[st].z * 0.65 + (bh.y - 0.5) * 1.4;
        float lean = fan * sA[st].w * (0.6 + 0.6 * bh.z) + sB[st].x;
        float x = a.x + ox + lean * t * sqrt(t) + a.w * bH * t * t;
        float w = mix(sD[st].w, 0.75, t);
        float dx = pc.x - x;
        bool onHead = inHead && abs(dx) < hR;
        if (abs(dx) < w * 0.5 + 0.2 || onHead) {
          float key = a.y + bh.w * 0.01 + (onHead ? 0.005 : 0.0);   // within a clump, a random blade order (heads in front of stems)
          if (key > bestKey) { hit = true; bestKey = key; bT = t; bK = k; bSide = dx; bA = a; bB = b; bCell = cell; bCentre = q == nb / 2; bHead = onHead ? 1.0 : 0.0; bHeadY = k - bH; bSeed = bh.z; }
        }
      }
    }
  }
  if (!hit) {
    vec4 fp = texelFetch(field, ivec2(pc), 0);
    int fst = int(fp.g * 255.0 + 0.5) % 32;
    if (int(sE[fst].z + 0.5) == 9 && fp.r > 0.62) {   // a rice paddy: standing water between the hills (the bund stays dry)
      vec3 sky = mix(vec3(0.62, 0.72, 0.74), vec3(0.78, 0.84, 0.82), vn(pc * 0.08 + vec2(wind * 0.2, 0.0)) * 0.5 + 0.5);
      outCol = vec4(mix(sky, vec3(0.45, 0.52, 0.42), ao * 0.6), 1.0);
      outInfo = vec4(1.0, 0.0, 0.0, 0.5);
      return;
    }
    outCol = vec4(0.0, 0.0, 0.0, clamp(ao, 0.0, 1.0));
    outInfo = vec4(0.0, 0.0, 0.0, ao > 0.02 ? 0.5 : 0.0);
    return;
  }
  // Colour: the ground's own tone under the clump (blurred: gradual, never speckled), root darker,
  // tip lighter, in soft bands.
  int st = int(mod(bB.x, 32.0));
  vec3 g = textureLod(ground, bA.xy * PX / worldSize, 4.0).rgb;
  // Serene: every grass is the ground's own colour, the blade only a breath darker at the root and
  // lighter at the tip (style colours are ignored; flowers keep theirs, below).
  vec3 base = g * 0.965;
  vec3 tip = mix(g * 1.035, hi, sB[st].w * 0.04);
  int crop = int(sE[st].z + 0.5);
  if (crop >= 6 && crop <= 9) { base = sC[st].rgb; tip = sD[st].rgb; }   // crops keep their own colour (like the flowers)
  float shade = (bB.w - 0.5) * 0.7;
  float tq = clamp(floor(bT * 4.0 + 0.35 + shade) / 4.0, 0.0, 1.0);
  vec3 c = mix(base, tip, pow(tq, 0.9));
  vec4 fv = texelFetch(field, ivec2(bA.xy), 0);
  float grove = fv.a;
  c *= mix(vec3(0.80, 0.82, 0.86), vec3(1.0), grove);  // shade under a grove: a little darker and cooler
  float tier = floor((fv.g * 255.0 + 0.5) / 32.0);
  c *= 1.0 + tier * tierLift;                          // raised ground: its grass lighter and drier
  if (bSide * sunX > 0.25 && grove > 0.8) c *= 1.015;  // the sun-facing edge (not in shade)
  c *= 1.0 + bB.z * 0.035 * tq * wind;             // a gust's crest catches the light: barely
  vec4 r = h42(bCell + 17.0);
  if (bCentre && bT > 0.84 && fract(r.x * 91.7 + r.y * 13.1) < sB[st].z)   // a flower on the tallest blade
    c = fl[int(fract(r.z * 37.3) * 3.99)];
  int sp = int(sE[st].z + 0.5);
  if (sp == 6 && bT > 0.72) c = mix(vec3(0.86, 0.72, 0.40), vec3(0.95, 0.84, 0.52), mod(floor(bK), 2.0));   // wheat: the ear, banded grain
  if (sp == 7) {                                                                                               // maize
    if (bT > 0.93 && bCentre) c = vec3(0.86, 0.76, 0.52);                                                     // the tassel
    else if (bCentre && bT > 0.45 && bT < 0.6 && bSide * (fract(bSeed * 5.3) - 0.5) > 0.0) c = vec3(0.80, 0.78, 0.46);   // a cob in its husk
  }
  if (sp == 8 && mod(floor(bK), 5.0) < 0.5 && bT < 0.7) c *= vec3(0.78, 0.7, 0.8);                           // sugarcane: the joints, a bloom of purple
  if (sp == 11 && bT > 0.35) {                     // heather: a soft mauve haze over the upper stems, close to the ground's tone
    c = mix(g, vec3(0.66, 0.50, 0.64), 0.45 + 0.2 * bT) * (0.94 + 0.08 * bT);
  }
  if (sp == 3 && bT > 0.55) {                      // lavender: purple spikes, banded florets
    float band = mod(floor(bK), 2.0);
    c = mix(vec3(0.56, 0.44, 0.78), vec3(0.42, 0.32, 0.66), band) * (0.9 + 0.2 * bT);
  }
  if (bHead > 0.5) {
    float u = bSide, v = bHeadY;                   // pixel offset from the blade's tip
    if (sp == 1) {                                 // tulip: a cup, lit at the rim, a dark split down the middle
      vec3 TC[4] = vec3[4](vec3(0.86, 0.2, 0.22), vec3(0.97, 0.78, 0.24), vec3(0.96, 0.58, 0.68), vec3(0.97, 0.94, 0.86));
      vec3 tc = TC[int(fract(bSeed * 7.31 + r.w * 3.7) * 3.99)];
      c = v > 0.0 ? tc * 1.08 : tc * (0.78 + 0.1 * (v + 1.7));
      if (abs(u) < 0.45 && v > -0.6) c *= 0.82;
    } else if (sp == 2) {                          // sunflower: a brown disc ringed with petals
      float d = length(vec2(u, (v - 0.25) * 1.15));
      c = d < 0.95 ? vec3(0.36, 0.22, 0.1) * (1.0 + 0.2 * step(0.5, fract(u * 1.7 + v))) : (d < 1.6 ? vec3(0.99, 0.8, 0.18) : vec3(0.9, 0.62, 0.12));
     } else if (sp == 4) {                          // poppy: red petals, a dark eye
       c = abs(u) < 0.35 && abs(v) < 0.35 ? vec3(0.42, 0.1, 0.1) : vec3(0.88, 0.2, 0.14) * (v > 0.0 ? 1.06 : 0.92);   // a soft deep-red eye (no speckle)
     } else if (sp == 10) {                         // bluebell: a nodding bell, the lip lit
       c = mix(vec3(0.33, 0.36, 0.78), vec3(0.50, 0.52, 0.92), clamp(-v * 0.4 + 0.3, 0.0, 1.0));
     } else if (sp == 12) {                         // alpine: edelweiss white, gentian blue, a yellow saxifrage
       vec3 AC[3] = vec3[3](vec3(0.95, 0.94, 0.88), vec3(0.26, 0.42, 0.86), vec3(0.96, 0.82, 0.30));
       c = AC[int(fract(bSeed * 5.17 + r.w * 2.3) * 2.99)] * (v > 0.0 ? 1.04 : 0.9);
     } else if (sp == 5) {                          // prairie seed head: a small warm, branched plume
       c = mix(g * 1.06, abs(u) < 0.4 ? vec3(0.88, 0.76, 0.42) : vec3(0.76, 0.62, 0.31), 0.3);   // close to the ground's colour
     }
  }
  outCol = vec4(c, 1.0);
  outInfo = vec4(bT, bK / 40.0, bSide > 0.0 ? 1.0 : 0.0, 1.0);
}
)";

// ---- Composite into the albedo / normal targets: blades carry their root's depth.
const char* FS_HEAD = R"(
#version 330
in vec2 wp;
uniform sampler2D meadowCol, meadowInfo;
uniform mat4 mvp;
uniform vec4 depthMap;
uniform float PX;
out vec4 finalColor;
float depthAt(float y) {
  float dn = clamp((y * depthMap.x + depthMap.y - depthMap.z) / depthMap.w, 0.0005, 0.9995);
  vec4 c = mvp * vec4(wp.x, y, dn - 1.0, 1.0);
  return c.z / c.w * 0.5 + 0.5;
}
)";
const char* FS_ALBEDO = R"(
void main() {
  ivec2 at = ivec2(gl_FragCoord.xy);
  vec4 info = texelFetch(meadowInfo, at, 0);
  if (info.a < 0.25) discard;
  vec4 c = texelFetch(meadowCol, at, 0);
  float py = (floor(wp.y / PX) + 0.5) * PX;
  if (info.a < 0.75 && info.r > 0.5) {   // paddy water
    finalColor = vec4(c.rgb, 0.82);
    gl_FragDepth = depthAt(py);
    return;
  }
  if (info.a < 0.75) {   // contact shade on the ground
    finalColor = vec4(0.06, 0.08, 0.04, c.a * 0.28);
    gl_FragDepth = depthAt(py);
    return;
  }
  finalColor = vec4(c.rgb, 1.0);
  gl_FragDepth = depthAt(py + info.g * 40.0 * PX);
}
)";
// Blades face the sky like the ground, tilting up toward the tip and a little to either side;
// a low painted height so they never draw ink outlines.
const char* FS_NORMAL = R"(
void main() {
  ivec2 at = ivec2(gl_FragCoord.xy);
  vec4 info = texelFetch(meadowInfo, at, 0);
  if (info.a < 0.75) discard;
  float t = info.r, side = info.b * 2.0 - 1.0;
  vec3 n = normalize(vec3(side * 0.22, 0.6 + t * 0.3, 0.78 - t * 0.2));
  float py = (floor(wp.y / PX) + 0.5) * PX;
  finalColor = vec4(n.xy * 0.5 + 0.5, (2.0 + t * 5.0) / 255.0, 1.0);
  gl_FragDepth = depthAt(py + info.g * 40.0 * PX);
}
)";

Vector3 v3(Color c) { return { c.r / 255.0f, c.g / 255.0f, c.b / 255.0f }; }

void quad(Rectangle r) {
  rlBegin(RL_QUADS);
  rlColor4ub(255, 255, 255, 255);
  rlVertex3f(r.x, r.y, 0); rlVertex3f(r.x, r.y + r.height, 0);
  rlVertex3f(r.x + r.width, r.y + r.height, 0); rlVertex3f(r.x + r.width, r.y, 0);
  rlEnd();
}

} // namespace

void MeadowField::init() {
  if (const char* k = std::getenv("EW_GRASS_SIZE")) sizeK = (float)std::atof(k);   // tuning
  shClump = LoadShaderFromMemory(VS, (std::string(FS_COMMON) + FS_CLUMP).c_str());
  shVol = LoadShaderFromMemory(VS, (std::string(FS_COMMON) + FS_VOLUME).c_str());
  shAlb = LoadShaderFromMemory(VS, (std::string(FS_HEAD) + FS_ALBEDO).c_str());
  shNrm = LoadShaderFromMemory(VS, (std::string(FS_HEAD) + FS_NORMAL).c_str());
}

void MeadowField::unload() {
  if (fieldTex.id) UnloadTexture(fieldTex);
  fieldTex = {};
}

void MeadowField::shutdown() {
  unload();
  if (fbo) { rlUnloadFramebuffer(fbo); rlUnloadTexture(colTex.id); rlUnloadTexture(infoTex.id); fbo = 0; }
  if (cfbo) { rlUnloadFramebuffer(cfbo); rlUnloadTexture(clumpA.id); rlUnloadTexture(clumpB.id); cfbo = 0; }
  UnloadShader(shClump); UnloadShader(shVol); UnloadShader(shAlb); UnloadShader(shNrm);
}

void MeadowField::build(const Image& field, float artPx, const std::vector<MeadowStyle>& styles, Color grassHi, const Color flowers[4]) {
  unload();
  fieldTex = LoadTextureFromImage(field);
  SetTextureFilter(fieldTex, TEXTURE_FILTER_POINT);
  px = artPx;
  nStyles = std::min((int)styles.size(), MAX_STYLES);
  for (int i = 0; i < nStyles; i++) {
    const MeadowStyle& s = styles[i];
    sA[i] = { s.hMin / px, s.hMax / px, s.spread / px, s.lean / px };
    sB[i] = { s.bias / px, s.spacing, s.flower, s.tipLight };
    Vector3 b = v3(s.base), t = v3(s.tip);
    sC[i] = { b.x, b.y, b.z, s.custom ? 1.0f : 0.0f };
    sD[i] = { t.x, t.y, t.z, std::max(1.7f, s.width / px * 1.1f) };
    sE[i] = { (float)s.perClump[0], (float)s.perClump[1], (float)s.species, 0 };
  }
  hi = v3(grassHi);
  for (int i = 0; i < 4; i++) fl[i] = v3(flowers[i]);
}

void MeadowField::ensureTargets(int w, int h) {
  if (fbo && w == tw && h == th) return;
  if (fbo) { rlUnloadFramebuffer(fbo); rlUnloadTexture(colTex.id); rlUnloadTexture(infoTex.id); }
  tw = w; th = h;
  fbo = rlLoadFramebuffer();
  auto make = [&](Texture2D& t) {
    t.id = rlLoadTexture(nullptr, w, h, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1);
    t.width = w; t.height = h; t.mipmaps = 1; t.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
  };
  make(colTex); make(infoTex);
  rlFramebufferAttach(fbo, colTex.id, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
  rlFramebufferAttach(fbo, infoTex.id, RL_ATTACHMENT_COLOR_CHANNEL1, RL_ATTACHMENT_TEXTURE2D, 0);
  if (!rlFramebufferComplete(fbo)) TraceLog(LOG_WARNING, "meadow: framebuffer incomplete");
}

// The clump grid: one texel per clump cell over the level, a margin of cells round it.
void MeadowField::ensureClumps() {
  const int CX = 7, CY = 4, M = 2;
  const int gw = fieldTex.width / CX + 1 + M * 2, gh = (fieldTex.height + 30) / CY + 1 + M * 2;
  gridOff = { (float)M, (float)M }; gridSize = { (float)gw, (float)gh };
  if (cfbo && gw == cw && gh == ch) return;
  if (cfbo) { rlUnloadFramebuffer(cfbo); rlUnloadTexture(clumpA.id); rlUnloadTexture(clumpB.id); }
  cw = gw; ch = gh;
  cfbo = rlLoadFramebuffer();
  auto make = [&](Texture2D& t) {
    t.id = rlLoadTexture(nullptr, gw, gh, PIXELFORMAT_UNCOMPRESSED_R32G32B32A32, 1);
    t.width = gw; t.height = gh; t.mipmaps = 1; t.format = PIXELFORMAT_UNCOMPRESSED_R32G32B32A32;
  };
  make(clumpA); make(clumpB);
  rlFramebufferAttach(cfbo, clumpA.id, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
  rlFramebufferAttach(cfbo, clumpB.id, RL_ATTACHMENT_COLOR_CHANNEL1, RL_ATTACHMENT_TEXTURE2D, 0);
  if (!rlFramebufferComplete(cfbo)) TraceLog(LOG_WARNING, "meadow: clump framebuffer incomplete");
}

void MeadowField::setStyles(Shader sh) {
  auto loc = [&](const char* n) { return GetShaderLocation(sh, n); };
  SetShaderValue(sh, loc("PX"), &px, SHADER_UNIFORM_FLOAT);
  SetShaderValueV(sh, loc("sA"), sA, SHADER_UNIFORM_VEC4, MAX_STYLES);
  SetShaderValueV(sh, loc("sB"), sB, SHADER_UNIFORM_VEC4, MAX_STYLES);
  SetShaderValueV(sh, loc("sC"), sC, SHADER_UNIFORM_VEC4, MAX_STYLES);
  SetShaderValueV(sh, loc("sD"), sD, SHADER_UNIFORM_VEC4, MAX_STYLES);
  SetShaderValueV(sh, loc("sE"), sE, SHADER_UNIFORM_VEC4, MAX_STYLES);
  SetShaderValue(sh, loc("gridOff"), &gridOff, SHADER_UNIFORM_VEC2);
  SetShaderValue(sh, loc("gridSize"), &gridSize, SHADER_UNIFORM_VEC2);
}

void MeadowField::render(const Camera2D& cam, int w, int h, float time, float wind, Vector2 sunShadow, Texture2D groundAlbedo, Rectangle world) {
  if (!ready() || grow <= 0.01f) return;
  // the costliest pass in a frame: with the camera still, the sway is redrawn every other frame
  // (30 a second at 60 fps); any camera move, resize or growth redraws at once
  const bool still = fbo && w == tw && h == th && cam.target.x == lastCam.target.x && cam.target.y == lastCam.target.y && cam.zoom == lastCam.zoom && cam.offset.x == lastCam.offset.x && grow >= 1;
  lastCam = cam;
  if (still && (++skipN & 1)) return;
  ensureTargets(w, h);
  ensureClumps();
  // ---- pass 1: every clump, once
  {
    RenderTexture2D rt{ cfbo, clumpA, {} };
    BeginTextureMode(rt);
    rlActiveDrawBuffers(2);
    rlDisableColorBlend();
    BeginShaderMode(shClump);
    setStyles(shClump);
    auto loc = [&](const char* n) { return GetShaderLocation(shClump, n); };
    Vector2 fs = { (float)fieldTex.width, (float)fieldTex.height };
    SetShaderValue(shClump, loc("fieldSize"), &fs, SHADER_UNIFORM_VEC2);
    SetShaderValue(shClump, loc("time"), &time, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shClump, loc("wind"), &wind, SHADER_UNIFORM_FLOAT);
    const float gd = density * std::min(1.0f, grow * 1.6f), gs = sizeK * (0.15f + 0.85f * grow * grow * (3 - 2 * grow));   // sprouting: clumps appear, then rise
    SetShaderValue(shClump, loc("density"), &gd, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shClump, loc("sizeK"), &gs, SHADER_UNIFORM_FLOAT);
    SetShaderValueV(shClump, loc("push"), push, SHADER_UNIFORM_VEC4, 16);
    SetShaderValue(shClump, loc("pushCount"), &pushCount, SHADER_UNIFORM_INT);
    SetShaderValueTexture(shClump, loc("field"), fieldTex);
    quad({ 0, 0, (float)cw, (float)ch });
    EndShaderMode();
    rlEnableColorBlend();
    rlActiveDrawBuffers(1);
    EndTextureMode();
  }
  // ---- pass 2: every art pixel
  RenderTexture2D rt{ fbo, colTex, {} };
  BeginTextureMode(rt);
  rlActiveDrawBuffers(2);
  ClearBackground(BLANK);
  rlDisableColorBlend();
  BeginMode2D(cam);
  BeginShaderMode(shVol);
  setStyles(shVol);
  auto loc = [&](const char* n) { return GetShaderLocation(shVol, n); };
  Vector2 ws = { world.width, world.height };
  SetShaderValue(shVol, loc("worldSize"), &ws, SHADER_UNIFORM_VEC2);
  SetShaderValue(shVol, loc("hi"), &hi, SHADER_UNIFORM_VEC3);
  SetShaderValueV(shVol, loc("fl"), fl, SHADER_UNIFORM_VEC3, 4);
  SetShaderValue(shVol, loc("wind"), &wind, SHADER_UNIFORM_FLOAT);
  float sx = sunShadow.x > 0 ? -1.0f : 1.0f;   // light comes from opposite the shadows
  SetShaderValue(shVol, loc("sunX"), &sx, SHADER_UNIFORM_FLOAT);
  SetShaderValueTexture(shVol, loc("clumpA"), clumpA);
  SetShaderValueTexture(shVol, loc("clumpB"), clumpB);
  SetShaderValueTexture(shVol, loc("ground"), groundAlbedo);
  SetShaderValueTexture(shVol, loc("field"), fieldTex);
  SetShaderValue(shVol, loc("tierLift"), &tierLift, SHADER_UNIFORM_VEC3);
  quad({ world.x - 8, world.y - 64, world.width + 16, world.height + 72 });
  EndShaderMode();
  EndMode2D();
  rlEnableColorBlend();
  rlActiveDrawBuffers(1);
  EndTextureMode();
}

void MeadowField::composite(bool normalPass, Vector4 depthMap, Rectangle world) const {
  if (!ready() || !fbo || grow <= 0.01f) return;
  Shader sh = normalPass ? shNrm : shAlb;
  rlDrawRenderBatchActive();
  BeginShaderMode(sh);
  SetShaderValue(sh, GetShaderLocation(sh, "depthMap"), &depthMap, SHADER_UNIFORM_VEC4);
  SetShaderValue(sh, GetShaderLocation(sh, "PX"), &px, SHADER_UNIFORM_FLOAT);
  SetShaderValueTexture(sh, GetShaderLocation(sh, "meadowCol"), colTex);
  SetShaderValueTexture(sh, GetShaderLocation(sh, "meadowInfo"), infoTex);
  quad({ world.x - 8, world.y - 64, world.width + 16, world.height + 72 });
  EndShaderMode();
}

} // namespace ew
