# Ember & Coals — Complete Audio Plan (10 Phases)

> Every place the game needs a sound, inventoried from three sources and planned
> into 10 production phases. Each phase *produces finished audio* (composed
> scores → rendered OGG → wired into the engine → QA'd), not just planning.
>
> Sources: (A) design intent in `docs/AUDIO.md`; (B) code-verified trigger points
> in `src/` (checked for this plan); (C) existing assets — 12 shipped loops in
> `audio/` and 158 archived one-shots in `tools/audio/archive/sfx/` with scores
> in `tools/audio/archive/library_sfx.py`.
>
> Outdated note: `docs/AUDIO.md:347` claims `src/game/sound.cpp` already has a cue
> list/voice mixer — it does not. Current engine is 108 lines of music/nature
> streaming only (`src/game/sound.cpp`); there is not one `LoadSound`/`PlaySound`
> call in `src/`. Phase 1 builds the missing SFX engine.

## 0. Global rules (from `docs/AUDIO.md:32`, applied to every phase)

- **Composed, never randomised.** Notes, timings, envelopes, filter moves are
  written in score files under `tools/audio/`; noise is raw material shaped by a
  written envelope/filter (`tools/audio/synth.py`). Seeds only vary breath/skin/
  bow texture, never pitch or rhythm choices.
- **Pitch discipline:** home key D Dorian; tonal SFX in key (arrows D/A, chimes
  pentatonic D–E–F#–A–B, coins A–D) so battles form chords.
- **Rounded transients:** 2–8 ms fade-in on every attack; impacts thud, never crack.
- **No harsh top:** SFX low-passed < ~9 kHz, music < ~12 kHz; nothing loud in the
  2.5–4 kHz band.
- **Loudness budget:** music ≈ −20 LUFS, ambience ≈ −28 LUFS, SFX peak −9 dBFS,
  whole mix ceiling −6 dBFS. Loudest game sound (boss) only ~6 dB above a tower shot.
- **Variants:** 3–5 composed variants per frequent sound; engine adds ≤ ±2% pitch,
  ±1.5 dB. No random detune as a substitute for variants.
- **Crowd control:** max 3 simultaneous copies of one cue (oldest fades); dense
  hits collapse into a "swarm" layer (one sound per ~80 ms per family).
- **Space:** stereo pan follows screen x (±60%); engine trims gain with camera
  distance.
- **Delivery:** 44.1 kHz review WAV in `tools/audio/out/lib/`, game OGG Vorbis
  q5–6 in `audio/sfx/`, named `cue_variant.ogg` (`keep_release_1..4.ogg` style).
  Every phase ends with `tools/audio/qa.py` numbers (LUFS, harsh %, clicks, seam)
  plus a listening checkpoint in-game.

## 1. Engine foundation required (built in Phase 1, used by all)

`src/game/sound.cpp` grows from music-only to three buses:

| Bus | Content | Mechanism |
|---|---|---|
| Music | stems/loops | existing `LoadMusicStream` tracks + crossfade (`step()`) |
| Nature | beds, weather, spots | existing tracks + scheduled spot one-shots |
| SFX | one-shots, loops-cues | new: `LoadSound` bank + `LoadSoundAlias` voice pool |

New API: `sound::play(Cue, pan, gain, pitch)`; looped-cue channels
(`loopStart/loopStop/loopGain`) implemented as extra music-stream tracks for the
few true loops (Heartflame crackle, slag hiss, spire charge, march layer,
levitate hum, rift drone). Per-cue rate limiting + swarm collapse in the wrapper.
Settings: `fxVol` today drives *nature* (`sound::setVolumes(music, fx)` →
`natureVol`); Phase 1 splits it into Music / Nature / SFX volumes in
`settings.h` + Settings screen, each with a test sound. All trigger sites below
were verified in code.

## 2. Complete cue inventory (where audio is needed)

### A. UI & flow (menus, HUD, meta screens)
ui_hover, ui_click, ui_confirm, ui_back, ui_error, ui_toggle_on/off, slider tick,
panel open/close, notify bell, pause/resume, speed up/down, coin batch, gem,
save-slot select/delete, map stone hover/unlock/realm-enter, hero-hall buy/select,
settings volume test. **Archive already has:** `ui_*` ×9, `notify`, `pause`,
`resume`, `speed_up/down`, `coin_1..3`, `gem`, `tick` (19).

### B. Game flow events (director + notify kinds, `waves.h:76`, `notify.h:14`)
WaveIncoming (horn far), WaveStarted (horn D–A + first drum), Cleared (resolved
harp chord), NewEnemy/NewTier (soft bell motif), Boss (see §E phase 7),
AllCleared→Victory (stinger + 3 braziers in key + stats ticking + new-best bell),
Defeat stinger, early-call (horn + coin), breach/HeartHurt merged ticks.
**Archive:** `wave_start/clear/early`, `victory`, `defeat`, `brazier_n1..3`,
`new_best` (9).

### C. Towers (all five + shared system, hooks in `towers.cpp`)
Shared: plot-hover knock, build (3-stage, per-tower chord), upgrade Lv2/Lv3
(climbing), specialise (signature per spec), sell (reverse+coins), targeting
tick, select lift. Keep: draw creak, release ×4, long-shot flight swish, hit
flesh/armour/ground, Fire/Poison/Blast variants. Mortar: fire, long-lob whistle,
impact, cluster puffs ×4, slag pool hiss loop. Spire: charge hum loop, chain
×1–5 pitched pentatonic, idle shimmer. Big Top: lob, splash/slow squelch, wand
send-back gliss+pop, Pip stunts (selected only). Firefly: release, mark chime,
mark-expire reverse chime.
**Archive:** `arrow_*` ×10, `build_*` ×5, `spec_*` ×5, `mortar_*` ×4, `cluster`,
`slag`, `spire_chain_x1..5`, `pip_*` ×3, `firefly_*` ×2, `upgrade_lv2/3`, `sell`
(41). Missing: draw, flight, armour/ground hits, build-stage detail per tower,
charge hum, mark-expire, wand landing pop.

### D. Enemies (hooks in `enemies.cpp` spawn/damage/kill/update)
System: mandala-form drone, rise whoosh, lake bloop, sky canvas/creak/landing,
march group loop (density-driven), hurt voices (heavy only, throttled), death
(normal/heavy/flyer), status ticks (burn sizzle, poison glug, slow drone, stun
tweet — all rate-limited). Traits ×12: Weave swish, Charge snort+rumble,
Hop hup/land, Split plip→2, Revive clatter down/up, Phase vwoom out/in, Pack
call, Ward bell + glassy shielded-hit, Dodge whiff, Brute rage growl, Levitate
hum loop, Slip skid. Families ×30 kinds mapped to 10 voice classes:
small (Gloamling, Skitterling, Bat), beast (Thornboar, Hollow Hound, Wolf),
husk, flyer (Duskmoth, Voidray), heavy (Elder Bramble), slime (Ink Slime/Inklet),
spirit (Shade), serpent (Nehebkau ×2), fire (Ifrit ×2), folk (Elf, Goblin,
Mongoose), undead-bone (Bonewalker), magus (Magus ×2), shinobi (×2), brute
(Rakshasa ×2), yogi (×2). Enhanced tier = same cue −3 semitones via engine pitch.
Boss: 0.5 s silence, horn + deep drum, individual footsteps.
**Archive:** `hurt_*` ×30 (10 classes × 3), `death_*` ×20 (10 × 2), `boss` (51).
Missing: everything trait/spawn/march/status above.

### E. Heartflame (hooks in `world_scene.cpp` render/update)
Idle crackle loop (gain by camera centrality), leak "whumpf", low ≤30%
heartbeat 60 bpm, critical ≤10% heartbeat 80 bpm + thinning crackle,
extinguished long exhale. **Archive:** `heart_hit_1/2`, `heart_out` (3).
Missing: both heartbeat loops, idle crackle loop.

### F. Heroes / aide / pets (hooks in `heroes.cpp`, `hero_moves.cpp:339 cast()`, `hero_pet.cpp`)
Shared: select motif, order acknowledge, arrive settle, footsteps per terrain
(grass/road/stone/water), hurt grunt (throttled), down/respawn motifs,
skill-ready tink, level-up bell. Per hero (Maren horn, Corvin flute, Ottilie
clarinet, Gorran cello+taiko): basic attacks, shield-bash (Maren 3rd), piercing
shaft (Corvin 4th), reflexes (Corvin leap-back, Ottilie Hearth Ring blink),
skills ×12 actual — Lantern Flare, Lamp Ward, Last Light; Hail of Shafts,
Pinning Shot, Rain of the Long Grass; Ember Rain, Firewall, Phoenix Cinder;
Ground Slam, Earthsplitter, Mountain's Hold. Aide = same cues +2 st, −3 dB.
Pets ×4: lion chuff/pounce/roar, wolf yip/growl/howl, parrot trill/coal-whistle/
dive, armadillo curl-click/roll/wall-thunk; down/back fall-rise per animal.
**Archive:** `hit_*` ×13 (Maren 3+shield, Corvin 3, Ottilie 3, Gorran 3),
`ab_*` ×12 (exactly the 12 skills), `hero_down/up`, `pet_howl/parrot/roar/roll`
(33). Missing: motifs, footsteps, select/order/arrive, hurt, skill-ready,
pet order/down/up sounds, cast whoosh layer.

### G. World ambience & weather (hooks in `sound.cpp` day/night crossfade)
5 biome day beds + night bed (shipped), rain 3-layer, snow hush, wind gusts,
**ash layer (missing in engine and files)**, dawn birds entering one-by-one,
dusk crickets, spot sounds per biome (birds/crickets/owl/woodpecker/cuckoo/
sheep/skylark/eagle…), pond lapping, stream, farmhouse/windmill creaks,
emitter sounds (fireflies twinkle, embers crackle, leaves skitter, spores puff,
sparkles grains; mist = treble duck). **Archive:** `amb_meadow_day` (1 pilot).

### H. Editor (hooks in `editor.cpp`, `overworld_edit.cpp`)
Tool select tick, place "pop", erase brush (rate-limited), sculpt scrape,
slider commit chord, undo/redo swoosh, validation error knock, save chime,
load-panel open, overworld stone drag. All new (small set).

### I. Music (states in `docs/AUDIO.md:99`)
Home theme, Map light, Map dark ("Under the Ash"), Build, Calm ×5 biome
variants, Peak (2 intensity layers), Boss, Victory stinger, Defeat stinger,
studio ident. Pause = duck + (Phase 3 decision) pre-rendered low-passed variant
stems, since raylib streams expose no filter.
**Archive:** old `music_*` ×4 (superseded by current 3 themes in `audio/`),
`studio_ident` (5) — recompose as stems, don't reuse blindly.

**Totals:** ~230 distinct cues needed (incl. variants ≈ 380 files); 158 archived
one-shots cover roughly half the one-shot list. Nothing in §D traits, §E loops,
§G spots, §H editor, or stem music exists yet.

---

## Phase 1 — SFX engine + UI sound set

**Produce:** engine (cue bank, voice pool with `LoadSoundAlias`, pan/gain/pitch,
rate-limit + swarm wrapper, looped-cue channels, Music/Nature/SFX settings with
test sounds) and the full UI set: hover, click, confirm, back, error, toggle
on/off, slider tick, panel open/close; notify kinds mapped to 4 cue classes
(info bell, urgent pulse, HeartHurt merged tick, NoEmbers knock).
**Reuse:** `ui_*` ×9, `notify`, `tick`, `pause`, `resume`, `speed_up/down`.
**New compose:** slider tick, panel open/close pair, merged-leak tick, settings
test clicks (one per bus).
**Wire:** every `ui::button`/`pui::plateButton`/`WorldScene::button` release,
`notify::push/pushCount` (`src/game/ui/notify.cpp`), speed/pause controls.
**Gate:** every clickable control in Home/Map/Settings/Pause/HUD sounds correct
on press-origin (no drag-in firing); volumes independent; ≤10 hover/s.

## Phase 2 — Game-flow & meta sounds

**Produce:** wave incoming/started/cleared/final-horn, early-call horn+coin,
victory (stinger bed + brazier_1/2/3 sequence in key + stats-ticking music box +
new-best bell), defeat (falling hook, cello, silence), coin batch shimmer, gem
chime, HeartHurt/HeartLow/HeartCritical notification tiers, story-card speaker
motif tick (quiet, per hero — final motifs in Phase 8, placeholder notes now),
map sounds (stone hover pitched by tier, unlock chime ladder + stone settle,
realm-enter breath), save-slot select/delete-confirm, Hero Hall buy/select/error.
**Reuse:** `wave_*` ×3, `victory`, `defeat`, `brazier_n1..3`, `new_best`,
`coin_1..3`, `gem`, `heart_hit_1/2`.
**New compose:** coin-batch (meta-streamed by engine count), stats-ticking,
map stone/unlock/realm trio, slot sounds, Hero-Hall buy (mallet-on-metal + motif).
**Wire:** `WaveDirector` events (`waves.h:76`), `notify` kinds, `level_end.cpp`
result card, `world_menus.cpp` slots/map, `meta_screens.cpp` purchases.
**Gate:** a full win and a full loss can be followed by ear alone.

## Phase 3 — Adaptive music stems

**Produce (composed scores → stem loops, 32–64 bars each, bar-aligned):**
Home/Light-Map/Dark-Map themes with signature hook; Build ("Laying Stones");
Calm variants ×5 biomes; Peak base + intensity layer 2; Boss ("The Tall Shadow",
hook inverted); Victory/Defeat stingers; studio ident (4 s). Pause handled by
crossfade to pre-rendered low-pass stem variants.
**Reuse:** current 3 themes in `audio/` as arrangement references (melodies
kept where good; re-rendered as stems — old `music_*` archive files retired);
`studio_ident` re-rendered to spec.
**Engine:** stem player in `sound.cpp` — stems share length and (re)start
together on state change (bar-quantised switch by delaying to next bar via the
sim clock); intensity layers crossfade by live enemy count/closest-progress.
**Gate:** 10-minute soak per state with no audible seam/drift; −20 LUFS music bus.

## Phase 4 — Nature, weather & spot sounds (Light realms)

**Produce:** audit/re-render the 12 shipped beds to one spec; new **ash layer**;
rain third layer (roof drips pitched pentatonic); snow hush already gain-based —
add powder-slide spot; windy gust layer synced to the visual `windAt()` gusts;
dawn/dusk spot schedules (birds entering one-by-one, crickets fading in);
per-biome spot sets (Meadow larks/bees/cowbell; Forest woodpecker/cuckoo/owl;
Downs sheep/skylark/curlew; Heights eagle/rockfall; Grassland hawk/seedheads)
on a quiet random scheduler, pan by screen side; pond/stream spots gated to
on-screen water; emitter sounds for fireflies/embers/leaves/spores/sparkles
(≤ −30 LUFS).
**Reuse:** `audio/nature_*.ogg`, `amb_meadow_day` pilot.
**Wire:** `sound::setNature` extensions (spot scheduler + emitter cues driven by
`Particles` emitter kinds), pond visibility from `view.visible`.
**Gate:** each biome × {dawn, day, dusk, night} × {clear, rain, snow, windy, ash}
loops seamlessly; no spot repeats audibly within its cooldown.

## Phase 5 — Towers I: shared system + Stone Keep

**Produce:** plot-hover knock; build 3-stage motif ×5 towers (chords D/G/A/F/Bm);
upgrade Lv2/Lv3 climbing motifs; specialise signatures; sell reverse+coin trickle;
targeting tick; select lift; Keep family complete: draw creak, release ×4
(D3/A2 alternate), long-shot flight swish, hit flesh/armour/ground, Fire
ignition+crackle, Poison wet-pluck+bubble, Blast "pomf".
**Reuse:** `build_*` ×5, `spec_fire/poison/blast`, `arrow_loose_1..4`,
`arrow_hit_1..3/blast/fire/poison`, `upgrade_lv2/3`, `sell`, `coin_*`.
**New compose:** draw, flight, armour/ground hits, plot-hover, select, targeting.
**Wire:** `Towers::build/upgrade/specialise/sell` (`towers.cpp:630`), arrow
loose/hit sites (`towers.cpp:753,780`), `Particles::impact` as the hit-sound hub.
**Gate:** spec arrows identifiable by ear; 20-archer volley stays under swarm cap.

## Phase 6 — Towers II: Mortar, Spire, Big Top, Firefly Jar

**Produce:** Mortar fire (×2 exist) + recoil creak, long-lob whistle, impact
(×2), Cluster 4-puff rhythmic run, Slag hiss **loop** tied to `FirePatch` life.
Spire: idle-charge hum **loop** (gain by charge), chain tink ×5 pentatonic climb,
hit fizz, idle shimmer. Big Top: splash squelch, slowed-group tape drone layer
(throttled, not per-foe), wand gliss→pop landing, Pip stunt cues (select-only).
Firefly: release cloud, mark chime, expire reverse-chime.
**Reuse:** `mortar_fire_1/2`, `mortar_land_1/2`, `cluster`, `slag`,
`spire_chain_x1..5`, `pip_lob/splash/wand`, `firefly_release/mark`.
**New compose:** whistle, recoil, charge hum, mark-expire, wand pop, Pip stunts.
**Wire:** `updateMortar/updateStorm/updateBigTop/updateFireflies`,
`Particles::coalBurst/slagSplash/zap/muzzle` (`particles.cpp:451,469,510,531`),
loop start/stop with patch/charge lifetimes.
**Gate:** a Spire chain reads as a rising scale; slag loop never outlives its pool.

## Phase 7 — Enemies: system, traits, families, boss

**Produce:** mandala-form drone + reversed bell; rise whoosh; lake bloop; sky
canvas flap + rope creak + landing; **march loop** (1–2 layers crossfaded by
on-screen enemy count); hurt/death voice classes (10) with enhanced-tier pitch;
status ticks (burn/poison/slow/stun, per-family rate limits); all 12 trait
sounds; boss arrival (duck-silence → horn + taiko) + individual boss footsteps.
Family→class map (30 kinds) written into the cue sheet; folklings get their
class cue +1 semitone character variant where the class already splits.
**Reuse:** `hurt_*` ×30, `death_*` ×20, `boss` — audit each against the family
map, re-render weak ones, keep the rest.
**Wire:** `Enemies::spawn` (arrivals), `damage()`→hurt (heavy-only throttle),
`kill()`→death (`enemies.cpp:261`), trait state fields in `update()`,
`Particles::impact` hit layering, march density from `list.size()` per frame.
**Gate:** 60-enemy wave: march layer audible, no voice stacking, boss arrival obvious.

## Phase 8 — Heroes, aide & companions

**Produce:** per-hero motifs (Maren horn, Corvin flute, Ottilie clarinet,
Gorran cello+taiko) for select/order/arrive; footsteps ×4 terrains; hurt grunts;
down/respawn motifs; skill-ready tink; level-up bell; basic attacks complete
(Maren swish×2+shield, Corvin pluck+pierce, Ottilie puff, Gorran thud+overhead)
+ reflex cues (leap, Hearth Ring blink); 12 skill casts as cast+impact pairs
(archive `ab_*` covers impacts; add cast whoosh layer); aide = engine pitch/gain
transform, no new renders except motif variants; pets: lion chuff/pounce/roar,
wolf yip/growl/howl, parrot trill/coal-whistle/dive, armadillo curl/roll/wall,
per-pet down/up.
**Reuse:** `hit_*` ×13, `ab_*` ×12, `hero_down/up`, `pet_howl/parrot/roar/roll`.
**Wire:** `Heroes::cast` (`hero_moves.cpp:339`), strike sites, pet AI
(`hero_pet.cpp`), terrain query for footsteps (`roadDist/wetDist/tierAt`).
**Gate:** each hero identifiable by motif alone; abilities match screen shake timing.

## Phase 9 — Heartflame, world events & editors

**Produce:** Heartflame idle crackle **loop** (gain by camera centrality),
low/critical heartbeat loops (60/80 bpm, crossfade by lives fraction), defeat
exhale tail; rift/mandala proximity drone (screen-gated, quiet); pond/stream
screen-gated spots (from Phase 4 sets, positioned); farmhouse/windmill creaks
where props exist; sandbox lantern place/remove thunks; editor set: tool tick,
place pop, erase brush, sculpt scrape (terrain-pitched), slider-commit chord,
undo/redo swoosh, validation knock, save chime; overworld editor ticks.
**Reuse:** `heart_hit_1/2`, `heart_out`.
**Wire:** `WorldScene` heart state (`heartShown/heartFlash`), editor input
hooks, `view.visible` gating, loop gain updates per frame.
**Gate:** low-heart heartbeat is unmistakable but not annoying at 3 min exposure.

## Phase 10 — Dark realms pass & final mix

**Produce:** cold variants of all 5 biome beds (hollow wind, bowed-metal moans,
slow ticks, still drips); dark level-music stems (detuned harp, low drone —
arrangement decision from Phase 3 stems); Gloam edge-crossing breath (subtle,
throttled — only if playtests like it); spore-pop + crawler sounds if Phase 7
left hooks; ash-weather default bed for Dark.
**Mix pass:** per-bus loudness audit (music −20, nature −28, SFX peaks −9,
ceiling −6 LUFS-measured), swarm/voice-limit stress test (60 foes, all towers,
all skills), pan/distance audit, settings-volume verification, `qa.py` sweep
over every shipped file, `docs/AUDIO.md` status rewrite.
**Gate:** full campaign-level soak (build → waves → boss → victory) stays inside
budget with no clipping, clicks, or seam; cue sheet shipped as `docs/AUDIO_CUES.md`.

---

## Cue-count summary per phase

| Phase | New/re-rendered cues | Reused archive | Files shipped (incl. variants) |
|---|---|---|---|
| 1 UI + engine | ~10 | 19 | ~29 |
| 2 Flow & meta | ~14 | 9 | ~23 |
| 3 Music stems | ~14 pieces (× stems) | 3 themes as ref | ~40 stem files |
| 4 Nature & spots | ~45 | 12 beds + 1 | ~58 |
| 5 Towers I (Keep) | ~14 | 32 | ~46 |
| 6 Towers II | ~12 | 16 | ~28 |
| 7 Enemies | ~35 | 51 | ~86 |
| 8 Heroes & pets | ~40 | 33 | ~73 |
| 9 Heartflame/world/editor | ~22 | 3 | ~25 |
| 10 Dark realms & mix | ~10 (+remix) | — | ~12 loops |

**Sequencing rationale:** Phases 1–2 make the game *respond* to sound everywhere
the player touches; Phase 3–4 deepen place; 5–8 cover combat in shooting order
(towers → enemies who receive → heroes who intervene); 9–10 finish the world and
lock the mix. Each phase ends in a listening checkpoint (`docs/AUDIO.md:361`
rule) before the next begins — no phase is "done" on numbers alone.

*Skipped: listening to any archived/rendered audio (this plan is inventory +
architecture, not audition); `tools/audio/archive/sound_runtime_synth.*` retire/
revive decision (defer to Phase 1 — current streaming engine is the keeper).
Risk: music-stem sync and looped-cue management are the two real engine unknowns;
both are contained in Phases 1/3 designs above.*
