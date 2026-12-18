# Creature sound design: research and brief (2026-12-18)

Why round 2 failed: every living thing ran through one synthesizer (`voice()`: a harmonic pulse
through three vowel formants) with different pitch and formant scale. Change pitch and size, and you
still hear the same throat. Real creatures differ first in **how** they make sound.

## What the research says

1. **Mechanism first.** Animals make sound in different ways:
   - Mammals: a larynx (vocal folds), whose sound is shaped by the vocal tract.
   - Birds: a syrinx, two independent sources that make pure, fast-gliding tones. Their nonlinear
     coupling makes sum and difference tones; there are no vowel formants.
   - Insects: stridulation. A scraper sweeps a toothed file. Each wing stroke is one pulse, and a
     chirp is many pulses. The tooth-strike rate (2-8 kHz in field crickets) sets the pitch, ringing
     through a fixed wing resonator.
   - Frogs: a larynx pulse rings a vocal sac. The sac is tuned to the call's main frequency and
     radiates most of the energy.
   - Snakes: turbulent air (a hiss) with no voicing.
2. **Size is heard in formant spacing, not only pitch.** A longer vocal tract makes lower, closer
   formants. Dogs match growls to body size by formant dispersion, and the same holds in rhesus
   monkeys and piglets. So a big beast needs close, low formants, not just a low note.
3. **Nonlinear phenomena make a voice sound animal:** frequency jumps, subharmonics, biphonation
   (two unrelated pitches at once) and deterministic chaos (rough noise from the folds themselves).
   A clean, periodic source sounds synthetic or human.
4. **Practice in film and games:**
   - Layer 3-4 different sources per creature.
   - Keep one coherent vocal identity across idle, attack and pain.
   - Tie sounds to visible actions.
   - Heavy pitching strips the organic feel.
5. **Mix:** frequent combat sounds sit below critical cues. Cap simultaneous voices, cull the
   oldest, and let important cues duck the rest.

## Rules adopted

- **One sound-production mechanism per creature,** chosen from its body. Pitch and size are only
  the last step.
- **Hurt:** the creature's own voice (or its body's sound, if it has no voice). There are 3
  variants, and each changes the gesture itself (contour, length, roughness), not just the pitch.
- **Death:** no vocal. It is an effect of what the body is made of: shadow dissolving, straw
  collapsing, timber splintering, bones scattering, ink bursting, fire guttering out, and so on.
- **Attack:** quiet and short (about 8 dB under the hurt sounds). It is the motion only (a swipe,
  bite, claw or thump), with at most a breath. It never leads the mix.
- **Every source carries irregularity:** jitter, shimmer and, where the creature calls for it,
  subharmonics, frequency jumps or chaos.

## Each creature's mechanism

| Creature | How it makes sound | Death effect |
|---|---|---|
| Gloamling | Tiny larynx; a rolled trill (fast tongue flutter) and squeaks; very short tract | Shadow unravels into a sigh of air and a faint sparkle |
| Husk | No voice: air whistling through dry straw (a bottle-like moan), rustle | Straw collapses, settles and crackles |
| Old Bramblehorn | No larynx: groaning timber (slow stick-slip through low resonances) | Timber splinters, cracks and falls heavily |
| Thornboar | Pig larynx: nasal, pulsed grunts; squeals with chaos when hurt | Heavy fall, hoof scrape, thorn rattle |
| Bog Hopper | Frog: pulses ringing a vocal sac (croak, ribbit) | Wet splat and splash |
| Bonewalker | No lungs: jaw chatter, wind whistling through ribs | Bones scatter |
| Shade | Breath only: inhaled whispers, smeared, in a cave | Dissipates into a fading glassy tone |
| Hollow Hound | Dog larynx: growl pulses and yelps, through a hollow chest | Collapses into dust and a hollow wind |
| Wolf | Dog larynx: clean growl pulses and a yelp-whine | Falls with a paw skid |
| Mongoose | Small mammal: rapid "chirr" chatter, squeaks | Small thud and skid |
| Bat | Syrinx-like FM chirps (fast downward sweeps), leathery wings | Wings stop, tiny fall |
| Duskmoth | No voice: a wing-beat buzz (amplitude pulses), dusty scales | Wings stop in a puff of dust |
| Voidray | Whale-like biphonation: two unrelated low tones gliding | Deflates in a deep falling tone |
| Skitterling | Stridulation: syllables of tooth-strike pulses | Chitin cracks, legs curl (slowing clicks) |
| Ink Slime / Inklet | Bubbles (pitch set by size, with a rising chirp), viscous squelch | Bursts into many bubbles and spatters |
| Nehebkau | Turbulent hiss, tongue flicks, scale rattle | Slumping coil, long scale drag, a last exhale |
| Ifrit | No larynx: combustion roar shaped by a "throat" of fire | Fire gutters out, embers hiss |
| Elf | Human: airy, light exhaled effort | Light fall, cloth, leaves |
| Goblin | Human: nasal, raspy, cackling | Fall with a clatter of small gear |
| Magus | Human: controlled voice, resonant hum | Ward shatters (glass), body falls |
| Shinobi | Trained silence: sharp unvoiced exhales | Smoke puff, soft fall |
| Rakshasa | Demon: roar with biphonation and chaos, very long tract | Huge fall, iron, dust |
| Old Yogi | Closed-mouth hum (nasal "mm"), calm | A singing bowl fades, a soft sit |

