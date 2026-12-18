# Ember & Coals — Performance, Resources, Reuse & Bug Audit

> Read-only static analysis of `src/` (134 files, 31,439 lines). Nothing was run or
> measured; costs are derived from the code structure. Verify with the built-in tools:
> `EW_TIME=1` (startup stamps), `EW_PROF` (CPU + GPU pass times), `EW_FPS=1`.

## 1. Loading time — where it goes

1. **All sprite art is CPU-painted, mostly single-threaded, at boot.**
   `paintArt` (`src/game/art/art.cpp:115`) runs tufts → fx → every enemy sheet →
   towers → heroes → picked prop styles sequentially on one worker thread
   (`src/game/scene/world_scene.cpp:72`). The job pool (`src/engine/core/jobs.h`)
   exists but art painting doesn't use it. Each sheet is 16 directions × frames,
   trimmed and copied per-texel (`src/game/art/pix3d.cpp:546`,
   `src/engine/render/atlas.cpp:57,82` — per-pixel loops where row `memcpy` would do).

2. **Boot is serialized behind audio + shaders first.** `onEnter` opens all 12 Ogg
   streams up front (15.8 MB in `audio/`, `src/game/sound.cpp:85`) and compiles
   ~13 shaders before the art worker even starts. Lazy-open each track on first
   use in `step()` spreads this out.

3. **Ground paint is the biggest single cost for level loads.** Canvas is
   4000×4000 texels (world 2000 × `GS=2`, `src/game/world/ground.cpp:23`) plus a
   second outer canvas (2840×2560). Several passes are full-canvas and
   single-threaded (road-network merge loops, prop shade, grove apply,
   `src/game/world/ground.cpp:224,1128`), while `grassBase`/field already use
   `parallelRows`.

   Transient RAM is the real problem: `Canvas` holds `col` (float4) + `hgt` +
   `nrm` (float3) + `mask` ≈ 570 MB at 16M texels (`src/engine/render/canvas.h:62`),
   and `network()` allocates ~10 more full-size float fields on top
   (`src/game/world/ground.cpp:198,238`) — peak well over 1 GB for one paint.
   On a 4–8 GB ultra-low machine this is page-fault city. Tile the painting
   (e.g. 512² tiles reused) or store distance fields as half/int16 and free
   `tmp` early.

4. **World/snow toggles freeze the main thread.** `setWorld` repaints all art
   *and* re-uploads every atlas page synchronously
   (`src/game/scene/world_scene.cpp:159`). The async pattern already exists for
   ground (`buildAsync`), just not for art.

5. **First-use hitches during play.** `ensureArt()` runs inside `render()`
   (`src/game/scene/world_scene.cpp:633`), so a prop style or enemy tier not yet
   painted stalls that frame; enemy tiers are painted on the main thread at
   level start (`src/game/scene/world_menus.cpp:79`). Paint the level's needed
   styles during the loading screen instead.

6. `overworld.build()` paints the whole world-map image on the main thread in
   `finishBoot` even when starting directly into a level
   (`src/game/scene/world_scene.cpp:127`). Defer until the map screen is shown.

7. Small but free: `planFor()` re-reads and re-parses the wave file from disk on
   every call (`src/game/campaign/campaign.cpp:958`), and level start calls it
   for *every previous level* (`src/game/scene/world_menus.cpp:78`). Cache per
   level, invalidate by file mtime.

## 2. Rendering — per-frame costs, biggest first

Pipeline (`src/engine/render/renderer.cpp:486` `end()`): meadow volume → albedo
pass → normal pass → emissive → mask → sun shadow → per-light passes →
composite → bloom → tilt-shift → grade.

