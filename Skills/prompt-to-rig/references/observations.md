# Two views, one clock

Give the video model the PNG exported by the bind and one of the four directions in `directions.json`. Keep fixed orthographic views, front on the left and profile facing screen right on the right. Keep the floor, scale and solid divider unchanged across the shot. Film the action in place. Do not overlay captions, cuts or scenery. Match the initial pose. A long tail or two wing tips must stay visible in both panels.

The example motion film is 124 frames of 24 fps video. The standalone reader accepts self-contained MP4 at constant 24 fps with 12–360 frames, 360–1080 pixels in height and an aspect ratio from 1.68 to 1.86. It ignores audio. Do not silently clip, duplicate or reorder frames to fit a particular result. The production worker has a separate, fixed delivery contract.

```sh
.venv/bin/python -IB scripts/rig.py build \
  --mesh assets/sky-quilt.glb --description 'A quilted sky manta' \
  --film assets/fin-stroke.mp4 --movement run --out results/observed --movie
```

## A sprint that stays on camera

If a fast character reaches the divider or runs out of the profile frame, inspect both panels before changing its skeleton. Scrub from one foot plant to the next. Look for toes touching a border, a divider that moves, an actor that grows larger or a pace change at the end of the stride. Cropping or recentering can hide that evidence.

The `sprint` direction for six or eight walking feet without pincers asks the actor to keep its body over the original mark. Each foot lifts, reaches, plants and sweeps back. Both cameras hold the same angle and distance. Keep the starting pose, seed and reader fixed when comparing directions. Capture both views in a single take. Pass the chosen film to the same build command with `--movement sprint`. The workshop exports the observed motion once. Inspect the seam before using it as a game loop.

In a paired production test on one beetle and one spider, the original direction produced 418 frames with a colored marker near a border in 2,976 frames. The revised direction produced zero. The spider also repeated its stride more cleanly. The new direction changed both the camera and the action cues. These observations only cover two rigs on the four-step local video model. [See the paired study and its scoring rules](https://github.com/jjcm/Promptknight-v3/blob/main/Docs/SkinQA.md#keep-the-runner-inside-both-cameras).

## Local reader

The workshop aligns the first frame to the calibrated reference. It checks that a dark vertical divider survives the entire movie and isolates the silhouette in each panel. The split varies by anatomy. The training renderer paints neighboring limbs different colors. Only these staging plates are tinted. The final GLB uses the character's own material.

The local CPU reader generates 768 paired rehearsals on the current character. A kernel ridge model learns joint offsets from material and silhouette features on 624 of them. Local optical flow transfers nearby poses. A separate set of 72 rehearsals calibrates that correction. The final 72 estimate synthetic error on poses the regressor never fitted. Report that as a synthetic test. The real clip has no known 3D ground truth.

The first detections stay in `detected.npz`. The solver fits a fixed-length skeleton, reprojects the geometry and compares foreground overlap on both cameras. Up to five refinements use optical flow between the current projection and the film. Strong matches can stop after the first fit. The last two refinements run only while a recent pass is still making progress. Later passes filter small frame-to-frame changes before fitting again. The reader keeps the strongest acceptable fit, even when the last attempt gets worse. All passes use the same clip. Up to four CPU threads render poses and measure flow in parallel, preserving frame order and the rehearsal seed. See `pass-*/overlap.png` for the worst combined frame and evenly spaced examples. White shows shared pixels, cyan shows extra rig pixels and orange shows missed film pixels. The winning measurements and observations are copied to the output root. A failed search stops with the evidence in place.

## External reader

Pass `--points landmarks.npz` to skip CPU training. Add `--film take.mp4` to verify the source digest. An external NPZ alone supports offline replay. For a fresh take, preserve the source and tie it to the points. New rigs require new calibration.

| Field | Representation |
| --- | --- |
| `names` | Unicode vector containing the exact names in `camera.json` keypoint order |
| `front_uv`, `side_uv` | Float arrays of shape (frames, points, 2) in the 1280 by 720 layout |
| `front_conf`, `side_conf` | Finite floats of shape (frames, points). Use peak scores between 0 and 1.25 |
| `fps` | Numeric scalar equal to 24 |
| `reader`, `film` | Lowercase SHA-256 digests as Unicode scalars |
| `calib` | Optional 2 by 3 matrix from source pixels to layout pixels |
| `framing` | Optional per-frame front zoom and vertical displacement in layout pixels |

Each panel has its **own** upper-left origin. The x coordinate in the side panel begins at zero. Both y coordinates increase down. Use the layout widths and floor line in `camera.json`. Do not center every subject by hand. Use a numeric NPZ under 12 MiB. Never insert a pickled object. The external reader path trusts the measured name order and source digest, then independently rechecks kinematics and the exported skin. It does not report synthetic holdout scores or run the CPU reader's silhouette refinements.

The solver reports residuals in layout pixels and the raw height disagreement between panels. These measure internal consistency. They cannot prove face fidelity, good timing, absence of self-intersections or true 3D pose error.
