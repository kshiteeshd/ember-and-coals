#pragma once
// GLSL 330 fragment shaders for the 2.5D deferred pipeline (raylib's default vertex shader).
// Every full-screen pass samples its inputs with gl_FragCoord / res: all screen targets share the
// same orientation, so no texture-coordinate flipping anywhere.
//
// Normal encoding (normal target): RG = normal.xy * 0.5 + 0.5, B = painted height / 255, A = coverage.
// Camera space: x right, y screen-up, z toward the viewer. The 3/4 camera looks down ~51 degrees:
//   world east  -> (1, 0, 0)
//   world north -> (0, 0.78, -0.62)
//   world up    -> (0, 0.62, 0.78)

namespace ew::shaders {

inline const char* COMMON = R"(
#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
out vec4 finalColor;
uniform vec2 res;
float hash12(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * 0.1031); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.x + p3.y) * p3.z); }
float vnoise(vec2 p) {
  vec2 i = floor(p), f = fract(p); vec2 u = f * f * (3.0 - 2.0 * f);
  return mix(mix(hash12(i), hash12(i + vec2(1, 0)), u.x), mix(hash12(i + vec2(0, 1)), hash12(i + vec2(1, 1)), u.x), u.y) * 2.0 - 1.0;
}
float fbm(vec2 p) { float s = 0.0, a = 0.5; for (int i = 0; i < 4; i++) { s += a * vnoise(p); p = p * 2.03 + vec2(17.1, -9.3); a *= 0.5; } return s; }
vec3 decodeN(vec4 t) { vec2 xy = t.rg * 2.0 - 1.0; return vec3(xy, sqrt(max(0.0, 1.0 - dot(xy, xy)))); }
vec2 screenUV() { return gl_FragCoord.xy / res; }
// Screen position with y growing downward (matches raylib's 2D coordinates)
vec2 screenPos() { return vec2(gl_FragCoord.x, res.y - gl_FragCoord.y); }
)";

// Ambient (sky/ground hemisphere) + sun, cloud shadows and cast shadows. texture0 = normal target.
inline const char* SUN = R"(
uniform sampler2D texture0;
uniform sampler2D shadowTex;
uniform vec3 sunDir, sunCol, skyAmb, groundAmb;
uniform vec2 camTL; uniform float zoom, time, cel;
void main() {
  vec2 uv = screenUV();
  vec4 t = texture(texture0, uv);
  vec3 n = decodeN(t);
  float ndl = dot(n, sunDir);
  // Realistic: soft wrapped Lambert. Cel: three flat bands.
  float soft = clamp((ndl + 0.15) / 1.15, 0.0, 1.0); soft = pow(soft, 1.2);
  float band = 0.18 + smoothstep(0.08, 0.13, ndl) * 0.42 + smoothstep(0.55, 0.6, ndl) * 0.4;
  float diff = mix(soft, band, cel);
  vec2 world = camTL + screenPos() / zoom;
  float cn = fbm(world * 0.0018 + vec2(time * 0.010, time * 0.004));
  float cloud = mix(smoothstep(-0.05, 0.4, cn), smoothstep(0.1, 0.22, cn), cel);
  float shadow = texture(shadowTex, uv).r;                       // 1 = sunlit, 0 = in shadow
  vec3 hemi = mix(groundAmb, skyAmb, mix(clamp(n.y * 0.5 + 0.55, 0.0, 1.0), step(0.0, n.y) * 0.7 + 0.3, cel));
  // Cast shadows block the sun and part of the open sky (crisp, deep shade).
  finalColor = vec4(hemi * mix(0.62, 1.0, shadow) + sunCol * diff * (1.0 - 0.32 * cloud) * shadow, 1.0);
}
)";

// One point light (drawn as a screen-space quad around it, additive), masked by point shadows.
inline const char* POINT = R"(
uniform sampler2D normalTex;
uniform sampler2D pshadowTex;
uniform vec2 lground;      // light's ground position, screen px (y down)
uniform float lz, lrad;    // height above ground and radius, world px
uniform vec3 lcol;
uniform float zoom, hscale, northScale, cel;
void main() {
  vec2 uv = screenUV();
  vec4 t = texture(normalTex, uv);
  if (t.a < 0.02) discard;
  vec3 n = decodeN(t);
  float hs = t.b * 255.0 * hscale;
  vec2 F = screenPos();
  float dx = (lground.x - F.x) / zoom;
  float dn = ((F.y + hs) - lground.y) / zoom / northScale;
  float dz = lz - hs / zoom;
  vec3 L = vec3(dx, 0.78 * dn + 0.62 * dz, -0.62 * dn + 0.78 * dz);
  float dist = length(L);
  float a = clamp(1.0 - dist / lrad, 0.0, 1.0);
  float attSoft = a * a * (1.0 + 2.0 * a) / 3.0 * 1.6;                       // smooth, bright core
  float attCel = smoothstep(0.0, 0.05, a) * 0.3 + smoothstep(0.35, 0.4, a) * 0.35 + smoothstep(0.7, 0.75, a) * 0.35;
  float ndl = dot(n, L / max(dist, 0.001));
  float diff = mix(clamp(ndl * 0.75 + 0.25, 0.0, 1.0), 0.35 + smoothstep(0.05, 0.12, ndl) * 0.65, cel);
  float sh = mix(1.0, texture(pshadowTex, uv).r, 0.85);
  finalColor = vec4(lcol * mix(attSoft, attCel, cel) * diff * sh, 1.0);
}
)";

