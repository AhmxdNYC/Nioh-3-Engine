# More FPS on the graphics card: what costs, what is left, what was built

2026-12-23, branch `feat/fps-gpu`. **Measured** and **estimated** are kept apart in every table. No game was started for this work.

## In short

- Almost every cut that keeps the picture the same is already in the mod or was measured and rejected (list below). What is left there is one big job: the meshlet culling front end.
- The levers that do give FPS cost a little picture. *Hold my FPS in fights*, which used them only while a fight needed them, was removed on 24 December: the user finds it useless (last code: `d9b573d2a`).
- World shading (on by default on graphics cards) costs processor time on every draw. A lighter version with the same picture (`VrsLight`) is on by default.
- A boss fight is now measured per pass (below). Particles are not the problem; bounce light and reflections are the biggest group.

## The data, and how old it is

| Data | Machine | Game | Good for |
|---|---|---|---|
| Radeon GPU Profiler trace, 2026-10-06 | RX 9070, 1440p, render 75 %, FSR 4 through OptiScaler, frame generation off | 2.02 | cost per pass, below |
| Pass ranking, Handheld preset | ROG Ally | 2.02 | the same on a handheld |
| Pass ranking, dense scene | RX 6650 XT | 2.02 | the same on a mid card |
| A/B runs of each setting | all three | 2.02 | FPS per setting |
| `gpuprof191880` (2026-12-13) | - | - | nothing: the run holds no GPU numbers |
| `gpustall-181522` | - | - | nothing: only a test program |

All of it is game 2.02. The user reports the same performance on the new version, so it is used as a starting point. Only what says so is measured on 3.00.02.

## Where a frame goes (measured, RX 9070, 10.7 ms)

| Pass | ms | Note |
|---|---|---|
| G-buffer (world and characters) | 1.9 | full render size; World shading works here |
| Upscaler (FSR 4) | 0.81 | output size; not ours |
| Bounce light and reflections | 0.71 at HIGH | about 2.5 at HIGHEST; 11-14 more on the Ally at HIGHEST |
| Full-screen copies | 0.55 | all used by a later pass |
| Shadow filter and blur | about 0.8 | 0.37 of it one blur |
| Particles (G1E) | 0.27-0.39 | quiet scene, not a boss fight |
| Volumetric fog | 0.29 | on the async queue, overlaps |
| TAA filter | 0.25 | |
| Particle update | 0.10 + about 0.20 | 75 tiny dispatches one after the other, card nearly idle |

The card is only 47 % occupied on average in this trace. The RX 6650 XT in a dense scene (29.9 ms) looks different: meshlet front end 6.5, G-buffer 6.3, copies 2.3, shadows 2.0.

## A boss fight at 1440p, XeSS, render size 75 (23 December, 3.00.02)

Measured on the RX 9070: Boss Rush, both attacking, frame generation off, no FPS limit, 3 x 30 s with the profiler on. The card needs 9.2-10.1 ms per frame, 93 % of it assigned to a shader. The profiler bills waiting to whatever ran before it, so a row is about right, not exact.

| What | ms | Compared with the quiet shrine on 2.02 |
|---|---|---|
| Bounce light and reflection gathers, with their blending | **0.78** (gathers alone 0.60) | the same |
| XeSS | 0.74 | FSR 4 there: 0.81 |
| Characters and things with the big material shader (`be0fa132`) | 0.48 | - |
| Ground and walls through the meshlet path (`1559714c`) | 0.45 | - |
| Marks and snow on the ground (decals) | 0.40 | 0.24 |
| **The sun's shadow on the screen**: worked out 0.08, blurred sideways 0.14, blurred up and down 0.15 | **0.37** | the up and down blur alone was 0.37 there |
| Sun shadow maps (cascades) | 0.33 | 0.23 |
| Copies and clears | 0.34 in 45 pieces | 0.55 |
| Particles | **0.30** | 0.27-0.39: a fight is not special |
| Screen reflections | 0.26 | 0.08-0.19 |
| Meshlet culling | 0.22 | - |
| Beside the rest, on the async queue | copies 0.45, clouds 0.32, fog 0.27, effect updates 0.3 | making these cheaper gave nothing before |

There is no single big waste. The biggest group is bounce light, and a row for it exists.

**Nothing found gives 0.5 ms alone without a picture change.** Together, these might, all live:

