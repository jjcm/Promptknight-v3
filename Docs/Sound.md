# PromptKnight sound

The runtime loads 48 kHz SoundWaves from `Content/Sound`. This audio pass adds 84 cues including 21 loops and about 10.5 MiB of editor assets. It requires no synthesis during play, new animation states or extra work when rendering a skin.

[Hear the train depart](../Proof/Excursion.html#express) · [Compare all six engines](../Proof/Excursion.html#dune) · [Listen to incoming rounds](../Proof/Excursion.html#shot) · [Lose a trial](../Proof/Excursion.html#blender)

The local field guide has 19 short samples. Play a waveform to hear it. Switching views stops playback. The six isolated engine previews run the same input sequence at a common gain. The other clips come from the offscreen game mixer, including separate tests of the sounds in each scene. Each stereo clip has its own listening gain, shared between channels. Use headphones to compare the direction and timing of each shot.

## Field recordings and body size

[Hear three sizes on one course](../Proof/Validation/Island/088/Footsteps.mp4) · [Check all 42 contacts](../Proof/Validation/Island/088/Footsteps.json)

Pea Pilot's steps sound higher than Sol's. The much larger Anchor Ace lands with a lower thump. Both the sole and the ground layers change pitch together. Size comes from the average visible area of the head and body before the match, so crouching or turning never changes pitch. The reference area is 6,290 cm². Very large or small shapes approach a pitch shift of four semitones. Each contact adds up to 2.3% variation.

The field recording mix uses 338 cues cut from 228 CC0 recordings. Each of the twenty surfaces has five walking and five running variations, three two-foot landings, an initial slide and a continuous scrape. A separate layer supplies the shoe, paw or shell. Both layers follow the same size pitch. The slide follows changes of surface and can sustain through a long descent.

The three clips use the same gain and the same scripted sprint. Their median playback rates were 1.1604×, 0.9868× and 0.8305×. After accounting for the mixer delay in each take, the largest timing difference between a logged contact and its recording was 10 ms.

To repeat the check, use a packaged Development client with separate user directories for `guest_pea`, `sol` and `guest_bulk`. Save each log as `unreal.log` within its directory. Use `-NightSandbox -NightExercise=survey -NightFly -NightTrialRun -NightPaint=1 -NightListen=20 -NightHz=30 -NightLimit=90 -UseFixedTimeStep -FPS=30 -NoVSync -DeterministicAudio -windowed -ResX=1280 -ResY=720`. Set `-NightSkin` to the skin ID and use the same take name in `-NightOut`, `-NightCache` and `-NightBounce`. The checker matches both layers against the original WAVs from `Tools/Sound/recorded.py`. Pass the directories in size order.

```sh
.venv/bin/python Tools/Sound/step_sizes.py "$PEA" "$SOL" "$ACE" --movie Saved/footsteps.mp4
```

### Rebuild the recordings

Sources include [Nox Sound's Essentials](https://nox-sound-design.itch.io/essentials-series-sfx-nox-sound), Kenney's [Impact Sounds](https://kenney.nl/assets/impact-sounds) and [RPG Audio](https://kenney.nl/assets/rpg-audio), and [Water Splash & Slime](https://cc0-sounds.exi.software/collection/40-cc0-water-splash-slime-sfx/). The [manifest](../Tools/Sound/field_sources.tsv) pins the paths and SHA-256 digests of the takes in the [CC0 collection](https://github.com/rowink/CC0-Sounds-Web). The editor import uses local PCM. No source recordings or network access are needed to play the game.

Install FFmpeg and the Python dependencies first. Render the recorded bank last if reproducing any of the older generated banks. For offline work, reuse the verified files in `Saved/FieldSources` and omit `--fetch`.

```sh
.venv/bin/python Tools/Sound/recorded.py --fetch
NIGHT_ART=sounds.py bash Tools/ue.sh assets -NightRecordedAudio
.venv/bin/python Tools/Sound/recorded.py --packages
```

## What to listen for

- The lobby plays *House Lights* without the breaking waves. During the drop and the match, surf follows the distance to the coast. Returning to the lobby fades it out quickly.
- At 160 m an incoming rifle round passes before its report. A slower pistol round can pass after its report. Crossing on the other side of the listener reverses the stereo cue. A round that stops short makes no pass. For a pellet volley the game follows the one trajectory sent to clients.
- Slop Radio has six transitions from DJ Dipstick. The names used by the mixer are `SlopTide`, `SlopSwitch`, `SlopSiren`, `SlopQuarry`, `SlopFoil` and `SlopLagoon`. `SlopEviction`, `SlopHologram` and `SlopRetro` play without a DJ break. To hear one from the driver's seat in a development build, use `record_night_mix radioSiren -NightHonk -NightRadioCue=SlopSiren` with the function below.
- Muzzle reports travel at 343 m/s after the launch event reaches the client. Visual bearings still respond at launch. The low-pass cutoff falls from 17.5 kHz at 13 m to 380 Hz at 342 m. The amber arc and arrow shrink and fade out toward the 600 m hearing limit. Cover further dulls the attack. Local fire keeps its immediate attack and adds one room response or outdoor reflection. Nearby walls and roofs are sampled from collision, so partial shelter and destroyed panels change the sound.
- Reloads have separate pull, seat and rack contacts for each gun family. Casings land on the floor where the shot happened, with different sounds on stone, timber, wet ground and soil. Slides still blend snow and ground, with a buckle sound for hard landings.
- Damage and near misses briefly lower the engine and surrounding ambience. Directional shield and health sounds follow the supplied contact. The heartbeat accelerates while downed. The existing final-duel music selection and level controls are unchanged.
- All six cars use throttle, wheel speed, slip, grip, boost and airtime. A separate gear threshold on the way down prevents chatter. Road and gravel fade out in flight. A damaged motor knocks, the turbo vents on release and passing vehicles change pitch. Engine components are released once their parked or distant fade finishes.
- Rain moves onto the roof when sheltered. Snow, blowing dust, night insects and delayed thunder follow the local forecast. Wheels and a horn follow the train. Zipline motion uses the cable timer since character movement is disabled during the ride.
- Menu switches, doors, launch pads, the supply chute, landings and the repair station have separate cues. The Blender effect starts at the time of its first visible frame and fades out when the reveal closes early.

## Edit and import

The checked-in game assets can play directly. For sound editing use the project Python environment with NumPy and SciPy. Each cue has an independent seed. Rendering the same cue again with the same environment produces the same PCM. The generated manifest is shared by the Unreal import script and C++ sound warmup.

For a small change, import only the changed cues to keep binary updates small.

```sh
.venv/bin/python Tools/Sound/nightmix.py --only GearShift BoostVent
NIGHT_ART=sounds.py bash Tools/ue.sh assets -NightMixOnly=GearShift,BoostVent
```

For a new cue or a change to a cue's name, channel count or loop flag, refresh the manifest with `--catalog` and rebuild the editor. For the full bank run the following from the project root.

```sh
.venv/bin/python Tools/Sound/nightmix.py --catalog
NIGHT_ART=sounds.py bash Tools/ue.sh assets -NightMixAudio
.venv/bin/python Tools/Sound/nightmix.py --packages
```

The renderer checks channel count, duration, levels, fourfold oversampled peaks, mono compatibility and loop joins through their third differences. One-shots are leveled by the loudest 80 ms. Loops use whole-file power. The `--packages` check also verifies that the editor imported those exact WAVs. Keep the WAVs and listening copies inside ignored `Saved` folders.

## Regression checks

Run the vehicle check without Unreal. The preview plays the Dune Buggy, Dust Devil, Tide Runner, Sunset GT, Reef Rover and Ridge Hauler in eight-second sections. It uses the production control curves and source WAVs, before device compression and spatialization. Regenerate the three original buggy beds with `Tools/Sound/accents.py` if needed.

```sh
mkdir -p Saved/QA/Acoustics
clang++ -std=c++17 -Wall -Wextra -Werror -O2 Tools/Sound/drive_check.cpp -o Saved/QA/Acoustics/drive_check
Saved/QA/Acoustics/drive_check --csv > Saved/QA/Acoustics/drive.csv
.venv/bin/python Tools/Sound/drive_preview.py
```

The in-engine proof records an isolated practice round with the offscreen, non-realtime stereo mixer. It places rounds and a temporary acoustic baffle around a stationary listener. The distance check destroys each shooter immediately after firing, exercising pending reports without live actors. These checks require a development editor build, the generated WAVs and the existing private `Shot` and `Distant` WAVs in `Saved/AudioSource` for comparison.

```sh
mkdir -p Saved/QA/Acoustics
record_night_mix() {
  local tag="$1"
  shift
  NIGHT_MIXDOWN=1 NIGHT_WIDTH=1280 NIGHT_HEIGHT=720 bash Tools/ue.sh exercise \
    -NightSandbox -NightExercise=practice -NightSeed=8179 -NightLimit=150 \
    -NightSkin=sol -NoVSync -UseFixedTimeStep -FPS=30 -NightListen=80 \
    -NightCache="$tag" -NightOut="$tag" -NightBounce="$tag" "$@" \
    > "Saved/QA/Acoustics/$tag.log" 2>&1
}
record_night_mix earsproof -NightAudioProof
record_night_mix earsrange -NightRange
.venv/bin/python Tools/Sound/check_mix.py --proof earsproof --range earsrange
```

Listen to the actual stereo outputs in `Saved/BouncedWavFiles`. The checker locates the source waveforms in the recording using normalized cross-correlation. It checks timing relative to the local shot, left and right separation, the absence of a false near miss, filtering behind the baffle, the fade with distance and the reveal timing. The audio proof and WAV recording are excluded from shipping builds.

Check the lobby separately at the default mix. The test checks that the shoreline voice is inactive and fits the music and surf tracks to the captured stereo signal. It needs `HarborLights.wav` and `Shoreline.wav` in `Saved/AudioSource`. Wait for the recording to finish before starting other audio tests.

```sh
NIGHT_MIXDOWN=1 bash Tools/ue.sh exercise -NightSandbox -NightExercise=menu \
  -NightSkin=sol -NightBounce=mylobby -NightCache=mylobby -NightOut=mylobby \
  -NightListen=2.5 -UseFixedTimeStep -FPS=30 -NoVSync >Saved/mylobby.log 2>&1
.venv/bin/python -B Tools/Sound/check_mix.py --lobby mylobby
```

The lobby rotates through three instrumental Suno tracks with a three-second equal-power crossfade. For a fresh import, run `Tools/Sound/lobby.py` with the three private 48 kHz PCM masters in play order, then run the normal sound import. Use a fixed 30 Hz for Unreal’s offline audio output. The accelerated check measures each incoming track in the full stereo mix during and after the transition.

```sh
NIGHT_MIXDOWN=1 NIGHT_WIDTH=1280 NIGHT_HEIGHT=720 bash Tools/ue.sh exercise \
  -NightSandbox -NightExercise=lobbyrotate -NightLobbyRotation -NightBounce=rotation \
  -NightListen=18 -NightLimit=21 -UseFixedTimeStep -FPS=30 -NoVSync >Saved/rotation.log 2>&1
.venv/bin/python -B Tools/Sound/check_mix.py --rotation rotation
```

To check the return from the island, run a complete practice tour without the sound proof flag. The recording should include the return to Play and end before the next match drops. The test matches two sections of the quiet wave loop to the game recording, then checks the returning music on both channels.

```sh
NIGHT_MIXDOWN=1 NIGHT_WIDTH=1280 NIGHT_HEIGHT=720 bash Tools/ue.sh exercise \
  -NightSandbox -NightExercise=practice -NightSeed=8179 -NightSkin=sol \
  -NightBounce=earstour -NightCache=earstour -NightOut=earstour -NightLimit=150 \
  -NightListen=47 -UseFixedTimeStep -FPS=30 -NoVSync >Saved/earstour.log 2>&1
.venv/bin/python -B Tools/Sound/check_mix.py --return-trip earstour
```

For a weather pass, supply a preview code. The mixer check looks for the expected loop repeatedly and checks the attack and tail of thunder in the seeded storm. Use `3` for night, `4` for rain, `5` for blowing snow and `6` for dust.

```sh
record_night_mix earsrain -NightAudioProof -NightFront=4
.venv/bin/python Tools/Sound/check_mix.py --proof earsrain
```

For a live traversal check, run Sol through the slide, vault, drive and exit route. This test needs the original footstep and travel WAVs from `Tools/Sound/recorded.py` and `Tools/Sound/accents.py`. The checker pairs shoe and floor waveforms with each logged contact and compares the sound of the transmission to the wheel speed saved in `travel.csv`.

```sh
NIGHT_MIXDOWN=1 NIGHT_WIDTH=1280 NIGHT_HEIGHT=720 bash Tools/ue.sh exercise \
  -NightSandbox -NightExercise=survey -NightFly -NightTrialRun -NightSkin=sol \
  -NightPaint=1 -NightBounce=earsride -NightListen=20 -NightNoFrames \
  -NightCache=earsride -NightOut=earsride -NightHz=30 -NightLimit=90 \
  -UseFixedTimeStep -FPS=30 -NoVSync > Saved/QA/Acoustics/earsride.log 2>&1
.venv/bin/python Tools/Sound/check_mix.py --ride earsride
```

## Regenerate the field guide audio

Run the vehicle preview and `earsproof` checks above first. Use 30 Hz for both routes below. The offscreen recorder must finish after the action and before the test exits. If loading changes the timing, check the frame stamps beside `Combat check. sol versus` and `riding train frame 369` in the logs. Allow at least 8 seconds after each timestamp. Set `-NightListen` accordingly and use the new tag in the guide command.

```sh
record_island_audio() {
  local tag="$1"
  shift
  NIGHT_MIXDOWN=1 NIGHT_WIDTH=1152 NIGHT_HEIGHT=648 bash Tools/ue.sh exercise \
    -NightSandbox -NightExercise=sights -NightFly -NightHz=30 -NightSkin=sol \
    -NightOut="$tag" -NightCache="$tag" -NightBounce="$tag" -NightSeed=444 \
    -NightLimit=150 -NoVSync "$@" > "Saved/QA/Acoustics/$tag.log" 2>&1
}
record_island_audio earsrail -NightListen=39 -NightExcursion
record_island_audio earsduel -NightListen=26.8 -NightCombatVisit -NightFront=2
.venv/bin/python Tools/Sound/guide_mix.py --ride earsrail --duel earsduel --cues earsproof
.venv/bin/python Tools/Art/test_field_guide.py
```

The tool uses ffmpeg with libmp3lame. It reads the successful test logs, locates the horn in the captured samples, cuts the recordings, and derives the waveform bars from the audio peaks. The browser check uses Chrome and Playwright and runs from the local HTML file with the game fonts.
