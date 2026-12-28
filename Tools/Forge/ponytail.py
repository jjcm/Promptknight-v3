"""A high, hanging ponytail or braid fitted to the reconstructed surface.

The scalp is often a single shell with the tie, and the lower ends can
arrive attached to the chest in the base rig. Find the free lock by
connectivity below the tie. Keep the attachment pinned to the skull.
"""

import copy
import re

import numpy as np
from scipy import sparse
from scipy.ndimage import gaussian_filter1d
from scipy.spatial.transform import Rotation


def outline(mesh, head, height, fan=False):
    """Identify the attachment by lowering a horizontal cut from the crown."""
    verts = mesh["v"]
    # Collapse UV duplicates for topology only. Never merge texture islands.
    unique, inverse = np.unique(verts.round(4), axis=0, return_inverse=True)
    inverse = inverse.ravel()
    points = (unique - head) / height
    x, y, z = points.T
    corners = inverse[mesh["f"]]
    edges = sparse.csr_matrix(
        (np.ones(corners.size, "u1"), (corners.ravel(), np.roll(corners, 1, axis=1).ravel())),
        shape=(len(points), len(points)),
    )
    # A cut through the jacket, cheek or a shoulder is not a hanging lock.
    field = (x < .055) & (x > -.35) & (abs(y) < .164) & (z > -.343)
    high = min(.196, z[field].max(initial=-1) - .014)
    for ceiling in np.arange(high, .018, -.005):
        region = np.flatnonzero(field & (z < ceiling))
        if len(region) < 88:
            continue
        box = edges[region][:, region]
        _, labels = sparse.csgraph.connected_components(box, directed=False)
        counts = np.bincount(labels)
        for part in np.flatnonzero(counts >= 65):
            ids = region[labels == part]
            pv = points[ids]
            lo, hi = pv.min(0), pv.max(0)
            depth, width, length = hi - lo
            # A high tied fan can spread wider than the length of its
            # hanging section. Only admit that case for a substantial rear
            # component whose entire top edge connects to the crown.
            limit = 1.42 if fan else .94
            if fan and (len(ids) < 216 or hi[0] > -.041 or depth > .742*length or
                        hi[2] < .066 or width > .15 or width < .748*length):
                continue
            if not (.071 < length < .402 and .009 < depth < .82 * length
                    and .013 < width < min(.19, limit * length)):
                continue
            if hi[0] > -.012 or hi[2] < ceiling - .009 or lo[2] > .047:
                continue
            if abs(pv[:, 1].mean()) > .048 or pv[:, 0].mean() > -.041:
                continue
            border = np.setdiff1d(edges[ids].indices, ids)
            if not len(border) or z[border].min() < ceiling - 1e-5:
                continue
            # Require the only connection to be a tether at the top.
            if np.ptp(x[border]) > .098 or np.ptp(y[border]) > .136:
                continue
            cut = np.isin(inverse, ids)
            root = unique[border].mean(0)
            top = height * ceiling + head[2]
            tip = unique[ids][pv[:, 2] < lo[2] + .058 * length].mean(0)
            base = height * lo[2] + head[2]
            span = top - base
            # Find the centre of the silhouette in each band. Sampling
            # percentiles prevents dense knots in the texture from pulling
            # the spine through a curl on one side of the braid.
            v = verts[cut]
            u = (top - v[:, 2]) / span
            samples = []
            for station in np.linspace(.025, .96, 16):
                near = v[np.abs(u - station) < .069]
                if len(near) < 3:
                    break
                samples.append(np.percentile(near, [4, 96], axis=0).mean(0))
            if len(samples) != 16:
                continue
            curve = gaussian_filter1d(np.vstack((root, samples, tip)), 1.35, axis=0, mode="nearest")
            s = np.array([.082, .231, .421, .611, .802])
            joints = np.column_stack([
                np.interp(s, (top - curve[:, 2]) / span, curve[:, k]) for k in (0, 1)
            ] + [top - span * s])
            return dict(ids=np.flatnonzero(cut), spine=joints, tip=tip, span=span, u=u,
                        station=s, fan=fan)


