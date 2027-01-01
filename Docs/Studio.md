# Make a character

[Play guide](Play.md) · [Production plan and timings](Production.md) · [Motion capture viewer](../Proof/Capture.html) · [Facial performances](../Proof/Performance.html#expressions)

## From prompt to one-match trial

Use the [web studio](https://promptknight.fun/studio) or choose **Describe a new skin** on the Play screen. Sign in to sync your trial to the account locker. **Use a reference image** opens the web studio with your draft. You can attach a PNG, JPEG or WebP under 6 MB and 16 megapixels. Other players can see the finished skin in matches. They don’t see your uploaded image.

Enter 3–240 characters. Name a subject, its proportions, colours, one or two costume details and the number of limbs if it matters. The studio detects anatomy from the description and any attached image. To distinguish a four-legged animal from an upright mascot, describe how it stands. Older clients’ body selections are ignored.

| Body | Example prompt | How it carries equipment |
| --- | --- | --- |
| Two legs | A tournament knight with silver plates, a gold gorget and a red plume. | Hands and support grip |
| Four legs | A corgi with brass goggles and a fitted teal flight vest. | A pivoting bracket on its harness |
| Eight arms | A violet octopus with green suckers, ink freckles and a tiny orange beanie. | Two front tentacles hold the weapon. Six support movement. |
| Wings / fins | A cobalt manta with turquoise spots and gold-tipped fins. | A suspended belly mount |
| 6–10 legs | A six-legged jewel beetle with enamel wing covers and a bronze horn. | A dorsal mount |
| 6–10 legs | A strawberry-red reef crab with six walking legs, two short cream pincers and a yellow sailor hat. | Paired handles on the two raised claws when the mesh passes fitting |
| Hover | A floating pocket arcade cabinet with red knobs and two mint pixel eyes. | A side mount |
| Serpent | A long river dragon with a raised neck, a jade head, ivory horns and a blue dorsal crest. | A side mount near the neck |

[Watch the crab study](../Proof/Crab.html#7/3) to compare a shell mount and front grips. The fitter checks for six, eight or ten walking legs plus two raised claws. When the prompt leaves the count open, the fitter uses the separated limbs on the sculpt. Each accepted claw has a fitted socket. The side handles follow the sockets as the creature lifts, aims, reloads and swings the hammer.

[Watch the camera test](../Proof/Framing.html#1/left/79/0) on Shellseek, a hermit crab with eight feet and two raised claws. Switch from both views to a single angle and step through the same frame across the original take, a fixed camera and a fixed camera with background markings. Only the tracker sees the joint colours. In the [game reel](../Proof/Studio/guest_shellseek_Solo.mp4), Shellseek wears its turquoise shell and orange claws.

[Compare five Starclaw sculpts](../Proof/Starclaw.html#7/5). Switch bodies to see the same point in each shot. The first two sculpts came from one set of drawings. The second request put both claws above the eyes. The last two versions came from a third request. Each has its own films, tracker, animation clips and hit areas.

The ten-foot sculpt uses 40 joints. All ten feet can plant on the ground and both claws have separate weapon sockets. The tracker starts from the eight-foot family and learns the extra landmarks on the new body. The other sculpt has six feet and two split pupils. The finishing pass fits the two eye stalks together and rounds the dark lobes into one pupil on each. The portraits and films use the corrected eyes. These extra versions were created for comparison. Live creation stops at the first suitable fit.

A crab can also arrive with both claws above its eyes. The fitter looks for the separate tips from the top, checks all the walking pads from below and tests whether each pincer has room for its own handle. The grip is attached to the claw, so the weapon can come down in front of the face while the feet stay on the ground. If the sculpt includes a disconnected extra pair of legs, the fitter can remove those isolated pieces when the prompt leaves the count open and a complete supporting skeleton remains.

On a raised-claw sculpt, the fitter also checks for two small, separate protrusions above the shell. Their tips follow the head bone. A higher portrait camera can see over the claws without framing the stomach as a face. Eye tracking still needs a confirmed pair of eyes and a reliable surface around each lid. Exposed round beads can keep their original texture without adding lids. When both stalks end in the same pair of dark lobes, the finishing pass can round the split surfaces and shade a single pupil on each. It leaves deliberately split eyes, eyewear and asymmetrical marks alone.

The studio processes one active request per account. To stop a queued or running free skin, open the [studio](https://promptknight.fun/studio), choose **Cancel request** and confirm. A canceled request loses its place and cannot be resumed. A completed trial stays in your locker. The free queue estimates delivery using its current job, completed work and each player ahead of you. You can play with a different trial or close the game. Check your job on the website or in **Multiplayer → My skins**. When the completed skin passes verification, the game downloads it to your locker.

**Rapid** costs $5 USD including tax. It sends your prompt and any resized reference to fal for the sketch. The video requests use generated views of your character. Sabin still builds the 3D model, rigs the body and fits the motion. The free queue runs those stages, the sketch and the video work on Sabin. Select the info button next to the queues for a breakdown. A failed paid generation triggers a full refund.

### What happens after a trial

**Win once and the skin stays yours**, even if you lose with it later. Check the lobby before committing a trial. You can try the skin in **Island practice** without spending it.

| Trial | What passed | What a first loss does |
| --- | --- | --- |
| Normal | All required animations passed the motion checks. | The skin enters the Blender. Another player can draw it. |
| Imperfect | One or two animations still have a small fault after repair. The skin is playable. | The skin is deleted. It never enters the Blender. |

A shaky hammer swing counts once, even when several camera takes needed repair. [See how the studio grades the final animations](PromptToRig.md#one-imperfect-swing-should-not-throw-away-a-whole-character).

### Local editor inspection

The following controls apply to a developer build connected directly to the production tools with `-NightLocalForge`.

During the 3D inspection, drag to orbit, use the wheel to zoom, **Space** to spin, **B** for bones, **H** for hit regions and **R** to reset. While watching footage, use the arrows to change cameras and **Space** to pause. Choose **Full video** to see both cameras together. Drag the timeline or use the arrows to step through a take. The speed button cycles between full speed, half speed and quarter speed. The view holds that take while you inspect it. Choose **Latest take** to load a newer one when available. These previews arrive before the finished performance. For final motion, open the **Motion Lab**.

The fitter supports variations within these body plans. Additional heads, unusual branch counts, merged legs and heavy skirts can make the connections ambiguous. The worker can try another drawing or reconstruction, repair a narrow class of rear-arm errors or reject the request. A character that needs another attempt costs more local GPU time. A retry that uses the same request ID can reuse verified stages.

## Where the work happens

The Mac, Windows and Linux clients connect to [the service](Online.md) over HTTPS. Neither Python nor SSH is required on a player’s device. A worker on Sabin claims jobs from the server and delivers finished models and portraits to private Cloudflare storage through the service. The direct editor workflow below uses Python and SSH. Its default GPU host is `sabin`, configurable via `SABIN_HOST`.

| Stage | Implementation |
| --- | --- |
| Request | [NightForge.cpp](../Source/PromptsNight/NightForge.cpp) stores an ID and prompt. [client.py](../Content/Forge/client.py) transports JSON to [courier.py](../Tools/Forge/courier.py) and retrieves progress and files. |
| Design | [brief.py](../Tools/Forge/brief.py) and [artist.py](../Tools/Forge/artist.py) select proportions and rank candidate views by limb separation and prompt fidelity. Ideogram 4.6 runs on Sabin for free jobs and [through fal](../Tools/Forge/fal_sketch.py) for Rapid. |
| Surface | [produce.py](../Tools/Forge/produce.py) invokes the Sabin worker for TRELLIS.2. The GLB and texture receipts are verified before rigging. Meshy is confined to the separate [comparison experiment](../Proof/Comparison.html). |
| Skeleton | [anatomy.py](../Tools/Forge/anatomy.py) fits landmarks and builds weights from the actual mesh. The surface is checked across poses for missing influences, bad lengths, deformation and splits. |
| Tracking | Each body generates labelled front and side views of itself. Sabin adapts a local landmark model or trains it from the local backbone, using held-out views to test the fit. These calibration poses are separate from the gameplay takes. |
| Capture | [direct.py](../Tools/Forge/direct.py) prepares the movement, weapon and action prompts. H3 generates paired views of the actual subject. The local motion workflow tracks the two views and fits the 3D pose over time. Poor fits can trigger another shoot. |
| Animation | [cut.py](../Tools/Forge/cut.py) edits loops from the solves. [feet.py](../Tools/Forge/feet.py), [tentacles.py](../Tools/Forge/tentacles.py), [grip.py](../Tools/Forge/grip.py) and the other anatomy solvers maintain support and prop contact. The runtime also handles blending, gliding, aim, recoil, terrain and transitions. |
| Delivery | [export.py](../Tools/Forge/export.py) writes glTF and the playable bundle. [Wardrobe.cpp](../Source/PromptsNight/Wardrobe.cpp) verifies and loads that data. The match uses the same skeleton, mesh and tracks on every machine. |

New requests now film 40 body and equipment takes, including the hammer, slide, climb and steering. Additional close-ups drive the face where the sculpt supports it. [Honey Hare](../Proof/Production.html#course) used four. In **Motion Lab → Travel** you can inspect both low and high ledges, the slide with different equipment and the buggy wheel. [Watch the recorded course](../Proof/Travel.html) to compare two characters side by side.

The original study used 36 body and equipment recordings per finished character, plus facial work where the surface supports it. Each library contains 51 tracks. A weapon performance can supply several related edits such as ready, aim and fire. Carrying and reloading use additional footage. The viewer also includes a live gameplay rehearsal. The raw H3 video may drift or change details. The game displays the rigged 3D character with the fitted motion.

## Checking a ledge grip

A biped’s gloves have to clear the moving surface of its chest. When the skin loads, [Wardrobe](../Source/PromptsNight/Wardrobe.cpp) measures half the shoulder span and the 97th percentile of both torso half-width and glove radius. The wider glove sets the clearance for both hands. [The climb pose](../Source/PromptsNight/NightStuntPose.cpp) uses the cached width and wrist orientation to guide both elbows and keep the palms on the ledge. A short visual setback gives the forearms room during the approach.

In [the five comparisons](../Proof/Grip.html#bolt), step across the first contact and pull. The [surface report](../Proof/Validation/Reach.json) compares 45,030 hand observations across 15 bipeds, three ledges and six frame rates. The number with more than 1 cm of total glove–torso intersection line fell from 1,265 to zero. This measures intersections between selected triangles. It can miss seams, coplanar surfaces and a fully buried object. It does not measure penetration depth. The largest gap in 10,860 paired grip samples including five additional loadouts was 8.5 mm. See also [sleeve deformation](../Proof/Validation/Sleeves.json), [foot placement](../Proof/Validation/Footing.json) and [interrupted approaches](../Proof/Validation/Interruptions.csv).

Run one development capture per rate at 24, 30, 45, 60, 90 and 120 Hz. This example writes the updated 60 Hz contact traces.

```sh
bash Tools/ue.sh capture -nullrhi -NightCheck -NightCache=pebbles60 -NightOut=pebbles60 \
  -NightStunts -NightContacts -NightPoseTrace -NightSkinTrace -NightRequireTakes -NightHz=60
```

Use the same cast and takes for the baseline (`geode60`) and the update (`pebbles60`). Repeat with `-NightDeckExit` and stems `geodeout60` and `pebblesout60` for running jumps and first steps. On the updated contact run, vary `-NightHeld` from 1 through 5 for the SMG, rifle, shotgun, sniper and melee weapon. Name these traces `reel1h60` through `reel5h60`. The default is 0 for the pistol. For abrupt stops, turns, attacks and crouches switch to `-NightStunts -NightBackAway -NightSweepHz`. Once all rates are recorded, run the [comparison tool](../Tools/Art/grip_report.py).

```sh
.venv/bin/python Tools/Art/grip_report.py geode pebbles --weapons reel \
  --weapon-hz 24 30 45 60 90 120 --out Saved/QA/reach311.json
```

## Files and recovery

Unreal's project Saved directory contains the following data. The editor uses this checkout's `Saved` folder. In a packaged game Unreal chooses the per-user save location.

| Relative path | Contents |
| --- | --- |
| `Locker/player.json` | Name, settings, wins, trial status, active match reservation, pending job and recent results |
| `ForgeRequests/<id>/` | Request, progress, previews, hashes and the completed download |
| `Skins/` | Custom bundles and portraits available to the runtime |

Back up the locker and its corresponding skins together. If the Mac disconnects after acceptance, Sabin keeps the job. Reopening the same profile reconnects to the saved request. Avoid submitting a second copy. If the studio is unreachable, confirm that Sabin is awake and this command works from the Mac.

```sh
ssh -o BatchMode=yes sabin 'cd demoBuild/prompts-night && readlink forge'
```

The studio uses a versioned worker under `~/demoBuild/prompts-night`. The `forge` link selects the revision for new requests. Jobs live under `jobs/<id>/`. Follow `state.json` for progress, `work.log` for the stage history and `film.log` and `solve.log` for motion diagnostics. Recorded takes and fit results remain on Sabin. The player receives a compact preview during production and the playable files at completion.

The [queue retention policy](Online.md) keeps the sources for three successes and three failures on Sabin across free and rapid. A new failure displaces only an older failure. Active jobs remain protected. A settled job marked `.trimmed.json` has already released its source files. Its final package, portrait and verification records remain available. Only rerun a fit while the original source files still exist.

### Replay a motion failure from saved work

Run `.venv/bin/python -B Server/ops/retry_skin.py SEQUENCE --motion` first. When the inspection succeeds and both queues are idle, add `--apply`. The operator tool prepares a separate copy and asks the service to requeue the same failed free request. A newly arriving player takes priority. The motion path requires complete matching pose evidence and never asks for replacement videos. If the original top-level reference has expired, a retained alternate sketch may still have the same input. The operator checks the job, specification and agreement between copies. The worker must reproduce the original motion receipt exactly before using the private staging copy. A different image or an unsafe file path stops the replay.

A surface stretch failure can appear after an earlier repair changed the weights. In that case the worker reconstructs the original bind from the saved anchors, verifies it, cuts every recorded take again and reruns the checks before delivery. Missing evidence, unexpected skeleton changes or an inconsistent capture list stop the replay. No previous grade is copied forward.

### Recovering a stretch failure

Forge 128 adds [a final surface path repair](PromptToRig.md#why-does-aiming-pull-a-sleeve-out-of-the-torso) before requesting another sculpt. It handles an open biped that failed the stretch check in isolation. It leaves accepted binds, trained readers, socket positions and every pass threshold alone. Run `python -B Tools/Forge/test_surface_paths.py` in the rig environment to reproduce the fault and check the rollback paths. The receipt method is `surface_paths`.

Forge 129 also checks a matching pair of forward reaches. A single wrist caught on a prop cannot authorize the wider reach. The repair narrows the shared strip between short legs to preserve the four largest influences through packing. The same ordinary, held-out and packed poses must pass before recording starts.

### Rechecking a rejected fit

The operator can run `python3 -B Tools/Forge/restage.py JOB_ID --reuse-sculpts` inside a newer Sabin studio release to retry a character that failed during rigging. This command is limited to an unfilmed shape rejection from an earlier revision. It takes both job locks, checks the prompt identity, seed and plate order, verifies the original images and worker receipts, then verifies the mesh, textures and metadata. If any check fails the job stays in place. The old state, designs, logs and timeline remain under `studies/earlyREVISION/JOB_ID`. Keep that original timeline when reporting end-to-end time. A retry can skip the drawing and sculpting work.

The [reader pool](../Tools/reader_pool.py) shares identical immutable starter weights across Sabin releases. Each release still has its own lookup directory. Training and job-specific checkpoints stay separate. Stage verifies the content of every linked model. The active studio only changes on publication.

## Update an existing studio

The installed environments, model weights and offline motion workflow on Sabin are prerequisites for the publisher. They are separate from this game checkout. On this workstation, the launcher uses the worker installed by the Sabin assets skill. To stage updated scripts and select the local pretraining set on a provisioned machine, run the publisher from the project root.

```sh
NIGHT_READERS=trellis03 bash Tools/publish-forge.sh
```

It checks the local dependencies, reader lineage, supported actions and camera setup before switching the link for new interactive jobs. The free and rapid queues have [separate release settings](Online.md#queue-operation). The default without `NIGHT_READERS` trains fresh readers. Existing requests keep their original worker revision. The production publisher excludes the external comparison client. No Meshy key is needed by the app or the Sabin worker.