| What | Off the frame | Known how | Picture |
|---|---|---|---|
| Bounce light at 35 % (`XGI` 3, a row that exists) | 0.34 ms | measured, this card and setting, 2.02, open sky; the passes cost the same now | no difference in stills; bounce light may follow later in motion |
| Shadow blur for several pixels at once (`VrsShadowBlur`, new, Off) | about 0.1 (level 1), 0.15-0.2 (level 2) | **estimated** from 0.29 ms for both blurs | shadow edges may get a little softer, level 2 rougher |
| Reflections at half size (`XSSR` 1, a row that exists) | up to 0.1 | **estimated** from 0.20 ms for the pass that traces | wet and shiny ground a little softer |
| Terrain detail distance (`XTER` 2) | 0.06 ms | measured on 2.02 | none seen |

**Measured in the game** (try/144, 3.00.02, RX 9070, Boss Rush arena held still, render size 75, no FPS limit; the card's time, on minus off):

| What | Card | Frame |
|---|---|---|
| Bounce light, shadow blur 1 and reflections together | **-0.62 ms** (-7.0 %) and, in 2 other moments, -0.51 (+-0.39) | -0.48 ms (+-0.44) where the card was the limit; not clear (-0.07) where it was 88-97 % busy |
| Bounce light at 35 % alone | -0.47 and -0.40 ms | -0.13 (+-0.12) and not clear |
| Shadow blur level 1 alone | -0.12 ms (+-0.03) | not clear |
| Reflections at half size alone | -0.02 (+-0.02): nothing | not clear |

So bounce light and shadow blur do it, reflections at half size can stay as they are. The moments of a run were nearly the same scene, so the real spread is wider than the numbers say. Shadow blur level 2 was not timed.

Pictures (off, on, off) of shadow blur 1 and 2 and of reflections: no difference seen, and none beyond what the scene does by itself. Only one arena, a still scene, the menu over 40 % of the width, few big soft shadows or clear reflections. Bounce light was not photographed there, and nothing was judged in motion.

What does cost picture quality, for the player to choose:

| What | Off the frame | Known how | Picture |
|---|---|---|---|
| World shading 4 instead of 2 | open; 4 instead of off gave 11-15 % FPS | 4 against 2 was never measured alone | ground and walls softer |
| Clouds, bounce light, World shading 4, contact shadows, fog and reflections together | 0.66 ms of 8.92 at the same clock | measured, 3.00.02, frozen fight, but at render size 100: probably less at 75 | softer, corners flatter, fog coarser |
| Contact shadows off (`XAO`) | 0.19 ms | measured, 2.02, this setting | flatter corners |
| Fog grid (`XFOG` 1) | 0.17 ms | measured, as above | glow dimmer, 15 % of the pixels change |
| Motion blur and depth of field off (`XPOST` 1) | 0.17 ms | measured, as above | both are gone |
| Game menu: post effect resolution STANDARD | 0.39 ms | measured once on the RX 9070, noisy; 0 on the RX 6650 XT | final picture may be softer |

### Built 3: shadow blur for several pixels at once

`[Perf] VrsShadowBlur`, ini only, Off. Live: `Tuning.VrsShadowBlur` 0, 1, 2. Needs World shading on since the start.

The game works out the sun's shadow for every pixel and then blurs it, first sideways, then up and down. World shading leaves both blurs alone at every strength, because it keeps everything without a depth test sharp. Level 1 lets the card work out each blur once for two pixels along its direction, level 2 once for 2x2. It uses the same standard shading rate call as World shading, on any maker's card that has it.

The two passes are found by what their shader says about its inputs and outputs, not by a hash of the code or a place in the game. If a game version changes that, the switch refuses and the log says so. In the game's shader file (2.02) three pixel shaders fit: the two blurs and a second version of the up and down one. The profile shows both blurs running unchanged on 3.00.02. **Not checked yet:** whether a shader in another file fits too, and the picture in motion. Rewriting these shaders stays rejected; this does not touch them.

### How it was measured, and what is left (`fps-abba2.py`; freeze a Boss Rush with F9, the open menu does not hold it reliably)

1. Game closed: `prep --settings user`. In a fight: `run NEAR --frozen` (bounce light, shadow blur and reflections together), then `run SHB --frozen`, `run GI --frozen`, `run SSR --frozen`. The log should name the pipelines found.
2. Pictures: `shots --part SHB`, also with `--level 2`, at shadow edges of trees and people. `shots --part SSR` at wet ground.

## Ranked: what gives FPS

| # | What | Gain, measured | Gain, estimated | Picture cost | State |
|---|---|---|---|---|---|
| 1 | World shading strength 4 instead of off | +11 to +15 % RX 9070; +3.6 % RX 6650 XT; +3 to +5 % Ally (later, cleaner run) | from the default strength 2: less, not measured | surfaces a little softer | in the mod |
| 3 | Bounce light at 35 % (XGI) | +3.6 % PC, +2.1 % Ally | - | none seen in stills | in the mod |
| 4 | Contact shadows off (XAO) | +1.8 % PC, +2.0 % Ally | - | flatter corners | in the mod |
| 5 | Coarser fog grid (XFOG) | +1.5 to +2.8 % PC | - | glow gets weaker | in the mod |
| 6 | Cheaper clouds (XCLD) | 0 PC, +2.5 % Ally | - | simpler cloud edges | in the mod |
| 7 | **Lighter World shading** (new) | 160 ns less per draw, outside the game | 0.4-0.8 ms of the render thread at 2500-5000 draws; FPS only when that thread is the limit | none | built, Off |
| 8 | Meshlet culling front end, rebuilt | - | 2-3.5 ms on RX 6650 XT, less on fast cards | none | open, weeks |
| 9 | Skip empty second-phase meshlet groups | - | 0.3-0.6 ms Ally | none | open |
| 10 | Skip the outline pass when nothing uses it (TOONEDGE2) | - | 0.05 ms RX 9070 | none | open, small |
| 11 | Heat haze at half size | - | up to 0.3 of its 0.51 ms on the Ally | softer haze | left to PC2 (effects at half size) |

Shadow distance, shadow filter and particle amount measured about 0 % in a quiet scene. Particles take 0.30 ms in a boss fight, no more than in a quiet scene.

## Removed: SkipRenewFilter ("Skip combat post-filter"). Do not build it again

It should save the grain and sharpening work in fights. It is gone since `perf/drop-skip` (23 December); presets 6-8 simply lost it.

- **It never worked in a release.** It wrote 1838 and 1844, two curve types of the colour table. `f0ddad1b9` corrected that to LensSimulationNoiseStrength 18B0 and HighPassStrength 18BC; the last code is in `b6c605624`. The measured preset numbers for 6-8 were taken without it.
- **Corrected, it saves next to nothing.** Main PC, 3.00.02, 23 December: 0.46 % less time per frame over all runs. With the scene frozen: 11.44 ms off, 11.35 ms on, the card's part 10.76 and 10.64 ms.
- **Why:** the game still draws the same final pass and only gives the shader a 0 instead of a 1 (55A169, 1BA14E4). The 0.50 ms the two passes cost on the Ally were never what this switch could save.
- **The slow frames of the first run were the fight:** 79 over 20 ms with it on, 15 with it off, 54 of the 79 in five short bursts in which the card itself needed twice its usual time. Frozen: 0 of 4138 frames off, 2 of 4197 on.

Not tried: leaving out the whole pass. It also does other work on the picture (guess), so that would be a new shader and not a switch.

## How the reports know whether the card is the limit

`mod/common/gpu_busy.h` (no hook, any card) puts a fence into the game's queue 25 or 50 times a second: it is done at once when the card is idle and has to wait when it works. In a test program with a known load it read 1-4 points more than the card's own timestamps with one submission per frame (up to 7 with four, 12 in one run), without measurable cost. What "at once" means is learned from the shortest answer of the last 2.5-5 minutes: up to 8 times that, at least 60 and at most 300 microseconds. A card that never has a gap gives no short answer; then one that is still waiting 2 ms after nearly every look counts as busy. The time the game waits for the card is no use: on 3.00.02 it was 0.2-2.8 % with the card 95-100 % busy. Windows' own count per program (the one of the Task Manager) is no use either: on the RX 9070 it stands still while the card is busy.

## Built: Lighter World shading

`[Perf] VrsLight`, ini only, on since `perf/review-gpu` (was Off). This was the Ally's idea (item 9 of its list). **It holds:** World shading told the driver a shading rate on every draw, read the pipeline's data on every bind, and counted every draw for the log. It was not among the things tried before.

Since `perf/review-gpu` most of it is always on, without the key: the rate is sent only when it changes, and draws are not counted. Also new there: with nothing else on, only the 16 list methods World shading needs are hooked, not all 62 and the barriers. `VrsLight` now switches only the last part: a pipeline is read once instead of on every bind.

The counts, samples and lines per draw kind in the log (up to 248 lines every 10 s before, each flushed) now need the debug key `[Perf] VrsReport = 1`, live `Tuning.VrsReport`. It also sends the rate on every draw, as before, so it is the way to compare pictures.

**In the game** (main PC, 23 December, 1280x720, standing, World shading strength 2, the processor as the limit): 3.35 % less time per frame (+-0.75). That was `VrsLight` as it was then, all parts together. The split, and the gain of the fewer hooks, are not measured.

**Exact, not an approximation:** the rate each draw gets comes from the same rule with the same inputs. Only a repeated identical message to the driver, a repeated lookup and log counters are left out. It does nothing when World shading is off, and nothing on a card without variable rate shading (tier 0): the check comes before the first message. Nothing in it depends on the maker of the card. Two thin edges: another program that sets the shading rate past our hooks, or makes a pipeline past them at the address of a deleted one, could leave a wrong rate until the list's next change. 

**Pictures** (main PC, 23 December, 2560x1440, `fps-abba2.py shots --part VRS`: off, on, off): a shrine, a grass field and a fight frozen with a big flame. No difference that comes from it. What differs is the shrine's own effect and creatures, leaves in the wind, and in the frozen fight only a pulsing icon of the game's display. Not seen: a level with snow, water or much glass. The part that is always on is checked with `--part SHADE` (`VrsReport` 0, 1, 0).

Measured in a test program on a real driver (RX 9070, median of 60): a draw with a pipeline switch takes 182-193 ns alone and 340-355 ns with the old work. Test: 560,000 random draws get the same rate with it, without it and while switching it.

## Checked: does each Extra performance row write the field its name says?

Yes, all of them, on 2.02, 3.00.01 and 3.00.02. The game keeps a list of its render settings (name and offset); every field the mod writes stands there under that name.

| Row | Field (offset) |
|---|---|
| XCLD | VolumetricCloudMaxRaySampleNum 410, MinRaySampleNum 40C |
| XFOG, XFOGS | VolumetricFogResolutionX 13DC, Z 13E0, ScatterScale 1398 |
| XSHD | ShadowEraseFarEnd AF4, FarStart AF8 |
| XSHF | ShadowSampleNum B44 |
| XTER | TerrainTessellationMaxDistance 1970, DistanceAdaptRate 1978 |
| XAO | SSAORayNum 12F4, StepNum 12F8, Contrast 12D8: the same three the game's own "off" clears (3.00.02 RVA 2C98CF) |
| XSSR 2 | RLRMaxRaySamples 107C (the mod called it RLRRaySteps; renamed) |
| ParticleVisibility | EffectColorScaler 19AC, RadialBlurAmount 16C0 |
| XSHARP | 1F58: not in the list, but the game's FSR setup writes its sharpness there (3.00.02 RVA 2BBDD12) |

XGI, XLOD, XPRT, XRES and RenderDistance change results of game functions instead of fields. Their places are found by pattern on 3.00.02 (install test); what they do there was not checked again. `run_extraperf_harness.py` now checks the names on every version we have.

## Settings the game has inside but does not offer

The useful ones are already rows: cloud steps, fog grid, shadow distance and taps, terrain, half-size reflections, bounce light scale. Tried and neutral: half post-effect size, and holding back sky, fog table and local probe updates.

## Do not try again

| Idea | Result |
|---|---|
| Batching barriers | -7 % on PC |
| Moving more passes to async compute (slots 11, 12) | slower; ambient occlusion on async is on by default (0.13 ms) |
| Rewriting the big shadow blur (WDO 28) | neutral |
| Rewriting the bounce light shader | slower on Linux drivers |
| Full fog rewrite | slower |
| Bounce light every second frame (XHALF) | flickers |
| Shadows every second frame | closed for the look |
| Coarse shading on effects | sparkles, so the glitter guard keeps them sharp |
| Leaving out copies | all are used |
| `SkipRenewFilter`, skip the fight filter | -0.46 % frame time, removed (see above) |
| `XFXLOW`, effects at half size | about -2 to -3 % of the card's time (+-1.5), removed: flames draw over thin things in front of them |
| Skipping the sharpening pass of FSR 3 | rejected for the look |
| Changing the render size live | crash (#80507) |

## How to measure

1. **Which one is the limit?** The performance snapshot says "gpu" or "cpu". Only "gpu" scenes tell anything about this page, except for `VrsLight`.
2. **Lighter World shading:** a scene limited by the processor, World shading on: `Tuning.VrsReport = 0`, then `1`, 30 s each, ABBA (1 = the old work on every draw), and the same with `Tuning.VrsLight`. The picture must be the same.
3. **GPU time per pass:** `fps-abba2.py prep --settings user --profile`, then `profile --fight`. Done once for a boss fight, see above.

## Not proven

- FPS gain of either build in the game.
- That the busy share agrees with PresentMon in the game, also with frame generation or OptiScaler running.
- How long a fence takes on an idle card of NVIDIA, Intel or on Linux (RX 9070: half of them under 8 microseconds). Up to 100 at best it adapts, above that it acts only while the card is 2 ms or more behind at nearly every look. The adapting itself is tested only with made-up times.
