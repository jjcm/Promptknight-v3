# How we put a skeleton in a drawing

[Open the interactive comparison](https://promptknight.fun/rigging) · [Offline version](../Proof/FromPrompt.html) · [Download the skill](https://raw.githubusercontent.com/jjcm/Promptknight-v3/main/Skills/prompt-to-rig.zip) · [Watch the hammer test](../Proof/FromPrompt/grip.mp4)

Our red panda looked fine until it took a step. A patch of tail followed its foot. On the worst frame, one edge of the model stretched to 38 times its original length.

We could have spent another round of generation trying to get a panda with a shorter tail. Instead, we kept the drawing, sculpture, colors, cameras and movement. We changed how the skeleton carried the fur. That experiment gave us a useful rule for making a playable character from a prompt. **Keep the last good result. Make the next attempt answer a specific question.**

The [viewer](../Proof/FromPrompt.html) runs offline from a checkout. Open `Proof/FromPrompt.html` in a browser. Choose **Inspect first fit**, then **Repaired**. Scrub or turn the panda without changing frames. **Stretch** colors each patch by its worst stretch over the clip. The number beside the character follows the current frame. The two are deliberately different so you can find a trouble spot and watch what happens there.

## 1. Let the character tell you where its feet are

PromptKnight takes a description, an image or both. A player can ask for a knight, a corgi, an octopus or a flying quilt. The generator has to make different decisions about the ground in each case. Is a curved limb a tail, a foot or the hand that will carry a tool?

We choose a family of skeletons from the description and visible anatomy. We can then ask the artist for something that will survive reconstruction. A two-legged figure needs daylight between its feet and a gap under each arm. A crab needs to show the walking feet separately from its raised pincers. An octopus needs eight visible tips. A ray needs a clear outline from wingtip to wingtip.

The free worker makes concept images locally. We score the actual cutout before sending it to TRELLIS.2. One white bird had a perfectly good face in the original drawing. The white background mask erased most of its head. Looking only at the original image sent us hunting for an error in the joint fitter.

[The cutout repair](../Tools/Forge/pale_surface.py) measures how much the studio background varies at the border. On a clean sheet it tries a lower color threshold, follows the connected region containing the original subject and checks how much material that would add. It leaves the pixels near the soles alone so a cast shadow cannot join two feet. An implausibly large disagreement rejects that candidate. We show the next vision check the cutout on a contrasting background.

The same principle applies to 3D. A thin web of geometry between a crawler's feet can come from a painted shadow. [The floor test](../Tools/Forge/pad_sheet.py) looks for distinct supports before trimming a sheet. If the evidence could describe a real base, we leave it alone.

### A better rig can still be the wrong character

Imagine two sketches for the same prompt. One shows a folded cloth with little arms and feet. In the second, the cloth drapes over a hovering figure. Both can match the description. If a repair discards the first sketch and starts with the words alone, the player can get a completely different character. Comparing the finished mesh only with the last drawing would miss the switch.

We now separate three kinds of repair. If the motion is wrong, keep the mesh and rework the motion. If the fit is wrong, try binding the same mesh again. If a fresh drawing is necessary, show the artist the original design. An uploaded reference takes priority.

For an eligible free retry, [the worker](../Server/worker/poller.py) checks the original thumbnail against the same request. [The artist](../Tools/Forge/artist.py) sees it when choosing the skeleton, describing the pose and drawing the first views. If neither of the first two views has a usable silhouette, the next seed can try a different pose without the image constraint. We still compare the candidates with the original, looking for the same face, markings, clothing, proportions and limbs. This costs no extra video clips.

There are two separate questions to check after this change. Did the rig pass? Would the player recognize the character? [The tests](../Tools/Forge/test_artist_flow.py) establish which inputs the artist gets. They cannot establish likeness by themselves.

### What if the first answer ends mid-sentence?

One request failed twice before the artist could draw anything. We replayed just the anatomy decision on a CPU. The model wrote 1,016 characters, hit the 232-token limit and stopped with an open JSON object. Retrying the same deterministic call gave us the same failure.

Giving it more space and asking for one sentence got us a complete answer. The sentence lost a requested detail. We then listed the relevant colour and proportion words from a fixed vocabulary and asked the model to keep each on the right part. The answer used **48 tokens** and kept all four attributes. That measured the description. The picture and the finished rig still have to pass their own checks.

The [artist](../Tools/Forge/artist.py) reuses the loaded model for one shorter answer. If that fails too, a reviewed retry can [separate anatomy from visual detail](../Tools/Forge/brief.py). The worker saves which form failed so it can resume at the right step. [Tests](../Tools/Forge/test_casting.py) cover interruptions, conflicting body choices and explicit refusals. A refusal ends the request. A network outage keeps its original request receipt.

We also ran the same [16 invented prompts](../Tools/SkinQA/casting_matrix.py) through all three forms on the local CPU. The cases include a courier, an octopus, an eel, a cricket and a levitating pencil. All three forms chose the intended skeleton for every prompt across seven body types.

| Form | Complete answers | Colour and proportion words kept |
| --- | ---: | ---: |
| Standard | 16 of 16 | 49 of 50 |
| Short with reminders | 16 of 16 | 49 of 50 |
| Separate anatomy and description | 16 of 16 | 50 of 50 |

In the first two forms, the octopus description lost the word “small.” [The counts](../Proof/Validation/Timing/GPU/Casting.json) only check whether the words survived. They can’t tell whether the eyes came out the right colour or whether a synonym conveyed the same size. We kept the two-call version for recovery. It would cost every player an extra model call to use it first.

## 2. Test a cheap pose before buying a film

[Anatomy](../Tools/Forge/anatomy.py) orients the sculpture, locates joints and builds a hierarchy. We give each vertex up to four joint influences. A leg joint should move the trouser leg, a wrist should move the glove, and two vertices split for a texture seam still need to travel together.

A point on a tail can sit a millimeter from the ankle while being a long walk away along the skin. Our first weighting method was fooled by that proximity. [The retry](../Tools/Forge/compact_fit.py) connects matching seam vertices and measures paths along the surface. It uses the result to decide which bone should move the patch. We replay the troublesome poses and then a second set with a different phase. That second pass can catch a fix that only works at one instant.

The panda still swept its tail through the floor on a deep step. [One additional joint](../Tools/Forge/low_tail.py) follows the pelvis with a short lag and lifts the brush when its lowest points approach the ground. We add it after tracking so the cameras can keep the original landmark order. This adds no video request.

### One panda, two fits

The Mac run checked 237,145 edges in each of 37 procedural poses. A separate Linux rebuild checked 237,147. Both measured the same peak values to two decimal places. Both files have the same vertices, triangles, UVs and motion on their 23 shared joints. The repair changes weights and adds a tail joint. The clip is a mobility test. We did not use it as evidence of video tracking.

| Measured on the exported GLB | First fit | Repaired |
| --- | ---: | ---: |
| Worst frame, 99th percentile of edge stretch | 3.63× | 1.41× |
| Worst frame, 99.9th percentile | 9.74× | 2.95× |
| Single worst edge | 38.32× | 5.99× |
| Maximum gap at a coincident seam | 0 cm | 0 cm |

To isolate the extra joint, we also measured the repaired bind immediately before and after applying the lift. The lowest tail point went from **7.83 cm below** the floor to **2.15 cm above**. The worst remaining edge still stretched nearly sixfold. That's a reason to look at the tail in motion, even after the overall distribution passes.

### Two legs under one robe

The bottom of a long robe joins the left and right legs. The first fit treated it like trousers. As the knees moved apart, a few triangles at the centre had to stretch across the entire gap. One edge stretched to 54 times its resting length.

You can catch this before filming. Check for a closed strip of fabric at several heights, two separate shoes, and hands clear of the torso. Spread the pull of the knees across the hem. Narrow that blend at the shoes and belt. Let a sleeve follow the arm while the collar stays with the neck. Each point on the cloth can follow at most four bones. We end one transition before the next begins so a fifth bone never displaces its neighbour.

| Rejected sculpt | Worst edge before | After | 99th percentile after |
| --- | ---: | ---: | ---: |
| A | 31.45× | 4.38× | 2.25× |
| B | 54.27× | 6.28× | 2.80× |

These [36 extra poses per sculpt](../Proof/Validation/Timing/GPU/HemRecovery.json) include running, aiming, crouching and jumping. Both are sculpts of **one design**. Six other meshes failed the clothing test and stayed untouched. We used no new drawing, sculpture or camera time. We still check the finished recordings for folds that pinch when the character crouches.

### Test the gap beside each hand

A hand hanging by a narrow waist can sit well below the point where a wide character's sleeve usually ends. Our old repair used torso width to decide which arm poses it could recognize. On one failed sculpt, the hands were clear of the body but the waist was too narrow for that repair to run.

Now we [check a few horizontal slices through each palm](../Tools/Forge/compact_fit.py). Adjacent slices must show an air gap on both sides. We then follow the connected mesh outward from each hand. This changes the weights without moving the original skeleton. A missing hand, a wing mount or a single stray gap cannot qualify.

On the retained sculpt, the worst pose stretched the 99th percentile edge to 5.22 times its rest length. Rebinding reduced that figure to 2.43. A second set of poses at different times also measured 2.43, below the unchanged 3.25 limit. This result covers the bind. The character still has to pass the weapon and movement checks.

### Why did a refrigerator door move with the hand?

The first rig puts the elbow almost at the wrist. When the character reaches for a shotgun, its hands drag the door and even the bottom of the cabinet along with them. Look at the yellow magnets and the corner beside the boots in the first row. Only the joint positions, weapon hold and skin weights change in the second row.

![First fit above and repaired fit below. The five views show a running pose, a shotgun from three angles and a pistol.](../Proof/Validation/Timing/GPU/CaseSleeves.png)

Try cutting a horizontal slice just below the shoulders. On this shape the part below the cut falls into three connected pieces. The two smaller pieces are the sleeves. A fingertip can sit millimetres from the door while the shortest path **along the surface** runs all the way back up the arm. That difference tells the solver where to stop the door following the forearm. The same cut would fail on a fused hand, so the worker checks connectivity before it moves any joints.

We measured one synthetic sculpt after packing the weights into bytes. On the 228 poses used during development, the worst frame’s 99th percentile fell from 6.44× to 2.56×. Then we tested [384 more pose combinations](../Proof/Validation/Timing/GPU/CaseSleeves.json). That figure fell from 6.36× to 2.50×. The single worst edge still stretched 8.37×, so the solver also checks for local spikes. Neither set opened a seam. All 30 hand contacts across five weapons stayed within the grip limits. These are pre-film checks. They tell us whether to spend time filming the sculpt.

To repeat the comparison, run [case_replay.py](../Tools/SkinQA/case_replay.py) with the archived synthetic bind directory and `--sheet comparison.png`. The program works on a temporary copy, verifies the surface arrays and bone hierarchy, then emits the measurements as JSON.

### How far can a weight change pull the skin?

The first solver sometimes fixes a stretched edge by pulling the sleeve too far from the wrist. We kept seeing two bad options. A full correction moved too much fabric. Taking a fixed fraction of that correction could still drag a point too far when the player lifted the arm.

Our [smaller retry](../Tools/Forge/fit_recovery.py) starts with the original weights. Imagine moving one quarter of a point's weight from a wrist to a palm joint 4 cm from the point. In a half turn the point could swing by 8 cm, so that transfer can move it by up to **2 cm**. For multiple joints, collect the contributions rotating around the same pivot first. Add the lengths of those vectors up the parent chain. That gives a conservative bound for any rotation on this fixed-length skeleton. We reduce the change again on individual points that could move more than 5.5% of the character's height.

We [replayed 71 research rigs](../Proof/Validation/Timing/GPU/BoundedWeights.json) from six designs, including broken early experiments. We left 53 alone. The usual fit saved one. The smaller retry saved a mushroom and a wizard. Fifteen still needed a different approach. In 228 extra poses each, the wizard's worst edge fell from 21.57 times its original length to 11.60 after rounding the weights for the game. Its worst frame at the 99th percentile fell from 4.07 to 3.17. We still inspect that isolated outlier. These are tests of the rig before filming. One player request can produce several rigs.

### Why did a simple humanoid fail after tracking?

A vertex can carry four bone entries even if only two matter. Our fitter sometimes stored joints `[4, 15, 4, 4]` with weights `[0.925, 0.075, 0, 0]`. The player blends those contributions correctly. One cleanup step unpacked the slots by assigning to each joint in turn. The final zero erased the first joint's 92.5% influence. The next step tried to fix the stretch using the wrong starting pose.

In one replay, **8,802 of 67,117 vertices** lost weight this way. We changed [the unpacker](../Tools/Forge/stretch.py) to add contributions with `np.add.at` and reject invalid indices, non-finite values and incorrect totals before looking for nearby influences. [The regression test](../Tools/Forge/test_stretch.py) also shuffles the slots. Reordering the same influences must leave the pose unchanged.

Run `.venv/bin/python -B Tools/SkinQA/bind_slots.py` against the bundled cast. The check compares direct four-slot blending with the expanded weights, repeats the primary joint in all empty slots, then splits one weight across slots and shuffles the order. Across 40 shipped skins and 2,579,372 vertices the maximum absolute difference was below 10⁻¹⁵. This checks the arithmetic. It cannot tell whether the fitted elbow follows the mesh.

We restored the original binding on a copy and replayed the same recordings. The worst frame's 99.9th percentile edge stretch went from **7.61× to 2.82×**. A local stock adjustment on one firing clip completed the repair. All 51 animations passed the final review. This is one recovered request. To measure the impact on the overall success rate, count fresh requests separately from replays.

### Check the pivot, too

On another sculpt the shoulders were 93.5 cm apart, while each arm could reach only 28 cm. The cloth had a real opening, but it was down at the cuffs. A stretch test alone missed that. The resulting hand could hang more than 20 cm off a weapon during a swap.

The [second check](../Tools/Forge/drape.py) traces the ridge of each sleeve back toward the neck. It only overrides an unusually wide, low pair of pivots when both sides agree and the hem is continuous. That brought the ratio of shoulder span to combined arm reach down from **1.67 to 0.48** on the same sculpt. The rule left the other seven fits in this replay alone. Fantasy bodies have wildly different proportions. The ratio on its own would make a poor rule.

### Why does aiming pull a sleeve out of the torso?

The closest bone can sit across empty air. A fold behind an elbow may almost touch it, even when the path along the cloth leads to the back. A walk can hide that mistake. Reaching forward for a rifle exposes it.

Our [surface path repair](../Tools/Forge/surface_paths.py) starts from the palms, forearms and boots. It measures paths on triangles to the limb and to the trunk. A tapered corridor around each outstretched arm keeps a fused shoulder from carrying the whole torso with it. Duplicate vertices at texture seams share one solution. We smooth it on the surface, keep the strongest four influences, and check for lost motion at each elbow, hand, knee and ankle.

We try this only on an initial biped bind that fails stretch alone, after narrower repairs. Bent-back arms, absent hands, a rider mount or an already trained actor are reasons to stop. We keep the original mesh and skeleton. The saved result must pass the regular eight poses, eight at a different time and another eight after byte packing. In every set the worst edge must improve and stay below 12 times its original length. The original file stays in place on failure.

A hand in front of the chest can be deliberate. A misplaced wrist on a backpack can look similar on one side. We compare both arm chains in shoulder coordinates, mirror the lateral axis, and check that the elbows, wrists and palms agree. If both arms reach forward and the limbs still separate, the fitter can try the same surface repair. At the inseam it narrows the region shared between legs. Otherwise some vertices need a fifth weight that disappears in the four-weight game format.

In one replay the rejected model had a worst-pose 99th percentile stretch of 6.49 and an extreme edge at 32.76 times its original length. After the correction those values were 2.12 and 4.21. The largest packed edge reached 4.26 and the seams stayed closed. The other seven candidates still failed. This is a skeleton-fit result. We check the animated skin separately.

[Reproduce this with a synthetic loose strip](../Tools/Forge/test_surface_paths.py) by running `python -B Tools/Forge/test_surface_paths.py` in the geometry environment. In this deliberately difficult fixture the worst pose's 99th percentile stretch drops from 12.51 to 1.30 after packing. This measures deformation on one controlled example. It doesn't tell us how often the studio can finish arbitrary characters.

### Which two footprints belong to the feet?

A short character passed the usual eight poses. A low appendage rested on the floor behind both boots. The fitter included it when placing each ankle. It also mistook the sides of the head for shoulders. The hands were too short to hold a weapon and the appendage sank through the ground on a stride.

We now [slice the floor twice](../Tools/Forge/rear_contact.py), once across the soles and again a little higher up. We look for two similar front prints with a third centred behind them. Both slices must agree. The fitter only tries this if both forearms look too short, an ankle sits well behind a knee, and an unusually stretched edge draws attention to a pose that otherwise passed. We shift the timing of the test first. If that also passes, the character keeps its original rig.

When the shifted poses fail, we can centre the body between the two boots, trace both sleeves again and seat the soles while keeping the toes free to roll. A small pivot follows the hips to lift the rear tip on contact. We add it after tracking, so it needs no additional film. We check every frame of idle and locomotion again on the rounded export.

In a rehearsal on that sculpt, the worst edge across **228 extra poses** with byte weights went from 41.49 to 8.61 times its original length. The worst of eight synthetic crouches went from 13.6 cm below ground to within a millimetre of the surface. No alternate fit was proposed for 109 other biped meshes. Those tests check this failure mode. They cannot tell us the success rate of new requests.

### Where does a short wing start?

![The original shoulder fit drops sharply from the neck into the wing.](../Proof/Validation/Timing/GPU/LevelWingBefore.jpg)

The front view hid the most useful clue. Look at the top view on the right. The body is thick from front to back, and the wing thins out abruptly. Measuring that change on both sides [gave us a shoulder](../Tools/Forge/shortwing.py) when the usual armpit search came up empty.

![The replacement joints follow the wings from the change in thickness out to the feather tips.](../Proof/Validation/Timing/GPU/LevelWingAfter.jpg)

We also found a seam where two vertices a few millimetres apart disagreed about which joint should get the fourth and final influence. We taper that weight as a fifth joint catches up. Across [228 extra poses on this mesh](../Proof/Validation/Timing/GPU/LevelWing.json), the worst frame's 99th percentile edge stretch fell from **8.74× to 3.04×**. Rounding the weights to bytes gave 3.04× too. All 30 hand contacts across five weapons stayed within the surface limits. The [replay](../Tools/SkinQA/shelf_replay.py) uses static poses. A separate test below checks how visible the feathers are in motion.

### Why was the bike floating?

A rider can have two planted feet, two free hands and the right number of wheels, yet the bike on their back can still hover in midair. Worse, a wheel has so many vertices that averaging the points near the shoulders can put the neck joint inside the spokes.

For a [rider carrying a folded bike](../Tools/Forge/rider_mount.py), we start at the soles and walk the mesh. Both feet must lead to one body. Below the armpits, the hands must stay separate. That gives us a surface for locating the head and a place to seat the load. We move all of the detached parts together and bind them to the chest. The arm can now swing without pulling on a wheel. If we can't find contact on both sides of the back, we leave the sculpt alone.

The [synthetic test](../Tools/Forge/test_rider_mount.py) puts a two-piece load behind a 180 cm carrier. The nearest points start **15.71 cm apart**. After the move the two contact pairs each measure **0.15 cm**. Run `python Tools/Forge/test_rider_mount.py` to repeat the check at three sizes. The pose test measures both pairs again while the character moves. A shifted load can fail even when every edge has kept its length.

The [packed attachment check](../Tools/SkinQA/packed_mount.py) follows the actual vertex pairs after rounding the joint rotations and weights for the game. For one other rider, the starting gap was **17.76 cm**. Across all 4,953 exported frames in 51 actions, the two contacts stayed within **1.79 mm** and **1.44 mm** of the body. A separate test detaches the load for a single frame to check that the scan catches it. These distances describe the two ties. Inspect the rest of the load for clipping too.

### How low can a chicken crouch?

[![The same stride at two crouch depths, sliced at the floor](../Proof/FromPrompt/dip.jpg)](https://promptknight.fun/rigging#crouch)

[Scrub the stride](https://promptknight.fun/rigging#crouch) · [Watch the slow replay](../Proof/FromPrompt/dip.mp4)

A third of a chicken’s height can be longer than its legs. We used to ask for that much movement in the crouch shot. Our synthetic rehearsal lowered the hips by a smaller, fixed fraction and still put this bird **24.3 cm underground**. Placing the toes on the floor didn’t catch it. The lowest point was on the belly.

Now [we measure two things](../Tools/Forge/crouch_space.py) while the character is still standing. How much space is under the torso? How far can the hips descend before the legs fold up? We reserve a little more room when one foot needs to swing. We use that budget in both the direction we give the video model and the examples we use to teach the tracker.

What if the video already exists? We keep the first solution, then try raising the body on a copy. We start the lift just before the low point, hold each planted foot to its original target and solve the knees again. We discard the copy if the feet slide too far, a knee snaps, the surface stretches or the loop no longer joins.

We ran [two rehearsals](https://github.com/jjcm/Promptknight-v3/blob/db557d66b6a7bddee7d9aad4a7d05ae49d61ef78/Tools/SkinQA/crouch_replay.py) on 45 short-legged skeletons that passed the original pose tests. They’re variations of **two designs**, a chicken and a mushroom. Each skeleton tried a still crouch and a crouching walk with the same rounded weights the game uses.

| Loops outside the test limits | Deep dip | Different depth, cadence and starting phase |
| --- | ---: | ---: |
| Original | 74 of 90 | 74 of 90 |
| Repair the same incoming motion | 12 of 90 | 4 of 90 |
| Measure first, then repair if needed | 0 of 90 | 0 of 90 |

[Full measurements and thresholds](../Proof/Validation/Timing/GPU/Crouch.json) · [Render the comparison](../Tools/Art/crouch_film.py)

Only one loop needed the second solve once we measured first. The deepest remaining dip was 1.8 cm, inside the 5 cm limit but still worth inspecting. This experiment uses synthetic motion. It tells us why measuring before filming helps. We track real delivery rates separately.

### What if the feet pass and the feathers move with them?

[![A slow sprint with a second camera watching the heel under the belly](../Proof/FromPrompt/shins.jpg)](https://promptknight.fun/rigging#sprint)

[Step to the biggest pull](https://promptknight.fun/rigging#sprint) · [Watch the slow replay](../Proof/FromPrompt/shins.mp4)

The feet passed on **all 32 loops**. The chicken still looked wrong. Watch the red feathers on the left in frame 15. When the heel lifts, the belly comes to a point. The knee is inside the body and it had picked up some of the feathers when we assigned the weights.

We found the bottom of the breast by taking slices through the standing mesh. [The repair](../Tools/Forge/shortwing.py) needs two narrow, separate shins over matching feet. A bridge, an extra foot or a low tail can make the measurement ambiguous. In that case we leave the old weights alone. Otherwise we blend from the shin into the pelvis and waist as we move up the body, and transfer the heel’s share of the knee motion to the ankle.

To check it, we picked a patch in the middle of the belly before the bird moved. On the bird in the replay, the two knees had **76% of the weight** across those 176 points. After the repair the pelvis and waist share over 99%. We calculated where each point would be if the pelvis carried it rigidly. Then we compared those positions with the actual skin in every frame. We want a little flex. We don’t want feathers chasing a foot halfway through a step.

Two sculpts of one bird, eight movements and two timings gave us 1,704 synthetic frames per version. With the final byte weights, the largest departure from the pelvis fell from **42.96 cm to 0.83 cm** across all 32 loops. The clip shows just one sprint, where the repaired peak was 0.70 cm. Both sides start from the same timing and speed. We solve foot placement again with each set of weights. The largest measured foot slide also went from 0.46 cm to under 0.01 cm. This check only describes the little patch we measured.

[Measurements before and after fitting](../Proof/Validation/Timing/GPU/ShortLegs.json) · [Replay the test](../Tools/SkinQA/short_leg_replay.py) · [Render the two views](../Tools/Art/shins_film.py)

### How much should a floating object bend?

A tall, rigid prop failed the crouch check. It was 137 cm high and just over 30 cm across. The camera had tracked the motion correctly. Nearby points on the sides of the shaft followed different joints. When those joints rotated, one part of the shaft pulled away from the next. At the worst frame the 99th percentile edge length was **4.12 times** its resting length.

We replayed the same 40 recordings. Giving a rigid shaft a single transform preserved the rise, tilt and turn while keeping that ratio at **1.00**. All 4,953 frames across 51 moves passed. We bought no new footage.

A tall piece of soft fabric should still bend. We also ran the same motion with a flexible rig. Scaling just the side and tail rotations left a warning at **2.55**. Scaling all local bends by the smaller of 1 and twice the larger horizontal span divided by height brought the peak to **2.30**. Root motion stayed intact. That last measurement comes from a controlled replay on one shape. Check the silhouette again on different materials.

[How the solver chooses](../Tools/Forge/floatrig.py) · [Test the same proportions with rigid and soft bodies](../Tools/Forge/test_floatrig.py)

### Can we still rescue an old take?

All 16 remaining misses in the middle row happened on a step. When the legs were very short, the solver sometimes requested more lift than we allowed. On another build, part of a thick knee was still below ground once the belly cleared.

We kept the same lift limit. For a deep walking failure we return to the original poses and try keeping more room between hip and ankle under load. When that calls for too much height, we stop at the limit and measure the actual surface. The new take must keep the rise and fall of the step and pass the same checks on both feet.

[Replaying the same 180 inputs](../Proof/Validation/Timing/GPU/CrouchStrides.json) cleared all 16 misses. We then [changed the cadence, roll and side-to-side movement](../Proof/Validation/Timing/GPU/CrouchTurns.json). All 180 additional rehearsals finished inside the limits. Those are new motions on the same skeletons. The sharpest joint movement still reached **42.5°** after repair, compared with **9.0°** when we measured before the quick stride. We prefer to get that first take right. Run the [current replay](../Tools/SkinQA/crouch_replay.py) on the synthetic archive with `--extra` for the additional motions.

### The waist cleared, but the knees did not

We had been measuring knee room only when a low belly was obvious. A higher waist can still sit over very short legs. Now, when the lower torso is clearly below the hips, we also compare its clearance with the vertical distance between ankles and hips. We reserve more of that distance during a step. The test poses keep their original depth.

That change admitted one more skeleton from the same archive, a penguin. We ran [the original pair of signals](../Proof/Validation/Timing/GPU/KneeRoom.json) and [two changes in timing and balance](../Proof/Validation/Timing/GPU/KneeRoomExtra.json) on 46 skeletons. Each signal drove a stationary crouch and a crouching walk. Of the 368 rehearsals, 296 missed a limit with the early solver. Both the repair pass and the measured approach cleared all 368. The worst floor intrusion on a measured take was still 2.91 cm against a 5 cm limit. These tests use synthetic motion and rounded game weights. They do not estimate how often a new prompt will succeed.

### When eight sculpts were really one orientation problem

We asked for a flying insect. The first seven reconstructions failed before the fitter could place a single joint. The eighth passed. The rejected models all had wide, open wings. Six faced the camera like a specimen in a display case. One faced sideways. Our fitter read the thin edge of the wing as the length of the animal.

We now check the shape before drawing again. Is the centre thicker than the two panels? Do those panels extend through every band out to each tip? Do their slopes agree? If so, we can tip the whole surface forward into flight. Every vertex and normal gets the same rotation. We keep the UVs, register the new floor height for eye and texture recovery, and repeat the motion checks between the original timestamps.

For a side view we also need to know which way the face points. We compare the two possible views to the original cutout. Both halves of the head must match at a common offset. A featureless silhouette gives us no evidence, so we decline the turn. In the [workshop](../Skills/prompt-to-rig/SKILL.md) pass the sculpt's cutout as `--concept` and review `wing_frame` in the receipt.

We replayed the same seven rejected sculpts privately. All seven passed 16 poses before and after packing the weights. Across 228 additional poses per sculpt the smallest measured distance from a weapon to the head was 1.97 cm, and no UV seam opened. Those 1,596 poses cover **one design**. They measure the bind. The filmed movements and the fidelity of the markings need their own review. A [synthetic closed surface](../Tools/Forge/test_wing_frame.py) tests the turn, face ambiguity, material registration and packed deformation without distributing player art.

## 3. Film two views on one clock

[Watch the sky manta source](../Skills/prompt-to-rig/assets/fin-stroke.mp4) · [Watch the reconstructed rig](../Proof/FromPrompt/manta.mp4)

A ray turns by flexing its wings. A human pose detector has no reliable name for those joints. Once we have the bind, however, we can pose that exact ray thousands of ways and know where its joints are in every rendered picture. That gives us training examples for a tracker tailored to a single character.

We render the front and profile side by side, with different colors on neighboring limbs. We ask the video model to animate the sheet in place. Generating both views in one film gives them a shared clock. The model can still invent an extra limb, drift away from the divider or put the same hand at two different heights. We keep both observations and their confidence. A solver fits a skeleton with fixed bone lengths, then projects it back into each panel. Low disagreement is useful evidence of consistency. It cannot tell us the true pose of an invisible joint.

The live worker trains a reader for the character and shares it across the action set. The [portable CPU reader](../Skills/prompt-to-rig/scripts/read_pair.py) rehearses 768 paired poses. It uses 624 for training, 72 for calibration and 72 to check its work. Up to four CPU threads can compare the film with the rehearsals. The first fit can stand on its own. If the silhouettes disagree, the reader uses optical flow to refine the landmarks up to five times. The last two passes only run if recent changes helped. We keep the strongest acceptable fit and an overlap image for every pass. White pixels match, cyan pixels belong only to the projection, and orange pixels belong only to the film.

The bundled manta take has **124 frames at 24 fps**. Start with the supplied observations and you get a 26-joint GLB in about 10 seconds on either of our test machines. Reading the film back from scratch took 23 seconds on the Mac. In the second run the 99th percentile of edge stretch peaked at 1.66×, the 99.9th at 3.13×, and no seam opened. These times start with a finished sculpture and movie. [Full production timings](Production.md) include concept generation, sculpting, model startup and many more actions.

### Can we keep the runner on camera?

[Watch the beetle and spider run side by side with their earlier takes](../Proof/Validation/Timing/GPU/CrawlerSprint.mp4)

A sprint can fail before we fit a single joint. In profile, our beetle charged toward the edge and lost its feet. The spider stayed closer to its mark but changed its gait between strides. Asking the actor to plant and sweep its feet while keeping its body centered helped both. We also specified a fixed size and extra space around the body in both cameras.

We kept the viewpoint, starting pose, reader and random seed paired across 24 comparisons. The revised takes had zero frames touching the edge strip, down from 418. All 24 passed our framing and gait checks. These were two synthetic bodies, so we limited the change to sprints with six or eight walking feet and no pincers. The [experiment](SkinQA.md#keep-the-runner-inside-both-cameras) explains how to repeat the comparison. The offline workshop includes the new direction in `directions.json`.

### Can we measure an invisible knee?

A good silhouette can hide a bad joint. We made one take where we knew the answer. We rendered an accelerating run from two angles, squeezed both views into one 832 × 480 movie, then gave the reader just the mesh, body description and movie. After the reader exported its animation, a separate player recovered every joint position from the GLB and compared it with the source.

| Character | Joints | Mean distance | 95th percentile | Worst sample |
| --- | ---: | ---: | ---: | ---: |
| Sol, armored knight | 23 | 1.43 cm | 3.27 cm | 8.88 cm |
| Dash, corgi | 26 | 1.28 cm | 3.12 cm | 6.41 cm |
| Sumi, octopus | 83 | 2.54 cm | 6.05 cm | 13.36 cm |

Each row covers 60 frames at 24 fps. These [7,920 comparisons](../Proof/Validation/PairedTruth.json) measure a controlled round trip. The renderer and reader share a skeleton and camera layout. A generative video can change the anatomy, hide a foot or give the two cameras different performances. We still need to inspect those clips.

Our first pass found a 19.4 cm error on Dash. Looking at the original 3D motion revealed that **the knee had already flipped in the rehearsal**. The paw rose nearly to the hip, leaving too little room for the two links to bend. We limited lift to the available space and made the bend follow the leg. That changes the source movement itself. The table above measures the corrected rehearsal.

[Watch the old and new stride together](../Proof/FromPrompt.html#stride). On a separate straight gallop we recorded 96 evenly spaced samples around a single stride. The biggest jump of the left knee [fell from 13.4 to 5.1 cm](../Proof/Validation/PawStride.json). This was a change to the rigging code. It cost zero additional video calls.

To reproduce both checks, run these commands from the repository root after installing the workshop dependencies. Each output directory should be new.

```sh
python -IB Tools/SkinQA/paired_truth.py --out Saved/paired-truth
python -IB Tools/SkinQA/paw_swing_replay.py --out Saved/stride
```

### Did the whole actor turn, or did the tracker lose one sleeve?

A robe hid the wrist midway through a turn. The tracker still found a plausible position in each view, but the forearm crossed the torso and the collar jumped in a single frame. Smoothing the whole skeleton would also have softened the head turn and the step.

We measured the wrist and elbow relative to the moving chest. A brief combination of rapid shoulder rotation and a joint inside the torso identified the bad interval. We interpolated between the last and next reliable orientations, carried the elbow, wrist and fingers with the shoulder, and measured the pose again from the bone rotations. This lets a slow reach across the body pass unchanged. The ankles use the pelvis as their reference, with a separate check for a shoe that still points across the centre after the ankle clears. We measured the bottom of the actual mesh again before export.

In a 79-frame replay the largest one-frame change at the left collar fell from **37.2° to 5.3°**. At least one ankle was on the wrong side of the pelvis in 19 frames before the change and none afterwards. A second rig with wings went from **38.0° to 13.0°** at the collar. These are two playbacks of saved motion. They measure local stability and clearance, and cannot establish the true position of an obscured hand.

The [turn repair](../Tools/Forge/turn_clearance.py) runs on unarmed single turns only. It tests each proposed limb against the input and can discard that limb's change independently. [Synthetic tests](../Tools/Forge/test_pivot.py) cover both sides, several sample rates, deliberate reaches, prolonged occlusion and a smoother but anatomically worse proposal. No extra filming is required.

### What if all eight feet are planted and the body still clips?

We had a failed take with perfect foot contact. The underside between the legs went **9.2 cm through the floor**. On two other motions the angle at a joint changed by as much as 88° between consecutive samples. When we planted the foot, the solver sometimes bent the knee the other way.

[![A mantis with the same foot position and two very different knee directions](../Proof/FromPrompt/hinge.jpg)](https://promptknight.fun/rigging#knees)

[Step through the knee flip](https://promptknight.fun/rigging#knees) · [Watch the replay](../Proof/FromPrompt/hinge.mp4) · [Render the test](../Tools/Art/hinge_film.py)

The mantis is a **synthetic stress test**. We deliberately feed the solver a bad observation of one walking leg. In frame 50 the original knee is below the floor. One frame later it turns 178.6°. With the fix the same joint turns 0.2° at that instant. Its biggest change over the whole test is 3.8°.

1. **Recover the bend.** The hip and foot give us the axis of a leg. We rotate the resting leg onto that axis, then add the twist we can still measure in the recording. We trust less of that twist as the observed knee straightens and its bend direction becomes uncertain.
2. **Check the shell.** We measure the lowest point on the weighted skin in every frame. If the shell dips, we start lifting it about 45 milliseconds ahead of the dip. We find a place for each foot that it can reach for the whole time it’s planted.
3. **Keep the beat.** The [support solver](../Tools/Forge/crawler_support.py) gets at most two more attempts. It preserves the stride length and contact times. It checks planted feet, joint speed and the join between the last frame and the first. The original solve stays available for rollback.

In [162 rehearsals on nine skeletons](../Proof/Validation/Timing/GPU/CrawlerSupport.json) with four, six or eight walking feet, the count outside the motion limits fell from **20 to zero**. These are nine actions under two conditions per skeleton. They measure this repair on known geometry. New prompts can still fail at other stages.

On the eight-legged failure that led us here, the [same 40 recordings](../Tools/Forge/production_checkpoint.py) produced all 51 gameplay tracks. The worst floor crossing fell to 1.6 mm. The offline replay passed all 96 foot-contact checks. We used the existing sketch, mesh, weights, video and tracker.

Run `python Tools/Forge/test_crawler_support.py` with the workshop dependencies for a small local test with generated geometry. With the original synthetic archives, [the larger replay](../Tools/SkinQA/crawler_replay.py) accepts the fixture directories as arguments.

## 4. Check the object in the hand

[Watch the same swing with two different grips](../Proof/FromPrompt/grip.mp4)

A good motion track can still put a hammer through a character's arm. Pulling both hands to a narrow shaft is especially hard on a broad body with short arms.

[The grip selector](../Tools/Forge/hammer_solo.py) measures the front of the dressed torso relative to the midpoint between the shoulders. It takes the 99.5th percentile of forward depth in a central, torso-weighted band, then divides by the reach from the right shoulder to the palm. At 0.60 or higher, we ask for a right-handed swing with the other arm balancing the body. A cape or a tail behind the character should not affect that decision. This is a starting heuristic that we can test on more bodies.

If a good recording fails clearance, we can reuse the timing and test a different arm path. The [review](../Tools/Forge/hammer_review.py) distinguishes tool contact from bad timing, a broken loop or a bad track. A wider grip cannot repair a missed impact. For a geometry retry, the right hand must stay on the shaft, the left must stay clear, and the head of the tool must clear the body. We check again [after quantizing rotations and weights](../Tools/Forge/hammer_seat.py), including sleeve rolls and any finger bones added during export.

- On the chicken's first swing, the original shaft reached 1.24 cm into the wing. The wider one-handed hold cleared it by 0.34 cm before packing.
- We replayed nine recordings across a chicken, a wizard and a refrigerator. Two strikes per recording at 61 samples each gave us **1,098 packed samples**. The striking hand stayed on the handle and the other hand stayed clear.
- Those three rigs had simple hands. A separate [articulated hand test](../Tools/Forge/test_hammer_solo.py) checks 30 finger joints and four sleeve joints across 122 samples. It also moves the shaft out of reach and verifies rejection.

That is a replay study and a synthetic export test. They do not give us a success rate for new prompts.

### Check what the palm controls before filming

The widest part of a character can be a wing. A fitter that treats that outline as arm reach can place an elbow at the hand and a palm in empty space. Enough feathers follow the palm to pass a test that only counts weighted vertices. Another camera take then records the same mistake.

[The arm fitter](../Tools/Forge/wing_arms.py) joins duplicate points along UV seams and cuts the mesh just outside each shoulder. It looks for a narrow forward branch on each side and a broader layer behind it that extends beyond the fingertips. A second plausible arm, unmatched sides or explicit landmarks leave the original assignment in place. The fitter follows the surface from the forearm back to the shoulder so a nearby feather cannot pull a hand along with it. When a robe hides two disconnected legs, it measures the knees from the parts that touch the floor.

On one test, the nearest vertices controlled mainly by the palm were 14.2 cm and 12.8 cm from their pivots. After refitting the same sculpt those distances fell to **1.6 cm and 1.4 cm**. Both palms now moved the fingers. All nine strikes in five archived camera takes passed the pre-export collision and hold checks on the refit. This replay isolates the cause. The original film still depicts the incorrect rig, so a delivery run needs fresh cameras and the complete export checks.

For a new rig, record the nearest controlled surface for both wrists and palms in `fitcheck.json`. Inspect both views if the wrist is far from its surface. A deep pivot inside a large glove can be legitimate. [The tests](../Tools/Forge/test_wing_arms.py) include a chest point exactly on the palm pivot to ensure an unrelated surface cannot pass the check.

### A good swing can still belong to a broken skin

In [one replay](../Proof/Validation/Timing/GPU/HandRecovery.json), the hand missed the handle by about 11 mm. We kept the timing from the recording and moved the grip a little higher and closer. After packing, the worst gap was under **1 mm** across all 61 frames. We also measured how much of the shaft the hand wrapped around. A hand buried in wood would score very well on distance alone.

The hammer passed. The pistol still failed, so the skin stayed out of the game. That independent check sent us back to the shoulders. Keep separate receipts for the individual repair and the final delivery, or a perfectly good fix can hide a broken character.

### Why did a good grip still look jerky?

Both hands stayed on the handles. The rifle changed direction so abruptly during a swap that the right collarbone snapped back with it. Our original correction only ran when a character's shoulders were unusually wide. That missed an otherwise ordinary pair of arms carrying a load on the back.

For a two-handed swap, [measure the acceleration of the weapon itself](../Tools/Forge/short_reach.py). If it crosses the warning threshold, fit the smallest smooth change that holds the opening and closing poses fixed. Move the wrists with the handles, preserve both hand orientations, and solve the shoulders and elbows again. Discard a candidate if it loses contact, introduces an obstruction or leaves the arms moving too fast.

On the same recording, moving the weapon by **at most 8 mm** reduced the peak change in travel per 60 Hz step from **5.14 to 2.17 cm**. The largest change in joint rotation per step on that clip fell from **24.21° to 13.24°**. Both hands kept their original offsets. Recutting the full library on CPU from 40 saved motion takes cleared both warnings in 46 seconds. This is the cost of a repair on one rig. Generating the footage in the first place took much longer.

### Which hand let go?

A rifle has to stay in the same place against the shoulder as a character raises it, aims and fires. Changing the grip on a single frame can make the weapon jump when the player pulls the trigger. The [repair planner](../Tools/Forge/repair_loop.py) therefore moves the ready, aim and fire clips together for the affected weapon. We evaluate the longer study, swap, carry and reload clips independently. On a reload, we expect the support hand to let go.

We [broke one test character in two ways](../Proof/Validation/Timing/GPU/StockRecovery.json). Removing a shoulder offset left a 2.29 cm gap during the weapon swap. Lowering the hold fixed it and left 50 of 51 tracks untouched. Shortening the offset from 46 to 28 cm broke several poses at once. Moving the guns forward and adjusting the swap brought the worst gap on the nine edited tracks down to 2.42 mm. Both tests reused the footage and original timing. Neither required an Astra call. These are controlled regressions on one body. They measure contact in recorded clips. When we played the results in Unreal, 63 of 240 combinations for the missing offset and 43 of 240 for the shortened offset still exceeded a wrist or grip limit. The untouched character passed all 240. A good frame in every clip can still make a bad transition.

The error surfaced when the left hand changed weapons. Each camera saved the gun's position and the bones of the subject alongside the original film. We can take the grip back into the chest's coordinate system and [recover the common shoulder offset](../Tools/Forge/stock_reference.py). First check the bone lengths and directions, the shape of the chest, the grip's height and lateral position, and the scale of the weapon. Each camera must agree with the first within 0.05 mm on each axis. If any of those checks fails, leave the rig alone.

The cameras agreed on **46.0 cm** in both cases. We reused all 4,953 frames of motion, cut the 31 weapon tracks again and left the 20 other tracks intact. Both runs produced the same game file. [Unreal replayed each one](../Proof/Validation/Timing/GPU/StockTransitions.json) against five weapons, eight gameplay sequences and six frame rates. The previous 63 and 43 failed combinations both fell to zero. All 72 hammer swings on each copy hit their targets. That verifies the repair for this test character. A different body still has to pass the same checks.

[Watch the same swap from both rigs](../Proof/Validation/Timing/GPU/Grip.mp4). In one 60 Hz tick, the left wrist turned 146.9° with separate fixes and 12.4° with the shared grip. The plot shows the [largest turn of any joint](../Proof/Validation/Timing/GPU/Grip.json) on each tick. The annotation isolates the wrist at frame 181. The new pose still pulls the feathers into long, thin shapes. A numerical pass is only part of a visual review.

The game stores rounded bone rotations and byte-sized weights. In a separate trial, a 1.493 cm gap became 1.501 cm after packing. We now check both sides of that conversion against the same 1.5 cm limit. The [offline reader](../Tools/SkinQA/packed_grips.py) can also remeasure a trusted biped export with `python -IB Tools/SkinQA/packed_grips.py character.pns`. It checked 6,024 hand contacts per export, including the moving gun parts. A positive number means a gap and a negative one means penetration. Live aiming and blends still need a game test.

### Is the first frame already wrong?

We started checking the [posed drawing used for the video](../Tools/Forge/camera.py) as well. A long upper arm can keep the trigger hand from folding back far enough. Moving the clavicle a little buys room to bend the elbow while the other hand, the prop and the wrist orientation stay fixed. A small neck tilt can clear the cheek. A new collision at the sleeve vetoes the edit.

In the [camera replay](../Proof/Validation/Timing/GPU/ReferenceContacts.json) we tried five weapons on 71 biped rigs and measured the same holds at two more angles. Of 1,065 poses, 14 missed the trigger target by over 1 cm and three had cheek interference. The revised holds cleared both checks. Measuring the surface separately caught six loose contacts on the supporting side, all on a single early wing rig that failed the stretch check. The 53 rigs that passed both sets of initial poses had zero surface gaps over 1.5 cm in 1,590 contacts. Only the five regular holds go to the camera.

### Is a six millimetre error worth correcting?

One sniper ready loop passed its one-centimetre release limit but raised a 6.008 mm warning at the trigger hand. The median error over 112 frames was zero. That distinction matters. Moving the rifle for the entire take would have changed the support hand and a sight line that already worked.

We ran the existing arm solver on the short reach error, keeping the rifle and wrist orientation fixed. The worst joint error fell below 0.01 mm. After packing, the deepest palm overlap fell from 4.99 mm to 2.37 mm. The peak surface gap stayed at 1.36 mm and the support hand measurements were unchanged. These measurements come from a replay of one take.

The [trigger arm check](../Tools/Forge/rear_grip.py) now considers small corrections on ready loops above the 1.5 mm review line. A tightly folded elbow can require a large change to close even a small gap. We keep the original if a joint would move more than 1.5 cm or the new pose fails motion, sleeve or hand contact checks. A [regression test](../Tools/Forge/test_rear_grip.py) exercises both outcomes with the same input error.

### Where does the scope go when the head fills half the screen?

We found a character whose palms both met the gun. The sniper scope still went through its face on recoil. The support arm was nearly straight, so pushing the whole weapon forward would pull the fingers off the rail.

The [stock correction](../Tools/Forge/cheek_room.py) first tests a change in head angle alone. During a run the character can look over the sight. To aim, a short-armed character can turn the chest slightly, bring one shoulder forward and slide the support hand toward the receiver. We move the wrist, solve both elbows and measure the deformed fingers against the gun. During a reload the support hand keeps its original path relative to the magazine. Aim and recoil must accept the same adjustment together. If the sleeve or chest sinks farther into the stock, we discard that alternative.

On **one privately replayed recording**, we changed 17 of 51 clips, using the same 4,953 frames. The worst measured gap between the posed face and gun during aim and recoil went from **−2.43 cm to +0.25 cm**. The largest gap from either hand to a held prop was 1.12 mm, including the packed checks. All 19 warnings cleared. A separate test of the rounded rotations and byte weights found no stretch warnings across 1,071 sampled poses. These are movement checks on one existing rig. They say nothing about how often a new prompt succeeds.

We also [tried 80 synthetic pairs of aim and recoil](../Proof/Validation/Timing/GPU/StockSpace.json). Only one pair changed. All 60 pairs from rigs that passed both original preflight poses stayed identical. To repeat the comparison, run `python Tools/SkinQA/stock_space.py "$STUDY"` on a local shape study. The [small tests](../Tools/Forge/test_cheek_room.py) build their own skeleton and need no saved study.

### The wing that passed every test and vanished

In the [next Unreal replay](../Proof/Validation/Timing/GPU/Wings.mp4), look at the silhouette as the bird turns. The wingtips almost disappear into the breast. At rest, only **13.9%** of the projected outer wing was visible across our first camera set. The skeleton was doing exactly what we asked. It had no idea how wide the chest was.

The [shoulder adjustment](../Tools/Forge/wing_clearance.py) measures the width of the chest at different heights and depths. On short folded wings, we ease the shoulder out along an arc and let the elbow and wrist come along. We reject the change if it adds too much stretch or makes the motion jerk. The [overlapping feathers](../Tools/Forge/wing_cover.py) now have rounder tips, with the innermost row anchored closer to the chest. We reused the same recordings, timing and triangle count. Only eleven unarmed tracks changed. All 31 gun tracks stayed byte-for-byte identical.

To test that, [render the near wing on its own and again with the whole bird](../Tools/SkinQA/wing_visibility.py). Count how many pixels of those same triangles survive. If fewer than a quarter remain, flag the view. Across 594 views of eleven actions, the [number of flags](../Proof/Validation/Timing/GPU/WingVisibility.json) fell from 311 to zero. The visible fraction at rest rose to **81.4%**. Changing the timing and camera angles gave us 880 more views of the same bird. Flags fell from 517 to two. Both came from behind the shoulder during a right strafe. A real occlusion from that angle can look like a rigging fault to a depth test.

### Why did the floor test fail when both feet were planted correctly?

The boot test can tell us that a foot stays still. It misses the underside of a low belly, where a few vertices followed the shin below the floor. A dangling hand did the same thing in a crouch. On a fresh sculpt we can catch the overhang before it picks up the shin's weight. On a filmed character the bind is already fixed.

We [measure the lowest surface points throughout the swing](../Tools/Forge/low_swing.py). For a swinging leg we lift the thigh and shin together while preserving the boot's orientation. For a free hand we turn the shoulder and let the whole arm follow. A point moving in that arc has a sinusoidal height curve. Two test rotations and its starting height let us try small angle changes without deforming the whole mesh on every guess. After smoothing, we recheck the full surface, stance and stretch. The [test puppet](../Tools/Forge/test_low_swing.py) also checks that a held arm stays still during the repair.

### Why can a hand turn over in one frame?

A character dropping to its knees passed the camera and tracking checks. At frame 31 its right wrist rotated 170.95° in a single frame. The hand was halfway between its filmed pose and the pose that holds the palm against the ground. The solver picked the shortest turn to that target independently in each frame. As the angle crossed 180°, the preferred direction reversed. Half of a turn clockwise and half of a turn counterclockwise put the hand on opposite sides of its arc.

The [hand plant](../Tools/Forge/handplant.py) now detects that reversal, follows both continuous ways round the joint and measures the biggest step through each transition, including the frames immediately before and after. It takes a new path only if that peak falls. The first and last poses stay fixed. On the original take, the largest step fell to 16.13° and the character passed the full motion review with a normal grade. That is one recovered case. The [regression test](../Tools/Forge/test_handpose.py) drives both wrists through the half turn at 24, 60 and 120 frames per second.

## 5. Recover the earliest broken step

| What we see | What to keep | What to try next | What still blocks release |
| --- | --- | --- | --- |
| Drawing meets the frame | Original RGB pixels | Pad only a verified blank rim. Otherwise redraw from farther back or open gaps around the limbs | A missing tip, a fused stance or multiple subjects |
| Pale face vanished | RGB drawing | Compare the masked sheet with a conservative connected cutout | No trustworthy face or silhouette |
| Legs end at pedals or hands end at handlebars | Character design | Try a second design with a folded bike or miniature motorbike on the rider’s back so feet and hands are free | A reference would have to change, or the anatomy is still fused |
| A folded bike hangs in midair | Body, UVs and rigid equipment | Measure the back using the connected torso, move the assembly as a unit and test two contacts | A part shares the body mesh, the feet touch the wheels or the load comes loose |
| A dense floating character loses its tips | Sculpt and verified material samples | Rebuild one opaque shell, transfer color and test the bind at two phases | Intentional transparency, uncertain color transfer or either pose test fails |
| Tail reads as a third foot | Sculpture | Separate the low rear mass and find a matching pair of soles | No evidence for two feet |
| Bad stretching or a seam opens | Geometry and rest pose | Reweight along the surface, replay the probe and check another phase | Either test still fails |
| Panel drifts or points jump | Bind, camera layout and other films | Recalibrate, compare both projections, then retake the affected action if necessary | Wrong limb count, unreliable observation or joint discontinuity |
| Barrel touches a large helmet | Arm lengths, timing and gun geometry | Test a forward mount on qualifying wide torsos, then check the second hand across aim angles | Head contact or a floating hand |
| Hammer crosses a sleeve | Source take and timing | Check grip and cuff alternatives, then measure the packed result | Missing contact, body intersection or a failed motion check |
| GPU runs out of space simplifying a very dense surface | Master mesh and the live material field | Cluster nearby vertices on the CPU before handing the smaller surface back to the GPU | A missing extremity, excessive loss or any failed final fit |
| Worker interrupted | Verified stage receipts, films and checkpoints | Reopen the same job, validate identity and resume at the first missing output | Incompatible inputs, stale calibration or a corrupt artifact |

The production worker checks the complete action set before making a trial available. The small public workshop exports one clip at a time. It handles a known set of body families, including upright figures, quadrupeds, crawlers, radial arms, rays, serpents and floating bodies. A novel arrangement of limbs may need a new family. A malformed face can pass every mathematical motion check.

We keep the latest three successful jobs and the latest three failed jobs separately across the free and rapid lanes. Active work does not consume those slots. Raw uploaded references have a separate, shorter lifetime. We keep bounded failure codes such as the grip, strike, affected region, frame and signed clearance when available. That lets us track recurring problems after the raw files expire. See [operator checks](SkinQA.md) and [queue retention](Online.md).

### One imperfect swing should not throw away a whole character

We count problems by the animation a player will see. Five failed takes of the same hammer swing count as **one** affected action. A pistol that floats away from the palm during aim, carry and fire affects **three** actions. If a later take fixes the only problem, the character gets a normal grade.

We apply the [strict measurements](../Tools/Forge/production_quality.py) first. After local repairs and the repair agent have both run out of options, the worker can make one more pass over the same recordings. It cannot buy another video on this pass. We keep the strict result alongside the final grade so we can tell a successful repair from a playable exception.

| Final result | What the player gets |
| --- | --- |
| All required mappings pass | A normal trial. Win to keep it. A loss sends it to the Blender. |
| One or two actions have bounded faults | An imperfect trial. Win to keep it permanently. A loss deletes the unwon skin. |
| Three or more faulty actions, missing evidence or a broken rig | No playable package. |

For a test we shortened the measured travel of the hammer in both camera views of a synthetic eight-armed character. A 17.2 cm descent fell short of the normal strike threshold. There was enough evidence for a short strike. The worker checked the grip, collisions, timing and the bytes of the final animation, then exported all 51 tracks with no substitute clips. Only the swing carried an exception. A stationary tool or a missing hand still fails. Measuring how often real players encounter this issue requires a separate sample of live jobs.

See [the swing checks](../Tools/Forge/hammer_review.py), [the retry decision](../Tools/Forge/repair_loop.py) and [the win and loss tests](../Server/grades_test.go).

## 6. Know when a retry is worth it

A tool can fail for two different reasons that look identical in a progress bar. When two or more checks consistently report a collision, the worker asks for a wider swing. When they consistently report missed impact, arc or travel, it requests a new strike path. Both corrections use the existing allowance for replacement recordings. If those measurements disagree, the worker passes the evidence on for review.

A solved problem at one step shouldn't make the next repair more expensive. We used to spend our only local repair on the first failure. A known grip error after a corrected fit still went to Astra. Now a new step gets its own measured fix. If the same step fails again, even with a different symptom, Astra reviews the evidence. A request can run at most five repairs in total, including at most four proposed by Astra.

We [tested a bad gun mount followed by a tight download budget](../Proof/Validation/Timing/GPU/RepairSequence.json). These are artificial limits on one synthetic example. With a limit of 9,890,000 bytes, stronger lossless compression kept the full 2,048-pixel texture and all the original data. At 9,800,000 bytes the worker resized the two material images together to 1,536 pixels. Every other decoded byte matched the repaired package, including all 51 animations. Both runs passed 6,024 hand contacts without a new video or model review. The live size limit is still 44 MiB.

Our [repair loop](../Tools/Forge/repair_loop.py) saves the diagnosis and selected operation before running it. This matters when a worker loses power halfway through a paid recording. The next worker can look up the original request and pick up the same repair. The [Azure agent](../Tools/Forge/astra_repair.py) only gets a small set of measurements, failure codes and permissible next steps. It gets no player prompt, image, video or shell access. A decision to take a new angle still has to pass the normal geometry, motion and export checks. A timeout leaves a request eligible for another attempt. A terminal failure needs an explicit decision that the available repairs are exhausted.

One failure taught us to look outside the skeleton. A sculpt had roughly 169 million triangles. GPU simplification ran out of memory. A helper then printed the end of its diagnostic log into the very file it was reading, so the error itself could keep the job alive. We separated the two logs and added a [preflight check](../Tools/Forge/sculpt_budget.py) for surfaces above 24 million triangles. Replaying the geometry alone on the CPU reduced that example to about 6.6 million triangles in 21 seconds. That tells us the smaller mesh fits the geometry budget. Color, motion and the finished character still need their own checks.

A later job taught us why the triangle count alone can mislead us. The simplified mesh had spent detail inside a glow and left almost no weight on the tips of the character. The [recovery](../Tools/Forge/dense_shell.py) starts from the original opaque material samples, removes the detached support and builds a new surface with a separate texture layout. We verified that the source and drawing matched the job before transferring color. One retained sculpt passed both pose checks at 72,000 triangles. This measures the bind. Animation and delivery can still fail.

We count each completed request once. How many requests need the agent? Of those, how many still fail? Multiplying those two fractions gives the final failure rate when every failure gets reviewed. A decline for content policy, a canceled request and an incomplete history are reported separately. A successful replay is useful evidence for a repair, but it earns no credit as a new player delivery.

## Run the experiment

Download the [self-contained skill archive](https://raw.githubusercontent.com/jjcm/Promptknight-v3/main/Skills/prompt-to-rig.zip) or use the [source directory](../Skills/prompt-to-rig/) inside this checkout. The archive includes the required rigging modules and an original example. No account, API token or GPU is required for the demo. Use Python 3.11 or 3.12, a C++17 compiler named `c++`, FFmpeg and ffprobe. On Linux, PyMeshLab may also need OpenGL libraries.

```sh
cd prompt-to-rig
python3.12 -m venv .venv
.venv/bin/python -m pip install --only-binary=:all: -r requirements.txt
.venv/bin/python -IB scripts/rig.py doctor
.venv/bin/python -IB scripts/test_workshop.py
.venv/bin/python -IB scripts/rig.py demo --movie --out results/manta
```

Open `character.glb`, `playback-0.mp4` and `inspection.json` in the output folder. The demo uses measured landmarks shipped with the take. To start from the actual movie and infer new landmarks, use a fresh output folder.

```sh
.venv/bin/python -IB scripts/rig.py build \
  --description 'A quilted sky manta' --mesh assets/sky-quilt.glb \
  --film assets/fin-stroke.mp4 --movement run --movie --out results/retracked
```

For another character, start with [the drawing and reconstruction guide](../Skills/prompt-to-rig/references/pipeline.md). The optional local artist and TRELLIS.2 adapters need their own model installations. Bring an original paired video to the [motion step](../Skills/prompt-to-rig/references/observations.md). The workshop cannot create a new source performance on its own.

### Reproduce the red panda repair

The second example starts with the textured static sculpt. It runs the original fit, the weight repair and an extra check at different points in the stride. It then adds the tail joint. You can run the whole comparison without network access.

```sh
.venv/bin/python -IB scripts/rig.py repair-demo --movie --out results/panda
```

Open `results/panda/recovery.html` or [the recorded comparison](https://promptknight.fun/assets/rigging/recovery.html). Switch between the texture and the stretch overlay. Scrub to frame 19 for a clear view of the snag. The chart uses the 99th percentile of edge stretch at each pose. Orange and red show where the largest local changes occurred. The experiment checks that all 23 shared joints move identically and that geometry and colors match, then saves both sets of measurements in `recovery.json`.

### What passes

[The independent inspector](../Skills/prompt-to-rig/scripts/inspect_rig.py) reads the exported hierarchy, inverse bind matrices, weights, animation keys and vertices. For each frame it divides each measured edge's current length by its length at rest. It excludes edges at or below the larger of 2 mm and 0.165% of the character's longest dimension. Vertices that coincide at rest are also checked for separation.

Every frame must have a 99th percentile under 3.25×, a 99.9th percentile under 7.4× and a seam gap under 1 cm. The clip must move. These are workshop rejection limits. The game has additional checks for hands, props, contacts, loop closure and the final packed animation. Watch the clip from behind and from the side before deciding it looks good.

### What to measure next

For each **new** character, record whether the first bind passed, whether a targeted retry helped, which check stopped the job, how many films it needed and total elapsed time. Track first-pass results separately from recovered results. Count every rejected job once. Watch a sample of accepted characters for defects that metrics missed. Replays answer whether a fix can repair the exact old defect. Fresh characters tell us whether it generalizes.