// Cast-shadow silhouettes: atlas coverage over the pixel's footprint, hard-thresholded (crisp),
// -> darkness, MIN-blended into a white target.
inline const char* SHADOW = R"(
uniform sampler2D texture0;
void main() {
  vec2 dx = dFdx(fragTexCoord), dy = dFdy(fragTexCoord);
  float a = 0.0;
  for (int j = 0; j < 3; j++) for (int i = 0; i < 3; i++)
    a += texture(texture0, fragTexCoord + (float(i) / 2.0 - 0.5) * dx + (float(j) / 2.0 - 0.5) * dy).a;
  a = step(0.45, a / 9.0);
  finalColor = vec4(vec3(1.0 - a * fragColor.a), 1.0);
}
)";

// Sprites into the art-pixel buffer: each buffer pixel averages the painted texels it covers
// (box filter over its footprint, coverage-weighted), so any sprite at any scale lands exactly
// on the pixel grid. alphaTest: hard edge (depth-correct layering); else soft coverage.
inline const char* SPRITE = R"(
uniform sampler2D texture0;
uniform float alphaTest;
void main() {
  vec2 dx = dFdx(fragTexCoord), dy = dFdy(fragTexCoord);
  float fp = max(length(dx), length(dy)) * 4096.0;   // atlas texels per buffer pixel
  vec4 acc = vec4(0.0);
  if (fp < 1.6) {                                     // pixel art at 1:1: exact texel
    vec4 s = texture(texture0, fragTexCoord);
    acc = vec4(s.rgb * s.a, s.a) * 16.0;
  } else {
    for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) {
      vec4 s = texture(texture0, fragTexCoord + ((float(i) + 0.5) / 4.0 - 0.5) * dx + ((float(j) + 0.5) / 4.0 - 0.5) * dy);
      acc += vec4(s.rgb * s.a, s.a);
    }
  }
  float a = acc.a / 16.0;
  vec3 c = acc.rgb / max(acc.a, 1e-4);
  if (alphaTest > 0.5) { if (a < 0.5) discard; a = 1.0; }
  finalColor = vec4(c, a) * fragColor;
}
)";

