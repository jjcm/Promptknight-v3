"""Keep a rehearsed grip when the strain solver rounds a forearm into the handle.

Called only when every filmed swing failed the normal final check and an
actual intersection was measured. Protect those vertices with the rig's
pre-stretch weights and feather into the optimized weights along mesh edges.
The *same* clearance check must then approve the actual result.
"""
from production_checkpoint import pending
from pathlib import Path

import numpy as np
import scipy.sparse as sp


def feather(surface, original, strikes, joint_count):
    # Weld UV duplicates exactly as the strain solve does. No diffusion
    # through open air from an elbow to the torso or the other arm.
    vertices, ids, inv = np.unique(np.round(surface["v"].astype("d"), 3), axis=0,
                                  return_index=True, return_inverse=True)
    inv = inv.ravel()
    faces = inv[surface["f"]]
    hit = np.unique(inv[np.asarray(strikes, dtype=np.int64)])
    fixed = np.zeros(len(vertices))
    fixed[hit] = 1.
    pairs = np.vstack([faces[:, [0,1]], faces[:, [1,2]], faces[:, [2,0]]])
    graph = sp.coo_matrix((np.ones(len(pairs)), pairs.T), shape=(len(ids), len(ids))).tocsr()
    graph = graph + graph.T
    graph.data.fill(1.)
    degree = np.maximum(1., graph.sum(1).A.ravel())
    core = (fixed + graph @ fixed) > 0.
    fixed[core] = 1.
    for _ in range(8):
        fixed = .35 * fixed + .65 * (graph @ fixed) / degree
        fixed[core] = 1.
    use = np.flatnonzero(fixed >= .01)
    # The old and new weights have different bone indices, even when
    # both are already sorted. Mix in joint space before reducing to four.
    blend = np.zeros((len(use), joint_count))
    for m, w in ((original, fixed[use]), (surface, 1. - fixed[use])):
        part = ids[use]
        np.add.at(blend, (np.arange(len(use))[:, None], m["joints"][part]), m["weights"][part]*w[:, None])
    chosen = np.argsort(-blend, axis=1, kind="stable")[:, :4]
    weights = np.take_along_axis(blend, chosen, axis=1)
    totals = weights.sum(axis=1, keepdims=True)
    if not (np.isfinite(weights).all() and np.min(weights) >= 0 and np.min(totals) > 0):
        raise ValueError("Invalid hand contact weights")
    weights /= totals
    selected = np.flatnonzero(fixed[inv] >= .01)
    rows = np.searchsorted(use, inv[selected])
    out = {**surface, "weights":surface["weights"].copy(), "joints":surface["joints"].copy()}
    out["weights"][selected] = weights[rows]
    out["joints"][selected] = chosen[rows]
    return out, len(selected)


def install(folder, model):
    target = folder / "surface.npz"
    with pending(target) as stream:
        np.savez(stream, **model)
        (folder / "body.bin").unlink(missing_ok=True)


def protect(role, collisions, validate):
    import courier
    import pose
    folder = Path(courier.read(Path("assets")/role/"creature.json")["bind"])
    source = folder / "anchors.npz"
    if not source.exists():
        return
    actor = pose.Actor(folder)
    if actor.kind != "biped":
        return
    with np.load(source, allow_pickle=False) as data:
        original = dict(data)
    model = actor.surface()
    if not np.array_equal(original["layout"], actor.p) or original["weights"].shape != model["weights"].shape:
        raise ValueError("The mallet anchors do not belong to this rig")
    accepted = False
    try:
        for take, strikes in sorted(collisions.items(), key=lambda item:len(item[1])):
            if not strikes:
                continue
            proposal, count = feather(model, original, sorted(strikes), len(actor.names))
            install(folder, proposal)
            result = validate()
            if result.get("selected"):
                accepted = True
                courier.save(Path("runs")/role/"protected.json",
                             dict(source=take, touching=len(strikes), feathered=count,
                                  vertices=len(model["v"]), selected=result["selected"]["take"]))
                return result
    finally:
        if not accepted:
            install(folder, model)
