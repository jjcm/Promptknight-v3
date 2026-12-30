# Frame pacing on Lantern Shoals

Open [Frame pacing](../Proof/FramePacing.html) locally to inspect a frame, switch seeds or compare a second running client. The viewer works offline. Use the arrow keys on the chart to move between samples.

## Reading a playtest

Choose **Settings → Show logs** and drop `PromptKnight-Crash.log` from one machine into [My log](../Proof/FramePacing.html#my-log). Files stay in the tab. The reader looks at session markers and timing summaries, ignores unrelated text and works offline. A session can contain several rounds. A file that begins mid-session may have no version label.

The client times consecutive Unreal frame boundaries with a monotonic clock. It keeps fixed-size counters for each match phase and writes them about every 15 seconds and at phase changes. The upper bounds for the 95th and 99th percentiles round up to 0.25 ms through 250 ms. For longer frames use the actual peak in the readout. Thresholds count frames strictly over 25, 50 and 100 ms. A sudden crash can lose the last partial period.

The horizontal axis shows time since launch, with equal space for each recorded period. An amber dot requires a timestamped entry from a second process inside that period. A silent window or one writing to a different file can go undetected. Frame times include FPS caps, OS delays and time spent in the background. These summaries can locate a slowdown. Use an engine trace to separate simulation, rendering and GPU costs.

For a cross-check, the game log and Unreal’s CSV profiler both counted 712 frames and four frames over 25 ms in the same solo boarding interval. They reported a 32.136 ms and 32.127 ms peak respectively. During the subsequent glide, the game logged 73.605 ms at the instant the profiler finished its capture. Keep profiler shutdown outside the measured interval.

## What affected play

On a Mac with an Apple M2 Ultra, a second game in the lobby with the default 120 FPS limit took the first game from about **105 FPS to 65 FPS** on a repeated drive. Limiting the inactive lobby to 15 FPS brought the drive back to **97 FPS**. The game restores the previous cap on focus. It only applies the limit after the island finishes loading in a standalone lobby. Online sessions, matches and foreground windows are unaffected. [Compare the drives](../Proof/FramePacing.html#clients) or [inspect the measurements](../Proof/Validation/Timing/GPU/LobbyLimit.json).

The single-client runs also caught slow frames. A 2560 × 1440 run with the offline Unreal audio mixer averaged **95.36 FPS** over 27,646 frames of flight and combat. The player covered 1,330 m and stayed active. The 99th percentile was 13.10 ms. Twelve frames took over 25 ms, including two render waits above 30 ms with no sampled compiler activity. A compiler was busy near the other ten. That overlap is a reason to repeat the test on a quiet machine. It cannot establish what caused any one frame. [Real-time captures](../Proof/Validation/Timing/GPU/MatchPacing.json)

The Mac comparisons use offscreen **Development** builds running Unreal 5.9 on Quality at full render scale. The solo matches use the default **120 FPS limit** with VSync off. The game can finish rendering well before 8.33 ms and still wait to start the next frame. The viewer includes the initial glide and identifies spectating separately. There is no window compositor, network client or physical audio device in the solo test. The paired fixed-step tests below use a 60 Hz simulation clock and measure real time between frames. Unreal skips the real-time frame limiter in that mode. None of these results predict FPS on a different computer.

### Repeat captures on the release code

Three more 100-fighter runs used the same seed and offline audio. The scripted player was eliminated at a different time in each match. The game then followed a survivor. Use the active column to judge play and the spectator column to judge the rest of the capture.

| Run | Resolution | Seconds active | Active FPS | Spectator FPS | Worst frame | Frames above 25 ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| [8](../Proof/FramePacing.html#match-8) | 2560 × 1440 | 57.1 | 90.5 | 99.6 | 34.89 ms | 22 |
| [9](../Proof/FramePacing.html#match-9) | 5120 × 1440 | 50.8 | 65.6 | 78.8 | 36.48 ms | 17 |
| [10](../Proof/FramePacing.html#match-10) | 2560 × 1440 | 70.1 | 90.5 | 101.7 | 36.62 ms | 18 |

Across the three captures, **zero of 79,243 frames exceeded 50 ms**. The CPU sampler saw a separate Go build near 55 of the 57 frames over 25 ms. Together those periods covered about 31 of 870 seconds. The comparison allows 35 ms before each frame and 95 ms after it for sampling and clock alignment. The background process ran independently throughout the tests. These numbers describe how often the events overlapped. They cannot identify what was running on a player's computer during a particular hitch.

### A full Mac round and a fresh Linux profile

[Run 12 on Mac](../Proof/FramePacing.html#match-12) followed a complete 100-fighter round at 1600 × 900. Active play averaged 97.87 FPS over 182.2 seconds, covering 577 metres on the ground. Spectating averaged 96.40 FPS for the remaining 548.0 seconds. The longest frame among 70,661 frames after the countdown was 45.44 ms. The sampler saw compiler activity near 76 of 77 frames over 25 ms.

[Run 11 on Linux](../Proof/FramePacing.html#match-11) used an empty cache, the default Vulkan SM6 renderer and offline mixing at 2560 × 1440. The Ryzen 9 7950X3D host ran the game with `-corelimit=6` on an RTX PRO 6000 Blackwell. The first 59.2 seconds of active play averaged 97.44 FPS. Spectating came close to the 120 FPS limit. None of the 33,219 frames after the map exceeded 50 ms. The **countdown** itself still paused on first use of some graphics pipelines. See the [Linux launch tests](#first-launch-on-linux). The two platforms had different resolutions, routes and drivers.

## Changes and checks

Each value below is the median of the slowest frame in each complete test window. Earlier and later changes have separate baselines. Their savings overlap.

| Test | Pairs | Before | After | Change |
| --- | ---: | ---: | ---: | --- |
| [Island assembly](../Proof/Validation/Timing/GPU/IslandSetup.json) at 1440p | 3 | 122.63 ms | 32.75 ms | Prepare building sections and ocean depth off the game thread, build the railway in shorter sections and reuse the filtered sky. |
| [Boarding with 99 bots](../Proof/Validation/Timing/GPU/Boarding.json) at 1440p | 3 | 304.34 ms | 27.77 ms | Spread placement across frames and prepare detailed event surfaces on worker threads. |
| [Night Market glide](../Proof/Validation/Timing/GPU/Glide.json) at 2100 × 900 | 6 | 26.64 ms | 21.59 ms | Reuse fixed placement data for destructible walls. |
| [Landing with 99 bots](../Proof/Validation/Timing/GPU/FrameHitches.json) at 1080p | 3 | 26.25 ms | 16.53 ms | Prepare equipped weapons ahead of landing. |
| [First view of parked vehicles](../Proof/Validation/Timing/GPU/FrameHitches.json) at 1080p | 4 | 26.35 ms | 9.49 ms | Spread the initial car geometry across frames. |
| [First HUD frames](../Proof/Validation/Timing/GPU/FrameHitches.json) at 1080p | 3 | 31.51 ms | 21.99 ms | Prepare HUD resources before showing them in play. |
| [First HUD frames](../Proof/Validation/Timing/GPU/GrassHitches.json) at 1440p | 3 | 22.70 ms | 15.50 ms | Prepare nearby grass before entering practice. |

The island took **3.23 s** to assemble, down from **4.68 s**. The largest island assembly step on the game thread took 9.92 ms, down from 67.26 ms. Isolated skin readers now decode the characters and pack mesh buffers before handing them to the game thread. The viewer includes the time to start the engine and present the first image separately. Of the next 718 frames in each of the three lobby captures, none exceeded 50 ms after the changes.

The layout audit checked 44,178 collision boxes, 33,035 panels, 836 rooms and 64 terrain tiles. The Mac and Linux outputs agreed exactly. Windows had seven box centers and one panel center differing by 0.001 cm at the printed precision and one equivalent rotation with the opposite quaternion sign. [See the full comparison](../Proof/Validation/Timing/GPU/IslandParity.json). A separate rendered check on Mac and Linux compared each of 12,482 converted panels against its original vertices, tangents, colors, texture coordinates, bounds and triangle indices.

### Editing the snowbanks

[Compare the raised banks with the original fields](../Proof/Drifts.html). The [painted edges](../Art/Islands/BiomeSeams.svg) place each patch. Forty [crest strokes](../Art/Islands/DriftCrests.svg) shape the high points. Each drawing unit is 3.75 m. In the crest drawing, `data-cm` sets the extra height and `data-feather` sets the soft edge in drawing units. A stronger stroke takes precedence over a weaker one. Change a crest to raise one side of a patch without changing the ground cover.

The bake adds detail around the banks and shares edge splits across tiles. The collision surface, footprints and tire contacts follow the raised mesh. Roads, building floors, shoreline and steep slopes limit the lift. The current bake adds 406,308 triangles across the island and reaches 60 cm at its highest. Both sides matched at all 203,154 split edges.

The builder also checks the slope of every collision triangle in the snowbank cells. A small lip on an existing hill can exceed the fighter’s 46° walking limit even when the hill and lip pass separately. The check uses the same packed heights and triangle splits as the game. Of 440,986 faces checked, none crossed from walkable to too steep.

Run these commands from the project root to check the split edges and compare the bake to the shipped file. If the paint changed, rebuild it first with [biome_paint.py](../Tools/Art/biome_paint.py). To accept an intentional change, run [snowdrifts.py](../Tools/Art/snowdrifts.py) again with `--publish` before packaging the clients.

```sh
.venv/bin/python Tools/Art/test_snowdrifts.py
.venv/bin/python Tools/Art/snowdrifts.py
cmp Saved/QA/Paint078/LanternDrifts.pni Content/Archipelago/LanternDrifts.pni
```

### From Play to the drop

The host used to place the entire field in one frame. It now places chests, vehicles, fighters, rail stops and other sites in small batches, preserving the original seed order and doing the detailed surface work in the background. Each match waits until the field is ready before the eight-second map opens.

Across [three paired solo starts](../Proof/Validation/Timing/GPU/Boarding.json), the median time from Play to drop was **9.89 s**, down from **10.00 s**. The worst whole frame in each run went from 298–306 ms to 25–33 ms. The 95th percentile changed little, from 16.91 to 16.89 ms at the median. Practice went from a peak of 219.85 ms to 22.02 ms in one pair. The analysis uses Unreal’s whole-frame clock and matches it to each controller sample. A controller interval can span pieces of adjacent frames, so its peak can differ from the whole-frame peak.

The [Linux check](../Proof/Validation/Timing/GPU/Formation.json) matched 10,249 placements across 13 pairs, and the [rendered Mac check](../Proof/Validation/Timing/GPU/FormationMac.json) matched 1,489 across two. In both rendered runs the staged geometry for all 24 event surfaces matched the original mesh data. These are local results. Networked starts also wait on party members and their skin downloads.

### Multiplayer

The [host](../Proof/FramePacing.html#duo) and [guest](../Proof/FramePacing.html#guest) comparisons each use three pairs of seeded matches through the live relay. The Mac ran offscreen with sound off, a 54 FPS limit and a CPU and GPU trace. Linux ran headless. Every pair had 30 bots and two scripted players in an isolated party. Each run checked the eight-second drop map, markers, a knockdown, a revive, an ambulance return and matching team results.

| Slowest frame in each run, median of three | Earlier | Revised |
| --- | ---: | ---: |
| [Mac host](../Proof/Validation/Timing/GPU/PartyStarts.json) at 2100 × 900, match entry | 1,129.17 ms | 33.34 ms |
| Host countdown | 186.33 ms | 33.33 ms |
| [Mac guest](../Proof/Validation/Timing/GPU/GuestStarts.json) at 1600 × 900, match entry | 688.49 ms | 687.39 ms |
| Guest countdown | 171.52 ms | 35.01 ms |

A fresh lobby can now host the match on the island it already prepared. The host checks the reserved seat, starts the listener and validates the seat again. After a previous round the client loads a fresh map. The host comparison includes the changes to island preparation. The median time from reservation to drop went from **16.22 to 13.04 seconds**. Network timing varies. The Linux builder was also compiling a separate Windows build during some early runs.

Guests replace the world to join the host. The first trace after staging sites spent 594 ms of a 710 ms frame purging objects. The client keeps immutable art between maps, then spreads the assembly of the 51 incoming sites across frames. The guest comparison toggles this last change in one build. All six guest clocks opened with eight seconds left. Median time to drop changed from 16.84 to 16.99 seconds.

Entry covers Unreal's outer game ticks starting between seconds 12 and 30 of the trace. The countdown is the client's own log interval from loading the cast through the map. It begins after the guest's world change. The two periods overlap. The host glide had 238 of 2,551 frames over 25 ms before these changes and 384 of 2,506 after. Neither group had a glide or combat frame over 50 ms.

**Profiling overhead.** By default, the co-op harness sets `-LLM` so simultaneous Development clients can safely record memory use. This matters when interpreting the load spike. A separate two-player run with one rendered Mac guest and a headless Linux host measured 652 ms inside `LoadMap` with the tracker and 271 ms with it disabled. The Shipping build omits the tracker. Both Development runs still use Unreal's debug memory fill. These times describe the pre-match world change and do not predict the duration in Shipping.

### Joining a teammate

The [next test](../Proof/FramePacing.html#travel) starts earlier, during matchmaking. Previously, the game waited for a confirmed connection before releasing all 44,178 collision boxes and 1,194 visible static meshes. The guest now releases them in small groups while waiting for a match. The game can do this for a party member because the leader always has the earlier seat. A solo player or party leader keeps the lobby ready to host until assigned a guest seat.

If matchmaking is cancelled, the game restores the groups it released. Three checks interrupted the process partway through, after all groups were cleared and just before immediate local play. All three restored all 44,178 collision boxes and the original visibility of all 1,425 static meshes. A separate live test cancelled a private party’s search after the last group cleared. The guest restored the island, queued with the same teammate again and finished the match. The game waits until the world change is final before handing vertex and index arrays from 13,564 mesh sections to a worker thread.

We compared three pairs of Linux-hosted rounds on seeds 8179, 3917 and 7025 at each frame limit. Each row shows medians from the Mac guest. The 120 FPS runs toggled cleanup in the same build. The 54 FPS controls ran on an earlier build with cleanup disabled. The interval runs from second 5 through second 30 of the trace, including all cleanup work. Excess time adds up just the portion of each frame beyond 25 ms.

| Guest setting | Worst frame, before → after | Frames over 25 ms | Excess time | Reservation to drop |
| --- | ---: | ---: | ---: | ---: |
| [120 FPS without memory tracking](../Proof/Validation/Timing/GPU/GuestTravel.json) | 271.11 → 49.20 ms | 4 → 4 | 258.69 → 32.48 ms | 13.796 → 13.605 s |
| [54 FPS with memory tracking](../Proof/Validation/Timing/GPU/GuestTracked.json) | 682.60 → 108.33 ms | 26 → 32 | 752.21 → 201.49 ms | 16.711 → 15.485 s |

At 120 FPS, each new run kept the worst frame between 49.12 and 49.25 ms. On the first seed, the game thread spent 25.3 ms on garbage collection in that frame. The old peak spent 220.6 ms there. The 54 FPS tests recorded more frames over 25 ms with the change, though the excess time fell 73%. A separate font cache flush during initial application startup still takes roughly 0.1 s and falls outside this interval.

All twelve rounds gave the guest eight seconds to choose a landing spot. At 120 FPS the median worst frame during the countdown rose from 25.70 to 30.77 ms. Neither set of 120 FPS runs had a frame over 25 ms during the glide or combat. These timings come from Development builds with sound off. Network latency varies, so a shorter frame does not guarantee a faster match start.

### Gliding over Night Market

When a wall breaks, the game changes which triangles it draws. Its position stays fixed. On supported desktop renderers, Unreal now keeps that placement data in GPU Scene instead of allocating a new buffer for each visible wall every frame. The fallback path still works with vertex factories that require their own buffers. The change keeps the original geometry, materials and draw distances.

The [Mac flight test](../Proof/FramePacing.html#glide) covered six pairs of 100-player drops at 2100 × 900. The baseline ran first in three pairs and second in the other three. We matched the seed, camera and route in each pair. All six flights ran faster. The median 95th percentile went from 19.50 to 17.59 ms. Over the combined 5,040 frames in each group, the count over 17 ms fell from 2,131 to 499. Five exceeded 25 ms before the change and none afterward. The single worst frame went from 37.49 to 22.07 ms.

We repeated the flight in three pairs each on a Ryzen 9 7950X3D and RTX PRO 6000 Blackwell. The Linux client used native Vulkan. The Windows client used D3D11 through Wine and DXVK in a six-CPU container. These are separate Development tests. Use them to compare the two rendering paths within a platform. Native Windows hardware still needs a separate measurement.

| Client | Pairs | Median FPS | Median p99 | Frames over 25 ms |
| --- | ---: | ---: | ---: | ---: |
| [Mac, Metal](../Proof/Validation/Timing/GPU/Glide.json) | 6 | 59.95 → 65.10 | 20.99 → 19.16 ms | 5 → 0 |
| [Linux, Vulkan](../Proof/Validation/Timing/GPU/GlideLinux.json) | 3 | 107.28 → 113.94 | 12.89 → 11.88 ms | 1 → 0 |
| [Windows, Wine](../Proof/Validation/Timing/GPU/GlideWindows.json) | 3 | 76.19 → 81.90 | 15.51 → 14.44 ms | 3 → 1 |

This test covers flight from seconds 1 through 15. In the Wine captures a 63–76 ms delay occurred around 26 seconds of wall time in all six runs. It fell just beyond the final route sample in two of the faster flights. Counts in the table therefore overstate the change in long stalls on Wine.

The [longer drop view](../Proof/FramePacing.html#drop) uses the same recordings and includes the first turn and the approach to the roof. The window starts at launch and ends at 17.5 seconds, after the local pilot lands. In [six Mac pairs](../Proof/Validation/Timing/GPU/DropMac.json), median FPS rose from 62.20 to 66.12. Frames over 17 ms fell from 2,246 to 585 of 6,300. Four frames still took over 25 ms, down from five. No frame took over 50 ms in either group.

The longer capture exposed a separate hitch. On [Linux](../Proof/Validation/Timing/GPU/DropLinux.json) all six runs paused for 204–215 ms at 16.067 seconds. On [Windows through Wine](../Proof/Validation/Timing/GPU/DropWindows.json) they paused for 98–102 ms at 16.083 seconds. Both groups started each run with a fresh test profile. The Linux profiles lacked even an empty cache directory. We investigated these events in separate Unreal Insights traces to keep the recording cost out of the frame times.

### First launch on Linux

On the 60 Hz test route with Vulkan SM5, the rendering thread waited 215 ms while a worker spent 224 ms on the first use of a lighting pipeline. Unreal had requested it earlier. The NVIDIA driver produced no disk cache in the test profile. Repeating the launch with just an empty `$XDG_CACHE_HOME` directory reduced the affected rooftop interval from 208–215 ms to 7–12 ms in three tests. No game assets changed.

The [launcher comparison](../Proof/FramePacing.html#cache) repeats the experiment using the actual [launch scripts](../Build/Linux/PromptKnight.sh) and the same packaged Development executable. The older script used a fresh profile with no cache directory. The new script created an empty directory before Unreal loaded. Each of the three new profiles ended up with about 63 MiB of driver cache. The player archive also reached the lobby on the NVIDIA driver using the updated script.

| Seed | At 16.067 s before | At 16.067 s after | Worst frame after |
| ---: | ---: | ---: | ---: |
| 8179 | 205.95 ms | 10.47 ms | 37.37 ms |
| 3917 | 202.99 ms | 8.05 ms | 33.22 ms |
| 7025 | 205.00 ms | 8.83 ms | 27.99 ms |

No frame exceeded 50 ms in the new [three drops](../Proof/Validation/Timing/GPU/LinuxCache.json). The worst frame moved to the first camera turn. Median p99 was essentially unchanged at 16.07 vs 16.23 ms. These runs cover a missing cache directory on one Linux driver. A normal desktop with a writable cache may already have the benefit.

A separate **Vulkan SM6** check used the default renderer and a real-time clock on the same six-core allocation as [run 11](../Proof/FramePacing.html#match-11). Two fresh profiles with empty cache directories still had three frames above 50 ms each during map preparation and selection. The worst took **156.02 and 153.24 ms**. Copying only the first run’s driver cache to a third fresh profile brought the peak to **30.00 ms**. None of these three drops had a frame above 50 ms once the glider opened.

A separate trace caught a 161.94 ms tick that waited 150.8 ms on rendering while workers were compiling pipelines. Unreal logged 50 pipeline creation hitches during startup. Several can overlap in one frame. Turning off global shader preparation introduced a 198.47 ms pause in flight. Disabling pipeline precaching raised the map peak to 226.33 ms and left a 102.21 ms pause in flight. Preloading more resource pipelines and keeping compiled objects in memory until first use also left three pauses above 50 ms each during the countdown. The game keeps the original settings.

### The Linux download

[Inspect each launch pair](../Proof/FramePacing.html#shipping) or [review the five timing windows](../Proof/Validation/Timing/GPU/ShippingDrops.json). This test uses the extracted 0.7.9 **Shipping** build on a Ryzen 9 7950X3D with an RTX PRO 6000 Blackwell. Each pair starts with two fresh profiles. The second inherits only the first profile's NVIDIA disk cache. Both play offline through the default Vulkan renderer at 1600 × 900 with a 120 FPS cap, sound off and a virtual X11 display.

Each player selects the same map point in Tea Terraces and runs across the snow line. The test checks the position of the map pin and the presence of all 100 fighters in the drop. It then holds W and D for 1.1 seconds and W alone for the rest of the first 30 seconds on foot. The game still draws random skins and chooses the weather and bot actions. The bars compare the same build across launches. OS file caches can warm up between runs too.

| Phase | Fresh profile | Driver cache retained |
| --- | ---: | ---: |
| Preparation and map | 145.69 ms | 33.96 ms |
| Glide, first 15 s | 32.89 ms | 11.65 ms |
| Glide, approach | 11.91 ms | 14.94 ms |
| Battle, first 15 s | 46.31 ms | 14.21 ms |
| Battle, next 15 s | 22.36 ms | 22.24 ms |

Each entry is the median of the three slowest frames, one per launch. All 13 frames above 50 ms came during preparation and map selection on fresh profiles. On each of those launches the worst frame ended 9.28–9.42 seconds before the glider opened. The eight-second [selection timer](../Source/PromptsNight/NightRules.h) starts [after preparation](../Source/PromptsNight/NightMode.cpp). The median wait from entering preparation to the glide was 12.37 seconds on first launch and 9.98 seconds with the cache retained.

Across all six launches, **none of 33,422 frames after the map exceeded 50 ms**. The longer approach frame with the cache retained was visible in all three pairs. The 99th percentile during the first 15 seconds of combat was 11.75 ms at the median in both groups.

[Three more pairs after the Linux focus fix](../Proof/Validation/Timing/GPU/ShippingRetest.json) produced a similar result. The median peak during preparation and selection was 164.91 ms on fresh profiles and 33.02 ms with the driver cache retained. All 11 frames over 50 ms occurred before the glide on fresh profiles. Among the next 33,190 frames, 12 exceeded 25 ms and the longest took 46.02 ms. These repeats used the same route. The game window stayed active throughout.

[Watch Paw Bell land at Tea Terraces](../Proof/TeaTerraces.mp4) or [view Kiko on the snow line](../Proof/Validation/Timing/GPU/TeaTerraces.png). The clip runs for 18 seconds at 60 FPS without sound. Both captures came from separate matches so recording them didn't affect these measurements.

To repeat on an NVIDIA Linux desktop with user namespaces enabled, install Bubblewrap, Xvfb, xauth, xdotool, Python 3 with Pillow and Node.js. Set `PLAYER` to the extracted folder containing `PromptKnight.sh`. The test runs on a private display without access to the network or your player profile. Use new folders for every run. The last command accepts more pairs of cold and warm files in launch order.

```sh
bash Tools/Network/linux_drop.sh "$PLAYER" Saved/first-launch
bash Tools/Network/linux_drop.sh "$PLAYER" Saved/second-launch measure Saved/first-launch
node --test Tools/Art/test-shipping.mjs
node Tools/Art/shipping.mjs Saved/first-launch/cold.txt Saved/second-launch/warm.txt > Saved/launches.json
```

Pass the resulting report to `frame_pacing.py` with `--shipping Saved/launches.json` when rebuilding the viewer. To collect only images, use a new output folder and `photos` in place of `measure`. Keep the disposable profiles and raw logs private.

### First 100 ms of a drop or battle

In all six pairs from [the original test](../Proof/Validation/Timing/GPU/ShippingDrops.json) and [the repeat](../Proof/Validation/Timing/GPU/ShippingRetest.json), the longest frame in the first 15 seconds of battle on a fresh profile ended **61.7–67.1 ms** after the phase changed. Those frames lasted **42.593–47.453 ms**. Battle usually begins once the last fighter has landed. A local player can already be on foot.

Compare frames ending within 100 ms of the phase boundary. On the second launch of each pair, every such battle frame took at most **32.474 ms**. The median paired difference between the slowest opening frames was at least **19.453 ms**. Four of six fresh drops also had a 32.9–33.5 ms frame ending about 51 ms after the glider opened. The other two drop peaks fell later.

The [analysis](../Tools/Art/linux_transitions.py) uses the peak's end timestamp and allows 0.1 ms for rounding the two clocks. If the peak fell later, the report can still bound earlier frames. For example, the second warm run had one frame over 25 ms in its first battle window. That frame ended 14.72 seconds into battle, so every opening frame took at most 25 ms. If multiple frames exceeded the threshold, the analysis retains the higher bound. The table uses zero for an unknown lower bound. A negative minimum gap leaves the direction uncertain.

```sh
python3 -B Tools/Art/test_linux_transitions.py
python3 -B Tools/Art/linux_transitions.py Proof/Validation/Timing/GPU/ShippingDrops.json Proof/Validation/Timing/GPU/ShippingRetest.json
```

These timings isolate a recurring transition on one GPU. The second launch also benefits from warm OS caches. To identify the cause, trace a separate fresh and warm Development pair on Vulkan SM6 with `-trace=cpu,gpu,frame,bookmark,log`. Align the game, rendering and pipeline worker threads around `Night fight started`. The [tide wall](../Source/PromptsNight/NightIsland.cpp) first becomes visible at battle. Check whether its first draw waits for pipeline creation and compare that with the cost of `TraceTide` on the game thread. A timing summary alone cannot identify a particular draw. If testing earlier preparation, repeat the untraced Shipping pairs and check for added stalls during map selection and flight.

### Switching windows on Linux

[Compare the Linux focus tests](../Proof/FramePacing.html#focus) or [read the three pairs of measurements](../Proof/Validation/Timing/GPU/LinuxFocus.json). We switched between the packaged game's lobby and a second window without touching the mouse. In the first build, returning focus via the keyboard left the lobby at 15 FPS until the next click. Unreal's Linux application updates the focused window first and can leave Slate inactive. The Linux player now checks which window has SDL keyboard focus when deciding whether to limit the lobby.

| Selected cap | Inactive lobby | Keyboard return before | Keyboard return now | Inactive glide |
| ---: | ---: | ---: | ---: | ---: |
| 120 FPS | 14.97 FPS | 14.98 FPS | 119.89 FPS | 119.99 FPS |
| 60 FPS | 14.99 FPS | 14.99 FPS | 60.27 FPS | 59.94 FPS |
| 30 FPS | 14.95 FPS | 14.99 FPS | 29.99 FPS | 29.93 FPS |

To repeat, use the same Linux test setup as above, plus `xmessage` and libXdamage. The test allows about 720 lobby frames for island assembly, then counts complete window redraws. Xvfb can send one frame in several horizontal strips, so the counter checks every row before recording a frame. Each reading covers three seconds after a two-second delay for the switch. The final reading moves focus away during a live solo glide to check that the lobby limit stays off. Choose a frame cap your test machine can sustain, or omit the last argument for the default.

```sh
bash Tools/Network/linux_drop.sh "$PLAYER" Saved/focus-60 focus 60
python3 -B Tools/Network/linux_focus.py Saved/focus-60/focus.json
```

### Playing alongside an older lobby

[Compare the nine drops](../Proof/FramePacing.html#overlap) or [check the frame counts and lobby redraws](../Proof/Validation/Timing/GPU/TwoGamesLinux.json). All nine matches used the 0.7.9 Linux download. The three solo controls are the warm runs from the repeat test. Each pair of extra matches inherited the same NVIDIA cache as that group’s control. Frame rates cover the glide through 30 seconds on foot, with a 120 FPS limit.

| Background game | Group 1 | Group 2 | Group 3 | Median FPS | Worst frame |
| --- | ---: | ---: | ---: | ---: | ---: |
| None | 115.48 | 116.36 | 117.32 | 116.36 | 43.88 ms |
| 0.7.8 lobby | 97.97 | 98.26 | 97.68 | 97.97 | 49.99 ms |
| 0.7.9 lobby | 115.94 | 116.07 | 112.41 | 115.94 | 44.15 ms |

The older lobby cost about **18 FPS** on this machine. With the new lobby open, the median was within half a frame per second of running alone. Across the 47,307 frames in these windows, 13 took longer than 25 ms and none exceeded 50 ms. An inactive 0.7.8 copy still runs at its old rate, so close that copy after updating.

The old lobby drew 116.38 FPS and the revised lobby drew 14.97 FPS at the median, measured across the second game's startup and play. Other changes between the two releases could contribute to the difference. The [Mac drive tests](../Proof/FramePacing.html#clients) isolated the effect of the cap in a single build. Both comparisons use a single GPU on each host. The Linux tests use the 1600 × 900 virtual desktop setup above. No two matches had to draw identical skins or weather.

To repeat the test, put the two extracted releases in separate directories. Set `PLAYER` to 0.7.9 and `OLDER` to the previous player. Use the [Linux download setup](#the-linux-download) with `xmessage` and libXdamage. Run the following block once per group with a different unused path in `SET`. The paired test waits for the idle lobby to finish loading and lose keyboard focus before it starts the match on a second virtual display. Both games can use the same GPU.

```sh
SET=Saved/group1
mkdir -m 700 "$SET"
bash Tools/Network/linux_drop.sh "$PLAYER" "$SET/cold"
bash Tools/Network/linux_drop.sh "$PLAYER" "$SET/alone" measure "$SET/cold"
python3 -B Tools/Network/linux_overlap.py "$PLAYER" "$OLDER" "$SET/cold" "$SET/old"
python3 -B Tools/Network/linux_overlap.py "$PLAYER" "$PLAYER" "$SET/cold" "$SET/new"
```

For the published measurements, we completed the solo runs first and swapped the order of the paired runs in group 2. Combine the three groups with the following command and pass the result to `frame_pacing.py` using `--overlap Saved/overlap.json`.

```sh
node Tools/Art/shipping.mjs --overlap \
  Saved/group1/alone Saved/group1/old Saved/group1/new \
  Saved/group2/alone Saved/group2/new Saved/group2/old \
  Saved/group3/alone Saved/group3/old Saved/group3/new > Saved/overlap.json
```

### Windows under Wine

[Three paired launches](../Proof/Validation/Timing/GPU/WineCache.json) used the same Windows build on the same Linux machine through Wine and DXVK. Each launch started with a fresh user profile. The second kept only the NVIDIA and DXVK shader caches. At the first local light on tick 965, the frame time dropped from **95–104 ms to 13–16 ms**. A second 65–84 ms stall near 26 seconds of wall time remained. In one trace, the game and render threads both spent about 58 ms signaling waiting workers. Restricting the container to six fixed CPU cores moved the stall to a different spot on the route and reduced overall throughput. We kept the normal scheduling settings.

These runs diagnose the compatibility layer on the build host. Native Windows frame timing still needs a check on a Windows PC.

#### Switching between Windows apps

[These foreground checks](../Proof/Validation/Timing/GPU/WindowsFocus.json) used the extracted 0.7.9 ZIP at 1600 × 900 on the same NVIDIA host, with sound off. Proton’s Wine runtime used DXVK for Direct3D 11. The game ran in a private virtual display. A small Win32 dialog took the foreground for roughly eight seconds, verified it retained focus, then handed it back to PromptKnight without a click. We checked the foreground process against the game log before and after the switches. Each reading counts three seconds of full window redraws.

| Selected cap | Lobby | Away | Return | Away again | Return again |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 120 FPS | 120.00 | 14.99 | 119.87 | 14.99 | 120.16 |
| 60 FPS | 59.95 | 14.99 | 59.98 | 14.98 | 59.94 |
| 30 FPS | 29.99 | 14.99 | 29.97 | 14.99 | 29.98 |

In a separate control, moving X11 keyboard focus to a Linux window alone left the Windows game at 120 FPS. A Wine session can still consider the Windows game active. To test this on a PC, switch to a second Windows app, confirm the original lobby slows down and check the return before clicking. To check the native Linux download, use the [Linux focus test](#switching-windows-on-linux).

### Checking destructible walls

The [visual check](../Proof/Validation/Timing/GPU/FacadeViews.json) compared 152 pairs of 1600 × 900 frames at the same simulation steps. Each test started with all 13,247 wall sections enabled, then hid 5,224, then 10,600, then restored them all. The section counts include cloth. Across all four sets, the largest mean absolute RGB difference was under 0.003 per channel on a 0–255 scale. At most 11 pixels in any image differed by over 36 in a channel. These comparisons match the same state across render paths so that animated fires and fabric move in sync.

### Three landmarks at 1440p

Open the comparisons for the [Moon Steps jazz pavilion](../Proof/Validation/Island/082/Nocturne.webp), [Maple bell foundry](../Proof/Validation/Island/082/Foundry.webp) and [Windward airpost](../Proof/Validation/Island/082/Hangar.webp). Both sides use the same camera. The new stage follows the curve of the piano, the tuning bench has a rack of forks, and you can see a letter sticking out of the postbox.

| Site | Old triangles | New triangles | GPU median before → after | GPU p95 before → after |
| --- | ---: | ---: | ---: | ---: |
| Moon Steps | 161,297 | 213,797 | 7.90 → 7.89 ms | 8.42 → 8.41 ms |
| Maple | 104,437 | 165,070 | 7.86 → 7.82 ms | 8.75 → 8.72 ms |
| Windward | 145,750 | 203,024 | 7.93 → 7.86 ms | 8.45 → 8.53 ms |

The [building survey](../Proof/Validation/Island/082/Survey.json) found new geometry in exactly three buildings. All 329 layout signatures still matched, including damage panels, collision, chest sites and paths. We checked 942 paths and 9,388 journeys across the island. Two demolition runs removed the same 2,445 panels.

For [the timing comparison](../Proof/Validation/Island/082/Costs.json) we ran the same 0.8.2 Mac Development build with each set of artwork. Only the three building sources changed. On an M2 Ultra at 2560 × 1440, all-view median GPU time changed from 7.90 to 7.85 ms. This difference is within the spread between launches. Frame time at the 95th percentile rose from 9.03 to 9.17 ms. These are stationary views with a warm cache. They tell us little about first visits, busy fights or lower-end GPUs.

To repeat, prepare two Development packages with the same settings and cooked content. Use the preceding artwork for `NightNocturne.cpp`, `NightFoundry.cpp` and `NightHangar.cpp` in the first executable. Pass the executable paths to the [capture script](../Tools/Art/landmark_cost.py). It warms both versions, alternates which runs first across six pairs and changes the starting point on the [18-camera route](../Tools/Art/landmark_views.csv). From each 90-frame view it keeps the middle 60 after dropping the first 25 and last five. Each side contributes 6,480 frames. Each table entry is the median of six per-run measurements.

```sh
python3 -IB Tools/Art/landmark_cost.py Saved/Landmarks --capture "$OLD" "$NEW"
python3 -IB Tools/Art/landmark_cost.py Saved/Landmarks
```

### GPU work

The seven translucent materials in the 49-material audit were all unlit. Disabling the translucent lighting volume removed about 0.63 ms of GPU work in the matched passes. Four paired 1,440-frame drives at 2560 × 1440 went from **99.11 to 105.94 FPS** at the median, with the 95th percentile frame going from 11.145 to 10.420 ms. [Driving results](../Proof/Validation/Timing/GPU/UnlitDrives.json) and [pass timings](../Proof/Validation/Timing/GPU/UnlitViews.json) use separate captures. GPU timer nesting means parent and child times overlap. The trace export had a few interleaved events. The report counts the collapsed events and excludes the final 16 frames from the pass comparison.

A second capture and filtering of the same sky cubemap happened when the island became ready. Unreal Insights showed a 19.16 ms reflection filter on top of the startup filter. Sharing the cubemap removed the second pass. The two scenes keep their own sky tint and intensity. Across [80 visual comparisons](../Proof/Validation/Timing/GPU/Skylight.json) the mean absolute RGB difference was 0.00174 per channel out of 255, close to 0.00172 for repeated captures of unchanged code. Each test used the same 16 cameras and a fixed 30 Hz clock with two captures per build in A, B, B, A order. The conditions were daylight, dusk, night, rain and snow.

Run the material check whenever a new translucent effect is added. If a material needs lit translucency, revisit `r.TranslucencyLightingVolume` and repeat the image comparisons.

```sh
NIGHT_ART=Art/verify_translucency.py bash Tools/ue.sh assets
```

## Repeating a measurement

Use a packaged Development client and a fresh tag for each run. Stop any second instance before the individual tests. This example uses the Mac candidate. Replace `CLIENT` with the executable you intend to measure. Keep the profiles, raw logs, traces and account data out of Git.

```sh
CLIENT="$PWD/Saved/Tests/Candidates/Development/PromptKnight.app/Contents/MacOS/PromptsNight"
measure_promptknight() (
  set -eu
  umask 077
  tag=$1
  shift
  dir="$PWD/Saved/QA/Passes/$tag"
  mkdir -p "$PWD/Saved/QA/Passes"
  mkdir "$dir"
  mkdir -p "$dir/Saved/QA/Timing"
  "$CLIENT" -RenderOffscreen -NoFocus -NoSplash -NoScreenMessages -NoCrashReports \
    -unattended -unattendedscript -stdout -installed -windowed -NoVSync -NoSound \
    -NightSandbox -NightOut="$tag" -NightCache="$tag" -UserDir="$dir/" \
    -ResX=2560 -ResY=1440 -NightQuality=0 -NightSkin=sol -NightHz=60 \
    '-ini:GameUserSettings:[ScalabilityGroups]:sg.ResolutionQuality=100' \
    "$@" > "$dir/measured.log" 2>&1
)
measure_promptknight road1 -NightSeed=8179 -NightExercise=practice -NightPassRun \
  -NightNoFrames -NightLimit=36 -NightTiming -NightFly -NightSerialGrass
measure_promptknight road2 -NightSeed=8179 -NightExercise=practice -NightPassRun \
  -NightNoFrames -NightLimit=36 -NightTiming -NightFly
.venv/bin/python -B Tools/Art/hitches.py first_hud:road1:road2
```

For an independent check, reverse the order using two new tags. Keep the seed, route, render settings, audio mode and profiler options identical within each pair. The full viewer reads the captures and revalidates them against the saved JSON. A public checkout includes the finished viewer and aggregate metrics.

| What to measure | Additional arguments and analysis |
| --- | --- |
| Lobby assembly | Use `-NightSeed=5479 -NightExercise=lobbyrotate -NightRealtime -NightLimit=14 -csvCaptureFrames=720`. Run `Tools/Art/world_setup.py --group candidate TAG --out FILE`. A complete capture must assemble the island and prepare all 34 remaining skins. |
| Boarding | Use `-NightSeed=8179 -NightExercise=skipper -NightExplore -NightJourney -NightLimit=38 -NightTiming -NightFly -NightRealtime -csvCaptureFrames=1200`. Increase the frame count if the CSV ends before the drop. Run `Tools/Art/boarding.py --pair BEFORE AFTER --out FILE`. |
| Multiplayer | Follow the [private relay setup](Online.md#multiplayer-verification). Run the same seed with `--timing --insights --wide --medic --report`. For a Mac host pass `--render 1 --linux-client 1`. For a Mac guest use `--render 2 --linux-client 0` and add `--immediate-sites` only on the earlier run. |
| Glide | Use `-NightSeed=8179 -NightExercise=skipper -NightGlidePass -NightGlideDistrict=3 -FixedSeed -NightLimit=58 -NightTiming -NightFly`. Compare `flight:BEFORE:AFTER` in `hitches.py`. Add `-NightPrivateFacades` to the baseline only. For the recorded comparison both runs used `'-ExecCmds=r.NumBufferedOcclusionQueries 1,r.Occlusion.ResetHoldsBufferedFrames 1,r.NumBufferedOcclusionQueries,r.Occlusion.ResetHoldsBufferedFrames,r.AllowOcclusionQueries'` and logged the console values. The pilot turns east after 0.6 s. The tool checks the drop pin, 13 route samples, all 100 fighters and the 840 frames from 1 s up to 15 s. |
| Through touchdown | Use the glide setup with `drop:BEFORE:AFTER` for a longer comparison. It checks 1,050 frames beginning on the first drop tick and records the timing of every frame over 25 ms. Use a separate run with `-trace=cpu,gpu,frame,bookmark,log` to inspect the threads. |
| Wine shader cache | Repeat the same Windows drop in two isolated DXVK profiles. Retain the NVIDIA and DXVK caches only. Write `Cache before N` and `Final driver cache bytes N` on separate lines of each measured log using the initial total cache and final NVIDIA directory sizes in bytes. Compare the pair with `drop:BEFORE:AFTER`. The tool records tick 965 separately from the worst frame. |
| Linux launcher | Run the drop with independent empty home directories and `XDG_CACHE_HOME=$HOME/.cache`. For each trial, put the same Development binary at the launcher’s expected game path. Run `sha256sum PromptKnight.sh` in each launcher directory and save the result to `launcher.txt` beside the log. Append `No NVIDIA disk cache` if the directory stayed absent or `driver cache KiB N` with the measured size from `du -sk` on the NVIDIA directory. Compare with `drop:BEFORE:AFTER`. |
| Landing | Use `-NightSeed=8179 -NightExercise=skipper -NightLimit=65 -NightTiming -NightFly`. Add `-NightColdLanding` to disable early weapon preparation. Compare `landing:BEFORE:AFTER` in `hitches.py`. |
| HUD and cars | Start with the road test. Swap `-NightSerialGrass` for `-NightColdHUD` or `-NightSerialCars`, then compare `first_hud` or `garage`. |
| Long match | Use the boarding arguments with `-NightLimit=303 -NightLongTiming` in place of the 38-second limit and CSV capture. To exercise the mixer, **replace** `-NoSound` with `-NonRealtimeAudio` and verify Unreal logged a NonRealtime device. Use `-NightLimit=1200` for a complete round. Keep the engine log so the reader can check the frame limit independently of the VSync option. |
| Render passes | Capture a separate drive with `-trace=cpu,gpu,frame,bookmark,log -tracefile=/absolute/path/drive.utrace`. Use Unreal Insights to find expensive passes. Keep this capture separate from the untraced FPS runs. |

For each relay run, export `timers.csv`, `threads.csv` and `game.csv` from Unreal Insights to the rendered client's numbered directory under `Saved/QA/LiveGame`. Use the timing events for the game thread from 12 to 35 seconds with columns for thread ID, timer ID, start, end and depth. The script compares the outer game ticks from 12 to 30 seconds, checks for dropped records, verifies the match result and computes the time from reservation to drop using the same client’s log.

```sh
.venv/bin/python -B Tools/Art/party_pacing.py earlier:revised --out host.json
.venv/bin/python -B Tools/Art/party_pacing.py --guest immediate:staged --out guest.json
```

To compare guest cleanup, export game thread events from the **start** of the trace through 35 seconds. Use a Linux host in slot zero and one rendered Mac guest. Add `--timing --insights --medic --report --render 2 --guest-120` to both launches. Add `--keep-lobby-bodies` to the control only. This setting retains collision, mesh visibility and CPU buffers until the standard world change. The analysis covers seconds 5–30 and verifies that every `NightGuestCleanup` event in the game log appears inside this interval. Use separate pairs for the 54 FPS rehearsal with `--guest-120` omitted.

```sh
.venv/bin/python -B Tools/Art/party_pacing.py --guest-travel intact:incremental --out travel.json
```

To check interrupted joins offline, add `-NightSandbox -NightExercise=skipper -NightRetireProof` to the Development client. This run stops on its own. Check all three `Night retire test round` lines for missing boxes and all three visibility checks for changes.

If a Mac Development client fails before logging its first frame, inspect the macOS crash report. One launch showed AppKit inside `FLLMTracker::PopTag` while the game thread cleared that tracker. For this signature, use `-LLM` to keep Unreal’s memory tracker active through startup. Keep that setting identical on both sides of a timing comparison. The Mac relay tests use it by default. A single local client running with `--guest-120` turns it off. Preserve the failed launch separately from completed samples.

Run the Python tests with the same environment as the analysis tools.

```sh
for check in test_hitches test_pacing test_layout_parity test_formation test_party_pacing
do
  .venv/bin/python -B "Tools/Art/$check.py" || exit 1
done
```
