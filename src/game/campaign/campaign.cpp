// Act I, Chapters I-II: Hearthmeadow (levels 1-5) and Goldensweep (levels 6-10). Designs and their reasons are in docs/CAMPAIGN.md;
// each level adds one idea to the last:
//   1 The Last Lane      build keeps; enemies die            a straight lane, 4 plots
//   2 Millrace Bend      a bend: one keep sees the road twice; Husks: upgrade
//   3 Orchard Rows       an S through the orchard: overlap your keeps; Skitterlings weave
//   4 Hedgerow Crossing  two lanes join: hold the junction; Thornboars charge
//   5 Bramble Hill       three long sweeps up the hill; Old Bramblehorn (boss)
//   6 Windgate           one long arc over the prairie; Duskmoths fly over everything
//   7 Stone Mile         a long straight under a ridge; the Cinder Mortar; Goblin mobs
//   8 The Split          the road forks to two Heartflames; Wolf packs
//   9 Harvest Ring       the road rings the old stones to the flame in their middle; Bats, Mongooses
//  10 Eye of the Sweep   two roads, one long loop; Elves; Old Bramblehorn returns, stronger (boss)
// Coordinates use a 1600 x 900 design inset centered inside the 2000 x 2000 world. A plot sits at
// least ~75 screen px (~110 ground px) from the road's centre so a base keep clears the road.
#include <filesystem>
#include <cstdio>
#include "game/campaign/campaign.h"
#include <algorithm>

namespace ew {

namespace {

using K = EnemyKind;

Prop P(Element e, int style, float x, float y, int dir = -1, float scale = 1) {
  Prop p; p.el = e; p.style = (uint8_t)style; p.variant = (uint8_t)((int)(x * 7 + y * 13) & 255); p.pos = { x, y }; p.scale = scale; p.dir = (int8_t)dir; p.phase = (x + y) * 0.01f;
  return p;
}
enum { MILL = 0, HOUSE, BARN, STACK, WELL, SCARECROW, SHRINE, FENCE, CART, SIGN };
void row(std::vector<Prop>& v, Element e, int style, float x0, float x1, float y, float step, int dir = -1) {
  for (float x = x0; x <= x1 + 0.5f; x += step) v.push_back(P(e, style, x, y + (dir >= 0 ? 0.0f : (int)(x / step) % 2 ? 6.0f : -6.0f), dir));   // hedges (set facing) stand in a line
}

std::vector<LevelDesign> build() {
  std::vector<LevelDesign> L;
  const char* CH1 = "Chapter I: Kindling";
  const char* CH2 = "Chapter II: The Open Road";
  using E = Element;

  // ---------------------------------------------------------------- 1. The Last Lane
  // A farm lane with one soft dip, coming in from beyond the hedges to the farmhouse.
  {
    LevelDesign d;
    d.number = 1; d.name = "The Last Lane"; d.chapter = CH1; d.realm = "Hearthmeadow";
    d.line = "The farm at the end of the lane went cold last night. I've brought it the last coal.";
    d.lesson = "Raise keeps beside the road. What comes up it, they shoot.";
    d.seed = 0x1A57; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 60, 520 }, { 130, 516 }, { 430, 470 }, { 760, 505 }, { 1060, 560 }, { 1280, 525 }, { 1420, 450 } };
    y.plots = { { 440, 395 }, { 750, 580 }, { 1020, 480 }, { 1270, 610 } };
    y.wood = 0.05f; y.clutter = 0.3f;
    y.spawn = 3;   // they come down the lane from beyond the screen
    y.props = {
      P(E::Structure, HOUSE, 1450, 280, 0), P(E::Structure, BARN, 1200, 250, 0), P(E::Structure, CART, 1330, 340, 2),
      P(E::Structure, STACK, 1060, 290), P(E::Structure, STACK, 1000, 255), P(E::Structure, STACK, 960, 310),
      P(E::Structure, WELL, 1460, 610), P(E::Structure, SCARECROW, 560, 700, 0), P(E::Structure, SIGN, 220, 450, 0),
      P(E::Structure, FENCE, 300, 610, 0), P(E::Structure, FENCE, 400, 620, 0), P(E::Structure, FENCE, 880, 650, 0), P(E::Structure, FENCE, 980, 660, 0),
      P(E::Structure, FENCE, 600, 380, 0), P(E::Structure, FENCE, 700, 385, 0),
    };
    d.beats = {
      { StoryBeat::Start, 0, "Maren", "They'll come up the lane. Click a bare plot beside it to raise a keep." },
      { StoryBeat::FirstBuild, 0, "Maren", "Good. A keep looses at anything in reach. Two see more of the road." },
      { StoryBeat::WaveStart, 1, "Maren", "When you're ready, call the next wave early. It pays embers." },
      { StoryBeat::WaveStart, 4, "Maren", "Darker ones. Nightlings: Gloamlings that drank longer. Twice the hide." },
      { StoryBeat::Victory, 0, "Maren", "The farm's warm again. Come on, there's more road." },
    };
    L.push_back(d);
  }

