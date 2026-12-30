# The drawing, mesh and bind

The workshop separates image creation, reconstruction, binding and motion. Run only the stages you need. A reader never needs the game service, and the image generator never receives an account credential.

## Art

```sh
desc='An upright red panda stationmaster standing on two feet, indigo jacket and one ringed tail'
.venv/bin/python -IB scripts/rig.py plan --description "$desc"
.venv/bin/python -IB scripts/design.py --description "$desc" \
  --input first.png second.png --out results/cutouts
```

The plan uses a compact English stance parser and the production drawing directions. A costume or a carried object can mislead a parser. Verify the subject from the visible anatomy. The live game also has a vision model. The workshop can operate offline without it.

For a humanoid, leave a gap at each armpit and between the legs. For a four-footed animal, show all four contacts. Give a crab daylight between feet, and keep both pincers above ground. Separate all eight tentacle tips around an octopus. Show the entire span of a ray, or an unbroken taper on a serpent. Keep wings, feet, eyes and long tails clear of the image border. A blank white studio or accurate alpha is important. A painted shadow can turn into solid geometry.

The optional local artist uses an installed Ideogram 4.6 Turbo 12 environment. The weights, software and any required licenses are supplied separately. Use a local weights directory compatible with `ideogram4`. The reference is optional. The script uses the local model's prompt expansion and tries up to three seeds. It never downloads a model.

```sh
"$ART_PYTHON" -IB scripts/design.py --description "$desc" \
  --weights "$IDEOGRAM_WEIGHTS" --reference my-reference.png \
  --seed 8191 --attempts 2 --out results/concepts
```

A reference guides the drawing. For example, the encoder can turn a 159 × 181 photo into a 128 × 160 image and then reject it for being too small. The adapter enlarges it proportionally, then adds a neutral border to reach 256 × 320. It keeps all four edges, ignores EXIF after correcting orientation, and leaves the file untouched. This fixes an input error. A tiny image still contains very little detail.

For an existing cutout or drawings from another model, use the first command with `--input`. The same checks apply. Inspect `sketch.json` and the selected `concept.png`. Preserve important internal whites like teeth and eyes. If a good drawing failed the background estimate, supply corrected alpha. Reusing the same geometry needs no additional video.

## Reconstruction

