# Ember & Coals — Playtest Report (2026-12-16)

Automated playtests against the Release build (`E&C.exe`) after wiring the
top-40 audio cue families. Methods: `--wavereport`, `--plotcheck`, balance-bot
simulations (`--simulate`), screenshot capture (`--shot`), live `EW_FPS` bench,
and an audible-mode bot run (`EW_SOUND=1`).

## Results

### Wave data (`--wavereport`)
- Levels 1–10: authored wave files present (5–10 waves each).
- **Levels 11–50: placeholder** — 40 "no wave file yet" warnings. These levels
  currently auto-win after the build countdown (known content gap, not a crash).

### Plot check (`--plotcheck=1-10`)
All healthy: every plot has a tent spot (`noTent=0`), closest plot pairs
189–307 px apart, plot-to-road gaps 35–73 px (tightest: level 4 at 35 px).

### Balance bot (`--simulate`, expert)
| Level | Result | Lives | Strain vs target |
|---|---|---|---|
| 1 | WIN | 20/20 | 18 vs 12 |
| 2 | WIN | 20/20 | 15 vs 14 |
| 3 | WIN | 20/20 | 12 vs 16 |
| 4 | WIN | 20/20 | 23 vs 19 |
| 5 | WIN | 20/20 | 19 vs 21 |
| 6 | WIN | 20/20 | 16 vs 23 |
| 7 | WIN | 20/20 | 19 vs 25 |
| 8 | WIN | 20/20 | 12 vs 28 |
| 9 | WIN | 20/20 | 15 vs 30 |
| 10 | WIN | 15/20 | 33 vs 32 |

Expert is flawless through level 9; level 10 is the first real pressure test
(strain on target).

### Balance bot (casual/noob, levels 1–5)
Wins 1–3 flawless; first leaks at level 4 (18/20, strain 31 vs target 19) and
level 5 (16/20, strain 35 vs 21) — a difficulty step for casual players there.

### Visual (screenshot, level 1 + autobuild + wave)
Renders clean: 4 keeps built, hero on road, wave countdown/banner and HUD
legible, terrain cliffs/trees/plots read well. Heavy tilt-shift haze at
top/bottom edges is noticeable but consistent with the intended look.

### Performance (`EW_FPS`, 1600×900 live window, wave 1)
Uncapped frame rate settles at a steady **128 fps (7.8 ms)** after boot —
large headroom on this machine; early intervals spike higher (430–530 fps)
before pacing stabilises.

### Audio paths (audible bot run, `EW_SOUND=1 --simulate=1-1`)
Clean win, **zero missing-SFX warnings** — every wired cue file resolved
(builds, releases, hits, hurts, deaths, coins). Audio is not audible in this
environment, so this verifies loading/playback calls, not timbre.

## Findings ranked
1. **Content gap (known):** levels 11–50 have no wave files and auto-win.
2. **Casual difficulty step at levels 4–5** (strain overshoots target for noob).
3. Expert curve is flat until level 10 (strains 12–23 vs targets 12–32).
4. No crashes, no missing assets, no plot/layout defects in levels 1–10.