  // ---------------------------------------------------------------- 2. Millrace Bend
  // Out of the hill and round the mill pond in one broad bend; a keep inside it sees the road twice.
  {
    LevelDesign d;
    d.number = 2; d.name = "Millrace Bend"; d.chapter = CH1; d.realm = "Hearthmeadow";
    d.line = "The mill's wheel has stopped. Something in the millpond is watching the bend.";
    d.lesson = "A keep in the bend sees the road twice. Raise what you have before you build more.";
    d.seed = 0x2B11; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 120, 235 }, { 200, 242 }, { 560, 232 }, { 880, 275 }, { 1080, 390 }, { 1110, 530 }, { 960, 650 }, { 660, 690 }, { 410, 655 }, { 280, 590 } };
    y.plots = { { 1005, 455 }, { 565, 305 }, { 1215, 550 }, { 680, 765 }, { 385, 555 } };
    y.ponds = { { { 690, 470 }, 92, 50, 0 } };
    y.wood = 0.10f; y.clutter = 0.4f;
    y.spawn = 3;   // they walk in from off screen
    y.props = {
      P(E::Structure, MILL, 820, 445, 0), P(E::Structure, CART, 560, 560, 3), P(E::Structure, STACK, 860, 540),
      P(E::Structure, HOUSE, 1390, 260, 0), P(E::Structure, STACK, 1270, 240), P(E::Structure, STACK, 1320, 330),
      P(E::Structure, WELL, 170, 700), P(E::Structure, SIGN, 330, 180, 0), P(E::Structure, SCARECROW, 1340, 760, 0),
      P(E::Structure, FENCE, 1220, 720, 0), P(E::Structure, FENCE, 1320, 700, 0), P(E::Structure, FENCE, 420, 160, 0), P(E::Structure, FENCE, 760, 170, 0),
    };
    d.beats = {
      { StoryBeat::Start, 0, "Maren", "Bends are where keeps see the most road. Put one inside it." },
      { StoryBeat::FirstUpgradeReady, 0, "Maren", "Click your keep: you can raise it. A raised keep is worth two new ones." },
      { StoryBeat::WaveStart, 2, "Maren", "Out of the millpond! They come from the water too." },
      { StoryBeat::Victory, 0, "Maren", "Gloamlings and Nightlings both. The dark is learning to mix its kinds." },
    };
    L.push_back(d);
  }

  // ---------------------------------------------------------------- 3. Orchard Rows
  // A lazy S down through the orchard: two wide turns, blossom rows between the runs.
  {
    LevelDesign d;
    d.number = 3; d.name = "Orchard Rows"; d.chapter = CH1; d.realm = "Hearthmeadow";
    d.line = "The orchard rows hide the road. Something small and quick is running between the trees.";
    d.lesson = "Skitterlings weave. A keep at level III can learn fire, venom or blast arrows.";
    d.seed = 0x3C0D; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 300, 215 }, { 360, 218 }, { 700, 235 }, { 900, 330 }, { 890, 460 }, { 690, 540 }, { 520, 620 }, { 560, 740 }, { 880, 775 }, { 1180, 715 }, { 1330, 640 } };
    y.plots = { { 810, 395 }, { 680, 630 }, { 1070, 665 }, { 520, 145 }, { 1275, 575 }, { 485, 535 } };
    y.wood = 0.03f; y.clutter = 0.25f;
    y.spawn = 1;   // a rune mandala in the grass
    auto& pr = y.props;
    row(pr, E::Tree, 9, 450, 680, 335, 76);       // the orchard: blossom rows between the runs
    row(pr, E::Tree, 9, 980, 1300, 470, 80);
    row(pr, E::Tree, 9, 380, 1340, 862, 80);
    row(pr, E::Tree, 9, 640, 980, 118, 85);
    pr.push_back(P(E::Structure, HOUSE, 1410, 340, 0)); pr.push_back(P(E::Structure, WELL, 1330, 420));
    pr.push_back(P(E::Structure, STACK, 1250, 230)); pr.push_back(P(E::Structure, STACK, 1190, 260));
    pr.push_back(P(E::Structure, CART, 1110, 330, 2)); pr.push_back(P(E::Structure, SCARECROW, 1040, 230, 0));
    pr.push_back(P(E::Structure, SIGN, 250, 290, 0)); pr.push_back(P(E::Structure, FENCE, 200, 430, 0)); pr.push_back(P(E::Structure, FENCE, 290, 560, 0));
    d.beats = {
      { StoryBeat::Start, 0, "Maren", "Raise a keep to its third level and choose: fire, venom, or blast." },
      { StoryBeat::WaveStart, 1, "Maren", "Skitterlings. They won't walk straight. Blast arrows catch the weave." },
      { StoryBeat::WaveStart, 5, "Maren", "The quick ones grew teeth. Hold the end of the rows." },
      { StoryBeat::Victory, 0, "Corvin", "Nice shooting, for a farm girl. Corvin, roadwarden. I'm going your way." },
    };
    L.push_back(d);
  }

  // ---------------------------------------------------------------- 4. Hedgerow Crossing
  // Two lanes, one from the west hedges and one up from the south fields, meet at the shrine and
  // run on together to the farm.
  {
    LevelDesign d;
    d.number = 4; d.name = "Hedgerow Crossing"; d.chapter = CH1; d.realm = "Hearthmeadow";
    d.line = "Two lanes meet at the hedge. Goblins in the barley, more than arrows can count.";
    d.lesson = "Mobs come close together: the Cinder Mortar's shells burst among them.";
    d.seed = 0x4D22; d.weather = Weather::Clear; d.purse = 340;   // two lanes: a keep more to start
    auto& y = d.layout;
    y.road = { { 60, 235 }, { 130, 240 }, { 430, 258 }, { 660, 345 }, { 830, 455 }, { 1090, 475 }, { 1310, 452 }, { 1450, 420 } };
    y.entries = { { { 380, 900 }, { 390, 830 }, { 480, 700 }, { 650, 560 }, { 830, 455 } } };
    y.plots = { { 900, 560 }, { 990, 400 }, { 1110, 550 }, { 325, 170 }, { 670, 465 }, { 550, 760 }, { 1320, 525 } };   // P0 by the trunk, P4 in the merge (the sweep: plots on one entry saw a third of the foes)
    y.wood = 0.06f; y.clutter = 0.35f;
    y.spawn = 3;   // both lanes come in from off screen
    auto& pr = y.props;
    row(pr, E::Bush, 4, 170, 420, 165, 54, 0);      // hedgerows along the west lane
    row(pr, E::Bush, 4, 170, 400, 318, 54, 0);
    pr.push_back(P(E::Structure, SHRINE, 900, 560, 0)); pr.push_back(P(E::Structure, SIGN, 880, 390, 0));
    pr.push_back(P(E::Structure, HOUSE, 1400, 260, 0)); pr.push_back(P(E::Structure, BARN, 1260, 740, 0));
    pr.push_back(P(E::Structure, STACK, 1150, 270)); pr.push_back(P(E::Structure, STACK, 1210, 300));
    pr.push_back(P(E::Structure, WELL, 1470, 610)); pr.push_back(P(E::Structure, CART, 1010, 720, 3));
    pr.push_back(P(E::Structure, FENCE, 250, 560, 0)); pr.push_back(P(E::Structure, FENCE, 250, 660, 0)); pr.push_back(P(E::Structure, SCARECROW, 200, 610, 0));
    d.beats = {
      { StoryBeat::Start, 0, "Maren", "My old mortar, out of the quarry. It lobs over everything, but not close in." },
      { StoryBeat::WaveStart, 1, "Maren", "Goblins, in a mob. One shell, many goblins." },
      { StoryBeat::WaveStart, 3, "Maren", "The second lane is waking. Guard where they meet." },
      { StoryBeat::Victory, 0, "Maren", "The hedges are moving up on the hill. Get some sleep." },
    };
    L.push_back(d);
  }

  // ---------------------------------------------------------------- 5. Bramble Hill (boss)
  // The road climbs the hill in three long sweeping runs, the Heartflame at the top by the shrine.
  {
    LevelDesign d;
    d.number = 5; d.name = "Bramble Hill"; d.chapter = CH1; d.realm = "Hearthmeadow";
    d.line = "The hill is all thorn. At dusk the hedge stood up.";
    d.lesson = "The boss comes last, slow and armoured. Everything you have learned, at once.";
    d.seed = 0x5E99; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 70, 760 }, { 140, 758 }, { 520, 742 }, { 1040, 705 }, { 1290, 610 }, { 1240, 480 }, { 900, 432 }, { 520, 405 }, { 310, 320 }, { 410, 200 }, { 820, 168 }, { 1150, 230 } };
    y.plots = { { 440, 670 }, { 735, 495 }, { 1040, 520 }, { 715, 345 }, { 1020, 280 }, { 250, 390 }, { 1260, 405 }, { 1420, 520 } };
    y.wood = 0.18f; y.clutter = 0.6f;
    y.spawn = 3;   // they walk in from off screen
    auto& pr = y.props;
    for (int i = 0; i < 7; i++) pr.push_back(P(E::Bush, 2, 1440 + (i % 2) * 36.0f, 260 + i * 46.0f));   // brambles up the east flank
    row(pr, E::Bush, 2, 560, 900, 845, 48);
    pr.push_back(P(E::Structure, SHRINE, 1290, 200, 0)); pr.push_back(P(E::Rock, 0, 230, 600)); pr.push_back(P(E::Feature, 5, 120, 280));
    pr.push_back(P(E::Structure, SCARECROW, 620, 520, 0)); pr.push_back(P(E::Structure, FENCE, 860, 520, 0)); pr.push_back(P(E::Structure, FENCE, 960, 520, 0));
    pr.push_back(P(E::Feature, 6, 560, 300)); pr.push_back(P(E::Rock, 4, 1180, 800));
    d.beats = {
      { StoryBeat::Start, 0, "Maren", "Old Bramblehorn. The hedges' warden. He'll come when the light goes." },
      { StoryBeat::WaveStart, 7, "Maren", "There. Every shell, every arrow, on him." },
      { StoryBeat::Victory, 0, "Wren", "The first Embershard. Warm as bread. Maren gave me her banner." },
    };
    L.push_back(d);
  }

  // ---------------------------------------------------------------- 6. Windgate
  // Goldensweep opens: one long gentle arc across the prairie, past the windmill to the farmstead.
  {
    LevelDesign d;
    d.number = 6; d.name = "Windgate"; d.chapter = CH2; d.realm = "Goldensweep";
    d.line = "Rain on the open prairie, and a crystal in Maren's pack that hums when it thunders.";
    d.lesson = "Rain makes every foe wet: the Crystal Spire's lightning leaps and bites deeper. Mongooses slip slows.";
    d.biome = Biome::Grassland; d.seed = 0x6F31; d.weather = Weather::Rain;
    auto& y = d.layout;
    y.road = { { 60, 335 }, { 130, 340 }, { 460, 412 }, { 790, 500 }, { 1080, 522 }, { 1330, 455 }, { 1460, 395 } };
    y.plots = { { 435, 485 }, { 720, 405 }, { 1010, 600 }, { 1135, 435 }, { 1310, 545 }, { 630, 540 } };
    y.ponds = { { { 800, 720 }, 70, 36, 0 } };
    y.wood = 0.04f; y.clutter = 0.45f;
    y.spawn = 3;
    y.props = {
      P(E::Structure, SIGN, 240, 290, 0), P(E::Structure, FENCE, 300, 260, 0),
      P(E::Structure, MILL, 560, 250, 0), P(E::Structure, CART, 640, 300, 2),
      P(E::Structure, HOUSE, 1380, 240, 0), P(E::Structure, BARN, 1250, 250, 0),
      P(E::Structure, STACK, 1180, 300), P(E::Structure, WELL, 1460, 560),
      P(E::Structure, SCARECROW, 860, 760, 0), P(E::Structure, FENCE, 1180, 760, 0),
      P(E::Rock, 4, 900, 250), P(E::Rock, 6, 960, 262), P(E::Feature, 3, 220, 700),
    };
    d.beats = {
      { StoryBeat::Start, 0, "Maren", "The Crystal Spire. It stores lightning. In this rain, every foe carries it." },
      { StoryBeat::WaveStart, 1, "Corvin", "Mongooses! Slows don't hold them. Hit them, don't hold them." },
      { StoryBeat::WaveStart, 4, "Ottilie", "Rain. Of course it's rain. My embers hiss out. Fine: I'm coming anyway." },
      { StoryBeat::Victory, 0, "Ottilie", "Ottilie Cinderhand, of the Wandering Lights. What's left of them." },
    };
    L.push_back(d);
  }

  // ---------------------------------------------------------------- 7. Stone Mile
  // A long, nearly straight road under a stone ridge. The Cinder Mortar arrives: goblin mobs come.
  {
    LevelDesign d;
    d.number = 7; d.name = "Stone Mile"; d.chapter = CH2; d.realm = "Goldensweep";
    d.line = "A long straight under the ridge. The wind is full of wings.";
    d.lesson = "Flyers follow the road through the air. The wind speeds them: keeps and Corvin hold the sky.";
    d.biome = Biome::Grassland; d.seed = 0x7A13; d.weather = Weather::Windy;
    auto& y = d.layout;
    y.road = { { 60, 615 }, { 130, 610 }, { 520, 565 }, { 960, 535 }, { 1290, 475 }, { 1450, 425 } };
    y.plots = { { 390, 505 }, { 725, 480 }, { 1065, 445 }, { 550, 635 }, { 895, 615 }, { 1215, 570 }, { 1380, 365 } };
    y.ponds = { { { 330, 760 }, 74, 38, 0 } };
    y.wood = 0.04f; y.clutter = 0.45f;
    y.spawn = 3;
    auto& pr = y.props;
    for (int i = 0; i < 9; i++) pr.push_back(P(E::Rock, i % 3 == 0 ? 6 : 4, 200 + i * 120.0f + (i % 2) * 30, 330 - (i % 3) * 22.0f));   // the ridge along the north
    pr.push_back(P(E::Feature, 3, 560, 260)); pr.push_back(P(E::Feature, 5, 980, 250));
    pr.push_back(P(E::Structure, MILL, 1420, 230, 0)); pr.push_back(P(E::Structure, HOUSE, 1280, 250, 0));
    pr.push_back(P(E::Structure, STACK, 1180, 300)); pr.push_back(P(E::Structure, WELL, 1460, 560));
    pr.push_back(P(E::Structure, SIGN, 220, 560, 0)); pr.push_back(P(E::Structure, CART, 760, 780, 2));
    pr.push_back(P(E::Structure, FENCE, 420, 780, 0)); pr.push_back(P(E::Structure, FENCE, 1060, 760, 0)); pr.push_back(P(E::Structure, SCARECROW, 1120, 790, 0));
    d.beats = {
      { StoryBeat::Start, 0, "Corvin", "The wind's up. Anything with wings will ride it." },
      { StoryBeat::WaveStart, 1, "Corvin", "Bats, out of the barns. Keeps shoot the sky; the Mortar can't." },
      { StoryBeat::Victory, 0, "Corvin", "The ridge is quiet. Not for long." },
    };
    L.push_back(d);
  }

  // ---------------------------------------------------------------- 8. The Split
  // One road in from the west; at the old milestone it forks, one way to the hill farm, one to the
  // river farm, each with its own Heartflame. Wolves pick a way and run it.
  {
    LevelDesign d;
    d.number = 8; d.name = "The Split"; d.chapter = CH2; d.realm = "Goldensweep";
    d.line = "The road forks to two farms, and the moths come down the wind.";
    d.lesson = "One flame, two roads. Duskmoths are the first of the bigger things.";
    d.biome = Biome::Grassland; d.seed = 0x8B57; d.weather = Weather::Windy; d.purse = 380;   // two flames to guard
    auto& y = d.layout;
    y.lush = true;   // green after the rain
    y.road = { { 60, 452 }, { 130, 452 }, { 450, 440 }, { 760, 452 }, { 1000, 340 }, { 1240, 255 }, { 1400, 245 } };
    y.exits = { { { 760, 452 }, { 1000, 575 }, { 1240, 665 }, { 1390, 675 } } };
    y.plots = { { 1015, 490 }, { 615, 380 }, { 605, 525 }, { 315, 520 }, { 820, 330 }, { 830, 580 }, { 1370, 320 }, { 1350, 600 } };   // P4, P5 either side of the fork (they saw only one exit's half)
    y.ponds = { { { 330, 270 }, 80, 42, 0 } };
    y.wood = 0.04f; y.clutter = 0.45f;
    y.spawn = 3;
    y.props = {
      P(E::Structure, SIGN, 800, 400, 0), P(E::Rock, 0, 860, 470),
      P(E::Structure, HOUSE, 1460, 160, 0), P(E::Structure, STACK, 1300, 150),
      P(E::Structure, BARN, 1470, 790, 0), P(E::Structure, WELL, 1290, 780), P(E::Structure, CART, 1100, 760, 3),
      P(E::Structure, MILL, 560, 170, 0), P(E::Structure, FENCE, 180, 640, 0), P(E::Structure, FENCE, 280, 660, 0),
      P(E::Structure, SCARECROW, 760, 700, 0), P(E::Feature, 3, 960, 180),
    };
    d.beats = {
      { StoryBeat::Start, 0, "Corvin", "Two farms, two flames. You'll have to hold both." },
      { StoryBeat::WaveStart, 1, "Corvin", "Duskmoths. Bigger than the bats, and they don't fall as fast." },
      { StoryBeat::Victory, 0, "Corvin", "Both farms lit. Harvest fair's next. You'll like it." },
    };
    L.push_back(d);
  }

  // ---------------------------------------------------------------- 9. Harvest Ring
  // The road circles the old stone ring in the stubble field and ends in its middle, at the flame.
  {
    LevelDesign d;
    d.number = 9; d.name = "Harvest Ring"; d.chapter = CH2; d.realm = "Goldensweep";
    d.line = "The harvest fair, in the rain. What's left of the circus is camped by the stones.";
    d.lesson = "Thornboars charge when struck. Pip's Big Top slows and soaks them, and wet foes take the Spire hard.";
    d.biome = Biome::Grassland; d.seed = 0x9C2D; d.weather = Weather::Rain;
    auto& y = d.layout;
    y.road = { { 60, 455 }, { 130, 458 }, { 330, 480 }, { 500, 640 }, { 800, 728 }, { 1100, 650 }, { 1225, 455 }, { 1110, 265 }, { 800, 185 }, { 545, 265 }, { 520, 405 }, { 640, 470 }, { 770, 462 } };
    y.plots = { { 975, 290 }, { 975, 620 }, { 630, 610 }, { 275, 390 }, { 1335, 460 }, { 800, 800 }, { 1265, 280 }, { 390, 680 } };
    y.wood = 0.03f; y.clutter = 0.45f;
    y.spawn = 3;
    y.props = {
      P(E::Feature, 5, 700, 380), P(E::Feature, 6, 860, 390), P(E::Rock, 6, 680, 540), P(E::Rock, 4, 880, 530),   // the old stones round the flame
      P(E::Structure, STACK, 250, 760), P(E::Structure, STACK, 320, 800), P(E::Structure, STACK, 1180, 800),
      P(E::Structure, STACK, 1430, 680), P(E::Structure, STACK, 1260, 130), P(E::Structure, CART, 420, 140, 2),
      P(E::Structure, HOUSE, 1460, 330, 0), P(E::Structure, SCARECROW, 1040, 820, 0), P(E::Structure, SIGN, 220, 400, 0),
    };
    d.beats = {
      { StoryBeat::Start, 0, "Ottilie", "The Big Top! Pip throws water: slowed, soaked, ready for lightning." },
      { StoryBeat::WaveStart, 1, "Ottilie", "Thornboars. Hit one and it charges. Slow it first." },
      { StoryBeat::WaveStart, 6, "Wren", "There's a note in the mud, in no hand I know: It has learned: arrows." },
      { StoryBeat::Victory, 0, "Ottilie", "Pip's chosen you. He never chose anyone. Keep the tent." },
    };
    L.push_back(d);
  }

  // ---------------------------------------------------------------- 10. Eye of the Sweep (boss)
  // Two roads, west and north, meet on the plain and loop round the great field to the flame by the
  // farm. The elves ride out of the tall grass; Old Bramblehorn, grown stronger, comes last.
  {
    LevelDesign d;
    d.number = 10; d.name = "Eye of the Sweep"; d.chapter = CH2; d.realm = "Goldensweep";
    d.line = "The wind turns round the great field like an eye. The thorns we burned are walking again.";
    d.lesson = "Two roads, one long loop. The boss comes back stronger: the Gloam learns.";
    d.biome = Biome::Grassland; d.seed = 0xA1E5; d.weather = Weather::Windy; d.purse = 420;
    auto& y = d.layout;
    y.road = { { 60, 565 }, { 130, 565 }, { 420, 600 }, { 700, 520 }, { 870, 385 }, { 1090, 300 }, { 1310, 375 }, { 1340, 560 }, { 1185, 690 }, { 985, 700 } };
    y.entries = { { { 700, 0 }, { 702, 70 }, { 740, 230 }, { 870, 385 } } };
    y.plots = { { 1240, 510 }, { 825, 540 }, { 605, 475 }, { 380, 675 }, { 1460, 520 }, { 1070, 225 }, { 1000, 430 }, { 920, 760 }, { 720, 370 } };   // P6 by the trunk, P8 in the north merge
    y.ponds = { { { 1290, 150 }, 66, 34, 0 } };
    y.wood = 0.04f; y.clutter = 0.45f;
    y.spawn = 3;
    y.props = {
      P(E::Structure, HOUSE, 1050, 810, 0), P(E::Structure, BARN, 1240, 820, 0), P(E::Structure, WELL, 1150, 560),
      P(E::Structure, STACK, 1000, 470), P(E::Structure, STACK, 1230, 470), P(E::Structure, MILL, 260, 330, 0),
      P(E::Structure, SIGN, 760, 610, 0), P(E::Structure, SCARECROW, 1440, 300, 0), P(E::Structure, CART, 300, 470, 2),
      P(E::Rock, 4, 520, 120), P(E::Rock, 6, 900, 120), P(E::Feature, 3, 1380, 200),
    };
    d.beats = {
      { StoryBeat::Start, 0, "Corvin", "Two roads, west and north, and they loop the whole field. Mind the inside of the loop." },
      { StoryBeat::WaveStart, 8, "Corvin", "Bramblehorn. Regrown. Bigger. Everything you have, now." },
      { StoryBeat::Victory, 0, "Gorran", "Tracked that beast across the whole plain. Gorran. I'll carry the heavy things." },
    };
    L.push_back(d);
  }

  // ================================================================ levels 11-25 (story: docs/STORY.md)
  // Roads drawn in docs/designs/paths/paths.py (approved; never changed here). Plots found on the built map
  // by EW_SUGGEST with --plotcheck (clear ground, tent room, road coverage); vegetation grows from the biome.
  const char* CH3 = "Chapter III: Under the Old Wood";
  const char* CH4 = "Chapter IV: Still Water";
  const char* CH5 = "Chapter V: Where the Sun Fell";
  {   // 11. Wisp Wood: winding and narrow: many small bends under the trees
    LevelDesign d;
    d.number = 11; d.name = "Wisp Wood"; d.chapter = CH3; d.realm = "Elderhollow";
    d.line = "Under the old wood the road winds like a lost thread. Wolves run the dark between the trunks.";
    d.lesson = "Wolves are fast in packs. Splash breaks a pack: shells, blast arrows, Ottilie's embers.";
    d.biome = Biome::Forest; d.seed = 0xB197; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.lead = { 0, 4, 0.70f };   // the leading tree (VEGETATION.md)
    y.road = { { 0, 0 }, { 70, 60 }, { 200, 150 }, { 330, 140 }, { 430, 240 }, { 400, 380 }, { 500, 480 }, { 660, 440 }, { 760, 300 }, { 900, 260 }, { 1010, 360 }, { 980, 520 }, { 1060, 640 }, { 1220, 620 }, { 1330, 700 }, { 1480, 800 } };
    y.plots = { { 875, 370 }, { 550, 380 }, { 310, 225 }, { 1185, 690 }, { 225, 80 }, { 900, 570 }, { 1450, 690 }, { 885, 465 } };
    y.widen = { { 660, 440, 18 } };
    y.spawn = 3;
    d.beats = {
      { StoryBeat::Start, 0, "Gorran", "Few places to build under these trees. Make each one count." },
      { StoryBeat::WaveStart, 1, "Corvin", "Wolves. Alone they're nothing. Together they're quick." },
      { StoryBeat::Victory, 0, "Wren", "A letter on a dead keeper's tent: You carry the last coal. Put it down, child. A." },
    };
    L.push_back(d);
  }
  {   // 12. The Clearing: a crooked corridor in, right round the clearing, then out to the south
    LevelDesign d;
    d.number = 12; d.name = "The Clearing"; d.chapter = CH3; d.realm = "Elderhollow";
    d.line = "Two trails meet and circle the clearing. Figures in leather step out of the ferns.";
    d.lesson = "Elves wear leather that turns a little of every arrow. Heavy blows and steady fire wear it down.";
    d.biome = Biome::Forest; d.seed = 0xB1BC; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.lead = { 0, 0, 0.55f };   // the leading tree (VEGETATION.md)
    y.road = { { 720, 0 }, { 725, 90 }, { 690, 230 }, { 800, 330 }, { 1000, 330 }, { 1150, 430 }, { 1120, 620 }, { 930, 700 }, { 720, 650 }, { 600, 720 }, { 560, 800 } };
    y.plots = { { 635, 320 }, { 720, 740 }, { 995, 620 }, { 1020, 430 }, { 335, 405 }, { 815, 250 }, { 620, 90 }, { 120, 500 } };
    y.widen = { { 1150, 430, 30 } };
    y.entries = { { { 0, 420 }, { 120, 422 }, { 330, 470 }, { 560, 420 }, { 800, 330 } } };
    y.spawn = 3;
    d.beats = {
      { StoryBeat::Start, 0, "Corvin", "Two trails, one clearing. They'll circle you." },
      { StoryBeat::WaveStart, 1, "Corvin", "Elves. Leather. Keep firing: it wears." },
      { StoryBeat::Victory, 0, "Maren", "Old fireside tales, walking. The Gloam eats stories too." },
    };
    L.push_back(d);
  }
  {   // 13. Rootways: over the roots: tight hairpins, up and down, working east
    LevelDesign d;
    d.number = 13; d.name = "Rootways"; d.chapter = CH3; d.realm = "Elderhollow";
    d.line = "Rain through the canopy. Hairpins over roots, and grey hounds that were never anyone's dogs.";
    d.lesson = "Rain soaks everything: the Spire chains through wet packs. Hollow Hounds hunt in numbers.";
    d.biome = Biome::Forest; d.seed = 0xB1E1; d.weather = Weather::Rain;
    auto& y = d.layout;
    y.lead = { 0, 1, 0.65f };   // the leading tree (VEGETATION.md)
    y.road = { { 300, 900 }, { 302, 800 }, { 330, 600 }, { 440, 520 }, { 560, 600 }, { 600, 760 }, { 720, 790 }, { 820, 680 }, { 800, 520 }, { 880, 420 }, { 1030, 450 }, { 1120, 580 }, { 1260, 560 }, { 1330, 420 }, { 1490, 330 } };
    y.plots = { { 695, 690 }, { 920, 510 }, { 430, 630 }, { 1200, 490 }, { 970, 285 }, { 395, 800 }, { 1440, 440 }, { 800, 380 }, { 850, 165 } };
    y.exits = { { { 880, 420 }, { 860, 300 }, { 940, 200 }, { 1000, 110 } } };
    y.spawn = 3;
    d.beats = {
      { StoryBeat::Start, 0, "Corvin", "Wet roots, tight bends. The Spire will love this." },
      { StoryBeat::WaveStart, 1, "Gorran", "Hollow Hounds. The Gloam's own hunters. Hold them in the bends." },
      { StoryBeat::Victory, 0, "Wren", "The trail forks to two flames past the roots. Both still lit." },
    };
    L.push_back(d);
  }
  {   // 14. Camp Ruins: two trails, from the north and the east, meet in the ruined camp
    LevelDesign d;
    d.number = 14; d.name = "Camp Ruins"; d.chapter = CH3; d.realm = "Elderhollow";
    d.line = "The night caravan's camp, burnt to the ground. Something hops in the ash and the puddles.";
    d.lesson = "Bog Hoppers spend half their time in the air: ground fire and shells miss them mid-hop.";
    d.biome = Biome::Forest; d.seed = 0xB206; d.weather = Weather::Rain;
    auto& y = d.layout;
    y.lead = { 1, 1, 0.75f };   // the leading tree (VEGETATION.md)
    y.road = { { 500, 0 }, { 505, 90 }, { 470, 220 }, { 560, 350 }, { 700, 430 }, { 800, 480 }, { 900, 560 }, { 960, 690 }, { 1100, 810 } };
    y.plots = { { 695, 525 }, { 945, 490 }, { 680, 345 }, { 1320, 320 }, { 335, 595 }, { 560, 200 }, { 1055, 670 }, { 980, 330 }, { 405, 90 } };
    y.widen = { { 800, 480, 24 } };
    y.entries = { { { 1600, 300 }, { 1480, 302 }, { 1300, 250 }, { 1120, 330 }, { 960, 420 }, { 800, 480 } } };
    y.exits = { { { 800, 480 }, { 690, 590 }, { 520, 600 }, { 360, 660 }, { 220, 640 }, { 110, 620 } } };
    y.spawn = 3;
    d.beats = {
      { StoryBeat::Start, 0, "Ottilie", "This was our camp. The night caravan. I know these wagons." },
      { StoryBeat::WaveStart, 1, "Gorran", "Hoppers. Shells land where they were. Arrows and lightning find them." },
      { StoryBeat::WaveStart, 6, "Ottilie", "My clubs. In the ash. They were mine." },
      { StoryBeat::Victory, 0, "Ottilie", "Whatever took the caravan, it went east. So do we." },
    };
    L.push_back(d);
  }
  {   // 15. Heart of the Hollow: boss: one long spiral in to the flame at the wood's heart
    LevelDesign d;
    d.number = 15; d.name = "Heart of the Hollow"; d.chapter = CH3; d.realm = "Elderhollow";
    d.line = "Snow at the heart of the wood. Three roads wind in, and the thorns are growing again.";
    d.lesson = "Snow slows them and shortens burns: shells and slams love a bunched road. The boss returns.";
    d.biome = Biome::Forest; d.seed = 0xB22B; d.weather = Weather::Snow;
    auto& y = d.layout;
    y.lead = { 0, 6, 0.60f };   // the leading tree (VEGETATION.md)
    y.road = { { 1600, 0 }, { 1520, 70 }, { 1350, 140 }, { 1150, 150 }, { 1000, 240 }, { 980, 380 }, { 900, 470 }, { 800, 450 } };
    y.plots = { { 995, 560 }, { 1100, 270 }, { 285, 475 }, { 815, 810 }, { 600, 525 }, { 885, 370 }, { 1460, 175 }, { 945, 655 }, { 1185, 80 }, { 120, 370 }, { 765, 645 } };
    y.entries = { { { 0, 450 }, { 120, 452 }, { 250, 380 }, { 380, 420 }, { 470, 560 }, { 620, 600 }, { 760, 560 }, { 900, 470 } }, { { 700, 900 }, { 702, 800 }, { 780, 720 }, { 940, 740 }, { 1080, 640 }, { 1080, 480 }, { 980, 380 } } };
    y.spawn = 3;
    d.beats = {
      { StoryBeat::Start, 0, "Gorran", "Snow in the Hollow. They'll walk slow and bunch up. Good for the Mortar." },
      { StoryBeat::WaveStart, 9, "Corvin", "Bramblehorn, wearing the wood now. Again." },
      { StoryBeat::Victory, 0, "Wren", "The third Embershard. Another letter: You light them, and you'll have to watch them go out." },
    };
    L.push_back(d);
  }
  {   // 16. Between the Ponds: two broad sweeps, north round one pond and south round the next
    LevelDesign d;
    d.number = 16; d.name = "Between the Ponds"; d.chapter = CH4; d.realm = "Stillmere Downs";
    d.line = "The downs open out. The ponds are too still, and the slime that crawls out of them splits.";
    d.lesson = "Ink Slimes split when they die. Splash and burning ground finish the pieces; rain soaks them for the Spire.";
    d.biome = Biome::Downs; d.seed = 0xB250; d.weather = Weather::Rain;
    auto& y = d.layout;
    y.lead = { 0, 3, 0.55f };   // the leading tree (VEGETATION.md)
    y.road = { { 1600, 650 }, { 1480, 652 }, { 1250, 700 }, { 1050, 600 }, { 1000, 400 }, { 1050, 220 }, { 900, 130 }, { 700, 170 }, { 620, 350 }, { 640, 560 }, { 520, 740 }, { 300, 760 }, { 180, 640 }, { 110, 520 } };
    y.plots = { { 935, 210 }, { 395, 690 }, { 1235, 630 }, { 780, 210 }, { 550, 525 }, { 1100, 500 }, { 250, 595 }, { 1485, 730 }, { 525, 345 } };
    y.ponds = { { { 820, 310 }, 120, 66, 0 } };   // lake spawns (waves: from lake)
    y.coast = { 2, 985 };   // the sea along the south: a beach below the road
    y.widen = { { 300, 760, 22 } };
    y.spawn = 3;
    d.beats = {
      { StoryBeat::Start, 0, "Maren", "Still water. Watch the ponds: things climb out." },
      { StoryBeat::WaveStart, 1, "Corvin", "Slime. Kill it and you get two. Splash them." },
      { StoryBeat::Victory, 0, "Wren", "The sea's on the edge of the downs. Grey, quiet, listening." },
    };
    L.push_back(d);
  }
  {   // 17. The Stone Ring: three-quarters round an old ring of standing stones
    LevelDesign d;
    d.number = 17; d.name = "The Stone Ring"; d.chapter = CH4; d.realm = "Stillmere Downs";
    d.line = "Snow on the standing stones. The old dead lie down, and get up again.";
    d.lesson = "Bonewalkers rise once. Burns and shells on the bones finish them for good.";
    d.biome = Biome::Downs; d.seed = 0xB275; d.weather = Weather::Snow;
    auto& y = d.layout;
    y.lead = { 1, 3, 0.70f };   // the leading tree (VEGETATION.md)
    y.road = { { 1180, 900 }, { 1175, 800 }, { 1120, 640 }, { 1110, 440 }, { 1000, 250 }, { 820, 170 }, { 640, 220 }, { 540, 380 }, { 560, 560 }, { 450, 660 }, { 280, 640 }, { 110, 540 } };
    y.plots = { { 635, 405 }, { 430, 585 }, { 490, 260 }, { 815, 235 }, { 1080, 800 }, { 970, 345 }, { 1210, 585 }, { 165, 225 }, { 275, 560 } };
    y.widen = { { 1110, 440, 20 } };
    y.exits = { { { 540, 380 }, { 420, 300 }, { 260, 200 }, { 130, 110 } } };
    y.spawn = 3;
    d.beats = {
      { StoryBeat::Start, 0, "Maren", "The stone ring. Lanternwrights laid it, long ago." },
      { StoryBeat::WaveStart, 1, "Gorran", "They fell. They're getting up. Hit the bones." },
      { StoryBeat::Victory, 0, "Maren", "Rest now, whoever you were." },
    };
    L.push_back(d);
  }
  {   // 18. The Ford: west along the far bank, across the ford, back east along the near bank
    LevelDesign d;
    d.number = 18; d.name = "The Ford"; d.chapter = CH4; d.realm = "Stillmere Downs";
    d.line = "Dusk at the ford. Two roads from the north, the lake, and shapes that are only there when they want to be.";
    d.lesson = "Shades phase out of reach. The Firefly Jar lights them: a lit foe cannot phase, and everything strikes it harder.";
    d.biome = Biome::Downs; d.seed = 0xB29A; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.lead = { 0, 4, 0.60f };   // the leading tree (VEGETATION.md)
    y.road = { { 800, 0 }, { 802, 90 }, { 760, 230 }, { 800, 380 }, { 800, 470 }, { 680, 580 }, { 700, 720 }, { 860, 780 }, { 1000, 700 }, { 1120, 790 } };
    y.plots = { { 695, 390 }, { 815, 680 }, { 900, 320 }, { 575, 270 }, { 705, 105 }, { 155, 190 }, { 980, 810 }, { 1200, 200 }, { 790, 585 }, { 1520, 165 } };
    y.ponds = { { { 310, 560 }, 300, 165, 0 } };   // lake spawns (waves: from lake)
    y.widen = { { 800, 420, 34 } };
    y.riverLine = { { 1750, 640 }, { 1450, 610 }, { 1180, 600 }, { 940, 560 }, { 760, 510 }, { 640, 500 }, { 480, 540 }, { 330, 560 } };   // from the east, over the ford, into the lake
    y.entries = { { { 0, 0 }, { 80, 70 }, { 240, 150 }, { 400, 260 }, { 560, 380 }, { 800, 380 } }, { { 1600, 0 }, { 1520, 70 }, { 1360, 180 }, { 1180, 300 }, { 1000, 400 }, { 800, 470 } } };
    y.spawn = 3;
    d.beats = {
      { StoryBeat::Start, 0, "Maren", "Fireflies in a jar: the Lanternwrights' oldest trick. Light finds what hides." },
      { StoryBeat::WaveStart, 1, "Corvin", "Shades. Gone, then not. Light them." },
      { StoryBeat::Victory, 0, "Wren", "The ford is lit on both banks." },
    };
    L.push_back(d);
  }
  {   // 19. Sunk Chapel: a horseshoe round the drowned chapel: in at the top, out at the top
    LevelDesign d;
    d.number = 19; d.name = "Sunk Chapel"; d.chapter = CH4; d.realm = "Stillmere Downs";
    d.line = "Rain on the drowned chapel. A runner in black sidesteps every arrow.";
    d.lesson = "The Shinobi dodges arrows and bolts, never a lit foe, a shell or a hero. The Crimson Shinobi comes last.";
    d.biome = Biome::Downs; d.seed = 0xB2BF; d.weather = Weather::Rain;
    auto& y = d.layout;
    y.lead = { 0, 7, 0.75f };   // the leading tree (VEGETATION.md)
    y.road = { { 420, 0 }, { 428, 90 }, { 380, 260 }, { 330, 460 }, { 410, 650 }, { 580, 770 }, { 760, 650 }, { 940, 770 }, { 1130, 690 }, { 1240, 480 }, { 1200, 280 }, { 1160, 120 } };
    y.plots = { { 550, 670 }, { 995, 680 }, { 1150, 450 }, { 335, 105 }, { 1280, 225 }, { 275, 295 }, { 755, 750 }, { 250, 525 }, { 1090, 610 }, { 285, 620 } };
    y.ponds = { { { 680, 440 }, 270, 148, 0 } };   // lake spawns (waves: from lake)
    y.spawn = 3;
    d.beats = {
      { StoryBeat::Start, 0, "Ottilie", "Rain again. At least it's the Spire's weather." },
      { StoryBeat::WaveStart, 1, "Ottilie", "That's from our show. The shadow-runner. That's our act!" },
      { StoryBeat::WaveStart, 7, "Wren", "A face in the chapel pool, not mine: I kept your circus's stories safe. A." },
      { StoryBeat::Victory, 0, "Ottilie", "He's wearing our stories. Aldric. I'll take them back." },
    };
    L.push_back(d);
  }
  {   // 20. The Great Pond: boss: a short causeway straight over the pond, and the long shore road
    LevelDesign d;
    d.number = 20; d.name = "The Great Pond"; d.chapter = CH4; d.realm = "Stillmere Downs";
    d.line = "The great pond, under a downpour. Something big is breathing under the causeway.";
    d.lesson = "The boss rises from the water. Then the first Crowned: stronger than any boss, and it shrugs off control.";
    d.biome = Biome::Downs; d.seed = 0xB2E4; d.weather = Weather::Rain;
    auto& y = d.layout;
    y.lead = { 0, 9, 0.50f };   // the leading tree (VEGETATION.md)
    y.road = { { 0, 300 }, { 130, 302 }, { 400, 330 }, { 700, 300 }, { 950, 330 }, { 1150, 420 }, { 1300, 470 }, { 1480, 460 } };
    y.plots = { { 1175, 355 }, { 1185, 510 }, { 1005, 250 }, { 1460, 380 }, { 320, 825 }, { 935, 630 }, { 140, 370 }, { 430, 260 }, { 755, 825 }, { 740, 235 }, { 70, 750 }, { 935, 415 } };
    y.ponds = { { { 550, 540 }, 280, 154, 0 } };   // lake spawns (waves: from lake)
    y.widen = { { 950, 330, 22 } };
    y.entries = { { { 0, 900 }, { 90, 820 }, { 300, 760 }, { 600, 780 }, { 900, 720 }, { 1100, 600 }, { 1150, 420 } } };
    y.exits = { { { 1300, 470 }, { 1250, 300 }, { 1100, 180 }, { 1000, 100 } } };
    y.spawn = 3;
    d.beats = {
      { StoryBeat::Start, 0, "Maren", "Causeway and shore. Two roads in, two flames." },
      { StoryBeat::WaveStart, 10, "Gorran", "Bramblehorn, out of the pond. It's wearing the water now." },
      { StoryBeat::WaveStart, 11, "Maren", "A crown on that wolf. The Gloam has crowned its best. Everything on it!" },
      { StoryBeat::Victory, 0, "Wren", "The fourth Embershard, cold from the water. One more, on the heights." },
    };
    L.push_back(d);
  }
  {   // 21. Switchbacks: three hard switchbacks up the face of the slope
    LevelDesign d;
    d.number = 21; d.name = "Switchbacks"; d.chapter = CH5; d.realm = "Sunfall Heights";
    d.line = "Wind on the switchbacks. A robed figure walks among them, and arrows break on its light.";
    d.lesson = "The Magus wards those near him. Kill him first: the Keep's targeting, Corvin's mark.";
    d.biome = Biome::Heights; d.seed = 0xB309; d.weather = Weather::Windy;
    auto& y = d.layout;
    y.lead = { 1, 5, 0.70f };   // the leading tree (VEGETATION.md)
    y.road = { { 1250, 900 }, { 1250, 825 }, { 1180, 775 }, { 500, 770 }, { 420, 735 }, { 405, 600 }, { 490, 530 }, { 1150, 520 }, { 1230, 480 }, { 1240, 330 }, { 1160, 275 }, { 520, 270 }, { 440, 235 }, { 425, 110 } };
    y.plots = { { 515, 680 }, { 550, 200 }, { 1125, 440 }, { 1100, 345 }, { 560, 595 }, { 1055, 705 }, { 740, 705 }, { 840, 595 }, { 815, 200 }, { 1355, 810 } };
    y.widen = { { 1190, 520, 22 } };
    y.spawn = 3;
    d.beats = {
      { StoryBeat::Start, 0, "Corvin", "Three switchbacks. The wind's behind them." },
      { StoryBeat::WaveStart, 1, "Ottilie", "The star-priest from our show. His ward soaks your blows: him first!" },
      { StoryBeat::Victory, 0, "Wren", "From the top you can see the crater. It's still smoking." },
    };
    L.push_back(d);
  }
  {   // 22. Three Roads: three mountain roads meet at the cairn, one road on to the flame
    LevelDesign d;
    d.number = 22; d.name = "Three Roads"; d.chapter = CH5; d.realm = "Sunfall Heights";
    d.line = "Ash falls on the three roads. A djinn of smokeless fire walks out of it, laughing at the flames.";
    d.lesson = "Ash makes fire strong, but the Ifrit can't burn. The Spire, shells and Pip's water answer it.";
    d.biome = Biome::Heights; d.seed = 0xB32E; d.weather = Weather::Ash;
    auto& y = d.layout;
    y.lead = { 0, 8, 0.55f };   // the leading tree (VEGETATION.md)
    y.road = { { 0, 450 }, { 130, 450 }, { 330, 330 }, { 520, 330 }, { 650, 450 }, { 900, 470 }, { 1100, 390 }, { 1300, 470 }, { 1480, 460 } };
    y.plots = { { 840, 405 }, { 600, 535 }, { 585, 285 }, { 1140, 475 }, { 120, 370 }, { 790, 165 }, { 780, 765 }, { 1340, 405 }, { 800, 570 }, { 320, 415 } };
    y.widen = { { 650, 450, 30 } };
    y.exits = { { { 650, 450 }, { 700, 300 }, { 860, 220 }, { 930, 100 } }, { { 650, 450 }, { 660, 620 }, { 820, 700 }, { 960, 800 } } };
    y.spawn = 3;
    d.beats = {
      { StoryBeat::Start, 0, "Ottilie", "Ash. My fire will roar. Oh no." },
      { StoryBeat::WaveStart, 1, "Ottilie", "The Ifrit. Fire is his. Use anything else." },
      { StoryBeat::Victory, 0, "Corvin", "Three roads, one cairn, and we're still here." },
    };
    L.push_back(d);
  }
  {   // 23. Fortified Pass: a narrow pass with two gate chicanes, east to west
    LevelDesign d;
    d.number = 23; d.name = "Fortified Pass"; d.chapter = CH5; d.realm = "Sunfall Heights";
    d.line = "Snow in the pass between the cliffs and the sea. Heavy bark-backed things climb through it.";
    d.lesson = "Husks are large and armoured: blast arrows and shells crack bark. Snow bunches them for the Mortar.";
    d.biome = Biome::Heights; d.seed = 0xB353; d.weather = Weather::Snow;
    auto& y = d.layout;
    y.lead = { 1, 8, 0.65f };   // the leading tree (VEGETATION.md)
    y.coast = { 1, 40 };   // the sea along the north: the pass runs above the beach
    y.road = { { 1600, 250 }, { 1470, 252 }, { 1300, 330 }, { 1150, 500 }, { 1000, 420 }, { 880, 520 }, { 760, 440 }, { 640, 540 }, { 500, 480 }, { 330, 380 }, { 110, 300 } };
    y.plots = { { 575, 440 }, { 1125, 390 }, { 320, 465 }, { 1355, 595 }, { 1440, 330 }, { 285, 610 }, { 1005, 525 }, { 1400, 825 }, { 180, 405 }, { 180, 680 }, { 1320, 465 } };
    y.widen = { { 1150, 500, 30 } };
    y.entries = { { { 1600, 900 }, { 1520, 820 }, { 1380, 700 }, { 1250, 620 }, { 1150, 500 } } };
    y.exits = { { { 500, 480 }, { 420, 600 }, { 280, 700 }, { 130, 790 } } };
    y.spawn = 3;
    d.beats = {
      { StoryBeat::Start, 0, "Gorran", "The old keeps stand empty in the pass. Ours will do." },
      { StoryBeat::WaveStart, 1, "Gorran", "Husks. Bark a hand thick. Shells and blast arrows." },
      { StoryBeat::Victory, 0, "Maren", "The pass is ours. The crater's next." },
    };
    L.push_back(d);
  }
  {   // 24. Crater Rim: up onto the rim and round it in hard straight legs, down the far side
    LevelDesign d;
    d.number = 24; d.name = "Crater Rim"; d.chapter = CH5; d.realm = "Sunfall Heights";
    d.line = "Ash on the crater rim. The demon of the epics climbs both sides, and slows barely hold him.";
    d.lesson = "The Rakshasa shrugs half of any slow and rages when hurt. Burns and the Spire wear him down.";
    d.biome = Biome::Heights; d.seed = 0xB378; d.weather = Weather::Ash;
    auto& y = d.layout;
    y.lead = { 1, 4, 0.75f };   // the leading tree (VEGETATION.md)
    y.road = { { 0, 900 }, { 90, 820 }, { 220, 680 }, { 300, 520 }, { 420, 420 }, { 600, 380 }, { 800, 380 }, { 830, 280 }, { 760, 200 }, { 800, 110 } };
    y.plots = { { 720, 320 }, { 1065, 450 }, { 465, 475 }, { 1235, 570 }, { 95, 705 }, { 1510, 705 }, { 360, 595 }, { 885, 200 }, { 935, 320 }, { 200, 825 }, { 1400, 825 } };
    y.ponds = { { { 800, 600 }, 255, 135, 0 } };   // lake spawns (waves: from lake)
    y.rim = { 800, 620, 470, 250 }; y.river = 0;   // the crater: the road climbs onto its rim, the lake lies in the bowl
    y.entries = { { { 1600, 900 }, { 1510, 820 }, { 1380, 680 }, { 1300, 520 }, { 1180, 420 }, { 1000, 380 }, { 800, 380 } } };
    y.spawn = 3;
    d.beats = {
      { StoryBeat::Start, 0, "Corvin", "Both sides of the rim. They'll meet under the flame." },
      { StoryBeat::WaveStart, 1, "Ottilie", "The Rakshasa. Slows hold him half. Burn him." },
      { StoryBeat::Victory, 0, "Wren", "The fifth Embershard, lying in the open. Too easy." },
    };
    L.push_back(d);
  }
  {   // 25. The Crater: boss: two ramps spiral down into the crater bowl, round the north and round the south
    LevelDesign d;
    d.number = 25; d.name = "The Crater"; d.chapter = CH5; d.realm = "Sunfall Heights";
    d.line = "Ash over the crater where the Sunforge stood. Four roads go down into the bowl.";
    d.lesson = "Four roads, the boss of glass, and the Crowned. Everything you have, everything you've learned.";
    d.biome = Biome::Heights; d.seed = 0xB39D; d.weather = Weather::Ash;
    auto& y = d.layout;
    y.lead = { 1, 9, 0.60f };   // the leading tree (VEGETATION.md)
    y.road = { { 1600, 0 }, { 1500, 90 }, { 1330, 200 }, { 1250, 380 }, { 1240, 560 }, { 1120, 700 }, { 900, 740 }, { 680, 720 }, { 520, 620 }, { 500, 450 }, { 560, 330 }, { 700, 300 }, { 820, 360 }, { 800, 450 } };
    y.plots = { { 430, 630 }, { 670, 390 }, { 1270, 680 }, { 1340, 380 }, { 585, 500 }, { 465, 310 }, { 740, 670 }, { 1440, 210 }, { 1150, 500 }, { 130, 200 }, { 1520, 750 }, { 275, 825 }, { 980, 655 } };
    y.widen = { { 900, 740, 24 } };
    y.rim = { 800, 500, 600, 380 }; y.river = 0;   // the bowl: the four roads come over the rim and spiral down
    y.entries = { { { 0, 0 }, { 90, 80 }, { 250, 200 }, { 380, 330 }, { 500, 450 } }, { { 0, 900 }, { 90, 820 }, { 250, 760 }, { 420, 720 }, { 520, 620 } }, { { 1600, 900 }, { 1510, 820 }, { 1380, 760 }, { 1240, 560 } } };
    y.spawn = 3;
    d.beats = {
      { StoryBeat::Start, 0, "Wren", "Four roads into the bowl. Here the Sunforge stood." },
      { StoryBeat::WaveStart, 11, "Gorran", "Bramblehorn, made of glass now. Last time." },
      { StoryBeat::WaveStart, 12, "Maren", "Crowned ones, two of them. Hold, Wren." },
      { StoryBeat::Victory, 0, "Wren", "The shards are pulling me down, through the crater's floor. Pip's in the lantern light. The road goes on, under the world." },
    };
    L.push_back(d);
  }

  // ---------------------------------------------------------------- Act II: the dark world (26-50), path stage
  // Paths are designed in docs/designs/paths/dark.py (rules: docs/PATH_RULES.md section 8): rifts inland, flames on
  // the edges, thick roads that may cross. Regenerate this block with tools/port_paths.py, not by hand.
  const char* CH6 = "Chapter VI: The Ashen Meadow";
  const char* CH7 = "Chapter VII: The Hollow Sweep";
  const char* CH8 = "Chapter VIII: Inkhollow";
  const char* CH9 = "Chapter IX: The Drowned Downs";
  const char* CH10 = "Chapter X: The Unlit Throne";
  {   // 26. Black Hearth (spiral out)
    LevelDesign d;
    d.number = 26; d.name = "Black Hearth"; d.chapter = CH6; d.realm = "Ashen Meadow";
    d.line = "A rift at the cold hearth; the lane coils outward to the south-east corner.";
    d.lesson = "Path stage: the road only, for review.";
    d.biome = Biome::Meadow; d.seed = 0xD42A; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 870, 450 }, { 899, 508 }, { 807, 573 }, { 617, 570 }, { 460, 464 }, { 487, 296 }, { 750, 173 }, { 1135, 200 }, { 1406, 400 }, { 1350, 682 }, { 1480, 790 } };
    y.roadHalf = 56;
    y.bare = true; y.spawn = 4;   // a rift standing in the land
    L.push_back(d);
  }
  {   // 27. Cinder Lane (loop-the-loop)
    LevelDesign d;
    d.number = 27; d.name = "Cinder Lane"; d.chapter = CH6; d.realm = "Ashen Meadow";
    d.line = "One rift; the lane loops over itself once, then out south-west and west.";
    d.lesson = "Path stage: the road only, for review.";
    d.biome = Biome::Meadow; d.seed = 0xD453; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 1300, 250 }, { 1200, 420 }, { 1050, 540 }, { 860, 570 }, { 680, 540 }, { 540, 430 }, { 570, 270 }, { 720, 190 }, { 880, 250 }, { 940, 400 }, { 880, 570 }, { 820, 700 }, { 640, 800 }, { 400, 810 }, { 120, 790 } };
    y.roadHalf = 44;
    y.widen = { { 1300, 250, 32 }, { 1223, 388, 22 }, { 540, 430, 32 }, { 564, 277, 32 }, { 689, 195, 29 }, { 837, 219, 32 }, { 626, 803, 17 }, { 110, 520, 19 } };
    y.exits = { { { 400, 810 }, { 240, 660 }, { 110, 520 } } };
    y.bare = true; y.spawn = 4;   // a rift standing in the land
    L.push_back(d);
  }
  {   // 28. The Knot (trefoil knot)
    LevelDesign d;
    d.number = 28; d.name = "The Knot"; d.chapter = CH6; d.realm = "Ashen Meadow";
    d.line = "One rift, one road tied in a three-crossing knot, out to the east.";
    d.lesson = "Path stage: the road only, for review.";
    d.biome = Biome::Meadow; d.seed = 0xD47C; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 1346, 641 }, { 1320, 704 }, { 1261, 753 }, { 1175, 782 }, { 1070, 789 }, { 955, 770 }, { 839, 726 }, { 732, 660 }, { 643, 575 }, { 578, 478 }, { 542, 376 }, { 536, 275 }, { 560, 185 }, { 610, 110 }, { 680, 58 }, { 763, 33 }, { 850, 35 }, { 932, 65 }, { 999, 121 }, { 1046, 198 }, { 1065, 291 }, { 1054, 392 }, { 1013, 494 }, { 944, 590 }, { 852, 672 }, { 743, 735 }, { 626, 774 }, { 512, 789 }, { 409, 779 }, { 327, 746 }, { 273, 695 }, { 253, 630 }, { 269, 559 }, { 321, 489 }, { 406, 425 }, { 519, 374 }, { 652, 342 }, { 1000, 300 }, { 1250, 250 }, { 1490, 260 } };
    y.roadHalf = 38;
    y.widen = { { 1346, 641, 37 }, { 1256, 755, 37 }, { 1110, 789, 22 }, { 629, 91, 22 }, { 768, 32, 30 }, { 917, 57, 23 }, { 386, 772, 37 }, { 266, 683, 37 }, { 281, 536, 37 }, { 1299, 248, 37 }, { 1459, 257, 37 } };
    y.bare = true; y.spawn = 4;   // a rift standing in the land
    L.push_back(d);
  }
  {   // 29. Ash Orchard (comb)
    LevelDesign d;
    d.number = 29; d.name = "Ash Orchard"; d.chapter = CH6; d.realm = "Ashen Meadow";
    d.line = "One rift, three flames: a long row with two teeth down to the south edge.";
    d.lesson = "Path stage: the road only, for review.";
    d.biome = Biome::Meadow; d.seed = 0xD4A5; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 650, 190 }, { 900, 180 }, { 1150, 200 }, { 1330, 300 }, { 1250, 460 }, { 1000, 470 }, { 600, 470 }, { 330, 490 }, { 200, 640 }, { 120, 790 } };
    y.roadHalf = 60;
    y.exits = { { { 1000, 470 }, { 1010, 640 }, { 1000, 800 } }, { { 600, 470 }, { 590, 640 }, { 600, 800 } } };
    y.bare = true; y.spawn = 4;   // a rift standing in the land
    L.push_back(d);
  }
  {   // 30. The Burnt Bramble (ring)
    LevelDesign d;
    d.number = 30; d.name = "The Burnt Bramble"; d.chapter = CH6; d.realm = "Ashen Meadow";
    d.line = "Boss: a rift outside and a rift in the bramble's heart; round the ring, out north and south-east.";
    d.lesson = "Path stage: the road only, for review.";
    d.biome = Biome::Meadow; d.seed = 0xD4CE; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 300, 200 }, { 420, 320 }, { 500, 450 }, { 540, 560 }, { 650, 641 }, { 800, 670 }, { 950, 641 }, { 1060, 560 }, { 1100, 450 }, { 1060, 340 }, { 950, 259 }, { 800, 230 }, { 640, 140 }, { 560, 110 } };
    y.roadHalf = 60;
    y.widen = { { 496, 442, 19 }, { 684, 165, 19 }, { 1480, 790, 32 }, { 1376, 676, 32 } };
    y.entries = { { { 800, 450 }, { 800, 560 }, { 800, 670 } } };
    y.exits = { { { 1100, 450 }, { 1300, 600 }, { 1480, 790 } } };
    y.bare = true; y.spawn = 4;   // a rift standing in the land
    L.push_back(d);
  }
  {   // 31. Grey Sweep (wings)
    LevelDesign d;
    d.number = 31; d.name = "Grey Sweep"; d.chapter = CH7; d.realm = "Hollow Sweep";
    d.line = "One rift, two mirrored wings out to the south-west and south-east corners.";
    d.lesson = "Path stage: the road only, for review.";
    d.biome = Biome::Grassland; d.seed = 0xD4F7; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 800, 170 }, { 800, 280 }, { 800, 380 }, { 640, 500 }, { 440, 600 }, { 260, 660 }, { 120, 790 } };
    y.roadHalf = 60;
    y.exits = { { { 800, 380 }, { 960, 500 }, { 1160, 600 }, { 1340, 660 }, { 1480, 790 } } };
    y.bare = true; y.spawn = 4;   // a rift standing in the land
    L.push_back(d);
  }
  {   // 32. Echo Road (echo)
    LevelDesign d;
    d.number = 32; d.name = "Echo Road"; d.chapter = CH7; d.realm = "Hollow Sweep";
    d.line = "Two rifts, two roads bending alike side by side, joining at the east.";
    d.lesson = "Path stage: the road only, for review.";
    d.biome = Biome::Grassland; d.seed = 0xD520; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 230, 250 }, { 400, 190 }, { 600, 260 }, { 800, 190 }, { 1000, 260 }, { 1200, 190 }, { 1360, 280 }, { 1420, 450 }, { 1490, 560 } };
    y.roadHalf = 70;
    y.widen = { { 376, 191, 16 }, { 1115, 217, 16 }, { 230, 560, 16 } };
    y.entries = { { { 230, 560 }, { 400, 500 }, { 600, 570 }, { 800, 500 }, { 1000, 570 }, { 1200, 520 }, { 1420, 450 } } };
    y.bare = true; y.spawn = 4;   // a rift standing in the land
    L.push_back(d);
  }
  {   // 33. Twin Mills (cross-and-hook)
    LevelDesign d;
    d.number = 33; d.name = "Twin Mills"; d.chapter = CH7; d.realm = "Hollow Sweep";
    d.line = "Two rifts; one road crosses the other, then hooks back along the south to join it.";
    d.lesson = "Path stage: the road only, for review.";
    d.biome = Biome::Grassland; d.seed = 0xD549; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 380, 230 }, { 600, 330 }, { 800, 450 }, { 1000, 570 }, { 1200, 680 }, { 1480, 790 } };
    y.roadHalf = 40;
    y.entries = { { { 1250, 260 }, { 1020, 330 }, { 820, 445 }, { 600, 570 }, { 400, 640 }, { 320, 740 }, { 480, 810 }, { 800, 810 }, { 1100, 770 }, { 1200, 680 } } };
    y.bare = true; y.spawn = 4;   // a rift standing in the land
    L.push_back(d);
  }
  {   // 34. The Whispering Ring (figure-eight)
    LevelDesign d;
    d.number = 34; d.name = "The Whispering Ring"; d.chapter = CH7; d.realm = "Hollow Sweep";
    d.line = "One rift; the road runs a figure-eight, out south-east and west.";
    d.lesson = "Path stage: the road only, for review.";
    d.biome = Biome::Grassland; d.seed = 0xD572; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 1440, 450 }, { 1406, 601 }, { 1320, 704 }, { 1214, 743 }, { 1110, 730 }, { 1019, 684 }, { 941, 618 }, { 873, 543 }, { 810, 464 }, { 749, 384 }, { 683, 307 }, { 609, 237 }, { 523, 183 }, { 423, 156 }, { 315, 176 }, { 219, 257 }, { 164, 396 }, { 175, 553 }, { 247, 676 }, { 350, 736 }, { 456, 739 }, { 552, 702 }, { 634, 642 }, { 704, 569 }, { 768, 491 }, { 830, 411 }, { 894, 333 }, { 965, 260 }, { 1047, 199 }, { 1330, 690 }, { 1480, 800 } };
    y.roadHalf = 42;
    y.exits = { { { 164, 396 }, { 110, 396 } } };
    y.bare = true; y.spawn = 4;   // a rift standing in the land
    L.push_back(d);
  }
  {   // 35. Eye of the Hollow (double spiral)
    LevelDesign d;
    d.number = 35; d.name = "Eye of the Hollow"; d.chapter = CH7; d.realm = "Hollow Sweep";
    d.line = "Boss: two rifts, each coiling outward, meet in the middle and run north.";
    d.lesson = "Path stage: the road only, for review.";
    d.biome = Biome::Grassland; d.seed = 0xD59B; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 470, 380 }, { 382, 382 }, { 310, 450 }, { 332, 556 }, { 470, 627 }, { 657, 594 }, { 770, 450 }, { 800, 450 }, { 780, 300 }, { 800, 110 } };
    y.roadHalf = 58;
    y.entries = { { { 1130, 380 }, { 1218, 382 }, { 1290, 450 }, { 1268, 556 }, { 1130, 627 }, { 943, 594 }, { 830, 450 }, { 800, 450 } } };
    y.bare = true; y.spawn = 4;   // a rift standing in the land
    L.push_back(d);
  }
  {   // 36. Pale Wood (bolt)
    LevelDesign d;
    d.number = 36; d.name = "Pale Wood"; d.chapter = CH8; d.realm = "Inkhollow";
    d.line = "One rift, a lightning bolt of hard zigzags down to the south-east corner.";
    d.lesson = "Path stage: the road only, for review.";
    d.biome = Biome::Forest; d.seed = 0xD5C4; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 280, 170 }, { 700, 190 }, { 560, 490 }, { 1120, 500 }, { 980, 800 }, { 1480, 790 } };
    y.roadHalf = 44;
    y.bare = true; y.spawn = 4;   // a rift standing in the land
    L.push_back(d);
  }
  {   // 37. The Tangle (braid)
    LevelDesign d;
    d.number = 37; d.name = "The Tangle"; d.chapter = CH8; d.realm = "Inkhollow";
    d.line = "Two rifts, two roads braided round each other, joining at the east.";
    d.lesson = "Path stage: the road only, for review.";
    d.biome = Biome::Forest; d.seed = 0xD5ED; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 250, 300 }, { 325, 344 }, { 400, 450 }, { 475, 556 }, { 550, 600 }, { 625, 556 }, { 700, 450 }, { 775, 344 }, { 850, 300 }, { 925, 344 }, { 1000, 450 }, { 1075, 556 }, { 1150, 600 }, { 1225, 556 }, { 1400, 450 }, { 1490, 450 } };
    y.roadHalf = 50;
    y.entries = { { { 250, 600 }, { 325, 556 }, { 400, 450 }, { 475, 344 }, { 550, 300 }, { 625, 344 }, { 700, 450 }, { 775, 556 }, { 850, 600 }, { 925, 556 }, { 1000, 450 }, { 1075, 344 }, { 1150, 300 }, { 1225, 344 }, { 1400, 450 } } };
    y.bare = true; y.spawn = 4;   // a rift standing in the land
    L.push_back(d);
  }
  {   // 38. Thread Road (coil)
    LevelDesign d;
    d.number = 38; d.name = "Thread Road"; d.chapter = CH8; d.realm = "Inkhollow";
    d.line = "One rift, a road coiled in three loops, then out east and south-east.";
    d.lesson = "Path stage: the road only, for review.";
    d.biome = Biome::Forest; d.seed = 0xD616; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 240, 400 }, { 191, 429 }, { 194, 500 }, { 269, 571 }, { 397, 600 }, { 525, 571 }, { 601, 500 }, { 603, 429 }, { 554, 400 }, { 505, 429 }, { 508, 500 }, { 584, 571 }, { 711, 600 }, { 839, 571 }, { 915, 500 }, { 917, 429 }, { 868, 400 }, { 819, 429 }, { 822, 500 }, { 898, 571 }, { 1025, 600 }, { 1153, 571 }, { 1229, 500 }, { 1232, 429 }, { 1182, 400 }, { 1133, 429 }, { 1136, 500 }, { 1212, 571 }, { 1340, 600 }, { 1420, 560 }, { 1490, 480 } };
    y.roadHalf = 56;
    y.exits = { { { 1420, 560 }, { 1440, 700 }, { 1480, 800 } } };
    y.bare = true; y.spawn = 4;   // a rift standing in the land
    L.push_back(d);
  }
  {   // 39. Violet Hollow (pools and threads)
    LevelDesign d;
    d.number = 39; d.name = "Violet Hollow"; d.chapter = CH8; d.realm = "Inkhollow";
    d.line = "Three rifts in ink pools; the roads gather into one, out south-west.";
    d.lesson = "Path stage: the road only, for review.";
    d.biome = Biome::Forest; d.seed = 0xD63F; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 1250, 450 }, { 1050, 560 }, { 800, 620 }, { 550, 640 }, { 350, 720 }, { 120, 790 } };
    y.roadHalf = 50;
    y.widen = { { 1250, 450, 22 }, { 190, 769, 24 }, { 551, 271, 24 }, { 465, 397, 22 }, { 1050, 180, 22 } };
    y.entries = { { { 680, 190 }, { 500, 320 }, { 460, 500 }, { 550, 640 } }, { { 1050, 180 }, { 950, 280 }, { 880, 430 }, { 800, 620 } } };
    y.bare = true; y.spawn = 4;   // a rift standing in the land
    L.push_back(d);
  }
  {   // 40. The Stag's Shadow (antlers)
    LevelDesign d;
    d.number = 40; d.name = "The Stag's Shadow"; d.chapter = CH8; d.realm = "Inkhollow";
    d.line = "Boss: four rifts at the tine tips; antlers into one stem, out south-east.";
    d.lesson = "Path stage: the road only, for review.";
    d.biome = Biome::Forest; d.seed = 0xD668; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 300, 200 }, { 380, 330 }, { 500, 420 }, { 640, 520 }, { 800, 600 }, { 900, 720 }, { 1100, 790 }, { 1480, 800 } };
    y.roadHalf = 46;
    y.widen = { { 300, 200, 38 }, { 1007, 770, 19 }, { 1165, 795, 43 }, { 1330, 799, 43 }, { 620, 170, 30 }, { 1300, 200, 43 }, { 1220, 330, 33 }, { 960, 170, 29 } };
    y.entries = { { { 620, 170 }, { 600, 300 }, { 500, 420 } }, { { 1300, 200 }, { 1220, 330 }, { 1100, 420 }, { 960, 520 }, { 800, 600 } }, { { 960, 170 }, { 880, 320 }, { 800, 420 }, { 640, 520 } } };
    y.bare = true; y.spawn = 4;   // a rift standing in the land
    L.push_back(d);
  }
  {   // 41. Inkmere (lakeshore)
    LevelDesign d;
    d.number = 41; d.name = "Inkmere"; d.chapter = CH9; d.realm = "Drowned Downs";
    d.line = "A rift and an ink lake; the road hugs the north and west shore, out south-east.";
    d.lesson = "Path stage: the road only, for review.";
    d.biome = Biome::Downs; d.seed = 0xD691; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 1150, 250 }, { 950, 230 }, { 700, 250 }, { 450, 300 }, { 300, 420 }, { 320, 600 }, { 480, 700 }, { 700, 740 }, { 900, 700 }, { 1100, 760 }, { 1300, 790 }, { 1480, 800 } };
    y.ponds = { { { 640, 470 }, 230, 130, 0 } };   // lake spawns (waves: from lake)
    y.roadHalf = 48;
    y.widen = { { 1150, 250, 43 }, { 993, 231, 43 }, { 925, 702, 43 }, { 1075, 753, 43 }, { 1226, 781, 43 }, { 1376, 795, 43 } };
    y.bare = true; y.spawn = 4;   // a rift standing in the land
    L.push_back(d);
  }
  {   // 42. The Drowned Ring (drowned ring)
    LevelDesign d;
    d.number = 42; d.name = "The Drowned Ring"; d.chapter = CH9; d.realm = "Drowned Downs";
    d.line = "A rift in the middle; down to a ring road between two ink pools, out west and east.";
    d.lesson = "Path stage: the road only, for review.";
    d.biome = Biome::Downs; d.seed = 0xD6BA; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 800, 450 }, { 800, 560 }, { 800, 680 }, { 650, 649 }, { 540, 565 }, { 500, 450 }, { 540, 335 }, { 650, 251 }, { 800, 220 }, { 950, 251 }, { 1060, 335 }, { 1100, 450 }, { 1250, 470 }, { 1490, 500 } };
    y.ponds = { { { 450, 160 }, 110, 60, 0 }, { { 1200, 170 }, 120, 65, 0 } };   // lake spawns (waves: from lake)
    y.roadHalf = 42;
    y.exits = { { { 500, 450 }, { 300, 450 }, { 110, 450 } } };
    y.bare = true; y.spawn = 4;   // a rift standing in the land
    L.push_back(d);
  }
  {   // 43. Pool Steps (pool steps)
    LevelDesign d;
    d.number = 43; d.name = "Pool Steps"; d.chapter = CH9; d.realm = "Drowned Downs";
    d.line = "A rift and two ink pools; the road steps between them, out east and south.";
    d.lesson = "Path stage: the road only, for review.";
    d.biome = Biome::Downs; d.seed = 0xD6E3; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 300, 200 }, { 450, 260 }, { 620, 250 }, { 720, 380 }, { 700, 540 }, { 820, 640 }, { 1000, 650 }, { 1150, 520 }, { 1300, 450 }, { 1480, 450 } };
    y.ponds = { { { 470, 450 }, 110, 70, 0 }, { { 1000, 400 }, 120, 70, 0 } };   // lake spawns (waves: from lake)
    y.roadHalf = 62;
    y.widen = { { 300, 200, 28 }, { 773, 617, 28 }, { 1322, 446, 25 }, { 1473, 449, 28 } };
    y.exits = { { { 1000, 650 }, { 1100, 740 }, { 1250, 800 } } };
    y.bare = true; y.spawn = 4;   // a rift standing in the land
    L.push_back(d);
  }
  {   // 44. Mirror Ford (reflection)
    LevelDesign d;
    d.number = 44; d.name = "Mirror Ford"; d.chapter = CH9; d.realm = "Drowned Downs";
    d.line = "Two rifts, the south road the north road's reflection across a long ink lake.";
    d.lesson = "Path stage: the road only, for review.";
    d.biome = Biome::Downs; d.seed = 0xD70C; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 450, 250 }, { 650, 180 }, { 900, 200 }, { 1150, 250 }, { 1300, 330 }, { 1400, 450 }, { 1490, 450 } };
    y.ponds = { { { 800, 450 }, 330, 70, 0 } };   // lake spawns (waves: from lake)
    y.roadHalf = 70;
    y.widen = { { 450, 250, 24 }, { 591, 192, 24 }, { 755, 180, 17 }, { 915, 202, 16 }, { 1079, 231, 24 }, { 450, 650, 24 }, { 591, 707, 24 }, { 755, 719, 17 }, { 915, 697, 16 }, { 1079, 668, 24 } };
    y.entries = { { { 450, 650 }, { 650, 720 }, { 900, 700 }, { 1150, 650 }, { 1300, 570 }, { 1400, 450 } } };
    y.bare = true; y.spawn = 4;   // a rift standing in the land
    L.push_back(d);
  }
  {   // 45. Mother Below (drain)
    LevelDesign d;
    d.number = 45; d.name = "Mother Below"; d.chapter = CH9; d.realm = "Drowned Downs";
    d.line = "Boss: two rifts and the great ink pool; roads pour round it and away to two flames.";
    d.lesson = "Path stage: the road only, for review.";
    d.biome = Biome::Downs; d.seed = 0xD735; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 380, 220 }, { 260, 380 }, { 300, 500 }, { 500, 530 }, { 800, 560 }, { 700, 720 }, { 450, 790 }, { 120, 800 } };
    y.ponds = { { { 800, 280 }, 200, 85, 0 } };   // lake spawns (waves: from lake)
    y.widen = { { 380, 220, 25 }, { 281, 339, 28 }, { 280, 483, 28 }, { 424, 523, 19 }, { 341, 797, 22 }, { 181, 799, 28 }, { 1220, 220, 25 }, { 1318, 339, 28 }, { 1319, 483, 28 }, { 1175, 523, 19 }, { 1480, 800, 28 }, { 1306, 799, 22 }, { 1150, 790, 18 } };
    y.entries = { { { 1220, 220 }, { 1340, 380 }, { 1300, 500 }, { 1100, 530 }, { 800, 560 } } };
    y.exits = { { { 800, 560 }, { 900, 720 }, { 1150, 790 }, { 1480, 800 } } };
    y.bare = true; y.spawn = 4;   // a rift standing in the land
    L.push_back(d);
  }
  {   // 46. The Long Stair (stair)
    LevelDesign d;
    d.number = 46; d.name = "The Long Stair"; d.chapter = CH10; d.realm = "The Unlit Throne";
    d.line = "One rift, three great right-angled steps down to the south-east corner.";
    d.lesson = "Path stage: the road only, for review.";
    d.biome = Biome::Heights; d.seed = 0xD75E; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 330, 200 }, { 600, 200 }, { 630, 230 }, { 630, 390 }, { 660, 420 }, { 900, 420 }, { 930, 450 }, { 930, 610 }, { 960, 640 }, { 1230, 640 }, { 1480, 790 } };
    y.roadHalf = 50;
    y.bare = true; y.spawn = 4;   // a rift standing in the land
    L.push_back(d);
  }
  {   // 47. Spoke Road (spokes)
    LevelDesign d;
    d.number = 47; d.name = "Spoke Road"; d.chapter = CH10; d.realm = "The Unlit Throne";
    d.line = "One rift far to the north-west; round the hub ring, spokes out to the bottom, east and top.";
    d.lesson = "Path stage: the road only, for review.";
    d.biome = Biome::Heights; d.seed = 0xD787; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 250, 250 }, { 420, 250 }, { 560, 330 }, { 600, 450 }, { 640, 550 }, { 750, 623 }, { 900, 650 }, { 1050, 623 }, { 1160, 550 }, { 1200, 450 }, { 1160, 350 }, { 1050, 277 }, { 900, 250 }, { 800, 110 } };
    y.roadHalf = 64;
    y.exits = { { { 900, 650 }, { 900, 800 } }, { { 1200, 450 }, { 1490, 450 } } };
    y.bare = true; y.spawn = 4;   // a rift standing in the land
    L.push_back(d);
  }
  {   // 48. The Throne Walls (battlements)
    LevelDesign d;
    d.number = 48; d.name = "The Throne Walls"; d.chapter = CH10; d.realm = "The Unlit Throne";
    d.line = "One rift; east along the upper wall's crenels, back west along the lower, out east and west.";
    d.lesson = "Path stage: the road only, for review.";
    d.biome = Biome::Heights; d.seed = 0xD7B0; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 250, 330 }, { 416, 330 }, { 450, 296 }, { 450, 204 }, { 484, 170 }, { 616, 170 }, { 650, 204 }, { 650, 296 }, { 684, 330 }, { 816, 330 }, { 850, 296 }, { 850, 204 }, { 884, 170 }, { 1016, 170 }, { 1050, 204 }, { 1050, 296 }, { 1084, 330 }, { 1216, 330 }, { 1269, 358 }, { 1321, 432 }, { 1322, 489 }, { 1268, 571 }, { 1216, 600 }, { 1084, 600 }, { 1050, 634 }, { 1050, 726 }, { 1016, 760 }, { 884, 760 }, { 850, 726 }, { 850, 634 }, { 816, 600 }, { 684, 600 }, { 650, 634 }, { 650, 726 }, { 616, 760 }, { 484, 760 }, { 450, 726 }, { 450, 634 }, { 416, 600 }, { 250, 600 }, { 110, 640 } };
    y.roadHalf = 56;
    y.widen = { { 1322, 489, 18 } };
    y.exits = { { { 1321, 432 }, { 1490, 460 } } };
    y.bare = true; y.spawn = 4;   // a rift standing in the land
    L.push_back(d);
  }
  {   // 49. Last Light Gate (funnel and fan)
    LevelDesign d;
    d.number = 49; d.name = "Last Light Gate"; d.chapter = CH10; d.realm = "The Unlit Throne";
    d.line = "Three rifts funnel into one gate, then fan out to two corners.";
    d.lesson = "Path stage: the road only, for review.";
    d.biome = Biome::Heights; d.seed = 0xD7D9; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 250, 250 }, { 420, 380 }, { 620, 460 }, { 800, 470 }, { 800, 620 }, { 1000, 720 }, { 1250, 740 }, { 1480, 790 } };
    y.roadHalf = 50;
    y.widen = { { 250, 250, 18 }, { 371, 347, 18 }, { 1250, 740, 18 }, { 1411, 773, 18 }, { 800, 190, 16 }, { 1350, 250, 18 }, { 1228, 347, 18 }, { 120, 790, 18 }, { 268, 755, 18 } };
    y.entries = { { { 800, 190 }, { 800, 330 }, { 800, 470 } }, { { 1350, 250 }, { 1180, 380 }, { 980, 460 }, { 800, 470 } } };
    y.exits = { { { 800, 620 }, { 600, 720 }, { 350, 740 }, { 120, 790 } } };
    y.bare = true; y.spawn = 4;   // a rift standing in the land
    L.push_back(d);
  }
  {   // 50. The Unlit Throne (star)
    LevelDesign d;
    d.number = 50; d.name = "The Unlit Throne"; d.chapter = CH10; d.realm = "The Unlit Throne";
    d.line = "Boss: a road traced as a five-pointed star, five crossings, out to two edges.";
    d.lesson = "Path stage: the road only, for review.";
    d.biome = Biome::Heights; d.seed = 0xD802; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 1199, 378 }, { 553, 747 }, { 800, 150 }, { 1047, 747 }, { 401, 378 }, { 250, 300 }, { 110, 250 } };
    y.roadHalf = 56;
    y.exits = { { { 1047, 747 }, { 1300, 800 }, { 1480, 800 } } };
    y.bare = true; y.spawn = 4;   // a rift standing in the land
    L.push_back(d);
  }
  // ---------------------------------------------------------------- end of Act II
  // ---------------------------------------------------------------- 90. The Proving Ground (test only)
  // Not on the campaign map: the balance bots' test bed for the folk of legend. One long winding road
  // (~3600 px) and twenty plots, listed so that any first N of them are spread along it: the bots can
  // be held to N (EW_PLOTS=N) and to some towers (EW_TOWERS=keep,mortar,spire,bigtop) to measure how
  // many plots a level needs, and what each tower does against each foe. Waves: levels/waves/level_90.waves.
  {
    LevelDesign d;
    d.number = 90; d.name = "The Proving Ground"; d.chapter = "Test"; d.realm = "Goldensweep";
    d.line = "A long road through the stubble, and every foe of legend on it.";
    d.lesson = "Test level: every enemy, every tower.";
    d.biome = Biome::Grassland; d.seed = 0x9090; d.weather = Weather::Clear;
    auto& y = d.layout;
    y.road = { { 60, 190 }, { 140, 192 }, { 520, 165 }, { 900, 200 }, { 1200, 250 }, { 1390, 380 }, { 1300, 520 }, { 1000, 520 },
               { 640, 470 }, { 330, 520 }, { 230, 660 }, { 420, 760 }, { 780, 745 }, { 1060, 720 } };
    y.plots = { { 350, 640 }, { 1510, 440 }, { 650, 80 }, { 990, 820 }, { 170, 280 }, { 790, 400 }, { 1110, 140 }, { 1190, 620 },
                { 1390, 240 }, { 430, 400 }, { 810, 660 }, { 290, 820 }, { 1050, 440 }, { 170, 100 }, { 210, 480 }, { 670, 260 },
                { 530, 560 }, { 1390, 580 }, { 1250, 420 }, { 110, 600 } };
    y.wood = 0.02f; y.clutter = 0.3f;
    y.spawn = 3;
    L.push_back(d);
  }
  return L;
}