Use the [upstream TRELLIS.2 installation](https://github.com/microsoft/TRELLIS.2) with CUDA, local model dependencies including the image encoder, cached `microsoft/TRELLIS.2-4B` weights, `o_voxel` and a compatible attention backend. The optional adapter uses the local trusted checkout explicitly. Omit `--trellis-root` when the package is installed. The default attention backend here is xformers. Set the installed backend in `ATTN_BACKEND` before launch if needed.

```sh
"$SCULPT_PYTHON" -IB scripts/sculpt.py --trellis-root "$TRELLIS_ROOT" \
  --image results/cutouts/concept.png --seed 48680 --out results/sculpt
```

The adapter checks alpha before allocating GPU memory, then runs the 1536 cascade with 16, 17 and 18 sampling steps for structure, shape and texture. It requests about 72,000 triangles and a 2048-pixel atlas. The actual triangle count is recorded. Retain the source and seed for a controlled retry. Model and GPU differences can change geometry even with the same seed.

## Interchange

Bring your own mesh when useful. Use glTF 2.0 binary with +Y up, the subject facing +Z, one identity mesh node, a single indexed triangle primitive, one non-repeating UV atlas and a baked base color texture. Apply the object transforms, join meshes and bake vertex colors before export. Save dense numeric accessors, embedded PNG or JPEG images up to 4096 pixels per edge, no plug-ins or external links. Use a solid opaque surface. Avoid alpha cards, secondary UVs, animation, morphs, compression and already fitted skeletons. The workshop bounds the file at 96 MiB and 300,000 input triangles. A bounded input parser is no substitute for isolating untrusted media and native libraries.

The camera and joint coordinates are regenerated for the actual surface. The same named bones on another mesh do not guarantee the same scale or placement. Keep the exact mesh, camera calibration, reader and take together.

## Bind

The fitter places anatomical landmarks, builds a hierarchy and estimates up to four weights per vertex. It stress-tests the skin at sampled moments and repeats the test at shifted times. Repairs are accepted only after measurement. The exported GLB contains parent-relative animation curves and inverse bind matrices. A separate player reads those bytes back and evaluates every exported key. The first screen is a mobility sample. Use the paired footage stage for observed motion.

The workshop expects a single body. It has templates for two-legged and four-footed subjects, eight-armed radial animals, crawlers with three to five pairs of walking legs, rays and broad flying wings, floating forms and serpents. A five-legged animal or a character made of independently floating objects requires a different solver. The fitted asset still needs a visual pass for proportions and contact with the ground.

## Sleeves, hems and tails

Check where the upper arm pivots. A bell sleeve can create a false opening that moves the pivot out to the cuff. For a long garment, the fitter checks how the top of each sleeve slopes toward the hand. It can move implausibly wide, low joints in toward the body if it finds a continuous hem and both sleeves agree. A bag or hair on one side is weak evidence. Watch the shoulders rise and both hands reach before trusting the result.

A broad head can also fool the fitter in the opposite direction. Check the distance from shoulder to elbow against elbow to wrist. If the upper arms dwarf the forearms on both sides, the original fit may have followed the cheeks. After a failed fit and unsuccessful weight repairs, the sleeve pass looks for a persistent air gap under each cheek and follows the centres of three sleeve slices down to each hand. It declines ambiguous or one-sided evidence. On acceptance, compare `landmarks-before.jpg` with `landmarks.jpg` in the same attempt. The sculpt, painted surface and bone names stay fixed. The shoulder sockets, elbows, wrists, palms and their skin weights can change.

The sleeve pass repeats the normal and offset pose tests and tries a third set with the four weights per vertex rounded to the bytes the game uses. Every set must pass the ordinary checks and its worst edge must stretch less than both the original peak and 12 times its rest length. A passing rest fit still needs a moving weapon check. Inspect the trigger grip through a swap and watch a hammer swing from the side.

A continuous skirt needs different weights from a pair of trousers. The pre-film repair checks both feet, each extended hand and four bands of the lower garment. If these checks pass, a point on the hem can follow two adjacent bones on each side. The blend gets narrower near the shoes. This keeps the cloth connected while the feet move apart. Check for a compressed fold behind each knee in the crouch.

Check the knees separately from the waist. Even when a belly clears the ground, a deep crouch can drive a short shin below it. The camera cue uses the smaller of the measured clearance and a fraction of the ankle-to-hip height. A moving foot needs more spare height than a planted foot. After solving, compare both kinds of crouch and look for a heel that slides as the body rises.

A long brush behind an upright body can look like a third leg to the fitter. The first pass looks for two matching feet and a broad mass behind them. After tracking, a qualifying tail gets one extra joint. The solver reads the pelvis motion, adds a small lag and predicts how high to lift the tip before a landing. It uses the convex hull of the tail to check contact with the floor. A safety cap limits the lift on extreme poses.

A narrow tip directly behind both boots can escape that first pass. If an ankle sits far behind its knee and both forearms are unusually short, inspect the floor at two heights. On a biped with high local stretch, two matching boot prints and a separate centre print warrant a second timing test. The `footprints` repair needs a confirmed failure at that timing. It refits both feet and sleeves around the centre of the front pair. A change of origin leaves the source coordinates recoverable. A pivot added after tracking lifts the trailing tip. Check `offset-before.json` for the original failure and step through the final export from the side.

`skeleton.json` always describes the camera and tracking points. When an extra joint is present, `export-skeleton.json` describes the final hierarchy. The `tail` section of `receipt.json` records minimum clearances before and after correction, in centimetres. Review any negative clearance and watch for sliding feet in the side view.