def locate(actor):
    if actor.kind != "biped":
        return
    if not re.search(r"\b(pony[ -]?tail|high braid|loose braid|long braid)\b",
                     actor.spec.get("prompt", ""), re.I):
        return
    if "head" not in actor.index or any(k.startswith("braid") for k in actor.names):
        return
    return (outline(actor.surface(), actor.at("head"), actor.h) or
            outline(actor.surface(), actor.at("head"), actor.h, fan=True))


def influences(t, station):
    """A cubic uniform B-spline reaches zero speed at the pinned root."""
    # The first interval repeats the head so that the weights and slope
    # match at continuously welded triangles across the cut.
    u = np.interp(t, np.r_[0., station, 1.], np.arange(len(station) + 2)) - 1.
    p = np.floor(u).astype(int)
    w = u - p
    weights = np.column_stack([(1. - w)**3, 4. - 6.*w*w + 3.*w**3,
                               1. + 3.*w + 3.*w*w - 3.*w**3, w**3]) / 6.
    ids = np.clip(p[:, None] + np.arange(-1, 3), 0, len(station))
    out = np.zeros((len(u), len(station) + 1))
    np.add.at(out, (np.arange(len(t))[:, None], ids), weights)
    order = np.argsort(-out, axis=1)[:, :4]
    return order, np.take_along_axis(out, order, axis=1)

def dynamics(actor, poses, fit, hz, loop):
    """Solve in head space using the filmed translation and angular acceleration."""
    from secondary import derivatives, response
    j = actor.index["head"]
    neck = np.stack([p.p[j] for p in poses])
    rot = np.stack([p.r[j] for p in poses])
    rigid = neck + rot @ (fit["tip"] - actor.p[j])
    # Measure down the lock as well as at the tie. This picks up angular
    # acceleration during a fast head turn even if the tie barely translates.
    v, acc = derivatives(neck + .74 * (rigid - neck), hz, loop)
    gravity = np.array([0., 0., -981.])
    mode = "wrap" if loop else "nearest"
    g = np.einsum("nij,nj->ni", rot.transpose(0, 2, 1), gravity - .87*acc - 2.3*v)
    g = gaussian_filter1d(g - gravity, max(.64, .027 * hz), axis=0, mode=mode)
    span = fit["span"]
    # A long lock moves more slowly. Increasing lag down the chain lets
    # the ends follow through even after the head has come to rest.
    down = fit["tip"] - fit["spine"][0]
    down /= np.linalg.norm(down)
    torque = np.cross(down, g) / max(span * .64, 10.)
    bend = []
    for k, (gain, cap) in enumerate(zip([.52, .49, .40, .31, .24], [.23, .25, .24, .22, .19])):
        natural = np.interp(span, [14., 28., 51.], [4.08, 2.86, 2.29]) - .212*k
        force = response(torque, hz, natural, .54, loop) * gain
        size = np.maximum(1.e-9, np.linalg.norm(force, axis=1, keepdims=True))
        bend.append(force * (np.tanh(size/cap) * cap/size))
    # A full fan has a short, stiff transition from the tied section.
    return np.stack(bend, 1) * (.65 if fit.get('fan') else 1.)


def smooth_bound(lower, hz, loop):
    """An attack and decay envelope that never undershoots a contact."""
    half = max(2, int(hz * .115))
    padded = np.pad(lower, half*2, mode="wrap" if loop else "edge")
    lifted = padded.copy()
    for i in range(1, half+1):
        cost = .29 * (i/half)**1.72
        np.maximum(lifted, np.roll(padded,i)-cost, out=lifted)
        np.maximum(lifted, np.roll(padded,-i)-cost, out=lifted)
    x = gaussian_filter1d(lifted, max(.52, hz * .023))[2*half:-2*half]
    return np.maximum(x, lower)


