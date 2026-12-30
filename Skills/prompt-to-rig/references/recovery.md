# Recover the earliest failed step

Keep a clean starting point and a new folder per attempt. Use the lowest-cost reversible correction supported by evidence. Never delete the bad result before recording the reason and the before and after numbers.

| First symptom | Inspect | Next attempt |
| --- | --- | --- |
| Wrong stance | Plan and source artwork | Describe the visible feet, wing posture or tentacles. Correct the drawing before reconstruction. |
| Missing foot, cut tail, detached face | Input edges, alpha, sketch scores | Restore the source silhouette. A rig cannot recreate missing anatomy. |
| A thumbnail fails before drawing | Check the encoder dimensions after rounding | Use `--reference` for a guide. The local adapter fits the image to the encoder grid and adds a border on extreme shapes. A finished `--input` cutout still needs at least 256 px on each edge. |
| An arm touches the frame | Original unmasked edge pixels | Pad a complete drawing only if there is visible background all around it. Ask for a more distant view when any body part leaves the frame. |
| Motorbike and legs fuse | Side view, boot gaps and wrist clearance | If a dismounted version fits the brief, keep a miniature of the vehicle on the back. Preserve the requested riding pose when it is essential and flag it for a separate vehicle rig. |
| GPU memory runs out during simplification | Triangle counts before and after preflight | Above 24 million faces, the sculpt command first merges nearby vertices on the CPU. Check the extremities and inspect the color bake. Geometry alone cannot restore lost material data. |
| Web between feet | Side and underside of the mesh | Check for a flat cast-shadow sheet. The crawler retry tests evidence near the floor before trimming. Preserve real connected feet. |
| One set of walking legs fails | Landmark image and contact count | Mirrored walking supports are a bounded retry. Check that the raised claws are still separate from walking feet. |
| Centre of a robe tears as the legs separate | Check the hem at several heights, both boots and both free hands | If only stretch fails before filming, the fitter can blend both knees across a closed hem. Keep the toes independent. Inspect a deep crouch for pinching. |
| Shoulders pivot at the cuffs | Compare shoulder span with combined reach and inspect both sleeve ridges | Check for a continuous hem and two similar sleeves. Rerun the bind on the original sculpt. Verify the joints before capturing any more video. |
| Full weight correction pulls skin too far | Compare the original and proposed vertex paths, including the elbow and clothing beside it | Before filming, try one shorter correction from the untouched weights if stretching was the only defect. Keep at most four influences. Limit the motion of each vertex under rotations of its whole parent chain, then check fresh poses on the saved weights. If the worst edge grows or a seam opens, discard the attempt. |
| Wrong sleeve follows torso | Stretch in normal and shifted stress poses | Refit weights before buying film. The compact biped pass handles stocky clothing only after earlier repairs fail. |
| A folded bike floats behind a rider | Check the side view. Trace the connected surface up from each sole and check both hand openings. | On a separated two-legged rider, the fitter can move an isolated bike pack as a unit and seat it against the chest. Check both contacts through movement. Redraw if the wheels meet the soles, the rider is fused to the bike or the player wanted a different pose. |
| Level wings disappear into the torso | Look from above for a sharp drop in thickness between breast and wing. Check for a matching drop on the opposite side. | If the ordinary shoulder search fails, the fitter can use those two breaks to position the shoulders. Check that both outer tips can still grip. |
| The boots clear the floor but the belly or a hand goes through it | Track the lowest weighted vertex on every frame. Identify its strongest joint and the foot contact interval. | Before filming, separate the overhang from the shin and the low cuff from the waist. On a captured gait, keep the supporting leg fixed and test a short swing on the free side. The game does that last step during its motion edit. |
| Octopus rear arm missing | Visible tips, front and back | Inspect the radial retry. Reject merged, duplicated or visibly artificial limbs. |
| Low confidence on only one view | Divider, array axes, panel width, color and first frame | Recalibrate and retrack the same film. For a frames by height by width array, split the width dimension. Verify that neither view has lost rows. |
| Detections appear correct but move out of phase | Height disagreement, retime and residuals | Verify the views really share an action. Check left and right labels. Reuse the calibrated tracks when possible. |
| One extreme pose tears | First bad frame in inspection, highest edge ratios, coincident vertex separation | Refit the surface. Keep the take if the landmark and camera contract still holds. Avoid freezing the limb or relaxing limits. |
| Multiple bad frames, moving divider, wrong anatomy or missing view | Actual film at full frame size | Correct the prompt and request a new take only after confirming that the evidence cannot be read back. Respect the user's budget. |
| A hand or cheek misses the first camera pose | Measure both hand surfaces on the prop in addition to the palm targets | If the firing hand cannot pull back far enough, let the clavicle rotate and bend the arm again. Keep the opposite hand planted and the stock out of the sleeve. For cheek contact, try a small neck tilt and check the eye line. Reuse the same camera count. |
| Palm leaves a grip as the elbow folds | Measure the desired wrist distance from the shoulder throughout recoil. A two-link arm can reach only between the absolute difference and the sum of its link lengths. | Check the inner limit as well as the outer one. In the game, we turn the clavicle just enough to seat the hand and project the elbow onto the intersection of the upper arm and forearm spheres. Reject a new sleeve collision, large shoulder jump or broken loop. For a very uneven arm, try lowering the carry or reload position. |
| Hand floats off a prop only in the game | Compare the posed hand surface before and after packing weights and rotations. Check the moving prop at the same frame. | Measure both the gap and how deeply the mesh intersects. Keep a consistent offset between related clips and exclude deliberate releases. Replay the transitions in the target engine. |
| Broken fingers, eyes, shoulder or prop clearance despite a pass | Three viewing angles and a close frame at speed | Hold the asset for visual review. The workshop's locomotion check cannot validate weapons or facial detail. |

## What counts as passing here

* A successful build ends with `passed` true in its receipt and a final `character.glb`. The presence of a partial folder is insufficient.
* The reader rejects missing views, unbounded arrays, wrong digests, invalid confidences and mismatched names. The CPU fit measures two silhouettes. Both must reach a median intersection over union of at least 0.53 and a tenth percentile of at least 0.34. A retry also has to improve a combined score without sacrificing either camera or allowing a large jump in joint acceleration.
* The motion screen requires a worst weighted projection axis below 15 layout pixels and mean raw view-height disagreement below 45 pixels. It is specific to the workshop's locomotion takes.
* The independent glTF reader tests weights, joint ancestry, inverse binds, key alignment, quaternion signs, displacement and deformation. For sufficiently long mesh edges, the per-frame 99th and 99.9th percentiles of stretched length over rest length must stay below 3.25 and 7.4. Coincident seam separation must stay under one centimetre. A repeated rest pose fails.
* Keep a separate human decision on silhouette, pose, contact, motion rhythm and likeness. Counts in the workshop concern a single clip. They are not a fleet-wide success rate.

For each incident, retain the stage, failing check, body family, attempted method, holdout result and final outcome. Use aggregate counts for public reporting. Keep account identifiers, private prompts, media, model weights and operator paths out of the report.

## Count outcomes per request

Save a receipt for the last valid stage, then choose one correction. Rerunning a saved action should consume an existing recording when it still matches the current source and camera. Send ambiguous evidence for review. Use a bounded list of approved repairs and run the usual checks again. A disconnected service means the attempt is pending.

For a batch, count accepted requests that have a final outcome. Give each request one row even if it needed several takes. Report the fraction sent for review, the fraction still failing among the reviewed requests, and total failures divided by all completed requests. Record missing evidence and cancellations separately. Never count a replay of the same request as another delivery.
