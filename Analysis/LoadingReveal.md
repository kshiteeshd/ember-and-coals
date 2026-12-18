# Staged Level-Load Reveal — backup note & plan

## Current settings noted BEFORE any change (2026-12-17)

### Backup (exact pre-change copies, restore = copy back over `src/...`)
Directory: `Analysis/LoadingBackup_pre/`
- `world_scene.cpp`, `world_scene.h` (scene, boot + pendingLevel flow, render)
- `world_menus.cpp` (current `drawLoading()` hearth screen)
- `world_view.cpp`, `world_view.h` (`submitWorld` prop/environment submission)
- `renderer.cpp` (ground quad scene pass)
- `settings.cfg.bak` — live settings at backup time: preset 2 (High), detail 2,
  pixel 0, shadows/contact/bloom/tilt/reflections/weather/timeofday 1, cel 0,
  particles 2, grass 2, surroundings 2, fullscreen 1, uifont 9,
  musicvol 1, fxvol 1, sfxvol 2

### Instant off-switch (no code restore needed)
`EW_STAGELOAD=0` env var → falls back to the current opaque hearth loading
screen (`drawLoading`). Also auto-off in captures (`--shot`) and bot runs.

### Revert procedure (if the experiment fails)
1. Quick: set `EW_STAGELOAD=0`.
2. Full: copy the 6 source files from `Analysis/LoadingBackup_pre/` back to
   their `src/` paths; rebuild release. (Working tree has other uncommitted
   work — do NOT `git checkout`, it would lose unrelated audio/UI changes.)

## Current loading behaviour (what we are replacing)
- Boot art paints on a worker behind `bootFrame` (unchanged by this experiment).
- Level load: click level → `pendingLevel` → map builds synchronously,
  ground paints async on a worker (`paintProgress()` 0..1), meanwhile
  `drawLoading()` covers everything (dark hearth card + coals). When
  `!ground.busy()`, the finished level pops in all at once, HUD included.

## New staged reveal (user order: camera → plain → grass → path → terrain → environment → UI)
Ground painting is one async canvas (grass/path/terrain bake together), so:
- **Camera**: slow drift-in (zoom 0.93→1.0, slight pan) across the whole load.
- **Plain / Grass / Path** (while painting): biome-coloured plain, seeded grass
  speckles grow with paint progress, the road draws itself along `map.roadLine`.
- **Terrain** (ground ready): veil lifts over ~0.5 s — the real painted ground
  (grass texture + path + terrain) fades in.
- **Environment** (reveal ≥0.45 s): props, bridges, rifts, Heartflame/lanterns,
  heroes submit (gated by `ViewState.loadStage` + submit calls in render).
- **UI** (reveal ≥1.05 s): HUD/token UI drawn last; card fades by 1.8 s, then
  `pendingLevel` clears and play begins.
- A slim loading card (level name, stage word, coals) stays visible throughout.

## Outcome (verified live, 2026-12-17)
- Implemented as above; `EW_STAGELOAD=0` restores the hearth screen instantly.
- Live run (`--play=1`): boot → plain/road stages → ground veil lift →
  environment → UI → playable level. Debug logs confirmed card fade 1→0 and
  reveal completion; screenshots show normal play afterwards.
- Bug found & fixed during testing: `drawLoadReveal` must set `loadingShown`
  (the build gate in `frame()` waits for a loading screen to have shown;
  with `--play=1` the old `drawLoading()` path was bypassed → deadlock).
- Capture/bot paths unchanged (reveal auto-off there).

## Round 2: equal stage times + Traditional/On-screen setting
- Each of the 7 stages now lasts exactly `LOAD_STAGE_T` (1.1 s): camera, plain,
  grass, path, terrain, environment, UI. Grass speckles grow across the grass
  stage, the road draws across the path stage, the veil lifts across terrain.
  Terrain additionally waits for the ground paint to finish before starting
  (path holds complete), so stages never go backwards. Minimum sequence after
  the click ≈ 7.7 s. Stage clock starts at build start, and staged mode builds
  in the same frame the level is picked (no one-frame hearth flash).
- New persisted setting `loadreveal` (settings.cfg) + Settings → LOADING →
  "Level loading": Traditional (old hearth card) / On-screen (staged reveal).
  Default On-screen. `EW_STAGELOAD=0/1` still overrides for testing.
- Verified live both ways: On-screen (plain+speckles+road+card "Laying the
  path", then veil/env/UI into play) and Traditional (`EW_STAGELOAD=0`:
  hearth flame/coals into play). Settings screen shows the new row selected
  correctly; `settings.cfg` gained only the `loadreveal 1` line.
