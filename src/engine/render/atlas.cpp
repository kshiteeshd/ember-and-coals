#include "engine/render/atlas.h"
#include "rlgl.h"
#include <algorithm>
#include <cstdio>

namespace ew {

static constexpr int PAD = 2;   // transparent gutter: no bilinear bleeding between sprites

Atlas::Atlas() { clear(); }
Atlas::~Atlas() {
  for (auto& i : imgA) UnloadImage(i);
  for (auto& i : imgN) UnloadImage(i);
  for (auto& t : texA) if (t.id) UnloadTexture(t);
  for (auto& t : texN) if (t.id) UnloadTexture(t);
}

void Atlas::clear() {
  for (auto& i : imgA) UnloadImage(i);
  for (auto& i : imgN) UnloadImage(i);
  imgA.clear(); imgN.clear(); dirty.clear();
  imgA.push_back(GenImageColor(SIZE, SIZE, BLANK));
  imgN.push_back(GenImageColor(SIZE, SIZE, { 128, 128, 0, 0 }));
  dirty.push_back(true);
  sprites.clear(); slots.clear();
  cur = 0; shelfX = shelfY = shelfH = 0;
}

void Atlas::usePage(int p) {
  if (p <= cur) return;
  while ((int)imgA.size() <= p) {
    imgA.push_back(GenImageColor(SIZE, SIZE, BLANK));
    imgN.push_back(GenImageColor(SIZE, SIZE, { 128, 128, 0, 0 }));
    dirty.push_back(true);
  }
  cur = p; shelfX = shelfY = shelfH = 0;
}

bool Atlas::place(int w, int h, int& x, int& y) {
  if (shelfX + w > SIZE) { shelfY += shelfH; shelfX = 0; shelfH = 0; }
  if (shelfY + h > SIZE) {
    if (cur >= 9) { std::fprintf(stderr, "atlas full\n"); return false; }
    usePage(cur + 1);   // spill onto a new page
  }
  x = shelfX + PAD; y = shelfY + PAD;
  shelfX += w; shelfH = std::max(shelfH, h);
  dirty[cur] = true;
  return true;
}

int Atlas::add(const Canvas& c, Vector2 pivot, uint8_t flags, float bump) {
  int x, y;
  if (!place(c.w + PAD * 2, c.h + PAD * 2, x, y)) return 0;
  Image a = c.albedoImage();
  {
    Color* dst = (Color*)imgA[cur].data; const Color* src = (const Color*)a.data;
    for (int j = 0; j < c.h; j++) for (int i = 0; i < c.w; i++) dst[(y + j) * SIZE + x + i] = src[j * c.w + i];
  }
  UnloadImage(a);
  if (flags == SPR_LIT) {
    // Copy (not blend) the normal image: ImageDraw would alpha-blend the encoded normals.
    Image n = c.normalImage(bump);
    Color* dst = (Color*)imgN[cur].data; const Color* src = (const Color*)n.data;
    for (int j = 0; j < c.h; j++) for (int i = 0; i < c.w; i++) dst[(y + j) * SIZE + x + i] = src[j * c.w + i];
    UnloadImage(n);
  }
  Sprite s;
  s.src = { (float)x, (float)y, (float)c.w, (float)c.h };
  s.pivot = pivot;
  s.worldW = (float)c.w / PAINT_SCALE; s.worldH = (float)c.h / PAINT_SCALE;
  s.texel = 1.0f / PAINT_SCALE;
  s.flags = flags;
  s.page = (uint8_t)cur;
  sprites.push_back(s);
  return (int)sprites.size() - 1;
}

int Atlas::addImages(const Image& a, const Image* n, Vector2 pivot, uint8_t flags, float texel) {
  int x, y;
  if (!place(a.width + PAD * 2, a.height + PAD * 2, x, y)) return 0;
  Color* dst = (Color*)imgA[cur].data; const Color* src = (const Color*)a.data;
  for (int j = 0; j < a.height; j++) for (int i = 0; i < a.width; i++) dst[(y + j) * SIZE + x + i] = src[j * a.width + i];
  if (n) {
    Color* dn = (Color*)imgN[cur].data; const Color* sn = (const Color*)n->data;
    for (int j = 0; j < a.height; j++) for (int i = 0; i < a.width; i++) dn[(y + j) * SIZE + x + i] = sn[j * a.width + i];
  }
  Sprite s;
  s.src = { (float)x, (float)y, (float)a.width, (float)a.height };
  s.pivot = pivot;
  s.worldW = a.width * texel; s.worldH = a.height * texel;
  s.flags = flags;
  s.texel = texel;
  s.pixel = true;
  s.page = (uint8_t)cur;
  sprites.push_back(s);
  return (int)sprites.size() - 1;
}

int Atlas::reserve(int w, int h) {
  int x, y;
  if (!place(w + PAD * 2, h + PAD * 2, x, y)) return 0;
  Sprite s;
  s.src = { (float)x, (float)y, 1, 1 };
  s.worldW = s.worldH = 1.0f / PAINT_SCALE; s.texel = 1.0f / PAINT_SCALE;
  s.flags = SPR_LIT; s.page = (uint8_t)cur;
  sprites.push_back(s);
  slots.resize(sprites.size());
  slots.back() = { (float)x, (float)y, (float)w, (float)h };
  return (int)sprites.size() - 1;
}

void Atlas::replace(int id, const Canvas& c, Vector2 pivot, float bump) {
  if (id <= 0 || id >= (int)slots.size() || slots[id].width <= 0) return;
  const Rectangle sl = slots[id];
  const int x0 = (int)sl.x, y0 = (int)sl.y, sw = (int)sl.width, sh = (int)sl.height;
  const int w = std::min(c.w, sw), h = std::min(c.h, sh);
  Sprite& s = sprites[id];
  Image a = c.albedoImage(), n = c.normalImage(bump);
  Color* da = (Color*)imgA[s.page].data; Color* dn = (Color*)imgN[s.page].data;
  const Color* sa = (const Color*)a.data; const Color* sn = (const Color*)n.data;
  std::vector<Color> ba((size_t)sw * sh, BLANK), bn((size_t)sw * sh, { 128, 128, 0, 0 });
  for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) { ba[(size_t)j * sw + i] = sa[j * c.w + i]; bn[(size_t)j * sw + i] = sn[j * c.w + i]; }
  for (int j = 0; j < sh; j++) for (int i = 0; i < sw; i++) { da[(y0 + j) * SIZE + x0 + i] = ba[(size_t)j * sw + i]; dn[(y0 + j) * SIZE + x0 + i] = bn[(size_t)j * sw + i]; }
  UnloadImage(a); UnloadImage(n);
  s.src = { sl.x, sl.y, (float)w, (float)h };
  s.pivot = pivot;
  s.worldW = (float)w / PAINT_SCALE; s.worldH = (float)h / PAINT_SCALE;
  if (s.page < texA.size() && texA[s.page].id && !dirty[s.page]) {   // already on the GPU: update just this slot
    UpdateTextureRec(texA[s.page], sl, ba.data());
    UpdateTextureRec(texN[s.page], sl, bn.data());
  } else dirty[s.page] = true;
}

