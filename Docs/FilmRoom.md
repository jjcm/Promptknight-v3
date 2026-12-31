# Local film room

This index describes the full review archive on the development Mac. The 31 GB of captures, source movies and interactive studies are optional. A fresh checkout includes the [five-character damage calculator](../Proof/Damage.html), the [cricket viewer](../Proof/Cricket.html), the [production clock](../Proof/Production.html), selected [multiplayer checks](../Proof/Validation/Online) and the [release receipt](../Proof/Validation/Archive.json). Links to other local captures need the corresponding files under `Proof/`. They are never needed to build or run the game. The capture and review tools live in [Tools/Art](../Tools/Art).

[Watch the sprint comparison](../Proof/Validation/Timing/Cricket/Stride.mp4) · [See the six-legged cricket](../Proof/Validation/Timing/Cricket/Runtime.mp4) · [Inspect the eliminations](../Proof/Combat.html#shatter) · [Compare the original 39 models](../Proof/Combat.html#lab/sumi) · [See the five finishes](../Proof/Combat/Armory.mp4) · [Watch a duel](../Proof/Combat/Duel.mp4) · [Watch the wall run](../Proof/Motors/WallRun.mp4) · [Watch Solo 100](../Proof/Encore.html) · [Movement course](../Proof/Travel.html) · [Skin deformation](../Proof/Sections.html) · [Film room](../Proof/index.html) · [Island guide](../Proof/Lookouts.html) · [Meet the cast](../Proof/Performance.html) · [Browse the motion captures](../Proof/Capture.html) · [Explore hit zones](../Proof/Balance.html)

## Inspect the work

| View | What to look for |
| --- | --- |
| [Down and revive](../Proof/DownAndRevive.mp4) | Follow eight different bodies through knockdown, movement and a full five-second assist. [Run the motion checks](SkinQA.md#full-crawl-and-revive). |
| [Snow on the ground](../Proof/Drifts.html) | Compare the painted snow line with the raised drifts at the same viewpoints. |
| [Frame pacing](../Proof/FramePacing.html) | Compare frame times for landing, driving and preparing the island. Inspect individual spikes in a real-time match. [Read how the tests work](Performance.md). |
| [Six legs in motion](../Proof/Cricket.html) | Step through ten actions on two crickets, [inspect the five gun classes](../Proof/Cricket.html#weapons), [compare the sprint timing](../Proof/Cricket.html#sprint), or [compare 480p with 768p](../Proof/Cricket.html#puffer) on the same pufferfish. Adjust the batch size to see what each take costs. |
| [Weapon finishes](../Proof/Combat/Sunstreak.png) | Compare one rifle at all five tiers. The [armory reel](../Proof/Combat/Armory.mp4) shows all five Legendary guns. |
| [Damage and drops](../Docs/Combat.md#reading-hits-and-collecting-gear) | Try **Motion Lab → Acts → Elimination** to examine a skin in slow motion. Follow a [duel](../Proof/Combat/Duel.mp4) from the first shield hit to the pickup. Check how much ammo changed hands in a [solo round](../Proof/Combat/Solo.json) and a [network test](../Proof/Combat/Network.json). |
| [Practice map](../Proof/Island/Play/Practice.png) | Press **M** during island practice, then choose a one, two or four seat vehicle to drive. |
| [Wall run](../Proof/Motors/WallRun.mp4) | In practice press **M**, then **B**. Press **E** and hold **W** to put a full Rover through the timber. [Compare the timber](../Proof/Motors/Timber.jpg) or [check each impact](../Proof/Validation/Island/WallRun323.json). |
| [Spike Cap in Solo](../Proof/Encore.html) | Play the [54-second third-person cut](../Proof/Play/Encore/Roving.mp4). Follow the fal motion trial from [third place](../Proof/Spike.html) to a second round with ten eliminations. |
| [Room for four](../Proof/Cabin.html#twins/both/162) | Watch six groups steer in both versions. Try [the two dragons](../Proof/Cabin.html#rays/both/173) or [the rear paws](../Proof/Cabin.html#hounds/both/42). [See the clearance measurements](../Proof/Validation/Island/Cabin321.json). |
| [Getting into a car](../Proof/Boarding.html#4/2) | Switch builds at Snowcap and compare the same sky, slopes and trees as the driver boards. |
| [First fights](../Proof/Solo.html#8179/319/23/10) | Follow Bot 10 to the first chest. Switch to the whole island to compare eight pairs of Solo matches at 100 players. [Check frame times across six openings](../Proof/Validation/Island/Solo321.json). |
| [Barley Abbey](../Proof/Details.html#barley_dormer) | Inspect the slate courses, [Emberhall’s lanterns](../Proof/Details.html#fire_skirt) and [the signal tower](../Proof/Details.html#opal_approach). |
| [Island details](../Proof/Details.html#hour_dial) | Inspect the underside of the clock, the [Coil’s gold eye](../Proof/Details.html#coil_eye) and [the great mask](../Proof/Details.html#mask_face). |
| [Weapon mounts](../Proof/Mounts.html#spike_hammer_rear) | Compare rifles, handguns and hammers on six rigs. |
| [Camera at the wall](../Proof/Motors/Shoulder.mp4) | Watch Kiko and Coral Pearl at quarter speed. Check [1,673 recorded approaches](../Proof/Validation/Island/Rails318.json). |
| [Landmark details](../Proof/Landmarks.html#rain_rays) | Drag the divider to compare 16 landmarks and the crate lids at Beacon Hill. |
| [Getting under a low beam](../Proof/Motors/Lintel.jpg) | Compare the same frame at Beacon Hill. [Check the view to each seat](../Proof/Validation/Island/Eaves322.json) on nine wall approaches in all three vehicles. |
| [Through the wall with four riders](../Proof/Convoy.html#1/all/201) | Switch between the driver and each passenger as the Rover hits the timber wall. Step through the impact, then watch the same group after the Blender draw. |
| [Crash test at Beacon Hill](../Proof/Motors/Wall.mp4) | Hit the same wall at 40 and 81 km/h. [See the two outcomes](../Proof/Motors/Result.jpg). |
| [Four aboard the Reef Rover](../Proof/Motors/Cabin.png) | Inspect the steering wheel and seating for four different skeletons. Compare the eight-client passenger tests [on loopback](../Proof/Validation/Island/CrewLocal322.json) and [with added delay and loss](../Proof/Validation/Island/Crew323.json). |
| [Solo 100](../Proof/Motors/Legendary.png) | Find the five gold bars on the rifle. [Compare six runs of the opening fight](../Proof/Validation/Island/Solo317.json). |
| [Kiko at the rail](../Proof/Motors/Kiko.mp4) | Compare the same approach, pickup and vault before and after the camera fix. |
| [Dune Buggy](../Proof/Motors/Buggy.png) · [Tide Runner](../Proof/Motors/Runner.png) · [Reef Rover](../Proof/Motors/Rover.png) | See the one, two and four seat layouts in Unreal. |
| [Spike Cap on two motion sets](../Proof/Validation/Timing/SpikeCap/Runtime.mp4) | Compare the same rig driven by the Sabin and fal videos. [Review timings and motion checks](../Proof/Validation/Timing/SpikeCap/Motion.json). |
| [Where the field lands](../Proof/Flights.html#8179/12/360) | Compare a 32-player field over five, twelve and sixteen landing areas. Follow a bot, jump to the next shot or inspect [the 24 recorded rounds](../Proof/Validation/Island/LandingPace.json). |
| [Snowcap stone](../Proof/Carving.html#mesa15) | Follow the snow around a ledge or inspect the [new slate fins](../Proof/Carving.html#mesa03) in 18 matching views. |
| [Island carvings](../Proof/Carving.html#rain_brow) | Drag across paired Unreal renders of the island landmarks. Press **2** or **3** for a closer look at the edge of a leaf or a carved face. |
| [Paw Bell in the driver’s seat](../Proof/PawBell.mp4) | Watch the ginger cat under a high camera. Compare [39 drivers on seven routes and angles](../Proof/Validation/Island/DriverCoverage30.json) and [114 camera tests](../Proof/Validation/Island/Orbit120.json). |
| [On the road](../Proof/Driving.mp4) | Compare the chase camera beside a tree and on a snowy ridge. Inspect [the measured paths](../Proof/Validation/Island/DriveCamera.json) at 24, 30, 60 and 120 Hz. |
| [Passing under trees](../Proof/Canopy.mp4) | Watch the same drive at normal and reduced speed. The right view shows how nearby branches clear the camera. |
| [Four stairways](../Proof/Lookouts/Stairways.mp4) | Watch Sumi, Paw Bell and friends open chests upstairs in the two builds. [See the matched runs](../Proof/Validation/Island/Indoor316.json) for all 39 characters in 35 buildings. |
| [Camera comparisons](../Proof/Camera.mp4) | Compare framing on ridges, alongside trees and through indoor staircases. |
| [Snowcap Pass](../Proof/Pass.html) | Drive to the crest and slide back down. Try it in **Island practice** with **M** then **9** to drive or **M** then **0** to slide. |
| [One tap downhill](../Proof/Chutes.html) | Switch from the side-by-side replay to Sumi’s view. Compare the [footing and camera](../Proof/Chutes.html#boots) at the same instant, then inspect [720 descents](../Proof/Validation/Island/Chutes.json) and [39 skins on two slopes](../Proof/Validation/Island/BankPose.json). |
| [Seven downhill camera comparisons](../Proof/Hills/Snowcap/ShoulderCam.mp4) | Watch the two versions at half speed. The graphs show camera motion relative to the player or how much of the body stays in frame. [Check the 828 runs](../Proof/Validation/Island/SlideCamera316.json). |
| [Coming out of a slide](../Proof/Hills/Snowcap/Runout.mp4) | Watch an octopus, a crab and a serpent pass a ledge. Check [framing at 30 and 60 fps](../Proof/Validation/Island/Runout315.json) across 360 courses and 468 extra runs with all 39 skins. |
| [Sliding past rocks and trees](../Proof/Hills/Snowcap/Outcrops.mp4) | Watch three runs in 0.3.13 and 0.3.14 at half speed. Compare the [camera report](../Proof/Validation/Island/BankCamera.json) with the [360 paired runs](../Proof/Validation/Island/BankCamera.csv). Turn off **Follow steep slopes** in Settings to control pitch manually. |
| [Driving on steep ground](../Proof/Hills/Snowcap/Shoulders.mp4) | Watch Kiko climb, cross a bank and start from rest. Check [tyre contact and parking](../Proof/Validation/Island/Shoulders.json) or [4,992 turns and restarts](../Proof/Validation/Island/Switchbacks.json). |
| [Chalet run](../Proof/Hills.html#chalet) | Follow Kiko from a glowing chest to a parked buggy, drive up Snowcap Ridge and slide back down. Jump to any of eight moments and see the controls. |
| [One hill, both ways](../Proof/Hills.html) | Compare driving uphill with a downhill slide on Snowcap Ridge. Drag along the elevation profile to see the speed at any point or [inspect the 6,144 approaches](../Proof/Validation/Island/Approaches.csv). |
| [Sumi on Snowcap Ridge](../Proof/SumiSlope.mp4) | The same 130 m slide from the side before and after the six trailing arms began following the snow. Try [Siren Tentacle](../Proof/BlueSlope.mp4) and [SquidPost](../Proof/CiderDescent.mp4) on two other slopes. |
| [Glove study](../Proof/Grip.html#bolt) | Follow the hands through five side-by-side wall climbs, including a [running jump on the island](../Proof/Grip.html#island). [Watch all five](../Proof/Grip/Grip.mp4). |
| [Chest opening](../Proof/Coffer.mp4) | Listen to the choir fade as the lock turns in this 60 fps close-up. [Find a chest in play](../Proof/Choir.mp4). |
| [Climb study](../Proof/Climb.html#atlas) | Step through nine paired climbs. Compare a [two-handed grip](../Proof/Climb.html#iris), [Sumi landing](../Proof/Climb.html#sumi) and [Dash’s first step](../Proof/Climb.html#dash). [Watch the film](../Proof/Sections/Grip.mp4). |
| [Movement course](../Proof/Travel.html#sumi/dash/119) | Compare the same moment in a sprint, slide, wall climb or buggy drive. Try Sumi and Dash together or match five pairs of TRELLIS.2 and Meshy sculpts. |
| [Film room](../Proof/index.html) | Step through 39 rigs, change weapons and isolate a movement. |
| [Across Lantern Shoals](../Proof/Outing.html) | Follow Coral Pearl from the first chest to the last fight in a 32-player field. The map tracks the shrinking circle and ground colors across four biomes. [Watch the two-minute cut](../Proof/Play/Outing/Highlights.mp4). |
| [In the Blender](../Proof/Match.html) | See Storm Seeker finish second in a field of 32. [Watch the 65-second cut](../Proof/Play/Lantern/Highlights.mp4) or choose a chapter on the map to skip the wait in the circle. |
| [Keeping feet in frame](../Proof/Framing.html#1/left/79/0) | Follow one step in three Sabin camera setups. Switch between the front and side views and see where the tracker loses a foot. |
| [One prompt, five sculpts](../Proof/Starclaw.html#7/5) | Compare Starclaw with six, eight and ten walking feet, plus a pair of articulated claws. Compare the individual motion films, claw grips and damage scales. |
| [Starclaw in sync](../Proof/Repeat.html#5/turn/33) | Inspect the same film after training the tracker twice. Jump to the worst frame in either fit, switch to a single angle or step through a turn. |
| [Six legs and two pincers](../Proof/Crab.html) | Scrub three versions of a crab at the same frame. Follow each pincer through the SMG reload and the hammer swing. |
| [One prompt, several takes](../Proof/Retakes.html) | Compare finger articulation on the same mesh, three corgis and two octopuses. |
| [Island guide](../Proof/Lookouts.html) | Explore eight biomes, measure the ground blend and inspect the texture repetition tests. |
| [Biome walks](../Proof/Walks.html) | Follow the feet across 14 transitions. **Equal mix** jumps to the boundary. Unmute to hear the surface change. |
| [Forts and lookouts](../Proof/Lookouts.html) | Pick a fort to watch the climb, step onto its terrace and find a chest route. Browse landmarks and storefronts in all eight biomes. |
| [Rooms and loot](../Proof/Rooms.html) | Follow a route through a building and check where its chests can appear. |
| [Breaking a wall](../Proof/Island.html#workshop) | See shots and hammer swings damage a shared panel. Watch a chest fall with its floor. |
| [Side-by-side character study](../Proof/Comparison.html) | Compare TRELLIS.2 and Meshy geometry for five prompts. Motion for both came from Sabin. |
| [Two steps or four?](../Proof/Steps.html#course/skid) | Compare source films for four bodies. Watch the finished [Honey Hare](../Proof/Validation/Timing/Steps/Runtime.mp4) and [Sunspot](../Proof/Validation/Timing/Steps/pd32472c455254737b259290fbec20328/Runtime.mp4) builds in Unreal or [inspect the corgi’s 44 takes](../Proof/Steps.html#sunspot/sprint). |
| [Production clock](../Proof/Production.html) | Compare real Sabin runs with a warm camera pool and a 20-second video scenario. |
| [Camera viewer](../Proof/Capture.html) | Scrub the recorded views, tracked joints and matching Unreal clips. |
| [Facial performances](../Proof/Performance.html#expressions) | Step through three victory reactions or match the same moment on the two versions of Kiko. |
| [Hit-zone calculator](../Proof/Balance.html) | Vary head and body area independently and inspect the depth-tested combat masks. |
| [Aim study](../Proof/Impact.html) | Try a single shot, vary aim error and compare five aiming methods. |
| [Damage model](../Docs/Combat.md) | See how the authority chooses the nearest struck surface, computes area and applies damage. |
| [Dragon contact test](../Proof/Play/Dragon/Contact.png) | Compare the first and revised spine fits using the same source takes. |

The alternate Meshy shapes live in the lab. Gameplay and new requests use the local versions.

## Compare two synthetic characters

The [recording tool](../Tools/Art/actor_reel.py) replays existing motion through the Unreal Development player. It accepts only completed [synthetic study runs](SkinQA.md) with matching package hashes and passing pose, drive and hammer checks. It creates a separate profile under `Saved/QA/Cuts` without touching a locker or making any generation requests.

Build the Mac Development candidate and point `STUDY` to the private folder containing your tested cases. Replace the two example slots with your own validated synthetic cases. Each recording needs a unique tag. The [pairing tool](../Tools/Art/actor_pair.py) requires Pillow, FFmpeg and ffprobe.

```sh
.venv/bin/python -B -I Tools/Art/actor_reel.py "$STUDY" pair01 bulldog beetle+wide --stock
.venv/bin/python -B -I Tools/Art/actor_pair.py "$STUDY" pair01 bulldog beetle+wide --out Motion-Lab
```

The five scenes use an orbit camera. To reframe a shot, edit that scene's lens settings in `TAKES`, then record only that scene with a new tag and `--shots tool` for the hammer. Add `--retake <new-tag>` to the pairing command and choose a fresh output name. Retakes must use the same packages, build, resolution and rate. The side-by-side output is silent.

To compare two revisions of a single character, record the old and new fits under different tags with the same player, lenses, resolution and frame rate. Put the earlier fit first. The command checks the package digests and character IDs before stitching the two films.

```sh
.venv/bin/python -B -I Tools/Art/actor_pair.py "$STUDY" newcut fridge+hinge fridge+checked --baseline originalcut --out Cabinet
```

The results camera has a separate check. Use `--stock --podium-only` to include the bundled roster without recording video. In the [0.7.0 run](../Proof/Validation/Timing/GPU/Podium070.json), all 42 characters fit across four aspect ratios. The narrowest gap between a model and the results panel was 4.395% of the screen width.


In [0.7.2](../Proof/Validation/Timing/GPU/Podium072.json) the roster grew to 48 for this test, including eight new synthetic packages. Every pose fit the results camera at 4∶3, 16∶10, 16∶9 and 21∶9. Across 69,888 sampled views, the least clearance from the reward panel was 4.395% of the frame.

The [0.7.5 results camera](../Proof/Validation/Timing/GPU/Podium075.json) kept all 55 actors in frame for 80,080 views. That includes 15 synthetic characters. The closest actor stayed 4.395% of the frame width away from the reward panel.

## Check the steering wheel and adjacent seats

For a visual check, record the wide shot and the grip close-up. Both use the existing steering track and the same seat adjustments as live play.

```sh
.venv/bin/python -B -I Tools/Art/actor_reel.py "$STUDY" drive01 mantis+fold giraffe+neck --shots cabin wheel
.venv/bin/python -B -I Tools/Art/actor_pair.py "$STUDY" drive01 mantis+fold giraffe+neck --shots cabin wheel --out Drivers
```

The [seat survey](../Tools/Art/actor_cabin.py) can also run with rendering off. Include the controls with `--stock`. For a full pass, list each synthetic slot to include in the survey. The adjacent-seat test uses the compiled triangle intersection probe from the cabin checks. It holds passengers unarmed and measures the surface of each rider at the same timestamps. The default 49 samples include both endpoints. Add `--every` for all 409 frames at 30 Hz.

```sh
.venv/bin/python -B -I Tools/Art/actor_cabin.py "$STUDY" crew01 mantis+fold giraffe+neck --stock --crew --every --out Saved/crew01.json
.venv/bin/python -B -I Tools/Art/actor_cabin.py "$STUDY" solo01 mantis+fold giraffe+neck --stock --side 0 --rate 60 --out Saved/solo01.json
```

## Check the scoped camera

Crossing a railing as the scope closed could move the camera several metres in one frame. The camera now keeps a shoulder position to return to after the scope closes. The scope still hides the wearer during magnification and uses the original weapon field of view.

On the [same 1,300 routes](../Proof/Validation/Island/Sightlines072.json) at 60 Hz, the maximum step fell from 330.576 cm to 52.854 cm. Steps over 60 cm fell from 1,733 to zero. A separate comparison of all five guns covered 259,000 frames per build. For the four other guns, the sampled view position and visibility values were identical.

The 0.7.2 check doubled the roster. All 2,600 runs finished with 992 vaults and zero irregular transitions. It included 228,288 frames near the shield. These are deterministic camera samples on the Development build. They do not measure GPU performance.

```sh
.venv/bin/python -I -B Tools/Art/actor_rails.py widecheck --study "$STUDY" \
  --actors bulldog mantis+fold beetle+wide jellyfish+front wizard+drape fridge+hinge snake+coil crab+crest \
  --all --weapons sniper --out Saved/QA/sightlines.json
```

The [0.7.5 run](../Proof/Validation/Island/Sightlines075.json) covered 15 synthetic actors, 325 routes and all five guns. All 24,375 runs finished, including 9,300 vaults. Every one of the 8,117,985 third-person frames retained visible body samples. The largest camera step at 60 Hz was 58.567 cm.

## Check body coverage and weapon fit

[Coverage checks](../Tools/Art/actor_targets.py) compare 12 angles for each of 24 poses against a second grid at twice the resolution and twice the viewing angles. Among 4,320 views in [0.7.5](../Proof/Validation/Island/Targets075.json), all target anchors registered. A head was completely behind the body in 21 views. The maximum errors in mean projected area were 0.262% for the body and 0.351% for the head. In-game checks passed 4,050 shot cases, 15 storm controls and 6,750 camera obstruction cases.

For [large cuffs and long arms](../Proof/Validation/Timing/GPU/WideGrips075.json), use the same synthetic character for the hull and hand probes. Each run takes the same motion plan at 24, 30, 45, 60, 90 and 120 Hz. Run `-NightTailor` for the hull and `-NightContact` for the hands with `-NightSweepHz` and either `-NightMatrix` or `-NightStress`. Pass the four separate run directories to [actor_grips.py](../Tools/Art/actor_grips.py).

```sh
.venv/bin/python -I -B Tools/Art/actor_grips.py "$CAST" fridge --require-fit \
  --matrix "$MATRIX_HULL" "$MATRIX_HANDS" --stress "$STRESS_HULL" "$STRESS_HANDS"
```

## Compare the installed players

First record the development player and the locally signed release with the same pair of actors. Give them independent guest profiles. [Compare the frames](../Tools/Art/actor_parity.py) to catch changes in animation or materials introduced by packaging.

```sh
.venv/bin/python -I -B Tools/Art/actor_reel.py "$STUDY" motiondev bulldog beetle+wide
.venv/bin/python -I -B Tools/Art/actor_reel.py "$STUDY" motionship bulldog beetle+wide --shipping
.venv/bin/python -I -B Tools/Art/actor_parity.py "$STUDY" --pair motiondev motionship --out Saved/QA/playback.json
```

The [Mac 0.7.1 check](../Proof/Validation/Timing/GPU/Playback071.json) covered 6,648 frames at 1920 × 1080 and 60 Hz across the bulldog, beetle, mantis and jellyfish. 5,826 frames had identical pixels. The largest frame difference above 20 channel values covered six pixels.

For cross-platform checks, [stage four validated synthetic characters](../Tools/Art/actor_crossplay.py) in a private directory. The Mac release uses Metal. The [Linux launcher](../Tools/Art/actor_linux.sh) uses an isolated CPU Vulkan device and an offline guest. Copy the same input directory and both tools to the Linux test host. Transfer only synthetic test assets. Set `LINUX` to a new empty private directory on that host. The game folder holds the unpacked PromptKnight.sh.

```sh
umask 077
.venv/bin/python -I -B Tools/Art/actor_crossplay.py stage "$STUDY" "$CAST" mantis+fold beetle+wide jellyfish+front bulldog
.venv/bin/python -I -B Tools/Art/actor_crossplay.py mac "$CAST" "$MAC" --width 1024
# On Linux
bash Tools/Art/actor_linux.sh "$GAME" "$LINUX" "$CAST" --width 1024
# After bringing the Linux pictures folder back beside the Mac recording
.venv/bin/python -I -B Tools/Art/actor_overlap.py "$CAST" "$MAC/pictures" "$LINUX/pictures" Saved/QA/platforms.json
.venv/bin/python -I -B Tools/Art/actor_board.py "$CAST" "$MAC/pictures" "$LINUX/pictures" Saved/QA/compare.mp4
```

The [full-frame check](../Tools/Art/actor_overlap.py) compares the shot plan and package list, then scores color changes and edge movement in both directions. The [960 × 540 test](../Proof/Validation/Timing/GPU/Platforms071Low.json) caught a colored strip in the bottom 30 rows on the software Vulkan renderer. The [1024 × 576 replay](../Proof/Validation/Timing/GPU/Platforms071.json) passed all 1,652 frame pairs. The second capture also tracks the head through the climb. The same bulldog shotgun take had no visible strip in the 720p and 1080p tests. This check measures how the two builds draw the same poses. It cannot predict frame rates on Linux graphics cards.

On the 0.7.2 release builds the [960 × 540 replay](../Proof/Validation/Timing/GPU/Platforms072.json) passed all 1,652 frames. The same input on 0.7.1 had flagged 195. On the software Vulkan device, limiting the bloom pass to quality 3 removed the colored strip at the bottom of the image. The override applies to llvmpipe only. The test compared four synthetic skins during five weapon moves, hammer, slide and mantle. It used the same error limits as the earlier run.

The [0.7.5 comparison](../Proof/Validation/Timing/GPU/Platforms075.json) used 15 synthetic packages. It flagged two of 6,195 Mac and Linux frame pairs. Both came from the same short-wing shotgun pose. The other 14 actors stayed within the image tolerances. These measurements compare renders across platforms and do not establish that every pose is anatomically correct.

Use [the joint check](../Tools/Art/actor_drive.py) on matching `-NightDriveTrace` runs to separate character motion from camera and lighting differences. With the two trace directories under `Saved/Surface`, compare the muzzle, joint and skinned vertex positions at the same sample times.

```sh
.venv/bin/python -I -B Tools/Art/actor_drive.py "$CAST" chicken --compare shotgun mac_trace linux_trace
```
