# Skin quality and timing

Use the [15 synthetic prompts](../Tools/SkinQA/cases.json) to exercise a candidate Forge build. Their requested anatomy stays in the evaluator. A player's request supplies a prompt and an optional image. The caster chooses the body. This study has no account, payment, queue submission or publishing step.

The original December study directories, regression fixtures and experimental source movies have been retired. The reports below preserve the measurements. Replay commands require equivalent inputs from a new private study. Use synthetic fixtures for these checks. The game workers [keep source files for the three most recent deliveries and three most recent failures](Online.md) and preserve finished downloads separately.

## Left arm clearance in a match

[Watch the swap](../Proof/Combat/Sleeve.mp4) at full and quarter speed. This reconstruction uses the same actor, weapon, camera and 30 Hz inputs on both sides. It renders the packed surface with joint transforms from Unreal. The change runs at playback time and requires no extra films.

The [stock fitter](../Source/PromptsNight/NightStock.cpp) estimates the shape of the torso once for a humanoid from the part of the mesh weighted to the chest, neck, waist and pelvis. The [animator](../Source/PromptsNight/NightAnimator.cpp) can then bend the supporting elbow around clothing and move the collar a little without steering the gun. While swapping guns, the free hand can take a wider path until it needs to meet the new grip.

The [comparison](../Proof/Combat/Sleeve.json) uses an independent estimate. Skin the torso in each frame, sample it in 62 directions and test seven points along the forearm centreline. A frame is flagged if any point is more than 1 cm inside this envelope. Thin cloth, the shape of a cuff and concavities can disagree with the estimate. It is useful for finding deep crossings and comparing two builds, not for certifying perfect contact.

Across 15 bundled humanoids and five weapons, flags fell from 83 to 4 in 22,950 held frames and from 448 to 0 in 4,050 release frames. The four remaining flags occurred in one pistol hold. The recorded weapon position, rotation and scale stayed identical. A separate test checked real hand contact on seven actors. All 10,150 fully seated support hands touched their weapon.

To reproduce, use a development build for both passes. Include the diagnostic export from `NightChecks.cpp` in both builds. For the baseline leave the original hand solver in place. Use a fresh `-UserDir` for each and the same `-NightCast` list. Compare the captures from the project root.

```sh
cast=guest_atlas+guest_bolt+guest_bulk+guest_delta+guest_iris+guest_juno+guest_mango+guest_marin+guest_nova+guest_pea+guest_saffron+kiko+sol+sol_meshy+kiko_meshy
bash Tools/ue.sh exercise -nullrhi -NightCheck -NightSandbox -NightReach -NightArmPath \
    -NightCast="$cast" -NightHz=30 -UserDir="$PWD/Saved/Tests/after/"
.venv/bin/python -IB Tools/SkinQA/sleeve_room.py \
    Saved/Tests/before/Saved/QA Saved/Tests/after/Saved/QA
```

## Results of the first study

The [recorded trials](../Proof/Validation/Timing/GPU/ShapeStudy.json) cover fifteen deliberately difficult designs. Three cleared on the first attempt. Eleven missed at the body fit or visual review, and one of the four that reached full motion failed. All fifteen ultimately passed after targeted repairs, retries and manual selection. This measures recovery on this set. It cannot predict the success rate of an unattended worker on new requests.

* The selected actors used 645 local films including 15 retakes. The library contained 765 tracks, 74,295 frames, 465 armed clips and 504 planted intervals. All releases used the same 51 movements. Nineteen advisory findings remained in the historical report, including compression near the chicken's shoulders.
* Unreal checked 49,335 travel frames at 24, 30, 45, 60, 90 and 120 Hz, examining 3,014,825,671 weighted positions. All 3,600 driving combinations and 1,080 hammer strikes passed their contact checks. These tests cannot establish whether an individual pose looks natural.
* [Repacking the same cuts](../Proof/Validation/Timing/GPU/RepeatExport.json) produced 15 identical binaries. [Repeating the entire finish](../Proof/Validation/Timing/GPU/FinishSweep.json) preserved all 765 source recordings and reproduced 13 packages and portraits byte for byte. The older bulldog and snake finishes changed. Both original packages remain selected.

### Time to a playable skin