**Heroes** are human, each with a different style of voice:
- Maren: older and steady, a voiced "hn!" effort.
- Corvin: mostly breath, a quiet archer.
- Ottilie: young and bright, with quick rises.
- Gorran: a big chest, vocal fry and subharmonics.

**Companions:**
- Lion: a roar with subharmonics and chaos, on a long tract.
- Wolf: canine.
- Parrot: a two-source syrinx with fast frequency modulation.
- Armadillo: snuffles and snorts (nasal noise bursts) and shell clicks.

## Sources
- [Creature voice tutorial (A Sound Effect)](https://www.asoundeffect.com/creature-voice-tutorial/)
- [Creature sound design for games (shapingwaves)](https://www.shapingwaves.com/crafting-convincing-powerful-and-emotional-creature-sound-design-for-games/)
- [Alien voice design guide (Screambeast)](https://www.screambeast.com/blog/alien-voice-design-practical-creature-guide)
- [Nonlinear phenomena in animal vocalisation (PMC11966166)](https://pmc.ncbi.nlm.nih.gov/articles/PMC11966166)
- [Nonlinear dynamics in bioacoustics (Anthropological Science)](https://www.jstage.jst.go.jp/article/ase/126/1/126_171130/_article)
- [Static and dynamic formant scaling conveys body size and aggression](https://www.ncbi.nlm.nih.gov/pmc/articles/PMC8753157/)
- [Vocal-tract resonances as indexical cues in rhesus monkeys](https://www.ncbi.nlm.nih.gov/pmc/articles/PMC2361420/)
- [Vocal allometry in piglets](https://www.ncbi.nlm.nih.gov/pmc/articles/PMC4920241/)
- [Body size and call frequency across mammals (Sci Rep 2017)](https://link.springer.com/article/10.1038/srep41070)
- [Two-source interaction in the chickadee syrinx (PMC3187623)](https://pmc.ncbi.nlm.nih.gov/articles/PMC3187623)
- [Bush-cricket stridulation (PMC3958512)](https://pmc.ncbi.nlm.nih.gov/articles/PMC3958512)
- [Mechanical phase shifters in cricket wings (Montealegre et al. 2009)](https://strathprints.strath.ac.uk/19362/1/Montealegre_etal_JEB_2009_Mechanical_phase_shifters_for_coherent_acoustic_radiation.pdf)
- [Vocal sac (overview)](https://en.wikipedia.org/wiki/Vocal_sac)
- [Treefrog vocal sac radiation (eLife)](https://elifesciences.org/articles/39946.pdf)
- [Dynamic game audio mix (Splice)](https://splice.com/blog/dynamic-game-audio-mix/)
- [Side-chaining in Wwise (MCV)](https://mcvuk.com/development-news/audio-guide-side-chaining-in-wwise/)
- [Valve soundmixers](https://developer.valvesoftware.com/wiki/Soundmixers.txt)
- [Designing Sound, "Mammals" practical (Farnell)](https://mitp-content-server.mit.edu/books/content/sectbyfn/books_pres_0/8375/designing_sound.zip/practical29.html)
