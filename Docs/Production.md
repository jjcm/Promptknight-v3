# From prompt to playable in under ten minutes

[Interactive production clock](../Proof/Production.html) · [Studio setup](Studio.md) · [Original timing records](../Proof/Validation/Timing/bench.json)

**The 600-second target starts when the player submits a prompt and ends when Unreal can equip the verified trial.** The game currently runs the models on Sabin. A warm B300 pool is a capacity estimate. No rental, deployment or B300 performance test has taken place.

## What 480p changes

[Step through the seven films and check costs](../Proof/Cricket.html) · [Watch the six-legged sprint](../Proof/Validation/Timing/Cricket/Stride.mp4) · [Compare the pufferfish renders](../Proof/Validation/Timing/NativeDraft/Runtime.mp4) · [See Flicker Fiddle use the rifle, SMG and hammer](../Proof/Validation/Timing/Cricket/Runtime.mp4)

For a rapid skin, use native **832 × 480 at 24 fps** in fal H3 Max Turbo. The first run was 1344 × 768. The resolution belongs to the camera footage used to recover motion. It has no effect on the resolution of the textures, the mesh or the player’s screen. The Unreal reels are 1920 × 1080 at 60 fps.

| Study | Camera takes | Last download | Video estimate | Median tracking residual |
| --- | ---: | ---: | ---: | ---: |
| Spike Cap, 768p | 42 | 11.47 s | $8.69 | 2.26 px |
| Spike Cap, native 480p | 42 | 18.90 s | $5.43 | 2.19 px |
| Flicker Fiddle, native 480p | 42 | 7.72 s | $5.43 | 2.56 px |

The pufferfish comparison used identical plates, prompts, seeds, rig and reader. Each independent video generation changed the performance a little. Both versions kept 51 tracks. Residuals measure the consistency of the fitted pose with the tracked images at 1024 × 576. They cannot establish the true position of each joint. [Native comparison data](../Proof/Validation/Timing/NativeDraft/Comparison.json) · [Separate downsample control](../Proof/Validation/Timing/SpikeCap/Draft.json)

