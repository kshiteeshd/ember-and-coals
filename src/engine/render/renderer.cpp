#include "engine/render/renderer.h"
#include "engine/core/gpu_timer.h"
#include "engine/render/shaders.h"
#include "engine/core/profiler.h"
#include "rlgl.h"
#include <algorithm>
#include <string>
#include <string_view>
#include <unordered_map>
#include <cstdlib>

namespace ew {

static RenderTexture2D makeTarget(int w, int h, int format, bool linear) {
  RenderTexture2D r{};
  r.id = rlLoadFramebuffer();
  rlEnableFramebuffer(r.id);
  r.texture.id = rlLoadTexture(nullptr, w, h, format, 1);
  r.texture.width = w; r.texture.height = h; r.texture.mipmaps = 1; r.texture.format = format;
  rlFramebufferAttach(r.id, r.texture.id, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
  rlFramebufferComplete(r.id);
  rlDisableFramebuffer();
  SetTextureFilter(r.texture, linear ? TEXTURE_FILTER_BILINEAR : TEXTURE_FILTER_POINT);
  SetTextureWrap(r.texture, TEXTURE_WRAP_CLAMP);
  return r;
}

static void attachDepth(RenderTexture2D& r, unsigned int depth) {
  rlEnableFramebuffer(r.id);
  rlFramebufferAttach(r.id, depth, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
  rlFramebufferComplete(r.id);
  rlDisableFramebuffer();
}

static void freeTarget(RenderTexture2D& r) { if (r.id) UnloadRenderTexture(r); r = {}; }

static Shader loadFs(const char* body) {
  std::string src = std::string(shaders::COMMON) + body;
  return LoadShaderFromMemory(nullptr, src.c_str());
}

static thread_local std::unordered_map<unsigned long long, int> locCache;
static int locOf(Shader& s, const char* n) {
  const auto key = ((unsigned long long)(unsigned)s.id << 32) ^ std::hash<std::string_view>{}(n);
  auto it = locCache.find(key);
  if (it != locCache.end()) return it->second;
  const int loc = GetShaderLocation(s, n);
  locCache[key] = loc;
  return loc;
}
static void setF(Shader& s, const char* n, float v) { SetShaderValue(s, locOf(s, n), &v, SHADER_UNIFORM_FLOAT); }
static void setV2(Shader& s, const char* n, Vector2 v) { SetShaderValue(s, locOf(s, n), &v, SHADER_UNIFORM_VEC2); }
static void setV3(Shader& s, const char* n, Vector3 v) { SetShaderValue(s, locOf(s, n), &v, SHADER_UNIFORM_VEC3); }
static void setC(Shader& s, const char* n, Col c) { setV3(s, n, toVec3(c)); }
static void setT(Shader& s, const char* n, Texture2D t) { SetShaderValueTexture(s, locOf(s, n), t); }

// Depth range covered by the depth buffer, in ground y (world px).
static constexpr float Y_NEAR = 12000, Y_FAR = -4000;

float Renderer::zOf(float depth) const {
  float d0 = Y_FAR * depthPerY + depthBias, dr = (Y_NEAR - Y_FAR) * depthPerY;
  float dn = std::clamp((depth - d0) / dr, 0.0005f, 0.9995f);
  return dn - 1.0f;   // ortho near 0 / far 1: z = 0 is nearest, z = -1 farthest
}

void Renderer::init() {
  shSun = loadFs(shaders::SUN);
  shPoint = loadFs(shaders::POINT);
  shComp = loadFs(shaders::COMPOSITE);
  shBright = loadFs(shaders::BRIGHT);
  shBlur = loadFs(shaders::BLUR);
  shGrade = loadFs(shaders::GRADE);
  shShadow = loadFs(shaders::SHADOW);
  shCopy = loadFs(shaders::COPY);
  shSprite = loadFs(shaders::SPRITE);
  // Soft radial disc for the territory mask.
  Image img = GenImageColor(128, 128, BLANK);
  Color* px = (Color*)img.data;
  for (int y = 0; y < 128; y++)
    for (int x = 0; x < 128; x++) {
      float d = std::hypot(x + 0.5f - 64, y + 0.5f - 64) / 64.0f;
      uint8_t v = (uint8_t)std::lround(255 * (1 - smooth(0.55f, 1.0f, d)));
      px[y * 128 + x] = { v, v, v, 255 };
    }
  softDisc = LoadTextureFromImage(img);
  SetTextureFilter(softDisc, TEXTURE_FILTER_BILINEAR);
  UnloadImage(img);
  // Hard disc (alpha) for contact shadows: thresholded into a crisp pixel ellipse.
  img = GenImageColor(64, 64, BLANK);
  px = (Color*)img.data;
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++)
      if (std::hypot(x + 0.5f - 32, y + 0.5f - 32) < 31) px[y * 64 + x] = { 255, 255, 255, 255 };
  hardDisc = LoadTextureFromImage(img);
  SetTextureFilter(hardDisc, TEXTURE_FILTER_POINT);
  UnloadImage(img);
}

void Renderer::shutdown() {
  for (auto* r : { &rtAlbedo, &rtNormal, &rtEmis, &rtMask, &rtLight, &rtComp, &rtBloomA, &rtBloomB, &rtShadow, &rtPShadow, &rtShadowTmp, &rtBlurA, &rtBlurB }) freeTarget(*r);
  for (auto* s : { &shSun, &shPoint, &shComp, &shBright, &shBlur, &shGrade, &shShadow, &shCopy, &shSprite }) UnloadShader(*s);
  UnloadTexture(softDisc); UnloadTexture(hardDisc);
}

void Renderer::ensureTargets() {
  // Framebuffer-sized targets (bloom, tilt-shift) follow the window; the scene targets follow the
  // art-pixel buffer, whose size changes with the pixel scale.
  int w = GetRenderWidth(), h = GetRenderHeight();
  bool fbChanged = w != W || h != H || !rtBloomA.id;
  bool bufChanged = !rtAlbedo.id || rtAlbedo.texture.width != BW || rtAlbedo.texture.height != BH;
  if (fbChanged) {
    W = w; H = h;
    for (auto* r : { &rtBloomA, &rtBloomB, &rtBlurA, &rtBlurB }) freeTarget(*r);
    rtBloomA = makeTarget(W / 4, H / 4, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16, true);
    rtBloomB = makeTarget(W / 4, H / 4, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16, true);
    rtBlurA = makeTarget(W / 2, H / 2, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16, true);
    rtBlurB = makeTarget(W / 2, H / 2, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16, true);
  }
  if (bufChanged) {
    // Freeing a target also frees its depth texture (raylib queries the attachment).
    for (auto* r : { &rtAlbedo, &rtNormal, &rtEmis, &rtMask, &rtLight, &rtComp, &rtShadow, &rtPShadow, &rtShadowTmp }) freeTarget(*r);
    rtAlbedo = makeTarget(BW, BH, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, false);
    rtNormal = makeTarget(BW, BH, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, false);
    rtEmis = makeTarget(BW, BH, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, false);
    rtMask = makeTarget(BW, BH, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, false);
    rtLight = makeTarget(BW, BH, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16, false);
    rtComp = makeTarget(BW, BH, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16, true);
    rtShadow = makeTarget(BW, BH, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, false);
    rtPShadow = makeTarget(BW, BH, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, false);
    rtShadowTmp = makeTarget(BW, BH, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, false);
    // One scene depth buffer shared by albedo, emissive and the shadow targets (shadows and glows
    // test against the scene); the normal pass redraws the same geometry into its own.
    depthA = rlLoadTextureDepth(BW, BH, false);
    depthN = rlLoadTextureDepth(BW, BH, false);
    attachDepth(rtAlbedo, depthA);
    attachDepth(rtEmis, depthA);
    attachDepth(rtShadow, depthA);
    attachDepth(rtPShadow, depthA);
    attachDepth(rtNormal, depthN);
  }
}

void Renderer::begin(const Camera2D& c, float t) {
  cam = c; time = t;
  items.clear(); lights.clear(); terr.clear(); dots.clear();
}

// Textured quad with a horizontally skewed top edge (wind sway), vertical stretch and depth
// (zTop at the top edge, zBot at the bottom; equal for standing sprites).
void Renderer::quad(const Sprite& s, const DrawItem& d, Color c, float zTop, float zBot) {
  if (d.part.width > 0 || d.rot != 0) {   // a piece of the sprite, or turned: four rotated corners about the pivot
    const Rectangle src = d.part.width > 0 ? Rectangle{ s.src.x + d.part.x, s.src.y + d.part.y, d.part.width, d.part.height } : s.src;
    const float sc = (d.part.width > 0 || !s.pixel ? d.scale : 1.0f) * s.texel;
    const Vector2 piv = d.part.width > 0 ? Vector2{ d.part.width * 0.5f, d.part.height * 0.5f } : s.pivot;
    const float w = src.width * sc, h = src.height * sc * d.stretchY;
    const float px = (d.flip ? src.width - piv.x : piv.x) * sc, py = piv.y * sc * d.stretchY;
    float u0 = src.x / Atlas::SIZE, v0 = src.y / Atlas::SIZE, u1 = (src.x + src.width) / Atlas::SIZE, v1 = (src.y + src.height) / Atlas::SIZE;
    if (d.flip) std::swap(u0, u1);
    const float cr = std::cos(d.rot), sr = std::sin(d.rot);
    auto P = [&](float x, float y) { return Vector2{ d.pos.x + x * cr - y * sr, d.pos.y + x * sr + y * cr }; };
    const Vector2 a = P(-px, -py), b = P(-px, h - py), e = P(w - px, h - py), f = P(w - px, -py);
    rlColor4ub(c.r, c.g, c.b, c.a);
    rlNormal3f(0, 0, 1);
    rlTexCoord2f(u0, v0); rlVertex3f(a.x, a.y, zTop);
    rlTexCoord2f(u0, v1); rlVertex3f(b.x, b.y, zBot);
    rlTexCoord2f(u1, v1); rlVertex3f(e.x, e.y, zBot);
    rlTexCoord2f(u1, v0); rlVertex3f(f.x, f.y, zTop);
    return;
  }
  float sc = (s.pixel ? 1.0f : d.scale) * s.texel;
  float w = s.src.width * sc, h = s.src.height * sc * d.stretchY;
  float px = s.pivot.x * sc, py = s.pivot.y * sc * d.stretchY;
  if (d.flip) px = w - px;
  float x0 = d.pos.x - px, y0 = d.pos.y - py;
  if (s.pixel) { x0 = std::round(x0 / s.texel) * s.texel; y0 = std::round(y0 / s.texel) * s.texel; }   // on the texel grid
  float x1 = x0 + w, y1 = y0 + h;
  float u0 = s.src.x / Atlas::SIZE, v0 = s.src.y / Atlas::SIZE;
  float u1 = (s.src.x + s.src.width) / Atlas::SIZE, v1 = (s.src.y + s.src.height) / Atlas::SIZE;
  if (d.flip) std::swap(u0, u1);
  float sw = d.sway;
  rlColor4ub(c.r, c.g, c.b, c.a);
  rlNormal3f(0, 0, 1);
  // Standing sprite (zTop == zBot) with art below its foot (flat bases, plazas, roots): that part lies
  // ON the ground in front of the foot, so its depth follows the ground row by row (else the ground
  // in front would hide it and the base would look cut in half).
  const float yf = d.pos.y;
  if (zTop == zBot && zTop > -0.9998f && d.lift == 0 && y1 > yf + 0.5f && yf > y0) {
    float t = (yf - y0) / (y1 - y0), vf = v0 + (v1 - v0) * t, swf = sw * (1 - t);
    float zg = std::max(zTop, std::min(zAtY(y1) + 0.0004f, 0.0f));
    rlTexCoord2f(u0, v0); rlVertex3f(x0 + sw, y0, zTop);
    rlTexCoord2f(u0, vf); rlVertex3f(x0 + swf, yf, zTop);
    rlTexCoord2f(u1, vf); rlVertex3f(x1 + swf, yf, zTop);
    rlTexCoord2f(u1, v0); rlVertex3f(x1 + sw, y0, zTop);
    rlTexCoord2f(u0, vf); rlVertex3f(x0 + swf, yf, zTop);
    rlTexCoord2f(u0, v1); rlVertex3f(x0, y1, zg);
    rlTexCoord2f(u1, v1); rlVertex3f(x1, y1, zg);
    rlTexCoord2f(u1, vf); rlVertex3f(x1 + swf, yf, zTop);
    return;
  }
  rlTexCoord2f(u0, v0); rlVertex3f(x0 + sw, y0, zTop);
  rlTexCoord2f(u0, v1); rlVertex3f(x0, y1, zBot);
  rlTexCoord2f(u1, v1); rlVertex3f(x1, y1, zBot);
  rlTexCoord2f(u1, v0); rlVertex3f(x1 + sw, y0, zTop);
}

// Draws the items `take` accepts with the pixel sprite shader. zMode: 0 = item depth (standing),
// 1 = ground depth per vertex (flat decals, nudged toward the camera), 2 = none.
template <class F>
void Renderer::sprites(bool normalPass, Texture2D tex, int zMode, F take) {
  const bool useNormal = tex.id == atlas.normal.id;
  BeginMode2D(cam);
  for (const DrawItem& d : items) {
    const Sprite* s = take(d);
    if (!s) continue;
    float zt = -0.9999f, zb = -0.9999f;
    if (zMode == 0) zt = zb = zOf(d.depth);
    else if (zMode == 1) {
      float sc = (s->pixel ? 1.0f : d.scale) * s->texel;
      float y0 = d.pos.y - s->pivot.y * sc * d.stretchY, y1 = y0 + s->src.height * sc * d.stretchY;
      zt = std::min(zAtY(y0) + 0.0002f, 0.0f); zb = std::min(zAtY(y1) + 0.0002f, 0.0f);
    }
    rlCheckRenderBatchLimit(8);
    rlSetTexture(useNormal ? atlas.normalOf(s->page).id : atlas.albedoOf(s->page).id);   // its atlas page
    rlBegin(RL_QUADS);
    Color tc = d.tint;
    if (emisPass) tc = { (unsigned char)(tc.r * d.glowTint.r / 255), (unsigned char)(tc.g * d.glowTint.g / 255), (unsigned char)(tc.b * d.glowTint.b / 255), tc.a };
    if (flashPass) { const float k = std::clamp(d.flash, 0.0f, 1.0f); tc = { (unsigned char)(d.flashTint.r * k), (unsigned char)(d.flashTint.g * k), (unsigned char)(d.flashTint.b * k), 255 }; }
    quad(*s, d, normalPass ? Color{ 255, 255, 255, d.tint.a } : tc, zt, zb);
    rlEnd();
  }
  rlSetTexture(0);
  EndMode2D();
}

void Renderer::scenePass(bool normalPass) {
  Texture2D tex = normalPass ? atlas.normal : atlas.albedo;
  auto litOrBackdrop = [&](const DrawItem& d) -> const Sprite* {
    const Sprite* s = &atlas[d.sprite];
    if (s->flags == SPR_LIT || (!normalPass && s->flags == SPR_UNLIT)) return s;
    return nullptr;
  };
  BeginShaderMode(shSprite);
  setF(shSprite, "alphaTest", 0);
  // Backdrop (clouds below the island): no depth.
  sprites(normalPass, tex, 2, [&](const DrawItem& d) { return d.depth < BACKDROP ? litOrBackdrop(d) : nullptr; });
  EndShaderMode();

  rlDrawRenderBatchActive();
  rlEnableDepthTest();
  rlEnableDepthMask();
  if (groundLayer) {
    // The ground writes its own depth (flat plane: depth grows with y), then grass blades test
    // against it and write theirs.
    BeginMode2D(cam);
    auto groundQuad = [&](Texture2D g, const Rectangle& r) {
      float zt = zAtY(r.y), zb = zAtY(r.y + r.height);
      rlSetTexture(g.id);
      rlBegin(RL_QUADS);
      rlColor4ub(255, 255, 255, 255);
      rlNormal3f(0, 0, 1);
      rlTexCoord2f(0, 0); rlVertex3f(r.x, r.y, zt);
      rlTexCoord2f(0, 1); rlVertex3f(r.x, r.y + r.height, zb);
      rlTexCoord2f(1, 1); rlVertex3f(r.x + r.width, r.y + r.height, zb);
      rlTexCoord2f(1, 0); rlVertex3f(r.x + r.width, r.y, zt);
      rlEnd();
      rlSetTexture(0);
      rlDrawRenderBatchActive();
    };
    // The surroundings first (no depth write: the play area's ground, painted finer and feathered
    // at its edge, lies over them), then the play area.
    static const bool noOuter = std::getenv("EW_NOOUTER") != nullptr;
    if (groundLayer->outerAlbedo.id && !noOuter) {
      rlDisableDepthMask();
      groundQuad(normalPass ? groundLayer->outerNormal : groundLayer->outerAlbedo, groundLayer->outer);
      rlEnableDepthMask();
      rlDisableDepthTest(); rlEnableDepthTest();
    }
    Texture2D g = normalPass ? groundLayer->normal : groundLayer->albedo;
    const Rectangle& r = groundLayer->world;
    float zt = zAtY(r.y), zb = zAtY(r.y + r.height);
    if (g.id) {   // id 0 = nothing painted yet (load reveal's plain stage): skip the white quad
    rlSetTexture(g.id);
    rlBegin(RL_QUADS);
    rlColor4ub(255, 255, 255, 255);
    rlNormal3f(0, 0, 1);
    rlTexCoord2f(0, 0); rlVertex3f(r.x, r.y, zt);
    rlTexCoord2f(0, 1); rlVertex3f(r.x, r.y + r.height, zb);
    rlTexCoord2f(1, 1); rlVertex3f(r.x + r.width, r.y + r.height, zb);
    rlTexCoord2f(1, 0); rlVertex3f(r.x + r.width, r.y, zt);
    rlEnd();
    rlSetTexture(0);
    rlDrawRenderBatchActive();
    }
    if (g.id && !groundLayer->hidden.empty() && groundLayer->bare.id && groundLayer->bareN.id) {   // the load reveal: bare land over the road still to come
      rlDisableDepthTest();
      rlSetTexture(normalPass ? groundLayer->bareN.id : groundLayer->bare.id);
      rlBegin(RL_QUADS);
      const float K = 44.0f / 64.0f, H0 = groundLayer->hideHalf, H1 = H0 + 9;
      for (auto& line : groundLayer->hidden)
        for (size_t i = 1; i < line.size(); i++) {
          const Vector2 a = line[i - 1], b = line[i];
          float dx = b.x - a.x, dy = (b.y - a.y) / K; const float l = std::sqrt(dx * dx + dy * dy); if (l < 1e-3f) continue;
          const float nx = -dy / l, ny = dx / l * K;   // across the road, back in world space
          auto V = [&](Vector2 p, float off, unsigned char al) {
            const Vector2 q = { p.x + nx * off, p.y + ny * off };
            rlColor4ub(255, 255, 255, al);
            rlTexCoord2f((q.x - r.x) / r.width, (q.y - r.y) / r.height); rlVertex3f(q.x, q.y, zAtY(q.y));
          };
          const float bands[4] = { -H1, -H0, H0, H1 };
          for (int k = 0; k < 3; k++) {
            if (normalPass && k != 1) continue;   // the normals: the core only (no blending there)
            const unsigned char a0 = k == 0 ? 0 : 255, a1 = k == 2 ? 0 : 255;
            // extend each piece a little along the road so the joints overlap
            const float ux = dx / l * 3, uy = dy / l * K * 3;
            const Vector2 a2 = { a.x - ux, a.y - uy }, b2 = { b.x + ux, b.y + uy };
            V(a2, bands[k], a0); V(a2, bands[k + 1], a1); V(b2, bands[k + 1], a1); V(b2, bands[k], a0);
          }
        }
      rlEnd();
      rlSetTexture(0);
      rlDrawRenderBatchActive();
      rlEnableDepthTest();
    }
    if (groundLayer->grass && groundLayer->reedsOn) {
      float d0 = Y_FAR * depthPerY + depthBias, dr = (Y_NEAR - Y_FAR) * depthPerY;
      groundLayer->grass->draw(normalPass, time, groundLayer->wind, { depthPerY, depthBias, d0, dr });
    }
    if (groundLayer->meadow) groundLayer->meadow->composite(normalPass, { depthPerY, depthBias, Y_FAR * depthPerY + depthBias, (Y_NEAR - Y_FAR) * depthPerY }, groundLayer->world);
    static const bool noTuft = std::getenv("EW_NOTUFT") != nullptr;
    if (groundLayer->tufts && !noTuft) {
      float d0 = Y_FAR * depthPerY + depthBias, dr = (Y_NEAR - Y_FAR) * depthPerY;
      groundLayer->tufts->draw(normalPass, time, groundLayer->wind, { depthPerY, depthBias, d0, dr }, normalPass ? atlas.normal : atlas.albedo);
    }
    EndMode2D();
  }

  BeginShaderMode(shSprite);
  // Decals lie on the ground: tested against the ground and grass (tufts in front cover them) but
  // drawn BEFORE upright objects and without writing depth, so anything standing (including a
  // structure's own flat base, which carries its foot depth) always covers them.
  rlDisableDepthMask();
  setF(shSprite, "alphaTest", 0);
  sprites(normalPass, tex, 1, [&](const DrawItem& d) { return d.depth >= BACKDROP && d.layer == LAYER_DECAL ? litOrBackdrop(d) : nullptr; });
  rlDrawRenderBatchActive();
  rlEnableDepthMask();
  // Standing sprites: hard alpha edge so their depth is exact per pixel.
  setF(shSprite, "alphaTest", 1);
  sprites(normalPass, tex, 0, [&](const DrawItem& d) { return d.depth >= BACKDROP && d.layer == LAYER_STAND ? litOrBackdrop(d) : nullptr; });
  rlDrawRenderBatchActive();
  rlDisableDepthTest();
  sprites(normalPass, tex, 2, [&](const DrawItem& d) { return d.depth >= BACKDROP && d.layer == LAYER_OVERLAY ? litOrBackdrop(d) : nullptr; });
  EndShaderMode();
}

void Renderer::fill(RenderTexture2D& dst, Color c) {
  rlDrawRenderBatchActive();
  rlDisableDepthTest();
  rlDisableColorBlend();
  DrawRectangle(0, 0, dst.texture.width, dst.texture.height, c);
  rlDrawRenderBatchActive();
  rlEnableColorBlend();
}

// Projected silhouettes: the part of each casting sprite above its foot is laid flat on the
// ground, pointing away from the sun (or from the nearest point light), MIN-blended so
// overlapping shadows don't double-darken. Hard-edged (pixel crisp) and depth-tested.
void Renderer::shadowPass(RenderTexture2D& dst, bool sun) {
  BeginTextureMode(dst);
  fill(dst, WHITE);
  rlSetBlendFactors(RL_ONE, RL_ONE, RL_MIN);
  BeginBlendMode(BLEND_CUSTOM);
  BeginShaderMode(shShadow);
  BeginMode2D(cam);
  // Each shadow pixel lies on the ground: it gets the depth of the ground point it covers (plus a
  // grass-height tolerance), so it darkens the ground and short grass there, but never anything
  // standing further in front of that point (trees, rocks, the caster's own body).
  const float TOL = 22;   // world px (about the tallest grass)
  rlDrawRenderBatchActive();
  rlEnableDepthTest(); rlDisableDepthMask();
  rlDisableBackfaceCulling();   // shadows cast toward the viewer flip the quad's winding
  for (const DrawItem& d : items) {
    if (d.shadow <= 0 || d.layer != LAYER_STAND || d.depth < BACKDROP) continue;
    const Sprite& s = atlas[d.sprite];
    if (s.flags != SPR_LIT) continue;
    if (s.shadow >= 0) {
      // Baked shadow: this frame's silhouette as the sun sees it, already projected onto the
      // ground in screen space; laid flat at the object's foot.
      if (!sun) continue;
      const Sprite& m = atlas[s.shadow];
      Vector2 at = { d.pos.x + env.sunShadow.x * d.lift, d.pos.y + d.lift + env.sunShadow.y * d.lift };   // airborne: shadow on the ground below, along the sun
      float x0 = std::round((at.x - m.pivot.x * m.texel) / m.texel) * m.texel, y0 = std::round((at.y - m.pivot.y * m.texel) / m.texel) * m.texel;
      float x1 = x0 + m.src.width * m.texel, y1 = y0 + m.src.height * m.texel;
      float u0 = m.src.x / Atlas::SIZE, v0 = m.src.y / Atlas::SIZE, u1 = (m.src.x + m.src.width) / Atlas::SIZE, v1 = (m.src.y + m.src.height) / Atlas::SIZE;
      float zt = std::min(zAtY(y0 + TOL), 0.0f), zb = std::min(zAtY(y1 + TOL), 0.0f);
      unsigned char a = (unsigned char)std::clamp(d.shadow * env.sunShadowAlpha * 255.0f, 0.0f, 255.0f);
      rlCheckRenderBatchLimit(4);
      rlSetTexture(atlas.albedoOf(m.page).id);
      rlBegin(RL_QUADS);
      rlColor4ub(255, 255, 255, a);
      rlTexCoord2f(u0, v0); rlVertex3f(x0, y0, zt);
      rlTexCoord2f(u0, v1); rlVertex3f(x0, y1, zb);
      rlTexCoord2f(u1, v1); rlVertex3f(x1, y1, zb);
      rlTexCoord2f(u1, v0); rlVertex3f(x1, y0, zt);
      rlEnd();
      continue;
    }
    float sc = (s.pixel ? 1.0f : d.scale) * s.texel;
    float w = s.src.width * sc, above = s.pivot.y * sc * d.stretchY;
    float px = s.pivot.x * sc;
    if (d.flip) px = w - px;
    float x0 = d.pos.x - px, x1 = x0 + w, base = d.pos.y;
    Vector2 off{};
    float alpha = d.shadow;
    if (sun) {
      off = Vector2Scale(env.sunShadow, above);
      alpha *= env.sunShadowAlpha;
    } else {
      const PointLight* best = nullptr; float bestD = 1e9f;
      for (const auto& l : lights) {
        if (!l.shadows) continue;
        float dx = d.pos.x - l.ground.x, dy = (d.pos.y - l.ground.y) / env.northScale, dd = std::sqrt(dx * dx + dy * dy);
        if (dd < l.radius && dd < bestD) { bestD = dd; best = &l; }
      }
      if (!best || bestD < 8) continue;
      float dx = (d.pos.x - best->ground.x) / bestD, dy = (d.pos.y - best->ground.y) / env.northScale / bestD;
      float len = above * std::clamp(bestD / std::max(best->z * 1.3f, 20.0f), 0.35f, 2.4f);
      off = { dx * len, dy * len * env.northScale };
      float f = bestD / best->radius;
      alpha *= 0.95f * (1 - f * f);
    }
    float zb = std::min(zAtY(base + TOL), 0.0f), zt = std::min(zAtY(base + off.y + TOL), 0.0f);
    float u0 = s.src.x / Atlas::SIZE, u1 = (s.src.x + s.src.width) / Atlas::SIZE;
    float v0 = s.src.y / Atlas::SIZE, vp = (s.src.y + s.pivot.y) / Atlas::SIZE;
    if (d.flip) std::swap(u0, u1);
    unsigned char a = (unsigned char)std::clamp(alpha * 255.0f, 0.0f, 255.0f);
    rlCheckRenderBatchLimit(4);
    rlSetTexture(atlas.albedoOf(s.page).id);
    rlBegin(RL_QUADS);
    rlColor4ub(255, 255, 255, a);
    rlTexCoord2f(u0, v0); rlVertex3f(x0 + off.x, base + off.y, zt);
    rlTexCoord2f(u0, vp); rlVertex3f(x0, base, zb);
    rlTexCoord2f(u1, vp); rlVertex3f(x1, base, zb);
    rlTexCoord2f(u1, v0); rlVertex3f(x1 + off.x, base + off.y, zt);
    rlEnd();
  }
  rlSetTexture(0);
  // Grass tufts cast their own (wind-animated) silhouettes.
  if (sun && groundLayer && groundLayer->tufts) {
    rlDrawRenderBatchActive();
    float d0 = Y_FAR * depthPerY + depthBias, dr = (Y_NEAR - Y_FAR) * depthPerY;
    groundLayer->tufts->drawShadow(time, groundLayer->wind, { depthPerY, depthBias, d0, dr }, env.sunShadow, env.sunShadowAlpha * 0.38f, 6, atlas.albedo);
  }
  // Contact shadows: a dark ellipse on the ground where each object stands (2.5D grounding).
  if (sun && env.contact) {
    for (const DrawItem& d : items) {
      if (d.contact <= 0 || d.layer != LAYER_STAND || d.depth < BACKDROP) continue;
      float rx = d.contact, ry = d.contact * (44.0f / 64.0f),   /* the ellipse rule: a ground circle */ cx = d.pos.x, cy = d.pos.y - ry * 0.25f;
      float zt = std::min(zAtY(cy - ry + TOL), 0.0f), zb = std::min(zAtY(cy + ry + TOL), 0.0f);
      rlCheckRenderBatchLimit(4);
      rlSetTexture(hardDisc.id);
      rlBegin(RL_QUADS);
      rlColor4ub(255, 255, 255, (unsigned char)std::clamp(env.sunShadowAlpha * 190.0f, 40.0f, 170.0f));
      rlTexCoord2f(0, 0); rlVertex3f(cx - rx, cy - ry, zt);
      rlTexCoord2f(0, 1); rlVertex3f(cx - rx, cy + ry, zb);
      rlTexCoord2f(1, 1); rlVertex3f(cx + rx, cy + ry, zb);
      rlTexCoord2f(1, 0); rlVertex3f(cx + rx, cy - ry, zt);
      rlEnd();
    }
    rlSetTexture(0);
  }
  rlDrawRenderBatchActive();
  rlEnableBackfaceCulling();
  rlDisableDepthTest();
  rlEnableDepthMask();
  EndMode2D();
  EndShaderMode();
  EndBlendMode();
  EndTextureMode();
}

void Renderer::blurInto(RenderTexture2D& a, RenderTexture2D& b, int passes) {
  Vector2 r = { (float)a.texture.width, (float)a.texture.height };
  for (int i = 0; i < passes; i++) {
    BeginTextureMode(b);
    BeginShaderMode(shBlur);
    setV2(shBlur, "res", r); setV2(shBlur, "dir", { (1.0f + i) / r.x, 0 });
    fullscreen(b, shBlur, a.texture);
    EndShaderMode();
    EndTextureMode();
    BeginTextureMode(a);
    BeginShaderMode(shBlur);
    setV2(shBlur, "res", r); setV2(shBlur, "dir", { 0, (1.0f + i) / r.y });
    fullscreen(a, shBlur, b.texture);
    EndShaderMode();
    EndTextureMode();
  }
}

void Renderer::fullscreen(RenderTexture2D& dst, Shader& sh, Texture2D input) {
  // DrawTextureRec binds `input` as texture0; the shaders sample via gl_FragCoord, so the
  // source rect only needs to cover the target.
  DrawTexturePro(input, { 0, 0, (float)input.width, (float)input.height }, { 0, 0, (float)dst.texture.width, (float)dst.texture.height }, { 0, 0 }, 0, WHITE);
  (void)sh;
}

void Renderer::drawDots(const Camera2D& view) {
  if (dots.empty()) return;
  // screen space (logical px): each dot is a crisp square of its world size, at least one screen pixel
  for (int pass = 0; pass < 2; pass++) {
    BeginBlendMode(pass == 0 ? BLEND_ALPHA : BLEND_ADDITIVE);
    for (const Dot& d : dots) {
      if ((pass == 1) != d.glow) continue;
      const Vector2 s = GetWorldToScreen2D(d.p, view);
      if (s.x < -8 || s.y < -8 || s.x > GetScreenWidth() + 8 || s.y > GetScreenHeight() + 8) continue;
      if (d.soft) {   // a soft point: a short glow in rings, then the round core
        const float r = std::max(0.9f, d.size * view.zoom);
        static const float RR[3] = { 3.0f, 2.2f, 1.6f }, AA[3] = { 0.07f, 0.12f, 0.2f };
        for (int k = 0; k < 3; k++) DrawCircleV(s, r * RR[k], { (unsigned char)(d.c.r * 0.85f), d.c.g, (unsigned char)(d.c.b * 0.6f), (unsigned char)(d.c.a * AA[k]) });
        DrawCircleV(s, r, d.c);
        continue;
      }
      // glowing specks are finer still (half size, a single screen pixel at most zooms): tiny points of light
      const float px = std::max(1.0f, std::round(d.size * view.zoom * (d.glow ? 0.5f : 1.0f)));
      if (d.glow) DrawCircleV(s, px * 1.4f, { d.c.r, d.c.g, d.c.b, (unsigned char)(d.c.a * 0.09f) });   // a faint warmth round it, no cross
      DrawRectangleV({ std::floor(s.x - px * 0.5f), std::floor(s.y - px * 0.5f) }, { px, px }, d.c);
    }
    EndBlendMode();
  }
}

void Renderer::end() {
  const Camera2D view = cam;   // the caller's camera (logical screen px), for the fine particles
  // ---- Art-pixel buffer: S screen px per buffer px (integer), the camera snapped so world pixels
  // stay put while panning; the leftover sub-pixel offset is applied when upscaling.
  const int fbW = GetRenderWidth(), fbH = GetRenderHeight();
  const float dpi = (float)fbW / std::max(1, GetScreenWidth());
  const float Z = cam.zoom * dpi;
  const Vector2 off = Vector2Scale(cam.offset, dpi);
  const bool pix = env.pixel > 0;
  // One buffer pixel is exactly env.pixel world px (= one pixel-art texel), whatever the zoom;
  // the upscale factor S is then fractional and the grade pass upscales sharp-bilinear.
  float Sf = pix ? std::max(1.0f, Z * env.pixel) : 1.0f;
  S = (int)std::lround(Sf);
  scaleF = Sf;
  {
    // Buffer size rounded up to 32 px steps so zooming doesn't reallocate every frame.
    int needW = (int)std::ceil(fbW / Sf) + 2, needH = (int)std::ceil(fbH / Sf) + 2;
    BW = pix ? (needW + 31) / 32 * 32 : needW; BH = pix ? (needH + 31) / 32 * 32 : needH;
  }
  ensureTargets();
  const float bz = Z / Sf;
  Vector2 ob = { off.x / Sf + 1, off.y / Sf + 1 };
  Vector2 o = { ob.x - cam.target.x * bz, ob.y - cam.target.y * bz };   // buffer position of the world origin
  if (pix) {
    shift = { o.x - std::floor(o.x), o.y - std::floor(o.y) };
    cam.offset = Vector2Subtract(ob, shift);
  } else {
    shift = { 1, 1 };            // grade maps buffer = screen / S + 1 - shift = screen
    cam.offset = off;
  }
  cam.zoom = bz;

  auto& prof = Profiler::get();
  {
    EW_PROFILE(P_SORT, "sort");
    std::stable_sort(items.begin(), items.end(), [](const DrawItem& a, const DrawItem& b) { return a.depth < b.depth; });
  }
  lastSprites = (int)items.size(); lastLights = (int)lights.size();
  prof.drawCalls = lastSprites;
  const Vector2 res = { (float)BW, (float)BH };
  const Vector2 camTL = { cam.target.x - cam.offset.x / cam.zoom, cam.target.y - cam.offset.y / cam.zoom };
  const uint8_t SEP = BLEND_CUSTOM_SEPARATE;
  const float celF = env.cel ? 1.0f : 0.0f;

  // The meadow volume, once, before the passes that composite it.
  rlDrawRenderBatchActive();
  gpu::begin(0);   // GPU timing (EW_PROF): meadow, g-buffer, the rest; queries can't nest
  if (groundLayer && groundLayer->meadow) groundLayer->meadow->render(cam, BW, BH, time, groundLayer->wind, env.sunShadow, groundLayer->albedo, groundLayer->world);
  rlDrawRenderBatchActive();
  gpu::end(0);
  gpu::begin(1);
  {
    EW_PROFILE(P_DRAW, "gbuffer");
    BeginTextureMode(rtAlbedo);
    ClearBackground(BLANK);   // colour + depth
    DrawRectangleGradientV(0, 0, BW, BH, toColor(env.skyTop), toColor(env.skyBottom));
    rlSetBlendFactorsSeparate(RL_SRC_ALPHA, RL_ONE_MINUS_SRC_ALPHA, RL_ONE, RL_ONE_MINUS_SRC_ALPHA, RL_FUNC_ADD, RL_FUNC_ADD);
    BeginBlendMode(SEP);
    scenePass(false);
    EndBlendMode();
    EndTextureMode();

    BeginTextureMode(rtNormal);
    ClearBackground({ 128, 128, 0, 0 });
    rlSetBlendFactorsSeparate(RL_SRC_ALPHA, RL_ONE_MINUS_SRC_ALPHA, RL_ONE, RL_ONE_MINUS_SRC_ALPHA, RL_FUNC_ADD, RL_FUNC_ADD);
    BeginBlendMode(SEP);
    scenePass(true);
    EndBlendMode();
    EndTextureMode();
    rlDrawRenderBatchActive();
    gpu::end(1);
    gpu::begin(2);

    // Emissive: free glows (flames, lamp halos) are untested light in the air; glow overlays of
    // lit sprites are depth-tested so grass in front hides them like the sprite itself.
    BeginTextureMode(rtEmis);
    emisPass = true;
    fill(rtEmis, BLACK);
    BeginBlendMode(BLEND_ADDITIVE);
    BeginShaderMode(shSprite);
    setF(shSprite, "alphaTest", 0);
    sprites(false, atlas.albedo, 0, [&](const DrawItem& d) -> const Sprite* {
      const Sprite* s = &atlas[d.sprite];
      return s->flags == SPR_EMISSIVE && d.layer != LAYER_DECAL ? s : nullptr;
    });
    rlDrawRenderBatchActive();
    rlEnableDepthTest(); rlDisableDepthMask();
    // glowing ground markings (mandalas, rings): on the ground, so anything standing covers them
    sprites(false, atlas.albedo, 1, [&](const DrawItem& d) -> const Sprite* {
      const Sprite* s = &atlas[d.sprite];
      return s->flags == SPR_EMISSIVE && d.layer == LAYER_DECAL ? s : nullptr;
    });
    rlDrawRenderBatchActive();
    sprites(false, atlas.albedo, 0, [&](const DrawItem& d) -> const Sprite* {
      const Sprite* s = &atlas[d.sprite];
      return s->flags == SPR_LIT && s->glow >= 0 ? &atlas[s->glow] : nullptr;
    });
    rlDrawRenderBatchActive();
    flashPass = true;   // struck: the sprite itself, added into the light (a white-hot blink)
    sprites(false, atlas.albedo, 0, [&](const DrawItem& d) -> const Sprite* {
      const Sprite* s = &atlas[d.sprite];
      return d.flash > 0 && s->flags == SPR_LIT ? s : nullptr;
    });
    rlDrawRenderBatchActive();
    flashPass = false;
    rlDisableDepthTest(); rlEnableDepthMask();
    EndShaderMode();
    EndBlendMode();
    emisPass = false;
    EndTextureMode();

    BeginTextureMode(rtMask);
    ClearBackground(BLACK);
    BeginBlendMode(BLEND_ADDITIVE);
    BeginMode2D(cam);
    for (auto& t : terr)
      DrawTexturePro(softDisc, { 0, 0, 128, 128 }, { t.x - t.width, t.y - t.height, t.width * 2, t.height * 2 }, { 0, 0 }, 0, WHITE);
    EndMode2D();
    EndBlendMode();
    EndTextureMode();
  }

  {
    EW_PROFILE(P_LIGHT, "light");
    // Cast shadows (sun and point lights): crisp, no blur.
    if (env.shadows) {
      shadowPass(rtShadow, true);
      BeginTextureMode(rtPShadow); fill(rtPShadow, WHITE); EndTextureMode();   // one world light: lamps cast no shadows
    } else {
      BeginTextureMode(rtShadow); fill(rtShadow, WHITE); EndTextureMode();
      BeginTextureMode(rtPShadow); fill(rtPShadow, WHITE); EndTextureMode();
    }

    BeginTextureMode(rtLight);
    ClearBackground(BLACK);
    BeginShaderMode(shSun);
    setV2(shSun, "res", res);
    setV3(shSun, "sunDir", Vector3Normalize(env.sunDir));
    setC(shSun, "sunCol", env.sun); setC(shSun, "skyAmb", env.skyAmb); setC(shSun, "groundAmb", env.groundAmb);
    setV2(shSun, "camTL", camTL); setF(shSun, "zoom", cam.zoom); setF(shSun, "time", time); setF(shSun, "cel", celF);
    setT(shSun, "shadowTex", rtShadow.texture);
    fullscreen(rtLight, shSun, rtNormal.texture);
    EndShaderMode();

    BeginBlendMode(BLEND_ADDITIVE);
    BeginShaderMode(shPoint);
    setV2(shPoint, "res", res);
    setF(shPoint, "zoom", cam.zoom);
    setF(shPoint, "hscale", cam.zoom / PAINT_SCALE);
    setF(shPoint, "northScale", env.northScale);
    setF(shPoint, "cel", celF);
    for (auto& l : lights) {
      Vector2 g = GetWorldToScreen2D(l.ground, cam);
      setV2(shPoint, "lground", g);
      setF(shPoint, "lz", l.z); setF(shPoint, "lrad", l.radius);
      setC(shPoint, "lcol", scale(l.color, l.intensity));
      setT(shPoint, "normalTex", rtNormal.texture);
      setT(shPoint, "pshadowTex", rtPShadow.texture);
      float r = l.radius * cam.zoom;
      DrawRectangleRec({ g.x - r, g.y - r * 1.6f, r * 2, r * 2.6f }, WHITE);
      rlDrawRenderBatchActive();
    }
    EndShaderMode();
    EndBlendMode();
    EndTextureMode();
  }

  {
    EW_PROFILE(P_POST, "post");
    BeginTextureMode(rtComp);
    BeginShaderMode(shComp);
    setV2(shComp, "res", res); setV2(shComp, "camTL", camTL);
    setF(shComp, "zoom", cam.zoom); setF(shComp, "time", time);
    setC(shComp, "gloamTint", env.gloamTint); setC(shComp, "gloamInk", env.gloamInk); setC(shComp, "rimCol", env.rim);
    setC(shComp, "hazeCol", env.haze);
    setF(shComp, "gloamOn", env.gloam ? 1.0f : 0.0f);
    setF(shComp, "outline", pix ? 0.0f : env.cel ? 0.85f : 0.35f);   // pixel art bakes its own outlines
    setF(shComp, "outlinePx", pix ? 1.0f : std::max(1.2f, cam.zoom * 0.9f));
    { static const char* aoE = std::getenv("EW_AO"); setF(shComp, "aoAmt", aoE ? (float)std::atof(aoE) : env.ao); } setF(shComp, "haze", env.hazeAmt);
    { Vector4 pr = { env.playRect.x, env.playRect.y, env.playRect.width, env.playRect.height }; SetShaderValue(shComp, locOf(shComp, "playRect"), &pr, SHADER_UNIFORM_VEC4); }
    { static const bool noFog = std::getenv("EW_NOFOG") != nullptr; setF(shComp, "fogAmt", noFog ? 0.0f : env.fog); }
    {
      int wc = env.reflections ? std::min(env.waterCount, 32) : 0;
      SetShaderValue(shComp, locOf(shComp, "waterCount"), &wc, SHADER_UNIFORM_INT);
      if (wc > 0) SetShaderValueV(shComp, locOf(shComp, "water"), env.water, SHADER_UNIFORM_VEC4, wc);
      setF(shComp, "wetness", env.wetness);
    }
    setT(shComp, "normalTex", rtNormal.texture); setT(shComp, "lightTex", rtLight.texture);
    setT(shComp, "emisTex", rtEmis.texture); setT(shComp, "maskTex", rtMask.texture);
    fullscreen(rtComp, shComp, rtAlbedo.texture);
    EndShaderMode();
    EndTextureMode();

    // Bloom: bright pass to quarter screen res, wide blur (skipped entirely at bloom 0;
    // the grade pass samples the stale target multiplied by env.bloom anyway).
    if (env.bloom > 0.001f) {
      Vector2 bres = { (float)rtBloomA.texture.width, (float)rtBloomA.texture.height };
      BeginTextureMode(rtBloomA);
      BeginShaderMode(shBright);
      setV2(shBright, "res", bres); setF(shBright, "threshold", pix ? std::max(1.05f, env.bloomThreshold + 0.3f) : env.bloomThreshold);   // pixel art: only real light sources bloom
      fullscreen(rtBloomA, shBright, rtComp.texture);
      EndShaderMode();
      EndTextureMode();
      blurInto(rtBloomA, rtBloomB, 2);
    }

    // Tilt-shift source: half-res blurred copy of the frame.
    if (env.tilt > 0) {
      Vector2 hres = { (float)rtBlurA.texture.width, (float)rtBlurA.texture.height };
      BeginTextureMode(rtBlurA);
      BeginShaderMode(shCopy);
      setV2(shCopy, "res", hres);
      fullscreen(rtBlurA, shCopy, rtComp.texture);
      EndShaderMode();
      EndTextureMode();
      blurInto(rtBlurA, rtBlurB, 3);
    }

    // Grade + nearest upscale of the buffer to the back buffer, in framebuffer pixels.
    rlDrawRenderBatchActive();
    rlViewport(0, 0, W, H);
    rlMatrixMode(RL_PROJECTION); rlLoadIdentity(); rlOrtho(0, W, H, 0, 0, 1);
    rlMatrixMode(RL_MODELVIEW); rlLoadIdentity();
    ClearBackground(BLACK);
    BeginShaderMode(shGrade);
    setV2(shGrade, "res", { (float)W, (float)H });
    setV2(shGrade, "bufRes", res); setV2(shGrade, "shift", shift); setF(shGrade, "S", scaleF);
    setF(shGrade, "bloom", env.bloom); setF(shGrade, "exposure", env.exposure);
    setF(shGrade, "saturation", env.saturation); setF(shGrade, "paper", env.paper); setF(shGrade, "time", time);
    setF(shGrade, "tilt", env.tilt); setF(shGrade, "pixel", pix ? 1.0f : 0.0f); setF(shGrade, "levels", env.pixelLevels);
    setF(shGrade, "raw", debugView == 0 ? 0.0f : 1.0f);
    setT(shGrade, "bloomTex", rtBloomA.texture);
    setT(shGrade, "blurTex", rtBlurA.texture);
    RenderTexture2D* v[] = { &rtComp, &rtAlbedo, &rtNormal, &rtLight, &rtMask, &rtEmis, &rtShadow };
    Texture2D t = v[std::clamp(debugView, 0, 6)]->texture;
    DrawTexturePro(t, { 0, 0, (float)t.width, (float)t.height }, { 0, 0, (float)W, (float)H }, { 0, 0 }, 0, WHITE);
    EndShaderMode();
    rlDrawRenderBatchActive();
    rlMatrixMode(RL_PROJECTION); rlLoadIdentity(); rlOrtho(0, GetScreenWidth(), GetScreenHeight(), 0, 0, 1);
    rlMatrixMode(RL_MODELVIEW); rlLoadIdentity();
    if (debugView == 0) drawDots(view);
  }
  rlDrawRenderBatchActive();
  gpu::end(2);
}

} // namespace ew