def garment(actor, fit, poses):
    """Rear of the moving jacket, including a raised shoulder on each side.

    The tie of a wide fan can be above the collar but its outer edge can
    brush an epaulette. Compute a conservative envelope in each filmed
    torso frame. At gaps between samples its height falls off linearly.
    """
    m=actor.surface()
    collar=fit["cloth"]
    verts=m["v"][collar].astype("f")
    joints=m["joints"][collar]
    weights=m["weights"][collar]
    chest=actor.index['chest']
    rot=np.stack([p.r for p in poses]).astype("f")
    pos=np.stack([p.p for p in poses]).astype("f")
    rotation=np.transpose(rot[:,chest],(0,2,1))
    t=pos-np.einsum("nbij,bj->nbi",rot,actor.p)
    t=np.einsum("nij,nbj->nbi",rotation,t-pos[:,chest,None])+actor.p[chest]
    r=rotation[:,None]@rot
    points=np.zeros((len(poses),len(verts),3),'f')
    for k in range(4):
        for j in np.unique(joints[:,k]):
            ids=np.flatnonzero((joints[:,k]==j)&(weights[:,k]>.001))
            if not len(ids):continue
            xyz=verts[ids]@r[:,j].transpose(0,2,1)+t[:,j,None]
            points[:,ids]+=xyz*weights[None,ids,k,None]
    # In (Z,Y), with a cell spacing of about .68 cm for an adult.
    unit=.00385*actor.h
    origin=actor.at("head")[[2,1]]-np.array([.242,.217])*actor.h
    size=(101,114)
    at=np.rint((points[:,:,[2,1]]-origin)/unit).astype(int)
    rows=np.arange(len(poses))[:,None]
    wall=np.full((len(poses),*size),-2.*actor.h,'f')
    z,y=at.transpose(2,0,1)
    inside=(z>=0)&(z<size[0])&(y>=0)&(y<size[1])
    f,p=np.nonzero(inside)
    np.maximum.at(wall,(f,z[f,p],y[f,p]),-points[f,p,0])
    # Extend half of the spacing in each direction before the falloff.
    from scipy.ndimage import maximum_filter
    wall=maximum_filter(wall,size=(1,3,3))
    for dim,cost in [(1,1.82),(2,1.46)]:
        a=np.moveaxis(wall,dim,-1)
        distance=(np.arange(a.shape[-1])*unit*cost).astype('f')
        up=np.maximum.accumulate(a+distance,axis=-1)-distance
        down=np.maximum.accumulate((a-distance)[:,:,::-1],axis=-1)[:,:,::-1]+distance
        a[:]=np.maximum(up,down)
    def query(local):
        loc=(local[:,:,[2,1]]-origin)/unit
        grid=np.clip(loc,0,np.array(size)-1.001)
        z,y=grid.astype(int).transpose(2,0,1)
        wz,wy=(grid-np.floor(grid)).transpose(2,0,1)
        q0=wall[rows,z,y]*(1.-wy)+wall[rows,z,y+1]*wy
        q1=wall[rows,z+1,y]*(1.-wy)+wall[rows,z+1,y+1]*wy
        d=np.abs(grid-loc)
        return (q0+(q1-q0)*wz)+local[:,:,0]-unit*(1.82*d[:,:,0]+1.46*d[:,:,1])
    return query

def shoulder_samples(actor,fit):
    m=actor.surface()
    points=(m['v']-actor.at('head'))/actor.h
    x,y,z=points.T
    mask=(abs(y)<.201)&(x<.051)&(z>-.201)&(z<.081)
    mask[fit['ids']]=False
    # Only use clothing with actual influence below the head. The hair
    # rooted in the skull can never be separated by this pose solve.
    moving=(m["weights"]*(m["joints"]!=actor.index["head"])).sum(1)
    ids=np.flatnonzero(mask&(moving>=.415))
    order=ids[np.argsort(x[ids])]
    ij=np.rint(points[order][:,[1,2]]/.00336).astype(int)
    return order[np.unique(ij,axis=0,return_index=True)[1]]

