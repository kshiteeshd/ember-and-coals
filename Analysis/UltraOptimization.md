# Ultra Optimization — 5-Phase Plan

> Goal: make the game hold frame budget on ultra-low-end hardware (integrated GPUs,
> 4 GB RAM, dual-core CPUs) without changing the look on High settings.
> Baseline measurements use the built-in tools: `EW_PROF=1` (per-pass CPU/GPU ms,
> printed every 120 frames), `EW_FPS=1` live bench, `--simulate` bot, `--shot`.
> Full background: `Analysis.md` (first audit) and `Analysis/Playtest.md`.

## Phase 1 — Kill waste (no visual change on High)

| # | Change | Where | Why |
|---|---|---|---|
| 1.1 | Low preset actually engages the art-pixel buffer; `load()` honours the `pixel` key | `src/game/scene/settings.h` (`applyPreset`, `load`) | Currently every preset forces `pixel=false` and the saved key is discarded, so Low renders at full res — the documented "Low holds 60 fps at 1080p" target (`docs/RELEASE_PLAN.md:72`) is unreachable. Low also drops contact shadows + weather particles. |
| 1.2 | Skip bloom bright+blur entirely when bloom amount is 0 | `src/engine/render/renderer.cpp` `end()` | `bloomOn=false` only zeroes the grade mix today; the quarter-res blur chain still runs every frame. |
| 1.3 | Gate composite AO loop and outline taps behind their amounts | `src/engine/render/shaders.h` COMPOSITE | 8 AO taps + 4 outline taps execute per pixel even with `aoAmt=0` (the default) / `outline=0` (pixel mode). |
| 1.4 | Gate tilt-shift sample in grade shader behind `tilt > 0` | `shaders.h` GRADE | Avoids a dead texture fetch + mix per screen pixel when tilt is off. |
| 1.5 | Cache `EW_NOOUTER` / `EW_NOTUFT` / `EW_NOFOG` env reads | `renderer.cpp` | `getenv()` per pass per frame in the hot path. |
| 1.6 | Cache shader uniform locations in renderer helpers | `renderer.cpp` `setF/setV2/setV3/setT` | ~80 `GetShaderLocation` string-hash lookups per frame across passes. |
| 1.7 | Lazy-load nature/music streams on first use | `src/game/sound.cpp` | Boot currently opens all 12 Ogg files synchronously before the art worker starts. |

**Gate:** `EW_PROF` bench (960p capture, wave + autobuild) post-pass ≤ baseline post-pass; Low preset screenshot shows pixel buffer engaged; build clean.

## Phase 2 — Resolution & effects tiers

| # | Change | Where | Why / risk |
|---|---|---|---|
| 2.1 | Meadow toggle (`gfx.meadow`): Low off, Medium reduced density, High full | `settings.h`, `ground.cpp` upload (`layer.meadow`), settings UI | The ray-marched volume is a full-screen per-pixel clump walk; Low must be able to kill it (today only density scales). |
| 2.2 | Skip outer-ground paint+draw when `surroundings=0` | `ground.cpp` (`paintOuter` gate), renderer already id-checks | Outer canvas is ~7.3M texels painted + uploaded + drawn twice per frame even at Low. |
| 2.3 | Sprite box filter taps: 16 → 4 on Low/Medium (`boxN` uniform) | `shaders.h` SPRITE, renderer env | 16 taps/pixel is the minification cost driver; 2×2 taps at Low is a fair trade. Mipmapped atlas (trilinear, 1 tap) evaluated as alternative — rejected for now: pages mix pixel-perfect sprites that would blur. |
| 2.4 | Ground canvas scale by preset (`GS` 2 → 1 on Low) | `ground.cpp` `paintGround` param, `settings.h` | Quarters ground paint time, CPU RAM (~570 MB → ~140 MB transient) and VRAM (128 MB → 32 MB/albedo+normal pair). |

**Gate:** Low at 1080p holds ≥60 fps in live bench; screenshot diff vs High reviewed (pixel look intentional).

## Phase 3 — CPU submit & simulation