const std::vector<LevelDesign>& all() { static std::vector<LevelDesign> L = build(); return L; }

} // namespace

const LevelDesign* levelDesign(int n) {
  for (auto& d : all()) if (d.number == n) return &d;
  return nullptr;
}

std::string wavesPath(int level) {
  std::string dir = "levels";
#ifdef EW_SOURCE_DIR
  if (std::filesystem::exists(EW_SOURCE_DIR "/src")) dir = std::string(EW_SOURCE_DIR) + "/levels";   // development: in the project
#endif
  char name[32]; std::snprintf(name, sizeof name, "/waves/level_%02d.waves", level);
  return dir + name;
}

LevelPlan planFor(const LevelDesign& d) {
  LevelPlan p;
  p.written = d.waves;
  p.waves = (int)d.waves.size();
  p.seed = d.seed * 7919 + 17;
  p.purse = d.purse;
  p.source = "code";
  for (auto& w : d.waves) for (auto& k : w.packs) if (std::find(p.roster.begin(), p.roster.end(), k.kind) == p.roster.end()) p.roster.push_back(k.kind);
  loadWaveFile(wavesPath(d.number), p);   // the curated file wins
  // Every campaign level's enemies are planned before the game, the same on every play (docs/CAMPAIGN.md):
  // a level without written waves is unfinished (its waves stage, docs/LEVEL_PIPELINE.md, is not done).
  if (p.written.empty()) { std::fprintf(stderr, "level %d: no wave file yet: its waves are a generated placeholder, not the game\n", d.number); p.source = "placeholder"; }
  return p;
}

const char* levelName(int n) { const LevelDesign* d = levelDesign(n); return d ? d->name : nullptr; }

} // namespace ew