def integrate(actor, poses, fit, hz, loop, collide=True):
    head, torso = actor.index["head"], actor.index["chest"]
    rest = np.vstack((actor.p[head], fit["spine"]))
    roots = np.stack([p.p[head] for p in poses])
    basis = np.stack([p.r[head] for p in poses])
    back = np.stack([p.r[torso].T for p in poses])
    offset = np.stack([p.p[torso] for p in poses])
    n = len(poses)
    force = dynamics(actor, poses, fit, hz, loop)
    field=garment(actor,fit,poses) if fit.get('fan') and collide else None
    def world():
        r = Rotation.from_rotvec(force.reshape(-1,3)).as_matrix().reshape(n,-1,3,3)
        centers, turns = [roots], [basis]
        for k in range(1, len(rest)):
            centers.append(centers[-1] + turns[-1] @ (rest[k]-rest[k-1]))
            turns.append(turns[-1] @ r[:,k-1])
        return np.stack(centers, axis=1), np.stack(turns, axis=1)
    def distances(positions, rotations):
        # A conservative profile of the jacket, in chest coordinates.
        # The driven points include four skin weights at each sample.
        probes, w, grid, depth = fit["profile"]
        deformed = np.zeros((n, len(probes), 3))
        for k in range(len(rest)):
            good = w[:, k] > 0.
            if not good.any():
                continue
            points = (probes[good]-rest[k]) @ rotations[:, k].transpose(0,2,1)
            deformed[:, good] += (points + positions[:, k,None,:]) * w[good,k,None]
        local = (deformed-offset[:,None,:]) @ back.transpose(0,2,1) + actor.p[torso]
        # Ease out above the top of the collar so a tilting head cannot
        # introduce a one-frame step when a sample crosses the last row.
        wall = np.interp(local[:,:,2], grid, depth)
        dz = np.maximum(0., np.maximum(local[:,:,2]-grid[-1], grid[0]-local[:,:,2]))
        dy = np.maximum(0., np.abs(local[:,:,1]) - .079*actor.h)
        excess = wall + local[:,:,0] - 2.4*dz - 1.43*dy
        if field is not None:
            excess=np.maximum(excess,field(local))
        size = np.maximum(6., fit["spine"][0,2] - probes[:,2])
        return np.max((excess + 1.01) / size, axis=1)
    if collide:
        # Keep the root behind the collar, spreading the correction down
        # the curve. Higher sections carry most of the weight of a swing.
        # A sideways glance turns the axis of the contact correction.
        # Pull toward the rear of the jacket in the head's local frame.
        normal = -(back @ basis)[:,0]
        toward = np.cross(np.array([0.,0.,-1.]), normal)
        toward /= np.maximum(.62, np.linalg.norm(toward,axis=1,keepdims=True))
        used = np.zeros(len(poses))
        for iteration in range(5):
            excess = distances(*world())
            if excess.max() < .001:
                break
            amount = np.minimum(np.clip(smooth_bound(excess, hz, loop), 0., .32), .82-used)
            used += amount
            force += amount[:,None,None] * toward[:,None,:] * np.array([.84,.55,.21,.064,.011])[None,:,None]
    centers, turns = world()
    tip = centers[:,-1] + turns[:,-1] @ (fit["tip"]-rest[-1])
    rigid = roots + basis @ (fit["tip"]-rest[0])
    travel = tip - rigid
    return centers[:,1:], turns[:,1:], travel, distances(centers,turns)