| # | Change | Where | Why |
|---|---|---|---|
| 3.1 | Frustum-cull inner props in `submitWorld` | `world_view.cpp` | Inner props are submitted unculled today (outer only); each costs a `windAt()` (~10 sin) + quad per frame. |
| 3.2 | Sort draw items by (page, depth) within pass | `renderer.cpp` `end()` | Depth-only sort thrashes atlas-page binds; depth testing already orders pixels. |
| 3.3 | Uniform-location cache for meadow/tufts/grass passes | `meadow.cpp`, `tufts.cpp`, `grass.cpp` | Same lookup waste as 1.6 in the remaining passes. |
| 3.4 | Spatial grid + id-map in Enemies (rebuilt at end of `update()`); tower targeting/splash/fires/puddles query it | `enemies.h/cpp`, `towers.cpp` | Removes O(T×E) rescans, O(E) `find()` per arrow, O(n²) Pack checks and per-patch foe scans from the 60 Hz tick. |
| 3.5 | Cache last `planFor()` per level (mtime-checked) | `campaign.cpp` | Level start re-reads+re-parses every previous level's wave file. |

**Gate:** bot simulations 1–10 produce identical win/lives/strain results (behaviour preserved); submit CPU ms in `EW_PROF` drops.

## Phase 4 — Loading & memory

| # | Change | Where | Why |
|---|---|---|---|
| 4.1 | Parallel-paint enemy/prop sheets in `paintArt` (jobs pool), pack sequentially | `art.cpp`, `jobs.h` | Boot art is ~2 s single-threaded; sheets are independent CPU paints (`pix3::make` is thread-safe), atlas packing is the only serial part. |
| 4.2 | Free sealed atlas CPU pages after upload (keep packing page + enemy page for death-breaking) | `atlas.cpp/h`, `world_scene.cpp` finishBoot/setWorld | CPU copies of 4096² pages (~128 MB/page) are retained forever today. |
| 4.3 | Async art repaint for world/snow toggles (reuse ground's async pattern) | `world_scene.cpp` `setWorld` | Toggling world/snow currently freezes the main thread for seconds (repaint + full re-upload). |
| 4.4 | Pre-paint a level's needed styles/tiers during its loading screen | `world_scene.cpp` pending-level flow | `ensureArt()`/tier painting in `render()` causes first-use hitches mid-level. |
| 4.5 | Ground scratch buffers reused (thread-local) in `network()` | `ground.cpp` | Repeated 600 MB+ allocations per paint; reuse cuts allocator churn/page faults. |

**Gate:** cold-start-to-title time (EW_TIME stamps) improves; editor world-toggle no longer freezes; peak RAM during ground paint measurably down.

## Phase 5 — Auto-quality governor + final validation

| # | Change | Where | Why |
|---|---|---|---|
| 5.1 | Runtime quality governor: rolling frame-time EMA; step down (meadow → pixel buffer → shadows → bloom → particles) after sustained >22 ms, step up on headroom; never persists to settings | `world_scene.cpp` frame/applyGfx path | Presets guess hardware; the governor adapts per machine. Uses existing Profiler measurements. |
| 5.2 | Final validation suite: live FPS bench (Low/Medium/High), bot 1–10, plotcheck, screenshot diffs, loudness/file audit re-run | — | Prove the budget on the documented target (Low, 1080p, 60 fps). |
| 5.3 | Update results in this file + `docs/RELEASE_PLAN.md` performance note | docs | Record achieved numbers against the target. |

**Gate:** Low preset + governor holds 60 fps at 1080p on integrated-class hardware (this test machine as proxy); no behaviour regressions in bot suite.

---

## Execution log

### Phase 1 — baseline (pre-change)
`EW_PROF` capture bench (level 3, autobuild + test wave, 1600×900):
`cpu: fx 0.03 submit 0.05 end 1.53 ui 0.00 ms | gpu: meadow 3.17 gbuffer 0.54 frame 5.63 ms`

### Phase 1 — results (done)
- Low preset now engages the pixel buffer (`pixel=1`, contact/weather off); `load()` honours the saved `pixel` key.
- Bloom chain skipped at bloom 0; AO/outline shader loops gated; tilt sample gated; env reads cached; uniform locations cached (renderer); audio streams lazy-load on first play.
- High settings bench: GPU frame **5.63 → 5.20 ms**, CPU end 1.53 → 1.60 ms (noise); no visual change.
- Low preset bench (same scene): GPU frame **1.58 ms** (meadow 0.77, gbuffer 0.24), CPU end 1.16 ms — **3.3× faster GPU frame**; screenshot verified (pixel look intact, UI stays crisp).
- Build clean; settings.cfg restored after the Low test.