The three fresh complete runs had a median of 29 min 46 s of active work on Sabin, including 15 min 55 s of filming. The [matched timing estimates](../Proof/Validation/Timing/GPU/CurrentSchedule.json) below assume a 20-second parallel camera wave for each dependent round. All fifteen cases retain their measured training, motion, failed attempts and retries as described [below](#comparing-different-loader-revisions). Queueing, operator time, client download and loading are excluded.

| Camera scenario | Median | 90th percentile | Under 10 min |
| --- | ---: | ---: | ---: |
| Historical sequence of loader builds | 14 min 21 s | 16 min 24 s | 1 of 15 |
| Matched sketch startup and early reader retry | 12 min 31 s | 15 min 42 s | 2 of 15 |
| Also crediting the smaller CPU sculpt saving | 11 min 51 s | 14 min 54 s | 3 of 15 |
| Also crediting the larger CPU sculpt saving | 11 min 43 s | 14 min 50 s | 3 of 15 |

The sub-ten-minute objective remains open. The last two rows are sensitivity estimates. Inferring a GPU speedup from each CPU comparison requires further measurement. The [reader review](../Proof/Validation/Timing/GPU/ReaderReroutes.json) found two avoidable short attempts across seven biped histories, worth 138.161 s in aggregate, with no successful short fit cut off.

## Local checks

Use the existing project environment from the checkout root. These commands read checked-in assets. The optional `--archives` flag to `shipped_cast.py` also requires the operator's original private motion archives.

```sh
.venv/bin/python -B -I Tools/SkinQA/study.py plan
.venv/bin/python -B -I Tools/SkinQA/test_study.py
.venv/bin/python -B -I Tools/SkinQA/test_priority.py
.venv/bin/python -B -I Tools/SkinQA/test_corneas.py
.venv/bin/python -B -I Tools/SkinQA/test_combat.py
.venv/bin/python -B -I Tools/SkinQA/test_finish.py
.venv/bin/python -B Tools/Forge/test_arm_motion.py
.venv/bin/python -B Tools/Forge/test_tail_integrity.py
.venv/bin/python -B -I Tools/SkinQA/shipped_cast.py
```

The [starting library](../Proof/Validation/Timing/GPU/SkinLibrary.json) contains 40 characters. The test projects 35 pairs of open eyes onto the actual weighted surfaces in the rest position, idle, run, jump and rifle aim. Across 350 eyes and poses the smallest visible fraction was 74.699%. Reassembling the final export inputs produced identical visible and detached fractions to five decimal places. The same test detects a Biscuit eye moved 6 cm behind or in front of the face. Models with static painted features stay static. The depth test cannot establish whether a texture looks like an eye.

The worker checks both open eyes before filming and repeats the depth test on the final weighted face before writing the package. Inspect `Export/*.aperture.json` if either eye disappears or floats in both rest and idle. A transient obstruction during a jump or aim remains visible in the report and does not by itself hold the export.

Thirty matching archives also passed checks on 1,530 clips, 148,590 frames, 930 armed clips and 792 planted intervals. These established characters are a regression set. Use fresh prompts to measure failure rates.

Check changes to the bundled animals separately. [Six playback rates](../Proof/Validation/Timing/GPU/QuadrupedTravel.json) cover the revised Biscuit and fox. Their [tail](../Proof/Validation/Timing/GPU/biscuit/Tail.json) and [turn](../Proof/Validation/Timing/GPU/fox/Turn.json) measurements use the actual runtime samples. The [four-legged carries](../Proof/Validation/Timing/GPU/QuadrupedCarry.json) and [crawler carries](../Proof/Validation/Timing/GPU/CrawlerCarry.json) compare grounded motion from the same recorded sources.

## Running on Sabin

Use an isolated, pinned copy of the studio with its matching `Skill`, `Readers`, `Tools/Forge` and `Tools/SkinQA`. It must sit beside the existing shared `jobs` directory to use the same GPU lock. Keep all QA output in a separate private directory outside that directory and every worker. A second volume can hold the dense masters. Set `FORGE` and `STUDY` to the absolute paths of those directories. Both commands use the local model and the usual two-step H3 camera. No camera provider keys are needed.

```sh
umask 077
PY="$HOME/code/TRELLIS.2/.venv/bin/python"
SURFACE_PY="$(dirname "$(realpath "$FORGE")")/.surface/bin/python"
RUN="$FORGE/Tools/SkinQA/study.py"
nice -n 5 "$PY" -I -B -u "$RUN" fit bulldog --forge "$FORGE" --root "$STUDY"
nice -n 5 "$PY" -I -B -u "$RUN" full bulldog --forge "$FORGE" --root "$STUDY"
```

- `fit` stops before training and filming. Inspect the concept, face, fit probes and the character's `fitted.json` in `cases/<name>`. A mismatched body holds the cameras. A fresh `full` also performs this check.
- `full` resumes the same private case. To investigate an interruption use the same slot and pinned version. Never edit a receipt to force a cache hit.
- `--suffix v2` starts a separate test. Add `--reuse-sculpt` on the first invocation to repeat a fit on verified original meshes. Use `--reuse-from v2` in a different slot to replay that variant. An archive carries drawing and sculpt receipts. The new trial has to bind and test its own model.
- Record a private visual hold with `"$PY" -I -B "$RUN" hold jellyfish --suffix solid --issue face_reversed --root "$STUDY"`. A hold is tied to one binding receipt. It blocks further work in that slot. Recheck repairs in a fresh slot, retaining the original failure in the report.
- The four-foot mantis experiment needs `--forearms` and a fresh suffix. That switch authorizes just this synthetic ID. Earlier game clients reject four-foot crawlers. Keep this writer disabled for live jobs until the clients and download policy support them.
- Player work takes priority. The study checks for a held player run lock before each local command. During sketches, sculpts, motion sample generation, reader training, facial inference and tracking it checks every 0.75 seconds. The active H3 camera checks at most every four seconds. Other CPU work can finish its current call. This is a finite command with no scheduling service. The runner reserves 25 GiB on both studio and study filesystems.

On a player arrival the private runner closes only its own camera and stops its own subprocess group before returning the studio lock. It retries the interrupted stage when players are done. Finished motion samples and reader checkpoints survive. A partly built sculpt restarts with the same seed in a fresh directory. A camera retries only the missing takes after checking the finished movies against their receipts.

New private studies pass `--checkpoint` to the local adapter. It saves the last improved epoch, optimizer, scores and random streams in two alternating slots. Changing the binding, sample pictures, labels, initial model, code or training settings starts a fresh fit. Low disk space disables further saves. Earlier worker builds and the external cold trainer restart at their first epoch. The production queue does not request this optional journal.

The first long hold came from a private 17-epoch reader that used to keep the lock until training ended. In an isolated lock handoff test on Sabin, even a child ignoring termination stopped within 0.36 seconds after the runner observed the claim. This measures the stop interval on a CPU fixture. GPU teardown, lock polling and the live worker's own queue checks can add time.

The [reader restart replay](../Proof/Validation/Timing/GPU/ReaderRestart.json) used 300 paired views from the synthetic mantis, including 20 validation pairs. A private process stopped after its first saved epoch and another resumed it. Across three deterministic epochs, all nine validation scores and all 88,800,024 values in 238 model tensors matched the uninterrupted run. This measures restart consistency on a sample subset. Normal training can use non-deterministic CUDA kernels.

```sh
nice -n 12 "$PY" -I -B -u "$FORGE/Tools/SkinQA/reader_replay.py" --root "$STUDY" --source "$STUDY/cases/mantisraised"
```

An actual player request interrupted the private grandmother test. A [camera handoff check](../Proof/Validation/Timing/GPU/CameraHandoff.json) compared the partial slate while paused with the finished slate. All 32 completed movies, their receipts and the fitted reader retained the same file identity, modification time, size and digest. The remaining 12 movies brought the total to 44. This verifies reuse of 65,032,419 bytes of camera output in this study. It measures neither the wait for GPU access nor the time lost partway through the active take.

```sh
# During an actual pause, capture once in a private study with finished takes.
"$PY" -I -B "$FORGE/Tools/SkinQA/handoff.py" "$STUDY" grandma --capture
# After the study reaches ready, run the read-only comparison.
"$PY" -I -B "$FORGE/Tools/SkinQA/handoff.py" "$STUDY" grandma
```

To check a new export gate on an existing run, reassemble its 51 tracks on the CPU. This reads the original under a shared lock and compares every package byte from a temporary copy. Both the bulldog with moving eyes (minimum exposed aperture 92.643%) and the beetle with painted features reproduced their original bytes after the final eye check was added.

```sh
nice -n 18 "$PY" -I -B "$FORGE/Tools/SkinQA/replay.py" bulldog --root "$STUDY" --source "$STUDY/cases/bulldog" --forge "$FORGE" --check-export
```

For an offline comparison on the same rejected biped sculpts, run `Tools/SkinQA/refit.py` using the studio's geometry interpreter. It takes a private study root and arguments such as `wizard:cases/wizard/Attempts/1`. It checks that the original indexed vertices and triangles still match, then compares the same eight test poses and measures ten calibrated palm contacts across five weapons. [The observed refits](../Proof/Validation/Timing/GPU/AnatomyFit.json) covered three wizard sculpts and four walking appliances. All seven passed after refitting. Only one had passed the earlier deformation check. Rigid shoulders and a robe hem need different treatment. An acceptable fit still needs a safe face and a complete motion pass.

The [long-neck replay](../Proof/Validation/Timing/GPU/LongNeck.json) keeps the same 26 joints, 50,624 original vertices and 71,362 source triangles on a standing giraffe. Its old head pivot sat halfway up the neck, and the ear joints bent the horns. The repair requires an explicit long-neck hint, two narrow cross sections, a forward muzzle and two lateral ears. It leaves manual landmarks alone. Average head influence on the skull rose from 7.92% to 98.43%. All 538 samples in the two eye regions then projected into the portrait, up from nine. This checks framing only. Check the separate eye patches and motion after binding.

```sh
"$SURFACE_PY" -I -B "$FORGE/Tools/SkinQA/longneck_replay.py" "$STUDY/cases/giraffehooves" "$STUDY/neck-replay"
```

The [short-wing and centaur checks](../Proof/Validation/Timing/GPU/RebindArms.json) repeat three rejected sculpts without drawing or filming again. The bird fit measures a pair of wing gaps, taper and shoulder height. It anchors the low belly and rear plume to the pelvis, leaving the outer feathers free. On the two birds, the 99.9th percentile edge stretch fell from 11.59× and 10.10× to 4.08× and 5.18×. All 20 gun contacts passed. The centaur fit samples the surface by area and uses its existing neck joint for the upright torso. Average head influence on the upper arms dropped from 82.33% to 0.017%. Mean head influence on the skull rose from 0.01% to 99.98%.

The same check separates a turned human head from the earlier horse-headed upper body by measuring five horizontal slices. Four need to show a broad forward muzzle before a new sculpt can be requested. Keep this rule off references, custom landmarks and explicit character head designs.

All three now pass eight deformation checks each. These old sculpts still have source defects, including missing forearms on the centaur. They are geometry stress cases only. Keep the visual holds and use the new full drawings for production review.

On the intact centaur the hind knee snapped during fast strides. The fitter now transfers the filmed bend to the plane of the placed hoof. It also lets a raised tail settle toward neutral when both hips fold back on the down track. These corrections apply only to a measured centaur. The [paired replay](../Proof/Validation/Timing/GPU/CentaurMotion.json) reused 44 movies. Sprint peak speed fell from 2,122 to 947 degrees per second. The highest measured slide across 28 support intervals held at 0.0058 cm. On the down track the 99th percentile edge length relative to rest fell from 2.392 to 2.193 before export. The repaired eyes and low contrast still warrant portrait review.

```sh
.venv/bin/python -B -I Tools/SkinQA/polish.py "$ROOT" centaur
```

The first mushroom fit put the shoulders up inside the cap. The [four original sculpts](../Proof/Validation/Timing/GPU/MushroomFit.json) all failed the stretch test. The fitter now looks for two short legs, a thick stem, two visible sleeve gaps and a broad, nearly circular cap. A hat, costume or explicit landmark override disables this rule. The shoulder line follows the arm openings and each hip pivots just inside the stem.

Three unchanged sculpts passed the same eight deformation probes. All 30 hand contacts on the accepted fits held and the closest head clearance was 4.138 cm. The fifth percentile of head influence at the two dark eye patches rose from zero to one on all three. That color check is specific to this test design. The compact third shape failed again without a change in strain. It remains in the count.

```sh
nice -n 19 "$SURFACE_PY" -I -B "$FORGE/Tools/SkinQA/stalk_replay.py" "$STUDY"
```

```sh
# Run in the same isolated study against the three archived rejections.
nice -n 19 "$SURFACE_PY" -I -B "$FORGE/Tools/SkinQA/shape_replay.py" "$STUDY/cases" "$STUDY/rebound"
```

Add `--raised` with a fresh destination to include three tougher high-wing birds from the revised drawing brief. All three original bindings failed. Following each wing's silhouette and measuring its turn at the breast reduced 99.9th percentile edge stretch from 19.15×, 16.02× and 18.25× to 4.48×, 4.34× and 3.68×. All 30 measured gun contacts passed with at least 14.93 cm of head clearance. This only checks the archived geometry and contact poses. The filmed take and gameplay checks are separate.

## Drawings and support legs

The [private crawler replay](../Proof/Validation/Timing/GPU/CrawlerChoices.json) uses five sets of three drawings, in order the mantis, three suited-crab trials and the mechanical beetle. The shape hints changed one ranking. The first mantis drawing had two very thin outer legs. That sculpture had extra ground contacts. Drawing two passed with four feet and two independent forearms. The classifications held across ten changes of scale and reflection per drawing. The rejected first attempt took 122.609 seconds. Skipping that work is a projection from one failure, and the four-foot writer remains opt-in.

On the last of those crab trials a gray cast shadow between two pincers became a flat sheet under the belly. The text-only studio cut now follows the white background into a connected neutral gradient. It preserves interior white details and skips pale materials, intentional stands and ambiguous cuts. On the three original frames it excluded 199,558 pixels at the final half-opacity threshold. No saturated pixel was excluded and the source colors were unchanged. Inspect the reconstructed belly and eyes before releasing the result.

The suited crab also passed the original rig tests with a sheet through its legs. Its plane sits 22.27% of the way up the model, with 4,159 coplanar faces. For text-only suited crustaceans the fitter now checks for a broad, neutral, nearly horizontal surface between the knees and the ground. A match uses the next existing sculpt attempt. This preserves the connected feet and requires no extra video. The check skips user references and descriptions of pale materials or bases.

On the study volume the following reads the original artist plates, rejected and accepted meshes and local asset manifests. The comparison never starts the renderer. For a local copy, use `--assets` for the private directory containing the two result manifests, `--first` and `--second` for the verified mantis mesh copies and `--suited` for the held crab.

```sh
"$PY" -I -B "$FORGE/Tools/SkinQA/plate_replay.py" "$STUDY" --output "$STUDY/CrawlerChoices.json"
```

## Reproducing orientation and grip failures

The [orientation and grip measurements](../Proof/Validation/Timing/GPU/SculptRepairs.json) come from the original synthetic captures. To reproduce them, point `JELLY` at the solid lavender jellyfish trial with the source GLB and selected concept. Point `ROBE` at the wizard's pre-stretch rehearsal with all three swing takes and its original binding. The test verifies the actor and source before working on a scratch copy. It needs no GPU or new camera takes.

```sh
.venv/bin/python -I -B Tools/SkinQA/repairs.py --jellyfish "$JELLY" --wizard "$ROBE" --fridge "$CABINET" --output "$ROOT/SculptRepairs.json"
```

The floating reconstruction had its face on the back. The fitter compares the concept to both textured projections and turns the mesh only when details on both sides agree. The independent white-pearl test recovered two separate eye patches on the same mesh. Rechecking the forward projection preserved its orientation. A helmet, an intentionally eyeless design and a tail marking resembling eyes are protected. This is a narrow check for reversed floating bodies with paired eyes. A failed depth or topology check still requires repair.

The wizard's sleeve touched the butt of the hammer on all three takes. A narrower grip seats both hands nearer the end cap while rotating the sleeve around the forearm. On the first take the worst contact improved from 1.83 cm inside the shaft to 0.46 cm clear. The pre-stretch check verifies 244 hand contacts per film. Export repeats the test against the quantized surface after finger, sleeve and tension work. The player still uses the same two strikes.

The optional `CABINET` input holds the refrigerator's original three pre-stretch swing takes. The rigid forearm needed a shallower roll. On its first take the wrist adjustment alone left 1.59 cm of penetration. The compact grip with 0.10 radians of forearm rotation cleared the shaft by 0.37 cm. The fallback keeps one fixed angle through both strikes. It cannot rescue a bad camera solve, missing hand contact or a shot that hits the body with the hammer head.

The [chicken's two broad wings](../Proof/Validation/Timing/GPU/OpposedCuff.json) both crossed the shaft. A single worst-point reading concealed the second collision. After the normal correction, if only the two forearms touch, the right cuff still crosses and every other check passes, try one fixed opposed hold. The palms rotate around the shaft with extra radial reach capped at 0.75 and 1.8 cm. All six strikes cleared. The worst overlap of 1.49 cm became 0.25 cm of clearance before packing. The impact beats were unchanged. The wizard, refrigerator and gorilla control packets matched their original bytes.

Keep the pre-retry rehearsal in `$STUDY/recovered/chickenspur` for the first command. The second resumes the active synthetic case after a tracking failure, locks out new filming, revalidates the reader and checks that all source movies and receipts still match. Cues for two optional expressions can exist with no movie when the original fitting identified no active facial features.

```sh
CUDA_VISIBLE_DEVICES=-1 nice -n 19 "$PY" -I -B "$FORGE/Tools/SkinQA/cuff_retry.py" "$STUDY"
nice -n 5 "$PY" -I -B "$FORGE/Tools/SkinQA/study.py" full chicken --suffix spur --recorded-only --root "$STUDY" --forge "$FORGE"
```

The [mushroom replay](../Proof/Validation/Timing/GPU/Windup.json) caught a different problem. The bell struck the cap during the first windup. The correction changes the pitch by up to 0.70 radians before contact, preserving both impact beats. On the first take 6.60 cm of penetration became 1.88 cm of clearance. Two of three takes passed. The third still failed the handle check. The wizard, refrigerator and gorilla retained their original packets. Use `--windup` with `cuff_retry.py` and a retained rehearsal at `$STUDY/recovered/mushroomcap`.

The [CPU clearance comparison](../Proof/Validation/Timing/GPU/HammerKernel.json) covered all 15 actors and 1,830 samples. The streamed calculation matched all 337,164,690 coordinates, every clearance and every guard set. Across the paired runs, the median time for the measured clearance step went from 1.347 s to 0.207 s. The original calculation remains the fallback. These numbers cover one part of hammer review only.

### Preserving short wings in weapon holds

In the Mac player the chicken's white wing pinched to a narrow strip above the red forearm. All five aim holds showed compression. The [separate CPU repair](../Proof/Validation/Timing/GPU/WingCover.json) smooths shoulder weights across neighbouring triangles and seats a row of small cover feathers under the original surface. It samples two existing bands of paint. The result retains all 51 motion records, all 479 grip samples, the original UV coordinates and the existing head weights. It adds 1,540 vertices and 3,024 triangles. A small red crease remains visible from some rear angles.

Only a text-only fit with matching raised wings, contrasting paint on both sides and compression advisories on multiple aims qualifies. The worker measures all 51 tracks on the same 11,000 original edges after the weight correction. It repeats the review on the enlarged mesh. Both must clear all edge advisories and the original palms must remain fixed. A failed optional correction leaves the previous surface in place.

The original packet had 13 edge advisories. On the same edges, the smallest first-percentile length ratio rose from 0.390 to 0.475. The largest 99th-percentile ratio rose from 2.329 to 2.346, close to the 2.350 advisory. The expanded mesh sampled 0.457 and 2.285. Neither review raised an advisory. The revised package passed the six-rate travel test, 240 driving combinations and all 72 hammer strikes. This later repair stays separate from the original fifteen-case counts and timing estimates.

To reproduce the comparison from private Mac copies, retain the original `chickenspur` and the separately exported `chickencovert` under the study's `cases` directory. Both must have matching movement and Unreal receipts. No actor media is written by the comparison.

```sh
.venv/bin/python -B Tools/Forge/test_wing_cover.py
.venv/bin/python -I -B Tools/SkinQA/wing_replay.py "$ROOT" --output "$ROOT/WingCover.json"
```

### Comparing earlier weapon repairs

Add `--wizard-pair "$BIND_ROBE" "$ROOT/cases/wizarddrape"` and `--fridge-pair "$BIND_RELOAD" "$ROOT/cases/fridgehinge"` with the respective pre-repair motion folders. The replay checks 31 tracks each, verifies the same source recordings and compares the original and corrected exported motion. The wizard's largest rifle step fell from 72.16° to 19.66°. The refrigerator's reload pushed both boots below the floor and snapped the hips through 158.49°. Correcting the common descent and adjusting the wrist around the grip reduced the step to 12.63°. Maximum separation of the gun grip from the palm fell from 2.03 cm to 0.31 cm. All 51 loose frames were repaired. Neither comparison required a new recording.

Use `--mantis-pair "$ROOT/cases/mantisraised" "$ROOT/cases/mantisfold"` to compare two exports of the same completed recordings. On Sabin, `replay.py mantis --root "$STUDY" --source "$STUDY/cases/mantisraised" --forge "$FORGE" --recut fold` produces a new candidate in an empty slot without calling the camera. The first mantis put a claw below the floor on 51 arm samples and crossed the midline on 43 samples. The corrected five actions had no such violations. The board checks all 9,906 arm samples in each packed mantis. It holds any four-foot crawler that crosses the midline or puts a claw more than 0.06 cm below the floor. The right claw's closest sampled distance to the face during weapon exchange rose from 0.31 to 10.88 cm. The exchange moved the weapon mount by up to 10.63 cm. All 16 non-arm joints, weapon rotations, rest positions and triangles stayed identical. The export refit adjusted weights on 43 out of 43,695 vertices, moving at most 10 of 255 weight units on any vertex.

## Through-holes and cloth

The [heavy ape probe](../Proof/Validation/Timing/GPU/GorillaLining.json) caught a defect a front portrait cannot show. From behind, a missing patch of fur let the camera see the eyes through the head. At 320 pixels, 512 rays reached beyond the head center between two solid flanks. An interior patch brought that count to zero. The larger area of openings fell from 871 pixels to 12. Nine rear angles showed 230 distant gold pixels before the patch and 13 afterwards, all at the two most oblique angles.

The packer requires a fragmented surface, two verified forward-facing animal eyes, depth discontinuities in the measured eye positions and a usable dark coat sample. It preserves the original vertices and triangles. Twelve viewing directions constrain the added surface, and five forward views protect the eyes. All added edges that deform must survive every frame at both floating and game weight precision. The numerical rehearsal above uses 18 pose samples. The separate export receipt, when present, must match the final mesh dimensions and the frame count of all 51 actions.

The [full silverback export](../Proof/Validation/Timing/GPU/GorillaPolish.json) needed a wider transition between skull and chest weights than the rehearsal predicted. The first patch compressed too far during the filmed win gesture and the exporter declined it. A blend width of 3.68% of actor height kept all 2,620 new deforming edges inside the original limits over 4,953 frames. In the packed character, sightlines through the skull fell from 527 to zero and the wider count of openings fell from 887 to 12 pixels. Oblique views retained 13 distant gold pixels. Review included those angles and the frames where the ape puts its hands over its eyes. Run `polish.py "$ROOT" gorilla` against the original and the `nape` recut.

For a conservative false-positive check, each control receives the ape's measured eye positions even when the control lacks eye sockets. This bypasses several of the rejection rules and exercises the depth check itself. Eight control sculpts across five prompts stayed unchanged. Use the original private fitting directories, with `request.json` and `Binds` in each, plus the original `Expressions` for the ape.

```sh
.venv/bin/python -I -B Tools/SkinQA/lining_replay.py "$GORILLA" \
  --control chicken "$WING_A" --control chicken "$WING_B" --control chicken "$WING_C" \
  --control fridge "$CABINET" --control penguin "$BIRD_A" --control penguin "$BIRD_B" \
  --control wizard "$ROBE" --control centaur "$HYBRID"
```

A closed robe can fold into one horizontal line behind a sharply bent knee. For this case the packer tests an angled crease limited to the leg weights, preserving the share of each leg. It can run only on a measured drape with crouch as the sole warning on the finished mesh. Compare the same sampled edges at package precision on all 51 actions, before and after the change. Keep the original weights if a warning remains, the crouch gain is small, or any other action exceeds the allowed change. The original motion check stays in the report. The separate `drape` entry records the before and after values for the package.

The [paired biped replay](../Proof/Validation/Timing/GPU/BipedPolish.json) decodes both wizard packages independently. Crouch p01 rose from 0.384 to 0.458 and sprint from 0.486 to 0.512. Across 51 actions, p99 reached 1.614 and peak stretch stayed at 5.796. The gate limits per-action p99 growth to 3%, p01 loss to 0.06 and peak increase to 0.025. It never clears the original warning on the source motion.

The short-armed space suit originally produced eight motion advisories. Redistributing the horizontal turn across the torso and smoothing the elbow near full extension cleared all eight. On the same 43 camera files, firing clearance at the shotgun went from −2.29 to +2.99 cm, the SMG reload joint speed peak from 1,874 to 985 degrees per second and the peak exchange acceleration from 8.02 to 2.91 cm per 60 Hz step squared.

```sh
.venv/bin/python -B -I Tools/SkinQA/polish.py "$ROOT" penguin wizard
```

## Review on the Mac

Keep reports and captures under `Saved/QA` with private permissions. Copy each synthetic case's JSON receipts, fitted rig and undercoat reports, portraits, concepts, motion and tracking reports, exported PNS and its JSON sidecars into the matching private case directory. Do not copy player jobs, references, environment files or API receipts. The optional board is plain local HTML with relative links.

```sh
ROOT=Saved/QA/ShapeStudy01
.venv/bin/python -B -I Tools/SkinQA/report.py "$ROOT" --board --numbers
.venv/bin/python -B -I Tools/SkinQA/exercise.py "$ROOT" bulldog
.venv/bin/python -B -I Tools/SkinQA/combat.py "$ROOT" bulldog
.venv/bin/python -B -I Tools/SkinQA/mounted.py "$ROOT"
.venv/bin/python -B -I Tools/SkinQA/reader.py "$ROOT"
```

Use `--history` on the original study archive to replay [the recorded order](../Tools/SkinQA/history.json). Each row begins with an implicit unsuffixed baseline. A missing last entry counts as pending even when the prior package passed. With a fresh study, omit `--history`. Use `--repeat beetle wide` in the report and `--suffix wide` in the exercise to check a separate run named `beetlewide`. List repeats in the order tested. Run the report again after the Unreal sweep. `--strict --require-travel --require-gameplay` requires each latest case and its native checks to pass. The private board at `index.html` starts with the latest 15 attempts. Expand a case at the bottom to compare earlier versions, or open **Time on this pass** for active stage times. `review.json` contains the per-attempt evidence and aggregate counts. The optional `numbers.json` limits the export to fixed aliases, predefined outcomes and measurements. Keep the private board and source captures off Git.

For each fit, keep `Binds/Local/<id>/landmarks.jpg` with the portrait to review the joints from three angles. The movement sheet shows five samples from each recorded hammer swing. The highlighted sample is frame 26 at the impact cue, before Unreal adjusts to the ground, body and impact plane.

The Unreal tests launch the existing editor without rendering or rebuilding. The sweep checks weighted vertices at six sample rates. The [reader fixtures](../Proof/Validation/Timing/GPU/CrawlerPackets.json) check the loader independently of character quality. They include the original six-foot mesh, two valid four-foot variants and ten malformed packets. The harness checks the game's own verdict and weapon rows in the CSV because an editor process can return success after a failed game check.

The gameplay test uses a separate temporary skin profile and derived data directory. It measures five guns across eight movement scenarios at 24, 30, 45, 60, 90 and 120 Hz, giving 177,120 gameplay frames per skin. The hammer check measures 12 hits on each of six surfaces, both at the impact cue and at the first gameplay tick. It samples the full weighted mesh at 4,326 poses. Contact errors, solid intersections and estimates at the outer rim are reported separately. Gaps between vertices can hide a triangle crossing. Review flagged poses before release.

A fresh [front hoof comparison](../Proof/Validation/Timing/GPU/HoofContact.json) uses a giraffe with a narrow neck and straight legs. The forehoof could turn almost 173° in one drive step. A time-based cap on its rotation lowered the worst joint step to 55.66°. None of the 240 combinations became worse. The 95th-percentile planted-foot miss stayed at 0.0079 cm. The same build passed all 1,920 combinations across the six bundled quadrupeds, this synthetic giraffe and a synthetic bulldog, totaling 1,416,960 frames. Each comparison requires the original actor bytes.

```sh
.venv/bin/python -B -I Tools/SkinQA/hooves.py "$ROOT"
.venv/bin/python -B -I Tools/SkinQA/combat.py "$ROOT" giraffe --suffix neck --mode drive
.venv/bin/python -B -I Tools/SkinQA/hooves.py "$ROOT" --pair "$DRIVE_BEFORE" "$DRIVE_AFTER"
```

Use the same private editor with the [biped test](../Proof/Validation/Timing/GPU/BipedGrip.json) to check gun swaps, ledge pulls and steering. The 15 shipped bipeds completed 450 swap sequences and 20,895 ledge and steering frames. Their maximum palm gap on the wall was 0.67 cm. The wizard's largest swap step fell from 91.69° to 68.50° with a slightly longer blend. Its worst ledge grip gap fell from 3.02 to 1.69 cm. Steering kept both palms on the wheel. The comparison accepts two drive captures from `combat.py` and two surface captures from `exercise.py`, all with the same package.

```sh
.venv/bin/python -B -I Tools/SkinQA/bipeds.py "$ROOT"
.venv/bin/python -B -I Tools/SkinQA/bipeds.py "$ROOT" --compare wizard drape "$DRIVE_BEFORE" "$DRIVE_AFTER" "$GRIP_BEFORE" "$GRIP_AFTER"
```

The first snake had a broken tail and missed two of 72 hammer contacts on a wall. Use `combat.py "$ROOT" snake --diagnose` only for an isolated measurement on this rejected package. The package remains held. Its [worst contact gap](../Proof/Validation/Timing/GPU/MountedContact.json) fell from 4.33 cm to 0.12 cm on the identical mesh. A small rotation around the tool mount brings the bell to the wall, subject to the normal floor and body checks. The 19 bundled characters with tool mounts passed all 1,368 strikes.

A separate [snake with an intact tail](../Proof/Validation/Timing/GPU/SerpentContact.json) missed three times when it had to reach down to the wall. At the impact cue the maximum gap was 24.54 cm. A bounded correction to the moving mount and reach reduced this to 0.09 cm. The largest first-tick gap dropped from 23.74 to 0.11 cm. The tip moved differently at 205 of 4,326 poses. Its maximum step remained 39.23 cm. Both versions used the same animation files. The verified broad phase matched the ordinary contact results on this snake and all 19 shipped mounts.

The mantis hit all 72 targets yet passed the hammer through its right claw just before one impact. Its four walking feet and two raised arms need earlier steering on the approach to a long downward swing. On the same package the minimum bell clearance changed from 1.05 cm inside the claw to 4.41 cm clear across all 4,326 poses. The trim cleared by at least 0.45 cm. The maximum movement of the hammer tip between consecutive samples went from 42.50 to 43.90 cm. The final mount speed cap, floor and slope constraints stayed in force.

For a mounted-tool change, run these checks on the same package before and after rebuilding the editor. Save the private run tags as `BEFORE` and `AFTER`. The comparison verifies the package digest, six targets, clocks and tool settings. It counts altered hammer paths and measures the largest tip change. The optional collision audit uses the editor to compare the quick patch test with an exhaustive search of the selected sites. The separate 60 Hz contact audit checks every weighted vertex.

```sh
.venv/bin/python -B -I Tools/SkinQA/combat.py "$ROOT" mantis --suffix fold --mode hammer --verify-hull
.venv/bin/python -B -I Tools/SkinQA/mounted.py "$ROOT" --compare mantis "$BEFORE" "$AFTER"
.venv/bin/python -B -I Tools/SkinQA/mounted.py "$ROOT" --verify-hull
```

### Looking for moving eye obstructions

For actors with independent eye controls, sample three distinct frames from each of the 51 decoded movements. The probes target whole-body movement, head turning relative to the neck and a joint passing close to an eye's line of sight. Keep both eyelids fully open and compare the actual eye surfaces to the deformed body. This detects body occlusion and gaps. Painted eyes, blinks, pupils and weapon occlusion require separate inspection.

```sh
.venv/bin/python -B -I Tools/SkinQA/test_face_motion.py
.venv/bin/python -B -I Tools/SkinQA/face_motion.py "$ROOT" wizard --stills
.venv/bin/python -B -I Tools/SkinQA/face_motion.py "$ROOT" --numbers > "$ROOT/eye-motion.jsonl"
```

The `--stills` option writes three head-relative views of each flagged pose below `eye-motion/` in the private study folder. It hides carried equipment so the body alone can be checked. If less than half of either aperture is visible, or more than half sits far ahead of the face, rescan the entire affected track. Count a loop across its boundary only once. In the wizard's SMG clip, a raised glove passes in front of one eye in the face-aligned view. The other stays visible throughout all 248 frames. This differs from a missing socket in the rest pose.

### Checking seams and isolated stretches

The release audit samples up to 11,000 edges and 21 frames per movement. To find rarer spikes offline, decode every frame of the 51 main actions and apply the game's 32-bit skin weights. The optional check matches vertices with exactly equal rest positions and refuses to merge them if their weights or active joints differ. This catches UV splits that could open when the joints move. An authored pair of lip rims may share a rest position. The checker keeps their vertices separate after measuring proximity to both mouth joints and confirming that only face joints influence them.

```sh
.venv/bin/python -B -I Tools/SkinQA/test_edge_peaks.py
.venv/bin/python -B -I Tools/SkinQA/edge_peaks.py "$ROOT" \
  --compare fridge shell --compare fridge frame --compare wizard drape --compare penguin visor \
  --compare centaur gauntlet \
  --numbers > "$ROOT/surface-frames.json"
.venv/bin/python -B -I Tools/SkinQA/edge_peaks.py "$ROOT" fridge --compare fridge frame
```

For each distinct edge, measure the largest positive change from its resting length in centimeters. The 5% and 10% counts compare this change with the largest axis of the actor’s bounding box. They help identify frames to inspect. A deliberate cloth fold, a hinge or a stretched leg can also produce a large measurement. The tool keeps these numbers separate from release policy and does not measure transitions between actions, hardware interpolation, held tools or texture quality.

The early cabinet export had 153 edges above the 5% mark. The next version had 91. The final cabinet had none. Its largest stretch dropped from 16.71 cm to 5.88 cm. Three controls on the wizard, bulldog and cabinet gave the same worst frame and peak length to the nearest millimeter using either double or single precision for the decoded weights.

## Learning from a failed fit

Run `python3 -IB - jobs --since 76 < Tools/SkinQA/rig_outcomes.py` from a checkout on Sabin, with the absolute production jobs directory in place of `jobs` when needed. The report reads acknowledged records, groups them by revision and skeleton, and excludes unsettled and declined requests. The same issue on three candidate meshes counts once for that skin. Rejected correction attempts are counted individually. Only the selected mesh receives credit for a successful local repair. Older workers may have recorded only the stage. Missing history means unknown.

1. Identify the first failed check and the last verified artifact. A repeated failure on different sculpts needs a local test before another expensive attempt. Preserve a small fixed code in the receipt. Keep footage and reference art under the existing three-skin policy.
2. Reproduce the fault on a private copy and keep an unchanged control and an intentionally unsupported case. Isolate the correction, recheck motion, and compare the final game model at playing distance and close up.
3. Count a delivery only after the normal game export, network upload and server acknowledgement. Check `with_refit_ready`, `refit_failed`, `swing_ready`, `swing_failed` and `after_rejected_sculpt_ready` separately. Track unresolved blockers and keep the existing acceptance limits. Compare like skeletons and versions as the sample grows.

Run the same report with `--since 89` to measure the repair loop. `repairs.sent_to_astra` divides reviewed requests by eligible requests. `repairs.failed_after_astra` uses only reviewed requests as its denominator. `repairs.failed_overall` divides unresolved requests by all eligible requests. Each entry includes the raw count and denominator. A missing rate means that no eligible observations exist for that fraction. Group by worker revision before comparing two policies. Historical jobs with no review receipt cannot demonstrate the reliability of the new worker.

Check `technical_failures` as well. This includes acknowledged technical failures with incomplete planner history. `by_first_obstacle` separates the issue that triggered the repair loop from the final rejection. `refit_tried` records proposals. A new assignment from the original mesh supersedes earlier corrections, so only the installed method receives credit in `refit_ready`.

The `replays` counts show what happened to requeued originals. The separate `latest_replays` report applies the version filter to the latest acknowledged retry, even when the original request used an older worker. Cancellations, refusals and pending retries stay outside its technical rates. A replay replaces the previous retry in this view. It never replaces the first attempt.

When the helper fails, compare `job.log` with `launcher.log` before blaming a fit. They must be distinct files. For a memory failure, check the master face count, the reported vertex count after CPU clustering and the axis extents before paying for new source art. A geometry-only checkpoint does not carry the voxel material field. If that field was lost, reuse the verified drawing and seed to rerun the sculpt, then check the texture bake and normal fit probes.

### Repairing a binding before cameras

A failed local fit can try a small correction before another sculpt. Coincident vertices at a texture seam take the assignment best supported by adjacent faces. A weak palm, toe or paw can borrow support from its own parent if the mesh has a distinct extremity. A trial runs on disposable files. The ordinary eight extreme poses and eight new poses at different times both read back the proposed weights before installation. An unsupported head, a missing limb or an invalid skeleton stays on the alternate-sculpt path. Final review always runs without repair.

Revision 87 adds a second chance for broad bipeds whose first local fit failed only the stretch test. When relaxing edge tension fails, the worker reopens the original surface. It checks that it can separate both hands and the lower trunk before changing how the crown and belt follow the body. The worst edge across all 16 poses must improve and stay below 12. A later motion transfer cannot invoke this fallback.

On one reconstructed failure the original worst edge stretched to 41.76 times its rest length. After correction the worst edge in 240 additional poses was 7.07, the largest 99th percentile was 2.15 and the seam gap stayed at zero. The correction and its first 16 checks took 2 seconds on Sabin. The mesh, textures and skeleton were unchanged. This measures the binding stage alone.

Run `python -B Tools/SkinQA/refit_replay.py /path/to/bind ...` in the geometry environment. [The original two-body test](../Proof/Validation/Timing/GPU/BindingRecovery.json) exercised seven successful repairs. A later comparison used 20 retained bindings with 104 trials per version. Revisions 86 and 87 agreed on all of them. All 20 good inputs were untouched, 47 errors were repaired, 36 unsupported cases stayed rejected and one perturbation remained within limits. These controlled results do not predict a production success rate.

### Checking a smaller weight correction and the first camera hold

Run these in the geometry environment with the paths to the synthetic study folders in a stable order. Each command uses the first example of a rest skeleton. Only fixtures named by the study manifest are eligible. The scripts leave the input binds intact.

```sh
python -IB Tools/SkinQA/bounded_replay.py "$STUDY" "$JOURNAL" "$EXTRA"
python -IB Tools/SkinQA/reference_contacts.py "$STUDY" "$JOURNAL" "$EXTRA"
```

[Bounded weights](../Proof/Validation/Timing/GPU/BoundedWeights.json) counts the first accepted route once per bind. The final reduced step is available only for a biped whose full proposal exceeded its movement budget before the off-phase check and whose sole failure was stretch. It cannot run during transfer or use the holdout to adjust the weights. The replay verifies every changed vertex's rotation bound. It adds 36 garment and 192 seeded movement probes, then repeats with byte weights.

[Camera holds](../Proof/Validation/Timing/GPU/ReferenceContacts.json) separates the real reference from two extra poses. The marker at the centre of the palm and the closest point on the posed fingers are different tests. Read the counts for both. The final group contains only the original binds that cleared both phases without repair. To test the entire finished recording, run the [packed grip audit](../Tools/SkinQA/packed_grips.py).

### When one garment spans two legs

For bipeds with a rejected stretch check, [the hem fitter](../Tools/Forge/hem_fit.py) runs only before recording, after the local corrections. The candidate needs continuous fabric across four horizontal slices, two grounded shoes and a palm clear of each sleeve. A garment in the prompt is insufficient. We only install weights after a fresh read passes the normal and shifted tests and the peak edge ratio improves to under 12. A valid binding always wins. See [the replay](../Proof/Validation/Timing/GPU/HemRecovery.json).

Run `python -B Tools/SkinQA/hem_replay.py "$BIND_A" "$BIND_B"` in the geometry environment. Both inputs must be original bind folders containing `rig.json` and `surface.npz`. It copies each pair to scratch and measures movement before and after a repair. Check the lowest percentile too. On the first sculpt it fell from 0.46 to 0.39, so the tighter folds still need review on the recorded clips. The [synthetic tests](../Tools/Forge/test_hem_fit.py) require no saved inputs or video.

## Checking downed motion on shipped skins

Start with the actual exported bytes. Use a directory containing only the exports being audited. For a live inventory, save the distinct ready bundle hashes as a private JSON array and pass `--manifest /path/to/hashes.json` to `skin.py`. It rejects empty, stale or incomplete inventories before reporting coverage. It needs no prompts, source images or videos.

```sh
python3 -B Tools/Recovery/test_skin.py
python3 -B Tools/Recovery/skin.py Content/Wardrobe
"$CLIENT" -NullRHI -NoSound -unattended -installed -NightSandbox -NightCheck -NightKnockdowns -NightSweepHz -NightOut=knock
```

Use a Development client. The second command groups distinct exports by family and checks the non-looping `down` take. It rejects empty, stationary or corrupt motion, including a sign flip of the same quaternion and movement confined to the face or hidden weapon. A malformed file stops the audit for separate review. The engine exercise checks knockdown, movement while downed and the return to the standing pose at 24, 30, 45, 60, 90 and 120 Hz. Its detailed CSV stays under the private user directory. Use `-NightCast=` with plus-separated test keys for a subset.

All 40 bundled and 21 published player exports in the December 29 audit contained 81-frame, 1.35-second takes. The client sampled 137,616 frames and all 61 returned to their expected poses. A legacy hover rig had a jaw after the 14 body joints. The loader now counts known expression joints at the end separately when they are direct children of the head. Copies with an unknown extra joint or an incorrect jaw parent both failed in the native client. No new video was needed.

### Full crawl and revive
Use the **Travel → Down & revive** rehearsal to include the entire five-second assist. The sweep compares every rig to its own standing control after recovery and checks the equipped weapon, floor contact, head speed, root motion and joint speeds. Set pitch and roll in degrees. The combined slope must be walkable, up to 46°. Use a separate private user directory for each capture.

```sh
python3 -B Tools/Recovery/test_check_recovery.py
"$CLIENT" -NullRHI -NoSound -unattended -installed -NightSandbox -NightCheck \
  -NightKnockdowns -NightRecovery -NightSweepHz -NightKnockPitch=0 -NightKnockRoll=46 \
  -NightOut=bank -UserDir="$PROFILE/"
python3 -B Tools/Recovery/check_recovery.py "$PROFILE/Saved/bank.csv" --skins 40
```

With a single `-NightHz=60` in place of `-NightSweepHz`, pass `--hz 60` to the report. Check all six rates on the flat and at the two extreme side slopes. A rigorous release test also runs the intermediate slopes in the [reference results](../Proof/Validation/Timing/GPU/Recovery.json). The original down animation supplies the collapse. Keeping the resting body aligned to the slope lets knees, arms and tentacles move without lifting a long torso. Floating bodies rock in time with their normal gait.

The December 29 recovery pass sampled 957,720 frames across the bundled cast and 78,372 frames from 21 live player exports. The largest root movement after settling, normalized to 60 Hz, was 4.11 cm or less on the bundled tests and 6.79 cm or less on the player tests. All weapons returned. The final difference from control rounded to zero. These are controlled plane tests. The [online drill](Online.md#multiplayer-verification) also interrupts an assist before trying again. The motion sweep does not measure crawling over uneven surfaces.

For a visual comparison, run the following command from the repository root on the Mac with a Development executable, Chrome, Playwright, FFmpeg and FFprobe. Use a new working directory for every capture. The [22-second preview](../Proof/DownAndRevive.mp4) includes eight bundled skins. Keep the raw frames in the private working directory.

```sh
python3 -B Tools/Recovery/reel.py Saved/RehearsalA --app "$CLIENT" --out Proof/DownAndRevive.mp4
```

## Replaying missing hammer observations

Run `python -B Tools/SkinQA/hammer_replay.py /path/to/settled/job` on Sabin with the Forge environment before the source footage expires. The test copies the necessary inputs into a temporary directory and checks the original 61-sample packet byte for byte. It then hides the side marker, hides both markers, and finally supplies two stationary, clearly visible markers. It leaves the job, export and clearance receipts alone.

[Three approved recordings](../Proof/Validation/Timing/GPU/HammerRecovery.json) reproduced all six contacts exactly with normal tracking. With the profile hidden, the front view recovered four contacts within two frames. One floating body had insufficient evidence. With both markers hidden, the two wrists of the biped recovered both contacts within one frame. Neither floating body passed without a visible tool. All three stationary controls were rejected. These are controlled losses of evidence in good recordings. We still need live attempts to measure the success rate on new requests.

After a real failure, inspect `swing_checks` in the job state. An `arc` failure means the recording lacked a confirmed lift and strike. The existing two retakes first isolate the hammer above the silhouette, then request a single deliberate hit. Other failures retain their own grip, clearance and motion checks. Review the final `swing_source` and `swing_attempts` along with the export receipt. Never turn an unobserved hit into a default animation.

### Check the hand on both sides of packing

A measured `slip` on a right-handed swing permits one closer grip on the same observations. It preserves the recorded arc. The exported hand must touch in every frame with at most 2.5 mm of positive gap and at most 14.5 mm of penetration. The check divides the shaft into twelve sectors. Contact needs at least two sectors every frame and four on average. The deep-overlap fraction must stay at or below 4%. The other hand stays clear. The same gate runs after reading the game packet. Missing or invalid measurements fail closed.

Run `python -B -m unittest test_drape test_hammer_solo test_review` in `Tools/Forge` with the geometry environment. The [separate replay](../Proof/Validation/Timing/GPU/HandRecovery.json) includes a case where the hammer cleared but firearm handling still blocked release. Inspect the upper arm pivots before spending another film on a character whose hands miss multiple weapons.

## How to read failures

| Check | Evidence and action |
|---|---|
| Wrong limbs | Compare the selected concept, rig family, pad count and raised pair. Hold filming if a requested count is wrong. |
| Detached body | Compare large separated sections of the actual mesh with the design. The original snake had 14% of its surface across a 20.87 cm gap. The serpent fitter now rejects that shape before filming. Packed packages have an independent check. |
| Missing eyes | Check the portrait against the sketch. Look at the socket reason, depth coverage and damaged head seams. A failed contour can try another measured angle before filming. A severely torn floating creature can reuse the existing bounded sculpt attempts. |
| Elbow snap | Compare the original tracking with the fitted shoulder and elbow. A wide sleeve can force a sudden swivel around the gunstock. The second solve limits turns on both arms, measures the loop seam and still requires hand contact and clearance. |
| Damaged motion | Read the exact track, joint, side and units in the quality report. Warnings warrant inspection. A blocker prevents export. An intentionally released hand during a reload is handled separately. |
| Interrupted motion | Preserve the camera and detection artifacts. The reader and full-motion checkpoints bind the actor to their source hashes. A broken pose solve can be rebuilt from valid detections without another camera call. |
| Broken packaging | Check the digest, portrait, actor, all 51 tracks and packed eye controls. A missing or stale quality report fails the current revision. Run the native check on the actual package. |

The [release tests](../Tools/Forge/production_quality.py) cover 51 clips, including 31 armed clips. For walking characters all 12 locomotion and carry clips must have measurements for every foot. The review includes edge distortion, seam continuity, forward kinematics, extreme joint speed, ground contacts, clearance and calibrated grip measurements. High acceleration is a warning because it can accompany an intentional impact.

## Replaying a completed camera slate

An independently filmed take can remain valid even if the final review is interrupted. The current worker saves the surface receipt only after the final hammer pass, because the guard can legitimately adjust the forearm weights. It checks the selected swing against the new surface and matches the original skeleton, anchors and motion receipt before saving. If the process stops before saving, the next attempt starts from the fixed anchors. Once the receipt exists the recut can replace derived poses without feeding them back into the surface fit. A changed receipt or bind halts the run.

The synthetic CPU comparison needs a fresh private output directory on the study volume. It takes a shared lock on the source, verifies the selected packages and every movie and exits on demand from either player lane. No paid provider, GPU process, camera or queue submission is involved. Reuse an output directory for different actors only. Repeat the first command for each selected actor, changing the prompt label and slot. The second uses a separate directory to interrupt the actual appliance repair after the guard writes the new weights and again after it has replaced the derived clips.

```sh
nice -n 19 "$PY" -I -B -u "$FORGE/Tools/SkinQA/finish_sweep.py" fridge \
  --source "$STUDY/cases/fridgechecked" --output "$CHECKS"
nice -n 19 "$PY" -I -B -u "$FORGE/Tools/SkinQA/finish_sweep.py" fridge \
  --source "$STUDY/cases/fridgechecked" --output "$INTERRUPTED" --interrupt
.venv/bin/python -I -B Tools/SkinQA/finish_compare.py "$ROOT" "$CHECKS" --interrupted "$INTERRUPTED"
```

Two early subjects predate per-cue hashes. The comparison validates the original receipt and independently checks each fitted movie before and after finishing. Three early recuts predate surface receipts. The comparison verifies their parent recordings and starts from the exact pre-recut copy. Applying another round to their derived poses can create a false failure. Existing selected packages and all historical receipts stay unchanged. The comparison reports timing for diagnostic purposes only. CPU scheduling, overlap with other private checks and machine load differ across these runs.

The [bulldog carry replay](../Proof/Validation/Timing/GPU/BulldogPaw.json) separately tests two bind surfaces and two swing filters on one recorded 64-frame SMG stride. At 134.42 samples per second, raising the smoothing scale from 1.79 to 3.20 samples changes the airborne paw by up to 8.26 cm. Swapping the two bind surfaces alone left every joint position unchanged. The ten planted samples match exactly. At touchdown, peak acceleration over the preceding quarter stride fell from 12.68 to 8.61 cm per 60 Hz step squared. Views from the side and front quarter confirmed less backward curling just before landing. Both fits reproduce their decoded game poses within 0.013 cm.

Use the two original private directories containing the bind and the `carry_smg` recording. On the Mac, a reduced copy of the recording needs `assets`, `Binds`, `request.json`, `spec.json`, `binding.json`, `tracking.json`, and the corresponding cue, movie, references, fitted clip and cut. All derived work goes to temporary storage.

```sh
.venv/bin/python -I -B Tools/SkinQA/paw_replay.py \
  "$ROOT/cases/bulldog" "$CHECKS/cases/bulldog" "$ORIGINAL_RECORDING" "$REPLAY_BIND"
```

### Do fixed cameras help a walking bug?

A reader can fit two very different strides to two perfectly plausible camera views. Compare the same action with three directions. Keep the original, lock both cameras, then lock the cameras and ask for a return to the opening pose. Only the seven looping actions get a return frame. The [study](../Tools/SkinQA/crawler_lens.py) holds the sculpt, view, props, reader, actor, action and seed constant. It uses the original six-legged and eight-legged trial sculpts without pincers. A digest check rejects a substitute.

On Sabin, point `PIN` at the installed revision 109 worker beside `trials/bugs01`. Set `TOOLS` to the absolute path of this checkout's `Tools/SkinQA`, `PY` to its tracking interpreter and `ROOT` to a private directory outside the worker and player jobs. Omit `--run` to prepare only the references and scripts. Captures run locally and yield to player requests.

```sh
set -eu
umask 077
for fixture in velvet scarab
do
    "$PY" -IBu "$TOOLS/crawler_lens.py" "$fixture" --forge "$PIN" --root "$ROOT" --run
done
for fixture in velvet scarab
do
    "$PY" -IBu "$TOOLS/crawler_lens.py" "$fixture" --forge "$PIN" --root "$ROOT" --confirm --run
done
"$PY" -IB "$TOOLS/lens_report.py" --root "$ROOT" --confirm
```

Each pass films 31 takes per animal. The first uses two sampling steps. The second uses the four steps of the free queue, checks every first-pass movie and reuses the exact reader. The [report](../Tools/SkinQA/lens_report.py) counts both fixes and regressions. It checks foot lift and sweep **before** foot planting, so a plausible edited stride cannot hide a stationary recording. Judge the four-step results per subject before changing any camera directions. These are matched takes on two test rigs. They cannot estimate the failure rate for new players.

The [measurements](../Proof/Validation/Timing/GPU/CrawlerLens.json) show the trap. At four steps a camera lock reduced clipped frames from 120 to 30 out of 2,976. Three takes cleared the checks and three previously good takes failed. Adding the return frame cut frames with missing foot observations from 114 to 20 but increased clipping from 30 to 63. Keep the original when it works.

We then tried [selective retakes](../Tools/SkinQA/lens_rescue.py) using fresh seeds on the same two bodies. Each of the three repeats per body starts with seven movements. Rank the weak original takes using only their initial measurements, retry at most two with locked cameras, and hold the seed constant for each pair. Accept a replacement only if it passes the same checks, has two or more footfalls and stays within the per-view and weighted error limits. Preserve the first take otherwise.

```sh
for fixture in velvet scarab
do
    "$PY" -IBu "$TOOLS/lens_rescue.py" "$fixture" --forge "$PIN" --root "$ROOT" --run
done
"$PY" -IB "$TOOLS/lens_rescue.py" --root "$ROOT" --report
```

| Four-step footage | Passed first | Retried | Passed after selection |
|---|---:|---:|---:|
| Eight walking feet | 14 of 21 | 6 | 17 of 21 |
| Six walking feet | 11 of 21 | 6 | 16 of 21 |
| Both | 25 of 42 | 12 | 33 of 42 |
| Run and left strafe, held out from the first study | 9 of 12 | 3 | 11 of 12 |

The last row is a subset of the total. Sprint accounted for five of the eight improvements. Three walks still missed the checks. No passing clip could regress under this rule because it never enters the retake list. The trial tests selection before publishing. A final skin still needs a usable rig, contacts, weapon alignment and gameplay checks.

### Keep the runner inside both cameras

Five of the sprint retakes in the previous experiment worked. Could that direction replace the first sprint, without filming twice? We froze the pass criteria and paired seeds in [the sprint study](../Tools/SkinQA/lens_sprint.py), then filmed 12 fresh pairs on each of two original bodies. Every pair used the same pose, seed, tracker and four-step local H3 recipe. Recording order flipped on each pair. We scored every take, even when both versions missed.

[Watch the first pair from each body](../Proof/Validation/Timing/GPU/CrawlerSprint.mp4) or read the [aggregate receipts](../Proof/Validation/Timing/GPU/CrawlerSprint.json). The screen checks the unedited film and the solved stride. It requires at least two foot contacts. The tracker measures an edge event when coloured markers reach the narrow strip beside the frame or divider. Lower cycle error means a cleaner repeat. Our limit is 0.37.

| Rig and direction | Sprints passing | Edge frames of 1,488 | Median cycle error | Median weighted error |
|---|---:|---:|---:|---:|
| Beetle, original | 0 of 12 | 308 | 0.187 | 5.32 px |
| Beetle, fixed cameras | 12 of 12 | 0 | 0.017 | 3.30 px |
| Spider, original | 0 of 12 | 110 | 0.628 | 5.30 px |
| Spider, fixed cameras | 12 of 12 | 0 | 0.042 | 3.30 px |

The old prompt asked for a strong forward lean and fast acceleration. The revised prompt directs the actor to sprint in place, keep the torso over the mark and lift and sweep each foot. Both views keep the same framing. We changed the action and the camera cues together, so we cannot attribute the gain to either one alone.

Forge 130 uses this direction on the first free four-step sprint for six and eight walking feet without pincers. This replaces a single prompt in the existing shot list. Every other action and all retakes keep their original directions. Rapid has its own camera recipe. This is a clip test across two rigs. It cannot estimate the success rate of new skins, even on the same body type.

To reproduce the comparison use the same pinned fixtures, readers and initial retake study above. Keep both the original and fixed camera takes. The reel uses only the first paired seed, checks the hashes of its four source files and renders each loop twice. It requires FFmpeg, ImageMagick and the fonts in Content/Type.

```sh
for fixture in velvet scarab
do
    "$PY" -IBu "$TOOLS/lens_sprint.py" "$fixture" --forge "$PIN" --root "$ROOT" --run
done
"$PY" -IB "$TOOLS/lens_sprint.py" --root "$ROOT" --report
"$PY" -IB "$TOOLS/sprint_reel.py" --root "$ROOT" --out "$ROOT/sprint-film"
```

## Timing

The report separates elapsed stage time from time spent waiting for a player, a GPU lock or an operator between phases. `camera20_s` substitutes a hypothetical 20-second camera wave overlapping sample preparation and tracking model training, preserving the measured costs of the remaining stages on Sabin. It includes later retake work. It excludes queueing, delivery and game loading. Replays count separately. Joining them to original drawing and sculpt times requires matching receipts, seeds, and the selected asset. When a later sculpt succeeds every replayed mesh attempt counts.

The additional `paired_camera20_s` scenario prices each dependent correction round at 20 seconds. In a given round the body and hammer cameras run together, matching the rapid worker's scheduling. The estimate subtracts only confirmed time between consecutive local camera ticks. It keeps all measured tracking and validation work. For a wider portrait take, keep the local camera log. The report checks the actor, frame size, clock times, take count and duration against the stage interval. It replaces only the confirmed render time and leaves the optical fitting in place. Interrupted or ambiguous camera intervals do not get a paired estimate. The board labels combinations of distinct runs as joined estimates. These projections use local tracker timings and can't establish a measured fal turnaround or B300 throughput.

The selected budget in `numbers.json` uses one estimate per latest accepted case with complete timing. It separates fresh, refitted and recut actors and reports how many cases cannot meet the target by speeding up just one group of stages. `required_for_all` is the largest minimum throughput factor among those cases. It is absent as a practical target if any case is unreachable. For an appliance with a post-pack edge review, `shell` reports separate quantized movement checks and keeps earlier pre-pack alerts in `warnings`.

### The ten-minute target

For each accepted actor with all intervals measured, `numbers.json` includes a [timing budget](../Tools/SkinQA/production_budget.py). The arithmetic on a complete run is

```
before_camera_s    = sketch + mesh + rig
initial_wave_s     = max(20, sample preparation + reader training)
corrections_s      = 20 × dependent retake rounds
review_to_export_s = tracking − measured retake filming + finish + export
```

These four parts add up to the paired projection. Each multiplier is the smallest modeled throughput gain in hundredths that would bring their sum below 600 seconds. `reader_only_x` changes training alone. `concept_mesh_reader_x` also accelerates the drawing and sculpt. `all_nonfilm_x` changes everything except the camera waves. `null` means the remaining fixed work already consumes the budget. `reader_only_floor_s` shows the optimistic lower bound with instantaneous training. The calculation retains repeat sculpts, failed-fit costs included in the measured run, camera selection and the extra motion solves. A recut subtracts the prior finish before adding its replacement. Compare fresh and joined estimates separately, paying attention to which loader revision produced each interval.

Free workers can leave an idle H3 camera loaded for a correction when at least 26,500 MiB remain free before tracking. A waiting priority job gets the reservation back at the stage boundary. If available memory falls below 16,384 MiB during the reader pass, the worker releases the camera and keeps its lock until the solver closes. A forced release or a camera restart affects latency only. Failed attempts count toward active time, with the pause for operator repairs recorded separately.

### Comparing different loader revisions

The current schedule estimate starts from each selected actor's paired camera projection. It preserves each original mesh, failed attempts up to the selected one, fitted motions, measured solves and later retake rounds. A private drawing receipt ties the cold source to the pinned Forge in its test log. The original and repeated build manifests identify each sculpt that already used the faster loader.

1. Apply the [41.932 s measured startup difference](../Proof/Validation/Timing/GPU/Sketch071.json) once to each text-only drawing stage on the older loader. Remove the recorded time after pass two only when the provisional biped reader actually failed and the replacement rule would have switched schedules. Keep the full fallback, sample preparation and the 20 s camera minimum.
2. Show this projection separately from a pair of sensitivity tests using the [two CPU flow loader comparisons](../Proof/Validation/Timing/GPU/SculptLoad072.json). For each old sculpt only, subtract up to 40.5127 s or 48.083 s. Stop at 65.149 s, the wall time of one direct GPU replay. A faster existing attempt gets zero adjustment. These CPU tests cannot establish a saving on each GPU job.
3. Keep the cold bulldog comparison separate. The same written request took 398.71 s from drawing through rigging in the first run and 242.16 s in the later one. The selected drawing, mesh and binding all changed.

On Sabin, `LOG_ROOT` holds just this study's logs. Retain the output privately. For the second command, use the assembled synthetic receipts at `ROOT`, including the separate `bulldogstopwatch` fit and the private loader witness. Use `--partial` only for an in-progress comparison.

```sh
"$PY" -I -B "$FORGE/Tools/SkinQA/current_schedule.py" "$STUDY" --capture "$LOG_ROOT" > "$STUDY/loader-witness.json"
.venv/bin/python -I -B Tools/SkinQA/current_schedule.py "$ROOT" --receipts "$ROOT/loader-witness.json"
```

For [two paired replays](../Proof/Validation/Timing/GPU/BulldogOverlap.json) of the same bulldog, solving the body, eyes and facial features concurrently reduced the median tracking stage from 43.63 s to 29.09 s. All 51 cuts, 386,334 position values, 1,159,002 rotation entries and 496 expression samples were identical in each pair. This saved 14.54 s on this stage alone. To repeat on the private study volume, use a completed four-portrait case without camera retries.

```sh
nice -n 5 "$PY" -I -B -u "$FORGE/Tools/SkinQA/replay.py" bulldog --root "$STUDY" --source "$STUDY/cases/bulldog" --forge "$FORGE" --pairs 2
```

The rapid worker also splits the final 11 facial actions across two CPU processes for eyelids and another two for facial features. The blink check waits for every file. On [four timed replays](../Proof/Validation/Timing/GPU/BulldogActions.json) of the same 1,364 frames, median CPU wall time went from 20.62 s to 9.49 s. All 55 evidence, control and inspection files matched byte for byte. This is a later step than the initial portrait solve and uses the same recorded actions.

```sh
nice -n 18 "$PY" -I -B -u "$FORGE/Tools/SkinQA/portrait_replay.py" --root "$STUDY" --source "$STUDY/cases/bulldog"
```

### Weapon contact and body audits

The studio can precompute the signed distances for the five current weapons, three moving parts per weapon and each rear housing. A single private directory holds 25 fixed slots shared by releases. Together they occupy about 254 MiB. Only the prewarm command writes grids. Running jobs verify each ordered collision hull, source and library versions, array dimensions and stored bytes before reading a grid. An absent, stale or damaged grid uses the original distance calculation.

The publisher attempts this after its tests. It reserves 25 GiB on the target volume and room for an atomic replacement. Concurrent writers or an abandoned `.warming.pkgrid` leave the previous volumes untouched and skip further warming. A separate test directory on a larger drive is suitable for validation. The following checks compare every grid, independent probes, five archived weapon edits, hand contacts, and every motion audit. No new videos or model training are involved.

```sh
(
export CUDA_VISIBLE_DEVICES=-1 OMP_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1 MKL_NUM_THREADS=1
FIELDS="$STUDY/WeaponFields"
WIZARD="$STUDY/cases/wizardcrease"
"$PY" -B "$FORGE/Tools/Forge/test_contact_fields.py"
"$PY" -B "$FORGE/Tools/Forge/test_sample.py"
"$PY" -B "$FORGE/Tools/Forge/contact_fields.py" --warm "$FIELDS" --reserve-gib 25
"$PY" -I -B "$FORGE/Tools/SkinQA/field_replay.py" "$FIELDS" --wizard "$WIZARD"
"$PY" -I -B "$FORGE/Tools/SkinQA/motion_cost.py" "$WIZARD" --fields "$FIELDS"
)
```

For the motion check, all cuts of an actor use the same unmodified bind surface and deterministic seed. Computing one sample per actor leaves all 51 comparisons intact. A separate packed surface still receives a new sample. The hand and body audits can overlap, so their isolated time savings cannot simply be added.

[Measured replays](../Proof/Validation/Timing/GPU/WeaponFields.json) matched all 66,690,280 grid cells, 102,400 probe distances, 230,052 values across eight movement tracks and all hand and deformation reports. The full grid timings were single passes. Each remaining row averages two runs per method in the order original, optimized, optimized, original. All times are CPU seconds of elapsed work on one archived wizard.

| Work | Sabin original | Sabin optimized | Mac original | Mac optimized |
| --- | ---: | ---: | ---: | ---: |
| 25 grip grids | 24.69 | 1.68 | 11.18 | 1.55 |
| Five weapon edits | 35.81 | 28.30 | 32.74 | 26.58 |
| Hand contact in 3,252 frames | 8.10 | 4.66 | 8.45 | 4.54 |
| Surface review of 51 movements | 9.51 | 1.90 | 8.15 | 1.99 |

### Reader transfer across floating bodies

The [soft jellyfish comparison](../Proof/Validation/Timing/GPU/PivotTransfer.json) tried adapting a rigid character's reader with the same 18 landmark channels and a different pivot. Nine passes took 217.85 s. The best front and side errors were 2.49 and 2.77 pixels. The 95th percentile was 8.29 pixels. The targets were 2.25 and 5.0 respectively. The experiment discarded the model without running the independent probe set. Soft floating characters still train their own readers.

```sh
nice -n 15 "$PY" -I -B -u "$FORGE/Tools/SkinQA/pivot_replay.py" --root "$STUDY" --suffix front
```

### Lower resolution during reader training

The [reader comparison](../Proof/Validation/Timing/GPU/ReaderScale.json) changes only the training resolution of the first four passes. The camera still records the same clips. Each candidate uses the same 2,016 paired samples, with 135 validation pairs. A full-precision CPU check covers 192 additional pose pairs, 27 joints and both cameras. Distances are in camera layout pixels.

| Training schedule | Fit time | Probe p95 | Foot p95 | Face p95 |
| --- | ---: | ---: | ---: | ---: |
| Nine passes at 448 | 254.37 s | 9.40 | 7.10 | 6.10 |
| Four at 336, three at 448 | 149.58 s | 9.95 | 7.80 | 6.53 |
| Four at 336, five at 448 | 204.48 s | 9.50 | 7.27 | 6.34 |

The shorter schedules traded away some placement accuracy on this bulldog. None met the early-stop goal. Keep the full-resolution default until more shapes and motion replays support a change. Use a fresh private directory with room for the reference and two candidates.

```sh
nice -n 15 "$PY" -I -B -u "$FORGE/Tools/SkinQA/scale_replay.py" --root "$STUDY" --source "$STUDY/cases/bulldog"
```

### Reader training at full resolution

The [step profile](../Proof/Validation/Timing/GPU/ReaderProfile.json) times the training kernel on the RTX PRO 6000. Twelve measured batches after warm-up, in two orders, gave a median 219 ms per batch with the complete network, 224 ms with channels-last layout, and 154 ms updating the last six feature blocks. This excludes loading, validation, avatar preparation and camera time.

The [nine-pass bulldog trial](../Proof/Validation/Timing/GPU/ReaderLateSix.json) kept every sample at 448. Four normal passes followed by five restricted passes took 214.99 s versus 254.37 s. Across 10,368 independent measurements, p95 increased from 9.40 to 9.52 pixels, foot p95 from 7.10 to 7.16 and face p95 fell from 6.10 to 5.92. Neither training run reached the early-exit goal.

Both [full replays](../Proof/Validation/Timing/GPU/ReaderLateSixMotion.json) passed all 51 tracks using the same 44 movies. Across 128,778 joint positions, median displacement was 0.10 cm and p95 was 0.69 cm. The largest differences rule out switching to this faster schedule without further work. The [source-frame comparison](../Proof/Validation/Timing/GPU/ReaderLateSixPhase.json) covers all six edited tracks with a difference over 5 cm. A right sidestep took its stride from 24.88 frames earlier. The rear left contact shifted by 21.8% of a stride and the pad moved up to 18.56 cm. The walk started within 0.01 frames of the original but its contact moved 13.45% and the pad moved up to 13.76 cm. The waist moved 20.35 cm between matching source frames of a turn before editing. These are differences between fits. They do not measure accuracy against ground truth. Keep the ordinary reader.

Updating just the [last two feature blocks](../Proof/Validation/Timing/GPU/ReaderLateTwo.json) after the first four passes reduced training to 190.14 s. The independent probe p95 went up by 0.236 pixels and the foot p95 by 0.291, both beyond the 0.15 px limit. Validation p95 also rose by 0.143 against a 0.10 px limit. This candidate did not advance to motion replay.

Use the 19-digit trial ID printed by `scale_replay.py`. The second command verifies the reader, training set and probe receipts before solving the original 40 body takes and all 51 exported tracks. It refuses to film any retakes. The separate comparison checks the final joint positions and orientations at matching phases, and lists changes in clip length.

```sh
nice -n 12 "$PY" -I -B -u "$FORGE/Tools/SkinQA/scale_replay.py" --root "$STUDY" --source "$SYNTHETIC_BULLDOG" --layout late_six
nice -n 13 "$PY" -I -B -u "$FORGE/Tools/SkinQA/reader_motion.py" --root "$STUDY" --source "$SYNTHETIC_BULLDOG" --trial "scale-$TRIAL"
"$PY" -I -B "$FORGE/Tools/SkinQA/reader_phase.py" "$STUDY/train-bench/scale-$TRIAL/motion-$REPLAY"
```

A [full-resolution attention comparison](../Proof/Validation/Timing/GPU/ReaderAttention.json) repeated the same 32-image bulldog batch at 448 pixels in both run orders. The default averaged 211.64 ms per step and forced Flash attention took 211.44 ms. The difference was smaller than the variation between runs. cuDNN took 214.00 ms and efficient attention took 242.14 ms. The production choice stays automatic. Reproduce this comparison with `--attention` in [reader_profile.py](../Tools/SkinQA/reader_profile.py) on a new private fixture.

### Repeated reader setup

On Sabin, [three CPU comparisons](../Proof/Validation/Timing/GPU/ReaderStartup.json) produced the same 238 tensors and random state each time. Reusing one interpreter would save about 1.82 s of CPU setup at the median. The [validation batch replay](../Proof/Validation/Timing/GPU/ReaderValidation.json) compared 510 tensors from already rendered views. The two reference schedules kept identical random state and all 18 sample orders. Rebuilding validation batches over nine passes took 5.68 s for 232 biped images and 5.64 s for 270 quadruped images. Keeping the batches resident would require 533 or 620 MiB, and the CPU work can overlap the GPU. Leave both stages unchanged. These CPU-only timings exclude the camera, GPU, training and inference.

```sh
CUDA_VISIBLE_DEVICES=-1 nice -n 19 "$PY" -I -B "$FORGE/Tools/SkinQA/reader_startup.py" "$STUDY"
CUDA_VISIBLE_DEVICES=-1 nice -n 19 "$PY" -I -B "$FORGE/Tools/SkinQA/reader_validation.py" "$STUDY"
```

### Earlier fallback for difficult biped fits

The automatic biped schedule can spend all five short passes on a difficult body before starting over. After two passes, look for the same camera angle with a mean miss at least 60% above the 2.25 px target in both passes. The overall 95th percentile must also be at least 50% beyond 5 px each time. If both conditions hold, drop the provisional weights and run the unchanged full reference training. The switch cannot approve the short reader, a manual short schedule or another body family.

In the [paired appliance rerun](../Proof/Validation/Timing/GPU/ReaderEarlyFallback.json), the unsuccessful short stage took 53.09 s instead of 115.34 s. The worker released the provisional checkpoint. The 62.25 s difference is for that failed stage alone. No later fitting or motion cost is included.

On restart, a verified automatic short miss can go directly to the full policy. This prevents the restarted short policy from discarding an in-progress private reference checkpoint. The two atomic records bind the measured miss to its exact family weights, schedule, code, device, labels, layout, input request, binding and each paired image. They also check each epoch and the selected score. Changed inputs, interrupted writes and unrecognized reports rerun the ordinary selection process. A miss cannot authorize model weights. The full fit and normal tracking receipt are still required.

The chicken's short policy took 50.409 s before handing off to full training. A [CPU-only restart rehearsal](../Proof/Validation/Timing/GPU/ReaderHandoff.json) verified its 3,456 source views and routing in 0.311 s. It reached the full model constructor and stopped there. An altered image or incomplete receipt caused the short fit to start again. This comparison excludes interpreter startup, GPU initialization and training. It measures a recoverable restart cost, with no change to uninterrupted timing projections.

```sh
.venv/bin/python -I -B Tools/SkinQA/reader_retry.py "$ROOT"
CUDA_VISIBLE_DEVICES=-1 nice -n 19 "$PY" -I -B "$FORGE/Tools/SkinQA/reader_handoff.py" "$STUDY"
nice -n 14 "$PY" -I -B -u "$FORGE/Tools/SkinQA/reader_retry.py" "$STUDY" --exercise
```

These estimates are local projections. They cannot establish B300 performance or prove a ten-minute service level. Measure warm and cold runs, provider queue time, the slowest required clip, upload and client import on the intended hardware before quoting delivery times.