def profile(actor, fit, weights):
    """A compact rear envelope and distributed surface samples on the braid."""
    from scipy.ndimage import maximum_filter1d, gaussian_filter1d
    m = actor.surface()
    x, y, z = m["v"].T
    head = actor.at("head")
    h = actor.h
    mask = ((abs(y)<.079*h) & (x<head[0]) & (z>head[2]-.365*h) & (z<=head[2]+.006*h))
    mask[fit["ids"]] = False
    if mask.sum()<28:
        return
    grid = np.linspace(z[mask].min(), z[mask].max(), 84)
    depth = np.full(len(grid), -np.inf)
    np.maximum.at(depth, np.clip(np.searchsorted(grid,z[mask]),0,len(grid)-1), -x[mask])
    found = np.isfinite(depth)
    depth = np.interp(grid, grid[found], depth[found])
    depth = gaussian_filter1d(maximum_filter1d(depth,3), 1.)
    # Sample front and sides so that the code handles a yawed head too.
    centers = m["v"][fit["ids"]]
    ids = []
    for a in np.arange(.15,1.,.05):
        inside = np.flatnonzero((fit["u"]>=a)&(fit["u"]<a+.05))
        if not len(inside):
            continue
        footprint = centers[inside,:2]
        dirs = np.array([[1.,0],[.51,.86],[.51,-.86],[0,1],[0,-1]])
        ids.extend(inside[np.argmax(footprint@dirs.T,axis=0)])
    if fit.get('fan'):
        fit["cloth"]=shoulder_samples(actor,fit)
        # Gather front-facing support points at several lateral offsets.
        order=np.argsort(-centers[:,0])
        ij=np.rint(centers[order,1:]/(.00526*actor.h)).astype(int)
        ids.extend(order[np.unique(ij,axis=0,return_index=True)[1]])
    ids = np.unique(ids)
    return centers[ids], weights[ids], grid, depth

def install(actor, clips):
    fit = locate(actor)
    if fit is None:
        return actor, clips, None
    order, weights = influences(fit["u"], fit["station"])
    dense = np.zeros((len(order), 6))
    np.put_along_axis(dense, order, weights, axis=1)
    fit["profile"] = profile(actor, fit, dense)
    if fit["profile"] is None:
        return actor, clips, None
    head = actor.index["head"]
    n = len(actor.names)
    palette = np.r_[head, np.arange(n, n+5)]
    report = {}
    prepared = {}
    for key, track in clips.items():
        poses = track["poses"]
        loop = bool(track.get("loop", False))
        hz = (len(poses) - (not loop))/track["length"]
        if not 1. < hz < 420.:
            raise ValueError("Invalid braid sample rate")
        centers, turns, travel, residual = integrate(actor, poses, fit, hz, loop)
        paths = []
        for i, source in enumerate(poses):
            dest = copy.copy(source)
            dest.p = np.vstack([source.p, centers[i]])
            dest.r = np.concatenate([source.r, turns[i]])
            paths.append(dest)
        prepared[key] = dict(track, poses=paths)
        distance = np.linalg.norm(travel, axis=1)
        step = np.linalg.norm(np.diff(travel, axis=0), axis=1)
        seam = np.linalg.norm(travel[-1]-travel[0]) if loop else 0.
        report[key] = dict(peak_cm=round(float(distance.max()),4),
                           seam_cm=round(float(seam),4),
                           p95_cm=round(float(np.quantile(distance,.95)),4),
                           max_step_cm=round(float(step.max()),4),
                           guard=round(float(residual.max()),5),hz=round(hz,3))
        if not np.isfinite(turns).all() or not np.isfinite(distance).all():
            raise ValueError("Non-finite braid motion in " + key)
    actor.p = np.vstack([actor.p, fit["spine"]])
    actor.parent = np.r_[actor.parent, head, np.arange(n,n+4)]
    actor.rel = actor.p - actor.p[actor.parent]
    actor.rel[0] = actor.p[0]
    names = ["braid"+str(i) for i in range(5)]
    actor.names = list(actor.names) + names
    actor.index = {k:i for i,k in enumerate(actor.names)}
    for track in prepared.values():
        for frame in track["poses"]:
            frame.a, frame.idx = actor, actor.index
    surface = actor.surface()
    surface["joints"][fit["ids"]] = palette[order]
    surface["weights"][fit["ids"]] = weights
    return actor, prepared, dict(names=names,length=fit["span"], vertices=len(order), track=report)