- **Default is full-resolution.** `pixel=0` (both High *and* Low presets force
  this — see Bug #1) makes BW/BH = framebuffer size, so every G-buffer target
  (9 × ~2 MP × 4–8 B ≈ 130–180 MB of writes/reads per frame at 1080p) plus the
  meadow raymarch run at screen res.

- **Meadow raymarch is always on.** Two extra full-screen passes
  (`src/engine/render/meadow.cpp:394`); the volume shader loops ~28 clumps ×
  up to 9 blades *per pixel* (`meadow.cpp:123`). There is no settings toggle to
  disable it — Low only lowers `density`, which still loops everything. This
  alone likely sinks integrated GPUs.

- **Sprites are drawn 6+ times.** `scenePass` scans the item list 4× per pass
  (backdrop/decal/stand/overlay) and runs twice (albedo + normal), plus 4
  emissive scans and 2 shadow scans (`renderer.cpp:224,567`). Each item does
  `rlBegin/rlEnd` + a texture bind (`renderer.cpp:201`), and `stable_sort` is by
  depth only (`renderer.cpp:521`), so atlas pages thrash constantly. Standing
  sprites are depth-tested with hard alpha, so painter order mostly doesn't
  matter — sorting by *(page, layer)* then depth would batch far better.

  Also: inner props are **not frustum-culled** (`src/game/world/world_view.cpp:165`
  — only outer props are), so every prop pays a `windAt()` (∼10 `sin()` calls)
  plus a dead quad every frame.

- **Sprite shader does 16 taps per pixel** when minified
  (`src/engine/render/shaders.h:114`) because atlas textures are uploaded with
  `TEXTURE_FILTER_POINT` and no mipmaps (`src/engine/render/atlas.cpp:142`).
  Enabling mipmaps + trilinear on the atlas (cost: +33% atlas VRAM) replaces
  16 taps with 1 — the single biggest shader win available. Same story in the
  shadow shader (9 taps, `shaders.h:94`).

- **Post stack runs even when "off".** Bloom bright+blur is unconditional
  (`renderer.cpp:687`) — Low's `bloom=false` only zeroes the grade mix. The
  composite shader always pays 8 AO taps (`shaders.h:153`, even though default
  `aoAmt=0`) and 4 outline taps (`shaders.h:179`), and evaluates several
  4-octave `fbm` calls per pixel. Tilt-shift (properly gated) is 3 blur passes
  at half-res. Grade runs at full framebuffer res and samples bloom/blur even
  when both are off.

- **Point lights are unbounded and unculled.** Every lantern, heart, rift,
  burning/warded/Ifrit enemy adds a light (`src/game/world/world_view.cpp:55`,
  `src/game/enemies/enemies.cpp:608`); each draws a large screen quad *and
  flushes the batch* (`renderer.cpp:637`). Cap to the N nearest lights to the
  camera centre and skip off-screen ones.

- **Uniform locations are re-looked-up by string every frame** — ~80
  `GetShaderLocation` calls per frame across renderer/meadow/grass/tufts
  (`renderer.cpp:40`). Cache them once per shader in a small struct; this is
  pure CPU overhead on low-end drivers.

- Minor: `getenv()` called per frame in a few hot spots
  (`renderer.cpp:260,285,666`, `world_scene.cpp:603,629`) — cache in
  `static const`.

### Simulation CPU (60 Hz fixed-step, runs before render)

- Every tower scans every enemy every tick; there are 5 near-identical
  targeting loops (`src/game/towers/towers.cpp:372,448` + archer/mortar/firefly).
  Splash weapons then re-scan all enemies per lob/puddle/fire patch
  (`towers.cpp:337,516`). A per-tick uniform grid in `Enemies` (cell ~64 px,
  query by radius) replaces all of these.
- `Enemies::find(id)` is a linear scan called per arrow/hero-skill per tick
  (`src/game/enemies/enemies.h:128`). An id→index map rebuilt per tick, or
  storing the index with a validity generation, kills this.
- Pack-trait enemies are O(n²) (`enemies.cpp:440`); the spawn queue erases from
  `begin()` repeatedly (`enemies.cpp:350` — use a head cursor); dead enemies
  are `list.erase(begin+i)` in a loop (`enemies.cpp:558` — swap-remove is safe
  here since external references are by id).
- Particles do 4 full-vector counting scans per tick plus `isLit()`
  (O(sources)) per spore/crawler (`src/game/fx/particles.cpp:49,179`).
  Maintain kind counters incrementally in `spawn()`/death.
- Deaths scan the full sprite texel-by-texel on the CPU
  (`src/game/enemies/deaths.cpp:91`) — a mortar mass-kill spikes hard.
  Precompute piece lists per sprite once at paint time.

## 3. Ultra-low-end recipe

Docs target "Low holds 60 fps at 1080p" (`docs/RELEASE_PLAN.md:72`) — currently
unreachable (Bug #1). A real **Potato** preset, in order of payoff:

| Knob | Now | Potato |
|---|---|---|
| Internal res | none (`pixel=2` exists but presets disable it) | `pixel=2` (¼ pixels) or 3 (1⁄9) |
| Meadow | always on | off (add `gfx.meadow`; fall back to tuft instancing or nothing) |
| Bloom | computed anyway | skip bright+blur entirely when off |
| Shadows / contact | Low: contact still on | both off |
| Atlas | point/no-mips, detail=2 (128² frames — 4× texels, `src/game/scene/settings.h:13`) | mipmaps on, `detail=1` |
| Outer ground | always painted + drawn | skip when `surroundings=0` (camera never leaves play area; `coverZoom` guarantees it) |
| Particles/weather | Low keeps weather on; hit-FX unscaled | weather off; `particles=0` also scales `impact/gush/death` counts |
| FPS cap | monitor Hz (can be 165) | cap 60 (`src/engine/app.cpp:33`) |
| Lights | unbounded | cap ~12 nearest |

Then add an **auto-quality governor**: CPU (`EW_PROFILE`) and GPU (gpu_timer)
per-pass times are already measured — if frame > 25 ms sustained, step down in
the order above; step back up if headroom returns. That one mechanism fixes
most of "runs badly on *my* machine" without presets guessing hardware.

Also consider sim at 30 Hz on Potato (`SIM_DT`, `src/engine/app.h:25`): at
30 fps render you currently pay 2 sim steps/frame of the O(T×E) targeting.

## 4. Resource management

- **VRAM:** ground albedo+normal 4000² ×2 ≈ 128 MB (+mips ≈170 MB), outer
  ≈78 MB, atlas 3 pages × 4096² ×2 textures ≈ 384 MB, render targets
  ≈150–200 MB at 1080p full-res. Total ≈ 800 MB before particles — too much
  for older integrated GPUs with shared RAM. Halving ground `GS` to 1 (2000²)
  quarters the ground cost; the ground detail is mostly below one art pixel
  anyway (see comment at `src/game/world/ground.cpp:1224`).
- **Atlas CPU copies are never freed after upload** (`atlas.cpp:134` keeps
  `imgA/imgN` forever — another ~384 MB RAM). Free sealed pages after upload;
  keep only the page being packed plus the enemy page (`alphaAt` needs it for
  deaths, `atlas.cpp:148`).
- **Undo stack copies whole maps**, up to 60 snapshots
  (`src/game/scene/world_scene.cpp:394`) plus a full `Map` copy per async
  ground build (`ground.cpp:1265`). Cap at ~12 or store deltas.
- **Ground cache:** cache the last level's `GroundData`/textures keyed by
  (level, seed, palette, snow, density). The sweep already special-cases this
  (`world_scene.cpp:260`); generalize it — editor undo/redo and level revisits
  become instant.
- **Audio:** lazy-load tracks; per-frame `UpdateMusicStream` is fine as-is.
- Use RAII for render targets/textures: today adding a target means editing
  the member list (`src/engine/render/renderer.h:165`), `shutdown()`, and three
  free loops — that's how the shared-depth hazard below happened. One
  `struct Rt { RenderTexture2D t; ~Rt(); }` + enum index removes the whole class.

## 5. Code reuse (highest payoff first)

1. **One targeting/splash query** over a spatial grid — replaces 5 tower loops
   + hero scans + splash loops (see §2). Biggest perf *and* code win.
2. **Shader uniform cache** — one small templated `Uniforms` helper used by
   renderer/meadow/grass/tufts; deletes ~40 string-lookup call sites.
3. **Sprite-submit builder** — hundreds of hand-built `DrawItem` blocks across
   `world_view.cpp`, `enemies.cpp`, `towers.cpp`, `deaths.cpp`; one
   `put(R, id, pos, depth)` with fluent tint/shadow options, plus a single
   `tintMul` helper (enemy submit alone mutates tint ~10 times).
4. **One validated KV/config reader** for settings, biomes, econ, wave files,
   save slots, level files — six hand-rolled parsers today, each with its own
   crash profile (Bug #4).
5. **Particle spawn table** — `P q{}; …; spawn(q)` is copy-pasted ~50 times in
   `particles.cpp`; a per-kind defaults table + one `spawnKind(...)` helper.
6. **Atlas blit** (`memcpy` rows) shared by `add/addImages/replace` and the
   `pix`/`pix3d` crop paths; one `bake(Frame)` serving both pixel kits.
7. **Road styles:** `lightRoad`/`darkRoad` duplicate a 17-case switch
   (`ground.cpp:320,388`, with a `TO_DARK` remap already hinting at unification)
   — one painter driven by a per-world style table.
8. **Unify buttons:** `WorldScene::button` (`world_scene.cpp:773`) duplicates
   `ui::button` in `pixui.cpp`. Also three wind implementations (`windAt` CPU,
   meadow GLSL, particle `curl` at `particles.cpp:9`) will drift — at minimum
   share the constants.

## 6. Bugs found

### Confirmed

1. **Low preset can't lower resolution.** `applyPreset` forces `pixel=false`
   and `load()` ignores the `pixel` key, so the art-pixel buffer never engages
   from settings (`src/game/scene/settings.h:33,58`; consumed at
   `src/game/scene/world_scene.cpp:281`). Low also keeps contact shadows and
   weather on (`settings.h:35`).
2. **Bloom renders even when disabled** (`renderer.cpp:687`); only the final
   mix is zeroed (`world_scene.cpp:694`).
3. **AO/outline taps run with amount 0** (`shaders.h:153,179`).
4. **Malformed level files crash instead of failing cleanly:** uncaught
   `std::stoi/stoul` (`src/game/world/map.cpp:1025`), unclamped
   `zones.resize(zw*zh)` (`map.cpp:1031`), negative `weather` → negative `%`
   index in `weatherName` (`map.h:64`), arbitrary `Element` cast from file
   used as array index (`map.cpp:1029`).
5. **Atlas overflow is silent corruption:** `add/addImages/reserve` return `0`
   on failure, indistinguishable from valid sprite 0
   (`src/engine/render/atlas.cpp:53,80,101`); `operator[]` is unchecked
   (`atlas.h:50`); an oversize sprite wraps into the next row
   (`atlas.cpp:57`); `clear()` doesn't unload GPU textures and a shrinking
   page count leaks them (`atlas.cpp:18,134`); `replace(0,…)` can never work
   (`atlas.cpp:113`).
6. **Shared depth texture double-delete hazard:** one depth texture attached
   to 4 render targets (`renderer.cpp:122`); freeing all four calls raylib's
   unload which deletes the depth attachment each time
   (`build/release/_deps/raylib-src/src/rlgl.h:3795`). Benign today (no
   allocation between frees), fragile tomorrow.

### Latent / fragile

7. `Enemies::spawn` does `entry % rifts.size()` unguarded and indexes
   `routes[e.route]` unchecked in arrivals (`enemies.cpp:127,574`) — safe
   only because current callers guarantee entries; `showcase` sets `route=0`
   even with no routes.
8. `pix3::addSheet` assumes shadow strips exactly match dir/frame counts;
   mismatch = OOB (`pix3d.cpp:573`).
9. F1 toggles dev bar *and* debug overlay in the same frame in-level
   (`world_scene.cpp:443,498`); dead `typing` flag in `cameraInput`
   (`world_scene.cpp:526`); `--frames=` with empty value reads `v[-1]`
   (`src/main.cpp:119`, dev-only).
10. UI font loads from hardcoded `C:/Windows/Fonts/` (`src/game/ui/theme.cpp:129`)
    — silently falls back to pixel font elsewhere; hover-animation map
    (`theme.cpp:16`) never clears and its key ignores height, so distinct
    widgets share animation state.
11. App header promises render interpolation (`src/engine/app.h:5`) but
    entities aren't interpolated — motion quantizes to 60 Hz sim on
    high-refresh displays. Not a crash; a comment/behaviour mismatch worth
    knowing before tuning "smoothness".

## 7. Suggested order of work

1. Fix Bug #1 + #2 + gate AO/outline in-shader (three tiny diffs, biggest frame win).
2. Add meadow toggle + Potato preset + atlas mipmaps.
3. Frustum-cull props in `submitWorld`; sort items by (page, layer, depth);
   cap/cull point lights.
4. Spatial grid for targeting/splash + id map; fix queue/death-node erasures.
5. Async art painting on world switch; paint level styles during loading;
   free sealed atlas CPU pages; cut ground `GS` or tile the painter.
6. Auto-quality governor last, once the knobs exist.

## Notes

- Skipped: running/profiling the game, editor/tool code paths in depth, and
  `docs/` design files beyond the perf target. Findings are static-analysis
  estimates to confirm with `EW_PROF` / `EW_FPS`.
- Risk: the GS/mipmap/atlas changes alter visuals (ground softness, sprite
  filtering) — A/B them with `--shot` captures before committing, especially
  the 16-tap box filter replacement.
