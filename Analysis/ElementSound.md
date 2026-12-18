# Elemental and tower sounds, round 4 (2026-12-18)

The towers' and elements' sounds, remade from how the real sounds are produced. The code is in
`tools/audio/elements.py` (the layers) and `tools/audio/sfx5.py` (the 32 cues). The checks are in
`tools/audio/listen5.py`, which writes `Analysis/ElementSound/spectra_*.png` and `metrics.json`. The
previous files are archived in `audio/sfx/archive/2026-12-18-pre-elements/`.

## What each real sound is made of (research)

| Sound | How it is made | Source |
|---|---|---|
| Bow release | The click of the release, a build-up as string and limbs move, then a ~50 ms ring of limbs and string. Faster-vibrating parts sound higher. | archery acoustics notes; bowstring-dampener patents (the "twang" is the string's high-frequency oscillation) |
| Arrow hit | A surface transient, a material layer (flesh: heavy thud and a wet puff; wood: dry thunk), and the shaft vibrating ("ruler twang") | arrow-impact library notes (ZapSplat build: body thud + ruler twang) |
| Spark / lightning | A spark recorded anechoically is nearly an ideal impulse, so the space shapes it. Arcs are modelled as hum + phase shift + crackles synchronised to the cycle. Thunder is superposed N-waves, lowpassed by distance. | Farnell, *Designing Sound* (MIT Press), chapters on electricity and thunder |
| Fire | Three layers: a low roar (lapping), a hiss (outgassing), and crackle (discrete impulse events, a few loud pops) | DAFx-12 fire model; procedural-audio literature |
| Water | Each bubble rings at the Minnaert frequency, f = 3.26 m·Hz / r, with damping, and its pitch rises as it nears the surface. A splash is mostly the bubbles it entrains, not the contact itself. | Minnaert (1933); van den Doel (2005) liquid sounds; Zheng & James, *Harmonic Fluids* |
| Slime | Squish = compression; squelch = wet movement and suction. Most of it is trapped air and suction: pops, stretchy pulls and strands parting. | slime-foley library notes |
| Explosion | Five layers: transient, body, sub, mechanical/debris, tail. Debris must match the material, and the size cannot be carried by the sub alone. | explosion sound-design guides |

## How the cues use it

- **Stone Keep release.** A bright 4 ms release click, then a string thrum (15 harmonics, a small downward bend, ~110 ms ring) and two limb modes (185 and 430 Hz). A short mid-band slap follows, then the arrow's air: a band falling from about 2.3 kHz to 1 kHz as it recedes, with a fletching flutter near 60–80 Hz. The pitched pluck and its "ding" are gone.
- **Arrow hits.**
  - Flesh: a thud, a wet puff, a short wet bubble and a faint shaft buzz.
  - Armour: inharmonic metal partials (2.35, 3.72, 5.89 and 7.3 kHz), a dull knock and a short whizz away.
  - Fire arrows add ignition, crackle and hiss.
  - Poison arrows add a squelch and acid fizz.
  - Blast arrows are a small explosion.
- **Mortar.**
  - The shot: the charge's pressure, a muzzle crack, the gas burst, the iron tube ringing (196, 523 and 911 Hz) and smoke rolling out.
  - The whistle: a narrow band of air with a faint tone, rising then falling.
  - Impacts and clusters: five-layer blasts with earth clods and grit.
- **Storm Spire.**
  - Each jump: a crack, a sizzle and an arc buzz whose hum climbs D-pentatonic steps along the chain.
  - Discharge: a large crack, a long sizzle and a short thunder rumble.
  - Charge loop: arc hum, corona whine and occasional crackles.
- **Big Top water.** Splashes are a surface slap, a small cavity bubble, a cloud of 48–60 bubbles (radii 0.5–3 mm, so roughly 1–6.5 kHz, power-law sized) and droplets falling back.
- **Slag.**
  - The hit: a viscous splat, the whoomph as it catches, crackle and steam hiss.
  - The pool loop: a low roar with thick bubbles rising and bursting.
- **Specialisations.** Each element at full scale, with one quiet bell left under it as the reward cue.

## The listening pass (measured; no ears)

Each shipped OGG is decoded and checked: spectrogram, attack, decay to -30 dB, spectral centroid early and late, band shares, clipping and click metric. The defects it caught and what fixed them:

| Found | Fix |
|---|---|
| Explosions, mortar shot and fire 76–94% below 120 Hz: nearly silent on laptop speakers | The mid-band body carries them; the sub was halved. Blasts now ~65% sub with 22–27% low-mid; the mortar shot went from 94% to 64% sub. |
| Bow release 40–60% sub, boomy | The string fundamental was thinned and highpassed at 160 Hz. Now ~2% sub, 60–80% mid. |
| The bow's air sat 20–29% in the harsh 2.5–4.5 kHz band | The whoosh now starts at 2.15–2.5 kHz. Harsh share is now 7–10%. |
| The splash was one low bloop (86% at 120–500 Hz) | More and smaller bubbles, as in a real splash. Now centred near 2 kHz. |
| Wet hits and poison chirped upward for 0.25 s (cartoon "boing") | A bubble's pitch may rise at most 60%. |
| Bubbles stopped mid-ring (clicks) | Every bubble now fades out. |
| One crackle pop dominated a fire | The crackle level is set by its bed (99.5th percentile, soft limit), and the pop's knock was softened. |
| The lava pool had no hiss (0.8% air) | Hiss raised (7.5% air now). |
| Lightning jumps were a 37 ms snap with no zap after it | Sizzle and arc lengthened and raised. |

The final table is in `metrics.json`. All 32 cues have zero clipped samples.

**What this cannot check:** taste. Whether the keep's loose feels satisfying, or the mortar heavy enough, in the game's mix needs your ears. Each cue's layer levels are single numbers in `sfx5.py`, so any one of them is a one-line change.