// Lit scene + ambient occlusion + Gloam + outlines + haze + emissive. texture0 = albedo target.
inline const char* COMPOSITE = R"(
uniform sampler2D texture0;
uniform sampler2D normalTex, lightTex, emisTex, maskTex;
uniform vec2 camTL; uniform float zoom, time;
uniform vec3 gloamTint, gloamInk, rimCol, hazeCol;
uniform float gloamOn, outline, outlinePx, aoAmt, haze;
uniform vec4 playRect;      // the play area (world): beyond it the land fades into distance fog
uniform float fogAmt;
uniform vec4 water[32];     // ponds / puddles (world ellipses)
uniform int waterCount;
uniform float wetness;
void main() {
  vec2 uv = screenUV();
  vec4 a = texture(texture0, uv);
  vec3 alb = pow(a.rgb, vec3(2.2));
  vec4 nt = texture(normalTex, uv);
  float cov = nt.a;
  vec3 lit = alb * texture(lightTex, uv).rgb;
  vec2 world = camTL + screenPos() / zoom;
  lit *= 1.0 + fbm(world * 0.0045) * 0.08;

  // Screen-space ambient occlusion from painted height: ground next to taller things darkens.
  float hc = nt.b * 255.0;
  if (aoAmt > 0.001) {   // 8 taps only when AO is actually on (default off)
    float occ = 0.0;
    float rad = max(2.0, zoom * 7.0);
    for (int i = 0; i < 8; i++) {
      float ang = float(i) * 0.785 + 0.3;
      vec2 o = vec2(cos(ang), sin(ang) * 0.7 - 0.35) * rad / res;     // biased up-screen (objects stand above their base)
      vec4 s = texture(normalTex, uv + o);
      occ += clamp((s.b * 255.0 - hc - 3.0) / 30.0, 0.0, 1.0) * s.a;
    }
    lit *= 1.0 - aoAmt * clamp(occ / 8.0 * 1.6, 0.0, 0.6);
  }

  // Territory edge: organic and slowly breathing.
  float m = texture(maskTex, uv).r;
  m += fbm(world * 0.016 + vec2(time * 0.03, time * 0.02)) * 0.16 * smoothstep(0.05, 0.4, m) * (1.0 - smoothstep(0.7, 1.0, m));
  float terr = mix(1.0, smoothstep(0.4, 0.56, m), gloamOn);
  float lum = dot(lit, vec3(0.299, 0.587, 0.114));
  vec3 desat = mix(vec3(lum), lit, 0.22);
  float ink = fbm(world * 0.006 + vec2(time * 0.02, -time * 0.015)) * 0.5 + 0.5;
  vec3 g = desat * gloamTint * 0.95 * (0.5 + 0.3 * ink);
  g = mix(g, gloamInk, 0.3 + 0.3 * ink);
  float veins = 1.0 - smoothstep(0.0, 0.03, abs(fbm(world * 0.011 - vec2(time * 0.01, 0.0))));
  veins *= smoothstep(0.55, 0.8, fbm(world * 0.0035 + vec2(3.1, 7.7)) * 0.5 + 0.5);
  g = mix(g, gloamInk * 0.25, veins * 0.6);
  float rim = smoothstep(0.3, 0.48, m) * (1.0 - smoothstep(0.48, 0.62, m)) * gloamOn;
  vec3 land = mix(g, lit, terr) + rimCol * rim * (0.32 + 0.14 * sin(time * 1.7 + world.x * 0.03 + world.y * 0.02));

  // Ink outlines (silhouettes and height steps), strength set by the lighting style.
  if (outline > 0.001) {
    float px = outlinePx;
    vec2 dU = vec2(px / res.x, 0.0), dV = vec2(0.0, px / res.y);
    vec4 n1 = texture(normalTex, uv + dU), n2 = texture(normalTex, uv - dU), n3 = texture(normalTex, uv + dV), n4 = texture(normalTex, uv - dV);
    float dh = max(max(abs(n1.b * 255.0 - hc), abs(n2.b * 255.0 - hc)), max(abs(n3.b * 255.0 - hc), abs(n4.b * 255.0 - hc)));
    float dc = max(max(abs(n1.a - cov), abs(n2.a - cov)), max(abs(n3.a - cov), abs(n4.a - cov)));
    float hmax = max(max(n1.b, n2.b), max(n3.b, n4.b)) * 255.0;
    float edge = max(smoothstep(9.0, 16.0, dh) * step(12.0, max(hc, hmax)), smoothstep(0.35, 0.7, dc) * step(0.02, max(cov, 0.5)));
    land = mix(land, land * vec3(0.22, 0.2, 0.3), edge * outline);
  }

  vec3 col = mix(alb, land, clamp(cov * 1.4, 0.0, 1.0));
  // Reflections: on water, mirror the scene about the far shore (objects standing there appear
  // upside down below it), with a rippling wobble; the water's own colour tints them.
  if (waterCount > 0 && nt.b * 255.0 < 3.0) {
    for (int k = 0; k < 32; k++) {
      if (k >= waterCount) break;
      vec4 w = water[k];
      vec2 q = (world - w.xy) / w.zw;
      float d = dot(q, q);
      if (d < 0.78) {
        float mirror = w.y - w.w * 0.92;                                   // far shore (world y)
        float wob = sin(world.y * 0.9 + time * 2.4) * 0.9 + sin(world.x * 0.35 - time * 1.7) * 0.5;
        vec2 src = vec2(world.x + wob, 2.0 * mirror - world.y);             // world point that reflects here
        vec2 sp = (src - camTL) * zoom;                                    // buffer px (y down)
        vec2 suv = vec2(sp.x, res.y - sp.y) / res;
        if (suv.y > 0.0 && suv.y < 1.0) {
          vec3 ra = pow(texture(texture0, suv).rgb, vec3(2.2)) * texture(lightTex, suv).rgb + pow(texture(emisTex, suv).rgb, vec3(2.2)) * 1.1;
          float edge = smoothstep(0.78, 0.45, d);
          float puddle = w.z < 24.0 ? 1.0 : 0.0;
          float k2 = (0.42 + puddle * 0.2) * edge;
          col = mix(col * (1.0 - puddle * 0.25), ra * mix(vec3(0.7, 0.85, 1.0), col / max(lum + 0.05, 0.05) * 0.5, 0.3), k2);
        }
        break;
      }
    }
  }
  // Atmospheric perspective: the far (upper) part of the view sinks into haze.
  float far = smoothstep(0.72, 1.0, uv.y);
  col = mix(col, hazeCol, far * haze * clamp(cov * 1.4, 0.0, 1.0));
  {   // distance fog over the land beyond the play area (ground and everything standing on it)
    vec2 o = max(max(playRect.xy - world, world - (playRect.xy + playRect.zw)), vec2(0.0));
    float d = length(vec2(o.x, o.y * 1.45));
    float fog = smoothstep(500.0, 1500.0, d) * fogAmt * 0.7;   // only the far distance: near the play area the land looks the same
    float lumc = dot(col, vec3(0.299, 0.587, 0.114));
    col = mix(col, mix(vec3(lumc), col, 0.6) * 0.75 + hazeCol * 0.35, fog * 0.55);
    col = mix(col, hazeCol, fog * 0.45);
  }
  col += pow(texture(emisTex, uv).rgb, vec3(2.2)) * 1.4;   // emissive surfaces: bright, little halo (the lights spread the glow on the ground)
  finalColor = vec4(col, 1.0);
}
)";

