"""Measure the handoff from a ledge climb into running on the actual deck.

Use -NightCheck -NightStunts -NightSkinTrace -NightDeckExit -NightHz=<fps>.
The phase in the trace keeps running beyond 1. The first frame with phase at
least 1 is the first walking update. The capsule starts that update as much
as 2.3 cm above the deck. The two flying families are exempt from footfall.
"""
from argparse import ArgumentParser
import csv
import json
import numpy as np
from scipy import sparse
from skin_motion import Skin, SAVED, norm


def floor_samples(s, frames):
    # Expand the affine skinning once per pose. Each row of the sparse
    # matrix is a vertex. Nonempty blocks point at its weighted joints.
    idx, slot = np.nonzero(s.weights)
    bind = np.column_stack((s.p, np.ones(len(s.p))))
    b = len(s.bones)
    op = sparse.csr_matrix(((bind[idx] * s.weights[idx, slot, None]).ravel(),
                            (idx.repeat(4), (4*s.links[idx, slot, None].astype(int) +
                                             np.arange(4)).ravel())), shape=(len(s.p), 4*b))
    out = []
    for start in range(0, len(frames), 36):
        f = frames[start:start+36]
        affine = np.concatenate((s.spin[f], s.off[f, :, :, None]), axis=3)
        xz = affine[:, :, ::2].transpose(1, 3, 0, 2).reshape(4*b, -1)
        samples = (op @ xz).reshape(len(s.p), len(f), 2)
        samples -= s.lip[None, f, ::2]
        gap = np.where(samples[:, :, 0] >= -6., samples[:, :, 1], np.inf)
        out.extend(gap.min(axis=0))
    return np.array(out)


def signature(s):
    import hashlib
    h = hashlib.sha256()
    h.update(json.dumps(s.bones).encode())
    for a in (s.p, s.tri, s.weights, s.links, s.rest, s.info):
        h.update(a.tobytes())
    return h.hexdigest()


def profile(tag):
    path = SAVED.parent/(tag+'.csv')
    rigs = {}
    for row in csv.DictReader(path.open()):
        assert row['part'] == 'climb'
        rigs[row['skin']] = row['rig']
    result = []
    for key in sorted(rigs):
        s = Skin(tag, key)
        assert np.array_equal(np.unique(s.test), [6, 7, 8])
        assert len(np.unique(s.rate)) == 1
        hz = int(s.rate[0])
        sign = signature(s)
        for test, height in [(6, 162), (7, 230), (8, 102)]:
            seq = np.flatnonzero(s.test == test)
            assert np.all(np.diff(s.phase[seq]) > 0)
            i = seq[np.flatnonzero(s.phase[seq] >= 1.)[0]]
            assert i > seq[0] and seq[-1]-i > hz*.32, (key, test)
            f = np.arange(i-1, seq[-1]+1)
            p = s.at[f] - s.lip[f, None]
            motion = np.diff(p, axis=0)
            gap = floor_samples(s, f)
            assert np.all(np.isfinite(gap)), (key, test)
            contact = np.flatnonzero(gap[1:] <= 3.5)
            result.append(dict(skin=key, rig=rigs[key], height=height, hz=hz,
                frames=len(seq), stamp=sign, exit=int(i-seq[0]),
                flight_cm=gap[0], floor_cm=gap[1], min_cm=min(gap[1:]),
                root_change_cm=norm(motion[0, 0]), root_dz_cm=motion[0, 0, 2],
                max_bone_cm=norm(motion[0]).max(),
                max_relative_cm=norm(motion[0]-motion[0, 0]).max(),
                contact_delay_ms=1000.*contact[0]/hz if len(contact) else None))
    return result


def summarize(rows):
    ground = [r for r in rows if r['rig'] not in ('ray', 'hover')]
    touch = [r for r in ground if r['floor_cm'] <= 3.5]
    foot = [r for r in ground if r['rig'] == 'biped']
    body = [r for r in ground if r['rig'] in ('radial', 'serpent')]
    return dict(landings=len(rows), ground=len(ground), within_35mm=len(touch),
                close_and_clear=int(sum(-1 <= r['floor_cm'] <= 3.5 for r in ground)),
                biped_first_frame_max_cm=max((r['floor_cm'] for r in foot), default=None),
                biped_first_frame_median_cm=np.median([r['floor_cm'] for r in foot]) if foot else None,
                soft_body_root_change_cm=max((r['root_change_cm'] for r in body), default=None),
                worst_first_frame_cm=min(r['floor_cm'] for r in rows),
                worst_runout_cm=min(r['min_cm'] for r in rows),
                max_root_step_cm=max(r['root_change_cm'] for r in rows))


def main():
    p = ArgumentParser(description=__doc__)
    p.add_argument('tags', nargs='+')
    p.add_argument('--earlier', nargs='+')
    p.add_argument('--out', type=str)
    args = p.parse_args()
    report = dict(method='Replay the same three ledges in Unreal through 0.43 s of walking. Measure the lowest skinned point over the deck in cm. Negative values indicate penetration. Root steps are in the ledge frame. Capsule clearance is up to 2.3 cm on the first walking step.')
    signatures = []
    for which, names in (('before', args.earlier), ('after', args.tags)):
        if not names:
            continue
        rows = [r for tag in names for r in profile(tag)]
        stamps = {(r['hz'], r['skin'], r['height']): r.pop('stamp') for r in rows}
        assert len(stamps) == len(rows)
        signatures.append(stamps)
        stats = summarize(rows)
        print(which, json.dumps(stats))
        report[which] = dict(sources=names, summary=stats, rows=rows)
    if len(signatures) == 2:
        assert signatures[0] == signatures[1], 'Geometry, weights, actor or clock changed'
    if args.out:
        from pathlib import Path
        Path(args.out).write_text(json.dumps(report, allow_nan=False, indent=2)+'\n')


if __name__ == '__main__':
    main()