void Atlas::upload() {
  texA.resize(imgA.size()); texN.resize(imgN.size());
  for (size_t p = 0; p < imgA.size(); p++) {
    if (!dirty[p] && texA[p].id) continue;   // only pages that changed
    if (texA[p].id) UnloadTexture(texA[p]);
    if (texN[p].id) UnloadTexture(texN[p]);
    texA[p] = LoadTextureFromImage(imgA[p]);
    texN[p] = LoadTextureFromImage(imgN[p]);
    for (Texture2D* t : { &texA[p], &texN[p] }) { SetTextureFilter(*t, TEXTURE_FILTER_POINT); SetTextureWrap(*t, TEXTURE_WRAP_CLAMP); }
    dirty[p] = false;
  }
  albedo = texA[0]; normal = texN[0];
}

static Color texelOf(const std::vector<Sprite>& sprites, const std::vector<Image>& pages, int id, int x, int y) {
  if (id < 0 || id >= (int)sprites.size()) return { 0, 0, 0, 0 };
  const Sprite& s = sprites[id];
  if (x < 0 || y < 0 || x >= (int)s.src.width || y >= (int)s.src.height || s.page >= pages.size() || !pages[s.page].data) return { 0, 0, 0, 0 };
  const Image& im = pages[s.page];
  return ((const Color*)im.data)[(size_t)((int)s.src.y + y) * im.width + (int)s.src.x + x];
}
Color Atlas::albedoAt(int id, int x, int y) const { return texelOf(sprites, imgA, id, x, y); }
Color Atlas::normalAt(int id, int x, int y) const { return texelOf(sprites, imgN, id, x, y); }

unsigned char Atlas::alphaAt(int id, int x, int y) const {
  if (id < 0 || id >= (int)sprites.size()) return 0;
  const Sprite& s = sprites[id];
  if (x < 0 || y < 0 || x >= (int)s.src.width || y >= (int)s.src.height || s.page >= imgA.size()) return 0;
  const Image& im = imgA[s.page];
  const int ax = (int)s.src.x + x, ay = (int)s.src.y + y;
  return ((const Color*)im.data)[(size_t)ay * im.width + ax].a;
}

} // namespace ew