At [fal’s listed video rates](https://fal.ai/models/minimax/h3-max-turbo/image-to-video), 42 × 5.17 seconds uses 217.14 billed seconds. At $0.025 per second the camera costs $5.4285, a saving of 37.5% over $0.04 per second. The $2 checkout leaves a **$3.43 shortfall per typical rapid skin** before GPU time, storage and payment fees. One additional take costs about $0.13. The original cricket run bought one extra swing that was discarded, bringing its estimate to $5.56. The worker has a ceiling of 60 paid takes, about $7.76. Charges in these estimates assume the published rate without account credits.

Parallel jobs reduce waiting. To spend less, submit the reference images once per planned shot, keep receipts on disk, resume downloads after a network failure and reshoot only failed camera angles. The current recipe retains all movement, weapon, traversal and portrait sources. Cutting to 15 takes would put the film bill below $2 but would remove most of the per-character observations. That reduced recipe has no quality validation.

## The six-legged test

Flicker Fiddle is a new TRELLIS.2 cricket, with six independently fitted legs, 22 bones and 70,254 triangles. The first 480p run produced 36 primary movement edits, three travel performances and a 51-track animation set. The hammer originally crossed the head. Adjusting its mounting arc restored at least 1.79 cm clearance and kept the original swing. All six feet made contact in walk, run and sprint. [All five guns in Unreal](../Proof/Cricket.html#weapons) · [Body, weapon and motion checks](../Proof/Validation/Timing/Cricket/Comparison.json)

A repeat run used the original sculpt and 42 previously purchased clips. Sabin fit the rig again, trained a fresh reader and repeated all solves and export. The [two tracker fits](../Proof/Validation/Timing/Cricket/Repeat.json) agreed on the rest skeleton but selected different cycles in the sprint footage. Both choices were smooth loops. The middle-left foot differed by up to 26.76 cm at the same animation time.

When several strides make smooth loops, the editor now compares all six feet. It favours the front and rear feet on one side landing with the middle foot on the other. Continuous contact timing keeps small reading changes from moving a footfall across a frame boundary. Both tracker fits selected frame 97.37. Across 1,408 joint samples for sprint, the 95th-percentile difference fell from 14.78 cm to 1.97 cm. The worst sprint difference fell to 4.02 cm. The largest remaining difference across 51 actions was 17.04 cm in the victory jump. This is a difference between two separate solves of the gesture. Planted feet in all three gaits accumulated zero measured slide on the flat test surface. [Before and after measurements](../Proof/Validation/Timing/Cricket/Stride.json)

### Can a rapid skin be ready within ten minutes?

| Step | Duration | Measurement |
| --- | ---: | --- |
| Concept and TRELLIS.2 | 262.53 s | First prompt to first fit on Sabin |
| Fresh fitting and camera preparation | 51.8 s | Replay from that sculpt |
| Calibration and training | 160.5 s | Replayed camera import in parallel |
| Solve, review and expression pass | 37.2 s | Three tracker streams on Sabin |
| Finish and export | 27.8 s | Verified 51 tracks |
| Combined estimate | **539.81 s** | **About 60 s left** for other work |

This estimate combines two measured runs. The original supervised workflow took 16 min 30 s including manual reviews, retake and a second solve. The 4 min 37 s replay reused the mesh and video, with no new camera purchases. In a new job, a 20-second camera wave can overlap the reader. The time budget remains sensitive to waiting for the GPU, another sculpt, a long camera queue, upload and game loading. No production percentile or B300 speedup has been established. Keep a warm worker for every simultaneous paid job before promising a delivery time.

### Can we shorten training?

On the same green cricket, two [three-pass replays](../Proof/Validation/Timing/Cricket/Training.json) produced byte-identical readers and exported 51-track skins. They froze the position table and used deterministic CUDA operations. The two five-pass replays also matched each other. With three passes, fitting the reader took about 110 seconds. The slower of the two three-pass replays took 245.61 seconds from an archived sculpt, including footage import, training, solve, review and export. Adding the earlier 262.53 seconds for concept and sculpt gives **8 min 28 s before queueing, delivery and loading**. This projection assumes a new camera batch finishes during training.

The shorter reader moved 95% of measured joint centers by at most 1.64 cm from the shipped fit. The biggest difference was 32.05 cm during the [victory leap](../Proof/Cricket.html#jump). Compare both front feet against that frame in the source take. The shorter fit raises both front legs together. A separate three-pass run on the blue cricket passed all 51 tracks with six planted pads per gait and a minimum 6.13 cm mallet gap. Keep the full schedule as the default while other body plans are tested.

[Check all five gun classes](../Proof/Cricket.html#weapons). On the two completed crickets, the [clearance test](../Proof/Validation/Timing/Cricket/GunClearance.json) measured 6,504 poses across 31 armed actions per rig. No skin vertex entered the gun boxes at the stored poses. The smallest separation was 2.78 cm. The intentional stand, triangle interiors, aim offsets and transitions between samples fall outside this test.

### Free queue with a reference

The separate blue cricket, Chirp Brass, started as an image reference submitted through the actual website API. The free worker on Sabin completed it in 40 min 34 s, including a second sculpt and a wider eye shot. The local video stage took about 27 min. Export joined ten detached antenna fragments and tightened the scarf gap from 6.24 cm to 0.16 cm. All 51 animation payloads matched byte for byte after the surface repair. A second test account drew the repaired skin from the Blender and verified its downloads. [Surface comparison](../Proof/Validation/Timing/Cricket/Antennae.mp4) · [Timing and geometry](../Proof/Validation/Timing/Cricket/Antennae.json)

## Spike Cap on fal and Sabin

[Replay the parallel batch](../Proof/Production.html#spike) or [watch both rigs in Unreal](../Proof/Validation/Timing/SpikeCap/Runtime.mp4). For this test, a completed pufferfish skin used [H3 Max Turbo on fal](https://fal.ai/models/minimax/h3-max-turbo/image-to-video) for the video stage only. All 42 submissions used the reference plates, prompts and seeds from the corresponding Sabin run. The rig, tracker and downstream tools were shared.

| Milestone | Measured time |
| --- | ---: |
| 42 jobs acknowledged | 0.77 s from launch |
| Last completion observed by polling | 10.64 s from launch |
| Last file on the Mac | 11.47 s from launch |
| Ingest and eye preparation on Sabin | 6.97 s |
| Pose tracking with three streams | 26.15 s |
| Camera review | 3.05 s |
| Expressions | 26.91 s |
| Polish and export | 21.21 s |

The two measured stages sum to **95.76 seconds** of active processing. A fresh prompt still needs character design, TRELLIS.2, rigging, tracker preparation, transfers, any queue time and the final Unreal load. The fal estimate was **$8.69** for this one 768p batch. This trial establishes neither billed cost nor latency percentiles.

Both versions produced 51 tracks for the same 14 bones. The [camera report](../Proof/Validation/Timing/SpikeCap/Motion.json) puts median weighted tracking error at 2.39 px with Sabin video and 2.26 px with fal video. The local workflow used one retake. The parallel workflow passed on its first batch. Review contact in the [paired clips](../Proof/Validation/Timing/SpikeCap/Runtime.mp4) alongside that error measurement.

[Watch Spike Cap play Solo 100](../Proof/Spike.html) with the fal motion set in build 0.3.18. The automated player finished third with six eliminations. The game sent the skin to the Blender on a temporary profile. The recording includes a two-minute edit and the full round. A scoped weapon hides the character during aiming, so use the glider and travel chapters to inspect body motion.

[In the second match](../Proof/Encore.html), build 0.3.19 loaded the same motion bundle. Spike Cap placed second with ten eliminations over 12m 22s. [Watch the third-person edit](../Proof/Play/Encore/Roving.mp4) for the glide, chest, sidearm reload and duel. The [frame list](../Proof/Validation/Timing/SpikeCap/Roving.json) gives the source ranges in that round. Both attempts exercised the loss path on separate profiles.

The free route still uses Sabin for camera work. The rapid worker runs the 480p recipe only for paid jobs. `Tools/Art/fal_takes.py` requires an explicit submission flag and persists the job receipts. Reopen a run without that flag to resume collection. Keep provider credentials and temporary media URLs out of the Unreal client. For deployment, time from prompt acceptance through equip, measure 95th-percentile latency on several rig types under concurrent load and reserve room for targeted retakes before making a ten-minute promise.

## Current budget including travel

[Try the 44-take clock](../Proof/Production.html#course) or [watch Honey Hare in Unreal](../Proof/Validation/Timing/Travel/HoneyHare.mp4). This TRELLIS.2 run used one sculpt, a compatible biped tracker and no reshoots. It is one measured job. The two projections assume warm models, three sketch lanes, a ten-second brief, separate resources for training and filming, and 15 seconds to deliver and equip.

| Stage | [Sabin log](../Proof/Validation/Timing/Travel/Run.json) | 8 video GPUs at Sabin rates | B300 planning case |
| --- | ---: | ---: | ---: |
| Design and select | 189.7 s | 50.3 s | 33.2 s |
| Sculpt, fit, face | 149.8 s | 149.8 s | 101.5 s |
| Labels and reader training | 133.8 s | 133.8 s during filming | 82.7 s |
| 40 body films and 4 portraits | 1,629.8 s | 208.1 s | 20 s during training |
| Track, solve, cut | During filming | 24.1 s | 24.1 s |
| Face tracking and review | 46.2 s | 46.2 s | 46.2 s |
| Polish and pack | 42.9 s | 42.9 s | 42.9 s |
| Deliver and equip | Outside measurement | 15 s | 15 s |
| **Elapsed** | **36m 32s to export** | **8m 56s** | **5m 46s** |

Sabin finished fitting all 40 body films 2m 20s before the final portrait was ready. The renders summed to 25m 26s. Setup and handoffs took 1m 44s. The parallel estimates budget a complete read of the body films **after** both filming and reader training finish. With the 20-second batch, reducing film time further does nothing for this skin until training falls below 20 seconds. The B300 column divides only the GPU work in drawing, TRELLIS.2 and training by 1.8. All CPU and tracking costs retain their Sabin timings. Durations are rounded separately.

### Faster source films on Sabin

[Compare the source films](../Proof/Steps.html#course/skid) or [watch both Honey Hare builds in Unreal](../Proof/Validation/Timing/Steps/Runtime.mp4). Switching H3 from four steps to two cut the 44 renders from 1,525.6 to 777.8 seconds. Each took 16.1–19.2 seconds. This [controlled replay](../Proof/Validation/Timing/Steps/Study.json) kept the mesh, references, cameras, prompts, seeds and trained tracker fixed. The single-GPU experiment took 17m 20s for filming and body fitting alone. [Facial processing, checks and export](../Proof/Validation/Timing/Steps/Post.json) added another 85.3 seconds. The comparison starts from an existing actor, so it excludes prompting, sculpting, rigging and training.

At Sabin rates, eight warm camera GPUs could film the same 44 takes in about 106 seconds. Since the reader takes 133.8 seconds to train in parallel, the projected total becomes **7m 42s**. Seven GPUs also fit within that training window at 123 seconds. Six take 139 seconds, four take 196. These estimates assume idle workers and no network delays or retries. A 20-second budget for the *whole* batch at these speeds would require 44 ready workers. The [clock](../Proof/Production.html#course) exposes the measured two-step clip durations under **Camera pool**.

All 40 Honey Hare body fits passed the camera checks. The median error for the weaker view fell from 2.20 to 2.11 pixels. In the separate [35-pair pilot](../Proof/Steps.html#pearl/swing/33) with a hare, corgi, octopus and crab, that error rose from 1.77 to 2.38 pixels. The pilot reuses several of the same prompts as the full sessions. Avoid counting overlapping takes twice. Keep four steps as the studio default while reviewing the finished characters. The study flag `NIGHT_H3_STEPS=2` is for the trusted film worker. It is part of the cache identity and cannot be selected by a player's prompt.

#### Complete performances

Each session includes the same 40 body actions. The face adds two or four close-ups when the rig has controls for them. Render times exclude startup, review, retakes and export. The error column gives the median across body shots of the less accurate camera’s median point error. Each comparison uses the same mesh and reader on both sides.

| Unreal comparisons | Matched shots | Four steps | Two steps | Error in pixels |
| --- | ---: | ---: | ---: | ---: |
| [Honey Hare](../Proof/Validation/Timing/Steps/Runtime.mp4) · biped | 44 | 1,525.6 s | 777.8 s | 2.20 → 2.11 |
| [Sunspot](../Proof/Validation/Timing/Steps/pd32472c455254737b259290fbec20328/Runtime.mp4) · corgi | 44 | 1,518.7 s | 773.9 s | 2.01 → 2.36 |
| [Coral Pearl](../Proof/Validation/Timing/Steps/paea38b513f1943019d08ec70d44a330a/Runtime.mp4) · octopus | 42 | 1,492.4 s | 765.3 s | 2.50 → 2.85 |
| [Shellseek](../Proof/Validation/Timing/Steps/p6372ff9c20094c7387e84fc1199c09e5/Runtime.mp4) · crab | 40 | 1,376.5 s | 704.5 s | 2.03 → 2.33 |
| [Jadeflow](../Proof/Validation/Timing/Steps/pcf6b753f78846e8bca861d1ca8691e40/Runtime.mp4) · serpent | 42 | 1,484.5 s | 759.3 s | 4.22 → 4.94 |

[Jadeflow’s fall](../Proof/Steps.html#jade/fall/62/retry) failed the first camera review. A single new take lowered the error score from 31.28 to 8.79. Both hammer strikes passed from the start. The extra film took 18.3 seconds on Sabin, while bringing up the cold worker took another 158.0 seconds. The [review receipt](../Proof/Validation/Timing/Steps/pcf6b753f78846e8bca861d1ca8691e40/Post.json) records 191.0 seconds including those two operations. The two-step run used 777.6 seconds of rendering including the replacement. The four-step reference combined the original performance, travel footage and hammer session, with the matching camera cue and film digest checked on each shot. Both were fitted with the same tracker and exported with 51 tracks.

[Sunspot’s first session](../Proof/Steps.html#sunspot/sprint) stopped at its 600-second experiment timeout. The retry verified and reused 26 films, then made the remaining 18. Its render total sums per-shot clocks from both attempts. In both Unreal builds, the largest planted-paw shift between consecutive samples was below 0.2 mm across 200 flat-ground samples from walk, run and sprint. Slopes require separate checks.

[Coral Pearl’s glance](../Proof/Steps.html#coral/glance) gave usable tracking on 43.55% of frames, below the 66% threshold. [Widening the shot](../Proof/Validation/Timing/Steps/paea38b513f1943019d08ec70d44a330a/Watch.mp4) brought that to 100%. The final animation uses the wider view and the original blink. The extra render took 19.6 seconds, or 157.1 seconds with a cold model. [Three CPU replays](../Proof/Validation/Timing/Steps/paea38b513f1943019d08ec70d44a330a/Retry.json) reproduced the same eye motion. Preparing the shot and rereading all three films added a median of 4.9 seconds.

[A second run with the worker held open](../Proof/Validation/Timing/Steps/paea38b513f1943019d08ec70d44a330a/Warm.json) filmed the original two portraits, read them, triggered the wider shot and verified the result under one GPU reservation. The extra pass took **22.97 seconds** including 0.67 s to prepare the cue, 18.21 s through the camera service and 4.09 s to read the eye movement. All three movies and the final eye animation were byte-identical to the earlier run. Initial startup alone took 146.72 s. This tests a retained worker for one character. It does not measure multitasking or a second player entering the queue.

The 42 measured pairs use the original hammer takes. In the [gameplay comparison](../Proof/Validation/Timing/Steps/paea38b513f1943019d08ec70d44a330a/Runtime.json), the four-step build uses a later hammer take, `swing_v2`, which rendered in 35.1 seconds. The two-step build uses its first take. The caption names the selected version when the production review chose a retake.

[Shellseek’s hammer](../Proof/Steps.html#shell/swing/71/retry) missed on the first two-step take. Its error column covers the 39 successful solves. The four-step film had two usable strikes. The replacement two-step film yielded one, enough for export. Both original sets also raised four movement warnings. Review replaced walk, run and both strafes, with a second attempt at the right strafe. These six extra renders added 110.04 seconds. The two-step batch with those corrections took **13m 35s** of rendering, 40.8% below the initial four-step batch alone. The crab has no separate portrait control, so the session contains only the 40 body takes. The movie shows the selected takes. The comparison table keeps the cost of the original exposures.

The [production clock](../Proof/Production.html#course) applies Coral Pearl’s wider eye shot to the hare’s schedule as a stress test. Select **Camera pool** and check **Use experimental two-step film times**. At eight GPUs the forecast rises from 7m 42s to **8m 05s** with a warm camera, or **10m 24s** with a cold start. Keep capacity warm until eye and grip checks finish. The pool has yet to be timed on rental hardware.

[Run the six-shot test](../Proof/Production.html#retries) to compare two ways of correcting Shellseek. Sabin’s [original review](../Proof/Validation/Timing/Steps/p6372ff9c20094c7387e84fc1199c09e5/Post.json) ran the four directions, then the second right strafe, then the hammer. The [grouped review](../Proof/Validation/Timing/Steps/p6372ff9c20094c7387e84fc1199c09e5/Paired.json) put the hammer in the first batch. The camera, reader, six resulting films and final skin all matched. The elapsed time on one GPU fell from **266.8 to 258.3 seconds**, including about 125 seconds for the cold start.

With eight warm cameras the same reviews project to 86.8 and 61.5 seconds. The estimate schedules each batch separately, charges each worker for sending and publishing its footage and keeps all processing time. Add the full crab review after the hare's initial review as a stress test. That gives **9m 09s** with separate batches and **8m 44s** with grouped ones. A warm eye retry brings the grouped estimate to **9m 07s**. A cold motion retry alone would raise it to **10m 48s**. These scenarios use two-step clips and exclude queueing. Use `h3_finish.py --retakes --paired` inside a private study to reproduce the comparison. The studio’s normal review order is unchanged.

To isolate the cost of tracking, Sabin replayed the same 40 finished videos twelve times, using 12 CPU workers and one GPU. One reader took 24.1 seconds by median. Two took 24.4, four took 25.1 and eight took 27.0. All twelve reproduced the reference observations and fitted motion, including the new steering, slide and climb takes. Start with one warm reader per GPU and scale the queue across GPUs. Measure the long tail with nonhumanoid rigs and failed sculpts before committing to a launch target. A second sculpt, cold start or reshoot can spend the remaining 4m 14s.

### From Sabin to the locker

The [paired delivery test](../Proof/Validation/Timing/Travel/Delivery.json) used the finished 10.3 MB Honey Hare package on Sabin. Six pairs alternated which Unreal build ran first. Each run started with an empty locker on the same Mac. The new client skips the design preview once the model is ready, fetches its portrait and animation bundle together and checks both before offering a trial. On a retry it keeps any file that still matches the receipt.

| From the first request for the completed skin | Earlier build | Current build |
| --- | ---: | ---: |
| Median time to both verified files | 0.88 s | 0.52 s |
| Median time to the dressed character | 2.25 s | 1.49 s |
| Slowest time to the dressed character | 2.73 s | 1.69 s |

The two timers start together. Add only the time to the dressed character. The helper checks every second during export, down from every eight seconds. The [calculator](../Proof/Production.html#course) offers a three-second local estimate using the slowest pickup plus a polling interval, rounded up. The default remains 15 seconds for deployment planning. The test excludes startup, transfer to other match participants and all work before the first check for a completed job. It measures one character on the local network.

## Earlier benchmark with two sculpts

Star Spin required two sculpts. Its [original record](../Proof/Validation/Live/delta/timeline.json) runs for 40m 28s on one RTX PRO 6000 Blackwell. That clock stops at export. The [camera timings](../Proof/Validation/Timing/bench.json) include all 36 full-body films and two portraits. Each full-body film carries both views, and the five weapon studies yield additional ready, aim and fire clips. No take is shared with another skin.

| Work | Original Sabin | B300 planning case |
| --- | ---: | ---: |
| Design, draw, rank | 177 s | 30 s |
| Sculpt, fit, check face | 408 s | 101 s |
| Train the pose reader | 165 s | 99 s |
| Film 38 takes | 1,392 s | 20 s during training |
| Read, fit and check | 204 s | 37 s |
| Polish, verify, export | 82 s | 48 s |
| Transfer and equip | Outside measurement | 15 s |
| **Elapsed** | **2,428 s** | **329 s** |

The 20-second allowance covers **the entire initial film batch**. Spike Cap’s 42 parallel videos arrived in 11.47 seconds on fal. That is one hosted trial. The same timing on rented B300s is still an assumption. If a single take needs 33 seconds, assigning each take a separate GPU still takes at least 33 seconds. A reshoot adds another batch.

Using the original take durations without changing the renderer gives the following schedule. Model startup is excluded. Each device receives the next take in recorded order as soon as it is free.

| Warm cameras per character | 1 | 4 | 8 | 13 | 19 | 38 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Star Spin filming time | 21m 30s | 5m 40s | 2m 54s | 1m 46s | 1m 11s | 36s |

At Sabin speed, roughly eight warm cameras per in-flight character bring filming close to its 165 seconds of reader work. Keep the rest of the pool available for candidate sculpts, training and detection. With 20-second filming, the next useful investment is the reader. The [held-out scores](../Proof/Validation/Timing/bench.json) show why skipping it by default would be risky. Star Spin started at 212.94 pixels of 95th-percentile joint error and reached 4.74 after six epochs on its own body. These are synthetic validation views in the 1280 × 720 tracking layout.

## How fast can the animation batch clear?

The [concurrent test](../Proof/Production.html#concurrent) used a second prompt for an octopus. The character took 38m 22s to download. The [studio receipt](../Proof/Validation/Timing/Captures/cider/timeline.json) shows 40 seconds waiting, 159 seconds drawing, 264 seconds for two sculpts and fitting, 269 seconds to teach the tracker, 1,440 seconds filming, 77 seconds reviewing and retaking a portrait and 45 seconds for polish and export. The client added 8 seconds. The original portrait camera missed the blinks, so this is a timing reference and the character is being refitted.

The [first pass](../Proof/Validation/Timing/Streams/cider.json) turned each of 36 two-view body films into animation in a median 4.8 seconds from delivery. The slowest took 9.9 seconds. It finished all 35 intervening jobs before the next body video arrived. The final animation was available 64 seconds before initial filming ended. Tracking already fits inside a single slow recording queue. A 20-second batch creates a different problem. The 36 jobs can become runnable at the same time.

I replayed the 36 pose reads on Sabin using their measured per-take delays and scheduling the weapon studies first. These delays simulate independent readers after the videos and trained model are ready. The CPU workers actually ran every fit, tracked each weapon against the original film and edited every clip. A separate GPU job was active on the machine. Each entry is a single trial in seconds. Storage setup, comparison and final packaging are outside this clock.

| CPU workers | All observations already available | 1 reader | 2 readers | 4 readers | 8 readers |
| --- | ---: | ---: | ---: | ---: | ---: |
| 6 | [31.2](../Proof/Validation/Timing/Bursts/cider/6-0.json) | [77.5](../Proof/Validation/Timing/Bursts/cider/6-1.json) | [40.4](../Proof/Validation/Timing/Bursts/cider/6-2.json) | [31.4](../Proof/Validation/Timing/Bursts/cider/6-4.json) | [29.2](../Proof/Validation/Timing/Bursts/cider/6-8.json) |
| 12 | [20.6](../Proof/Validation/Timing/Bursts/cider/12-0.json) | [77.5](../Proof/Validation/Timing/Bursts/cider/12-1.json) | [40.2](../Proof/Validation/Timing/Bursts/cider/12-2.json) | [22.4](../Proof/Validation/Timing/Bursts/cider/12-4.json) | [18.7](../Proof/Validation/Timing/Bursts/cider/12-8.json) |

**Start the pilot with four readers and 12 CPU workers per active solve.** A reader is one independent inference stream. Test GPU sharing before assigning each a separate accelerator. With four readers the final simulated observations arrived after 19.5 seconds and the last CPU work took another 2.9 seconds. Eight readers gained under four more seconds. All 10 runs matched all 36 recorded fits and 51 game clips exactly. The shorter eight-reader result compared to releasing all observations at once illustrates variability in machine load and worker startup. Repeat on dedicated hardware before budgeting tail latency.

The [camera](../Tools/Forge/camera.py) now records which pixels of the prop were visible at capture. The [tracker](../Tools/Forge/barrel.py) uses these masks even if the editor subsequently changes the skin weights. Older takes reconstruct them with the pre-edit weights. Without that distinction, a new fingertip position can shift a tracking corner and change which frame starts an aim loop.

## How much tracker training can we skip?

[Compare the same frames in Unreal](../Proof/Production.html#grips). For each of two Starclaw sculpts, Sabin trained two trackers from the same starting weights and used each tracker on the same 37 films. It fit the skeleton again and cut 51 movement and gun clips. It checked both strikes on the separate hammer track. Training times below cover the optimizer loop on one RTX PRO 6000. The savings reduce end-to-end latency only when the reader finishes later than the camera pool.

| Study | Original | Short | Saved | 95th percentile of claw shift | Largest shift |
| --- | ---: | ---: | ---: | ---: | ---: |
| [Six feet](../Proof/Validation/Timing/Readers/berryread60.json) | 250 s, 9 passes | 110 s, 4 passes | 140 s | 3.50 cm | 24.11 cm during the SMG reload |
| [Eight feet](../Proof/Validation/Timing/Readers/tenread60.json) | 255 s, 9 passes | 187 s, 7 passes | 68 s | 3.24 cm | 27.07 cm while running |

Each shift compares the same claw socket at the same point in the edit, relative to the root. The comparison includes both claws on every frame of the 51 clips. Movement cycles can have slightly different durations, so the test compares equal fractions of each cycle. The [clip check](../Tools/Art/reader_clips.py) verifies the film hashes, skeleton, socket positions and starting model. The [screen check](../Tools/Art/reader_screen.py) samples six of the finished actions again in Unreal.

Both faster trackers met the held-out landmark targets. The eight-foot run still triggered review of its running take. On the six-foot model the largest gun shift was 6.94 cm even though the supporting claw moved more than three times as far. These differences measure sensitivity to training, and either tracker can be wrong. Keep the full schedule for these families until independent video landmarks confirm the fast reader can follow the most difficult grips. Score the supporting limb alongside the prop when evaluating weapon motion.

### Can the same tracker be trained twice reliably?

[Compare four synchronized Unreal views](../Proof/Repeat.html#5/turn/33). Each row uses one motion fit. The columns use the original tracker and a second tracker trained on the same sculpt. On the fifth Starclaw, the same training recipe produced a 90.07 cm difference during a fast turn. Fitting the shell direction across more joints, handling occluded grips and choosing the movement cycle from the visible motion cut that turn to 3.50 cm and the worst difference across the full set to 8.46 cm. The largest difference now occurs in the fall.

| Sculpt | Original and repeat training | Earlier and revised P95 | Earlier and revised maximum |
| --- | --- | --- | --- |
| [5 · six feet](../Proof/Repeat.html#5/turn/33) | 168 s and 143 s, same recipe | 3.61 → 2.31 cm | 90.07 → 8.46 cm |
| [1 · six feet](../Proof/Repeat.html#1/reload_smg) | 250 s and 110 s, shorter repeat | 3.50 → 4.30 cm | 24.11 → 17.03 cm |
| [2 · eight feet](../Proof/Repeat.html#2/run) | 255 s and 187 s, shorter repeat | 3.24 → 3.43 cm | 27.07 → 20.07 cm |

Each [paired analysis](../Proof/Validation/Timing/Readers/Replay.json) compares both claw sockets through 4,953 frames across 51 motion clips. The 24 scenes in the player are selected examples. The two dedicated hammer swings have a separate check. This measures repeatability. Two runs can still make the same mistake, and the 95th percentile rose on the first two sculpts.

For the fifth sculpt, six of eight completed training experiments passed static landmark validation. Two additional layout tests stopped after two passes. The fastest passing recipe took 123.44 seconds. It saved 19.07 seconds over the standard repeat, but the worst difference on replay rose from 8.46 to 16.63 cm. Keep the standard schedule for pincered characters. Include turns, carry, reload, gliding and a fall in a pilot that compares a faster recipe. See the [training table](../Proof/Repeat.html#training).

An independent [gameplay test](../Proof/Validation/Timing/Readers/Runtime.json) exercised the two revised fits on all three sculpts. The shorter first-sculpt tracker exceeded the body step limit on a sideways stride in 15 trials. Sampling the shell halfway between the usual gait samples brought the maximum from 9.03 to 7.70 cm per 60 Hz frame. Foot and claw rotations keep their original timing. All 2,160 gameplay trials passed after the change, covering 1,594,080 frames across six rates. The eight-clip viewer plays the original measured clips directly. This extra filtering only applies when the game blends a fast stride.

## Cut sculpt retries before adding workers

[The fitting replay](../Proof/Production.html#firstfit) tests seven archived TRELLIS.2 jobs on Sabin. For a six-legged crab with two pincers, try repairing a rejected leg fit before launching another sculpt. This kept the second sculpt, both pincer grips, the binding and the portrait byte-for-byte identical to the longer search. That search tried four distinct sculpts. Their original mesh-stage times sum to 490.09 seconds. The two used in the shorter replay took 245.37 seconds. Fitting the archived meshes on CPU took another 15.51 seconds.

The difference of 244.71 seconds applies only to sequential sculpt time on this job. If all four had already been launched in parallel it would save GPU work only to the extent that the unused jobs could be cancelled early. Count wall time and GPU seconds separately. Glimmer Courier passed earlier with a different model. Star Jumper lacked one archived comparison. The four octopus characters keep the original preference for naturally formed arms. All seven passed the eight pose checks without a split seam. See the [individual records](../Proof/Validation/Timing/Fits.json).

### Preserve the eyes and their motion

A small hole in the face can leave the overall silhouette almost unchanged. For a four-legged character with extensive repairs near the skull and no working eye pair, [the camera](../Tools/Forge/faceview.py) estimates head direction separately from body direction. [The depth check](../Tools/Forge/cranial.py) compares the fitted face with the original TRELLIS.2 sculpt from the front and from 12° on either side. It looks for connected patches of missing surface where the source was smooth and solid. A gap present in both depths costs nothing.

When at least two views show a large deficit, the worker builds a denser surface, reapplies the original stance and samples the saved material field. The recovered surface has to clear the multi-view check. If the eyes already fit, the worker keeps those colors. Otherwise [the repair](../Tools/Forge/animal_face.py) requires the original cutout and the new portrait to agree on a visible pair. It transfers only the front layer of the eye regions, returns stray ear influences to the skull and tests the result under deformation. Each eye must have at least 94% support. A failed repair of a confirmed hole sends the character back for another sculpt before recording motion.

Some facial takes contain two closures and a partial reopening. Compressing these as a single blink can reduce the reopening to one frame. The [eye tracker](../Tools/Forge/readface.py) keeps the measured opening and shortens only the two holds. Both closures and the intervening movement must last several samples. The horizontal and vertical gaze tracks keep the original clock.

The [synthetic checks](../Tools/Forge/test_cranial.py) cover head orientation, intentional openings, stance, occlusion, UV layers, fur color, ear weights and eyelid motion from 24 to 144 Hz. Run `.venv/bin/python Tools/Art/check_portrait.py` to check framing on six bundled quadrupeds. Private player imagery stays out of the fixtures.

### Keep the recorded performance

If a biped's forearm clips the hammer shaft during an otherwise valid motion, the [swing review](../Tools/Forge/hammer_review.py) tries a small change to the elbow and wrist angles on the affected arm. It keeps the same video, tracker fit, contact frame and hand spacing along the shaft. It checks the deformed surface again against the original clearance, slip and timing limits. The final grip check runs after weight fitting.

The [completion record](../Tools/Forge/production_checkpoint.py) lets an interrupted worker reuse finished motion only when the source and selected takes still match. It reruns the final checks before producing a package.

## What runs on Sabin

- The [producer](../Tools/Forge/produce.py) holds one production lease during GPU work. Each job has an ID, prompt, selected concept, verified TRELLIS.2 reconstruction, joint layout, training record and per-take source receipts. The live game needs only the finished package to play.
- The [reader](../Tools/Forge/filmstream.py) overlaps video decoding and the two calibration warps with AnyMove inference. A bounded queue prevents an entire character's worth of uncompressed frames from collecting in RAM. It keeps the original sample order, landmarks, batch size and review overlays.
- The [solver](../Tools/Forge/stream_solve.py) hands complete detections to six CPU workers. Each solves a fixed-length skeleton and edits just its own action. The final edit repeats on the adjusted weights. Every clip must match the fitted reader and movie digest. The [background pass](../Tools/Forge/overlap.py) can start under the existing GPU lock when 84 GiB are free before camera startup. Otherwise the same finite pass runs after filming.
- Camera review can replace only the affected takes. Source movies, calibration, fit records and chosen versions remain available for inspection. A failed reconstruction or incomplete animation library cannot become a winning skin.

The [nine replay reports](../Proof/Production.html#evidence) cover seven body types. The test used already-filmed movies with an existing trained reader. The reference is the selected source footage and fitted pose arrays. Final animations are compared against a serial edit with the **same code and weights**, which isolates changes in scheduling from subsequent artistic revisions. The hovering subject still had a flagged stop. Equality with a reference measures repeatability and does not guarantee the take looks correct.

## How to deploy a rental pool

This is a proposed deployment design. The local scripts remain usable without a cloud account.

1. **Admit the job.** Start the clock at submit. Store the game request ID, player identity, a reproducible seed, asset revision, model versions and a deadline. Use an idempotent reservation so reconnects reuse the same request. Check the estimated queue against the remaining budget. Maintain warm workers for expected arrivals, including spare capacity for retries.
2. **Choose the shape.** Resolve the body plan once. Draw the candidate views concurrently. Rank them for separated limbs, unobstructed eyes, shape fidelity and weapon reach. Race the two best through independent TRELLIS.2 builds with isolated outputs. Choose the highest-ranked one that passes geometry, joint, face and camera checks. Preserve the selected mesh, skeleton, texture and skin weights together. Show the real fitting to the player as soon as it is available.
3. **Start filming and training together.** Publish an immutable bind and the camera references. Each camera works on a whole synchronized front and side pair. Load the body-family reader, render labelled samples of this mesh and measure held-out error. Train when needed. A full new reader can take several times as long as adaptation. Reserve that path for unusual anatomy. Keep private player assets out of shared training.
4. **Process each take immediately.** Keep H3 workers resident. Publish the MP4 and receipt together. Rank weapon studies, difficult turns and portraits early to discover bad views in time to replace them. Workers can decode and check the framing before training completes. Start landmark inference when both the movie and the exact actor reader are ready. CPU workers handle the fit and edit in parallel while other films finish. Never mix a new bind, an old reader or a different player's cue.
5. **Join at the quality checks.** Review the two cameras, eye motion, wrist or tentacle contacts, barrel clearance, planted feet, seams and moving skin. Retry only failed takes. Recompute the deformation weights and re-edit. Measure exposed critical and body areas on the server's approved package. Require the 51-clip manifest, matching source digests, transfer size and a client equip check before counting success.
6. **Deliver and recover.** Send the signed result via authenticated storage, verify it on the client and register a single trial. A timeout keeps the original request resumable. Offer the player an existing character while work continues. Preserve their pending trial and track the miss. A partially processed skin must never enter the locker or Blender.

## What the estimate assumes

The [calculator](../Tools/Art/pipeline.js) supports a recorded run, parallel cameras at Sabin speed, and an assumed whole video batch on warm B300 workers. Its default GPU factor is 1.8×, chosen for planning. GPU phases accelerate independently. The 46% GPU share of the optimized detection pass is also an assumption. CPU fitting, archive checks and network delivery get no hardware multiplier. Design adds 10 seconds for the brief and ranking. Each shape wave adds 24 seconds for fitting and facial validation. Camera and face review add 14 seconds plus any corrective waves. The reader and film branches share elapsed time. A measurement from the same body type supplies the detection and re-edit estimates when a character has no fresh replay.

The seven original runs cover six bipeds and one flyer. Their projected range is a small sample, not a service guarantee. The separate nine-character replay checks do cover seven body types. The time to acquire a cold instance, download weights, queue after a burst or recover a completely different body plan can exceed the budget.

## Next service test

Use the same subjects, inputs and source settings for an instrumented rental pilot. Record queue, model loading, inference, CPU work, bytes transferred, retry count and time to a playable frame. Include a cold start, a burst of simultaneous users, a new skeleton and deliberately interrupted jobs. Compare on-screen deformation and camera residuals with the Sabin baseline. Report all requests, including timeouts and failed binds. Review median, p95, p99 and the fraction under 600 seconds by body type. A proposed first checkpoint is a p95 below 510 seconds, leaving 90 seconds to resolve outliers. The 600-second ceiling still applies to every player.

Measure occupancy per pool in GPU-seconds. At a given arrival rate, multiply that rate in requests per second by mean GPU-seconds for the stage and divide by target utilization. Round up and check the result against the simultaneous devices required to finish one character's batch. Calendar time and GPU-seconds are different quantities. Parallelism cuts waiting time but can leave total rental cost unchanged or increase it.

## Reproduce the checks

Run these commands from the game folder on the Mac to rebuild the clock from saved receipts and verify the UI without making a GPU request.

```sh
.venv/bin/python Tools/Art/measure_studio.py
.venv/bin/python Tools/Art/production.py
.venv/bin/python Tools/Art/test-production.py
```

Pass `--collect` to the measurement tool to reread only the reviewed studio jobs from Sabin. On Sabin, use the pinned studio interpreter for a new replay. The replay takes an exclusive GPU lease, requires a fresh directory outside the job store, and uses the completed test's own reader. It performs no new video generation.

```sh
cd ~/demoBuild/prompts-night
OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 \
  ~/code/TRELLIS.2/.venv/bin/python -B forge/Tools/Forge/replay.py \
  Tests/Timing/StarSpin01 --test p8e8babde1bb8484b828efd374b9b1e69 --serial
```

To reproduce the CPU replay, copy the archived [delivery log](../Proof/Validation/Timing/Streams/cider.json) to the test directory on Sabin. Use the same script revision and recorded test ID as the log. Each output folder must be new. Setting `--readers 0` releases every existing observation immediately.

```sh
cd ~/demoBuild/prompts-night
OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 CUDA_VISIBLE_DEVICES='' \
  ~/code/TRELLIS.2/.venv/bin/python -B forge/Tools/Forge/arrival.py \
  Tests/Timing/Octopus04 p84b5636ee8714431916921b92458d96b \
  Tests/Timing/cider.json --workers 12 --readers 4
```

To archive a fresh in-house test, run [measure_overlap.py](../Tools/Art/measure_overlap.py) inside its Sabin job folder after `solve.json` arrives and before a reshoot replaces any body video. Save stdout as `stream.json` with its local study files. Once the job finishes, include the film log, reader metrics, polish report and exported motion manifests. Run `.venv/bin/python Tools/Art/stream_receipt.py NAME --archive Saved/QA/Live/NAME` on the Mac. It checks the player download, footage, reader identity and selected motion before archiving. The seven sequential baseline jobs stay separate from runs with overlapping stages.