inline const char* BRIGHT = R"(
uniform sampler2D texture0;
uniform float threshold;
void main() {
  vec3 c = texture(texture0, screenUV()).rgb;
  float l = max(c.r, max(c.g, c.b));
  finalColor = vec4(c * smoothstep(threshold, threshold + 0.6, l), 1.0);
}
)";

// Copy (downsample) without thresholding.
inline const char* COPY = R"(
uniform sampler2D texture0;
void main() { finalColor = vec4(texture(texture0, screenUV()).rgb, 1.0); }
)";

inline const char* BLUR = R"(
uniform sampler2D texture0;
uniform vec2 dir;          // texel step
void main() {
  vec2 uv = screenUV();
  vec3 c = texture(texture0, uv).rgb * 0.2270270;
  c += (texture(texture0, uv + dir * 1.3846153).rgb + texture(texture0, uv - dir * 1.3846153).rgb) * 0.3162162;
  c += (texture(texture0, uv + dir * 3.2307692).rgb + texture(texture0, uv - dir * 3.2307692).rgb) * 0.0702702;
  finalColor = vec4(c, 1.0);
}
)";

// Final: nearest upscale of the art-pixel buffer (S screen px per buffer px, sub-pixel shifted for
// smooth scrolling), bloom, tilt-shift blur, exposure, filmic tonemap, saturation, paper,
// vignette, gamma; in pixel mode also a posterize with an ordered dither on the art-pixel grid.
// raw = 1 shows a debug target unchanged.
inline const char* GRADE = R"(
uniform sampler2D texture0;
uniform sampler2D bloomTex, blurTex;
uniform vec2 bufRes, shift;
uniform float S, bloom, exposure, saturation, paper, time, tilt, pixel, levels, raw;
vec3 aces(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
float bayer4(vec2 p) {
  int x = int(mod(p.x, 4.0)), y = int(mod(p.y, 4.0));
  int m[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
  return float(m[y * 4 + x]) / 16.0 - 0.5;
}
void main() {
  vec2 frag = gl_FragCoord.xy;
  vec2 sp = vec2(frag.x, res.y - frag.y);              // screen px, y down
  vec2 b = sp / S + 1.0 - shift;                        // buffer px, y down
  vec2 cellB = floor(b);
  // Sharp-bilinear: each art pixel is a solid block, only its 1-screen-px border blends with the
  // neighbour (even blocks at any zoom, no shimmering).
  bool whole = abs(S - floor(S + 0.5)) < 0.01;                                         // integer scale: pure nearest
  vec2 bt = cellB + 0.5 + ((S < 2.5 && !whole) ? clamp((fract(b) - 0.5) * S, -0.5, 0.5) : vec2(0.0));
  vec2 uv = vec2(bt.x, bufRes.y - bt.y) / bufRes;
  vec3 c = texture(texture0, uv).rgb;
  if (raw > 0.5) { finalColor = vec4(c, 1.0); return; }
  vec2 su = frag / res;                                 // screen uv (GL orientation)
  // Tilt-shift: the top and bottom of the view melt into a soft blur (miniature diorama).
  if (tilt > 0.001) {
    float band = smoothstep(0.12, 0.0, su.y) + smoothstep(0.86, 1.0, su.y);
    c = mix(c, texture(blurTex, uv).rgb, clamp(band, 0.0, 1.0) * tilt);
  }
  c += texture(bloomTex, uv).rgb * bloom;
  c = aces(c * exposure);
  float l = dot(c, vec3(0.299, 0.587, 0.114));
  c = mix(vec3(l), c, saturation);
  // (no paper grain: the image stays clean)
  vec2 q = su - 0.5;
  c *= mix(1.0, smoothstep(0.95, 0.25, length(q * vec2(1.0, 1.15))), 0.5);
  c = pow(c, vec3(1.0 / 2.2));
  // (no posterize / ordered dither: colours blend smoothly; the art-pixel grid alone gives the pixel look)
  finalColor = vec4(clamp(c, 0.0, 1.0), 1.0);
}
)";

} // namespace ew::shaders
