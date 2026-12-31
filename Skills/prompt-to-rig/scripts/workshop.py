"""Production bind and solve adapters for an isolated, single-character workspace."""
import hashlib
import io
import json
import os
from pathlib import Path
import re
import shutil
import struct
from types import SimpleNamespace
import zipfile

import numpy as np
from PIL import Image

from glb_io import GLB, at, require

MOVEMENTS = ('idle', 'walk', 'run', 'sprint')


def dump(path, value):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, indent=2, ensure_ascii=False, allow_nan=False) + '\n', encoding='utf8')


def load(path):
    return json.loads(Path(path).read_text('utf8'))


def digest(path):
    h = hashlib.sha256()
    with Path(path).open('rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            h.update(chunk)
    return h.hexdigest()


# An offline description adapter. The game uses a vision-language model
# instead. Unclear anatomy should stop here, before any frame is commissioned.
def route(description):
    from brief import SIZES
    import crawler_brief
    text = ' '.join(description.split())
    require(2 < len(text) <= 640, 'Describe one character in 3–640 characters')
    normal = re.sub(r"[-_/]+", " ", text.casefold())

    def match(pattern, *, subject=False):
        # Accessories such as a dog carrying a lantern or a knight in a
        # crab costume are poor signals for the underlying anatomy.
        body = re.split(r"\b(?:dressed as|wearing|carrying|holding|with|in an?|in the)\b", normal, 1)[0]
        return re.search(r"\b(?:" + pattern + r")\b", body if subject else normal)

    if match(r'(?:three|five|seven|nine|eleven|twelve|3|5|7|9|1[1-9]|[2-9]\d+|twenty) (?:walking )?(?:legs?|legged|feet)'):
        raise ValueError('No symmetric walking template for this leg count')
    if match(r'(?:six|four|two|ten|twelve|[246]|10|12) (?:\w+ ){0,2}tentacles'):
        raise ValueError('Radial fitting requires eight tentacles')

    winged = False
    if match(r'(?:four|4) (?:walking )?legs') and match(r'mantis|crab|spider|insect', subject=True):
        raise ValueError('This workshop expects three to five pairs of walking insect legs')
    if match(r'on (?:all )?fours?|(?:four|4) (?:paws|feet|legs)|quadruped|(?:four|4) legged|centaur'):
        kind = 'quadruped'
    elif match(r'biped(?:al)?|standing upright|on (?:two|2) (?:\w+ ){0,2}(?:legs|feet|paws)|humanoid|anthropomorphic|person in|man in|woman in'):
        kind = 'biped'
    elif match(r'knight|human|man|woman|person|kid|mage|guard|student|school ?(?:kid|boy|girl)|soldier|paladin', subject=True):
        kind = 'biped'
    elif match(r'corgi|dog|puppy|kitten|hound|cat|fox|panda|pony|horse|bear|raccoon', subject=True):
        kind = 'quadruped'
    elif match(r'octop(?:us|od)|kraken|(?:eight|8) (?:\w+ ){0,2}tentacles'):
        kind = 'radial'
    elif match(r'sea serpent|serpent|snake|cobra|eel|legless dragon|viper|python|wyrm'):
        kind = 'serpent'
    elif match(r'(?:manta|sting|eagle|sky) ?ray|manta|skate fish'):
        kind = 'ray'
    elif match(r'moth|butterfly|bat|flying dragon|wings spread|bird in flight|soaring|outstretched wings'):
        kind, winged = 'ray', True
    elif match(r'crab|lobster|spider|scorpion|beetle|centipede|millipede|cricket|mantis|ant|ladybug|grasshopper|arthropod|tarantula|insect|(?:six|eight|ten|6|8|10) legged|(?:six|eight|ten|6|8|10) (?:walking )?legs'):
        require(not match(r'centipede|millipede|(?:twelve|12|twenty) legs'), 'The walking template supports 3–5 leg pairs')
        kind = 'crawler'
    elif match(r'fish|puffer(?:fish)?|hover(?:s|ing)?|float(?:s|ing)?|levitating|drone|blimp|submarine|whale|orb|ghost|lantern|balloon'):
        kind = 'hover'
    elif match(r'knight|human|student|school ?(?:kid|boy|girl|child)|kid|child|pupil|man|woman|person|king|queen|explorer|guard|mage|wizard|witch|soldier|pirate|bearer|astronaut|conductor|stationmaster|warrior|goblin|elf|chef|robot|paladin'):
        kind = 'biped'
    elif match(r'corgi|dog|hound|puppy|pup|cat|kitten|fox|wolf|tiger|lion|horse|giraffe|pony|deer|goat|pig|boar|cow|panda|bear|capybara|rabbit|bunny|otter|lizard|raccoon|mammoth|rhino|elephant|tortoise|turtle|sheep|gecko'):
        kind = 'quadruped'
    else:
        raise ValueError('Unclear stance. Inspect the model and add a factual description of the feet, wings or tentacles.')
    result = dict(id='subject', rig=kind, height=SIZES[kind][1], name='Character',
                  prompt=text, original=text, seed=0)
    if kind == 'radial':
        result.update(repair_rear=True, curl_weights=True)
    if winged:
        result.update(winged=True, span=224)
    if kind == 'crawler':
        result['pairs'] = crawler_brief.pairs(text, text)
    return result


def canonical(source, dest):
    """Preserve vertices, order and UVs. Add an ORM fallback for painted interchange files."""
    glb = GLB(source)
    v, f, uv, base, _ = glb.surface(static=True)
    doc = glb.doc
    mat = doc['materials'][0]['pbrMetallicRoughness']
    blob = bytearray(glb.binary)
    changes = []

    def texture(image):
        data = io.BytesIO()
        image.save(data, format='PNG')
        payload = data.getvalue()
        blob.extend(b'\0' * (-len(blob) % 4))
        doc['bufferViews'].append(dict(buffer=0, byteOffset=len(blob), byteLength=len(payload)))
        blob.extend(payload)
        doc['images'].append(dict(bufferView=len(doc['bufferViews'])-1, mimeType='image/png'))
        doc['textures'].append(dict(source=len(doc['images'])-1))
        return {'index': len(doc['textures'])-1}

    def tint(texture, factor):
        # glTF stores RGB in sRGB. Multiply by the material factor in linear space.
        lut = np.arange(256) / 255.
        linear = np.where(lut < .04045, lut/12.92, ((lut+.055)/1.055)**2.4)
        channels = []
        for channel, value in zip(texture.convert('RGB').split(), factor):
            c = linear*value
            srgb = np.where(c <= .0031308, c*12.92, 1.055*c**(1/2.4)-.055)
            channels.append(channel.point(np.rint(255*srgb).astype('u1').tolist()))
        return Image.merge('RGB', channels)

    def factor(key, n, default):
        value = np.asarray(mat.get(key, [default]*n if n > 1 else default), dtype=float)
        require(value.shape == ((n,) if n > 1 else ()) and np.all((0 <= value) & (value <= 1)),
                'Invalid PBR factor '+key)
        return value

    color = factor('baseColorFactor', 4, 1.)
    with Image.open(io.BytesIO(base)) as image:
        # An OPAQUE material ignores alpha. Atlases often have zero alpha in the gutters.
        alpha = doc['materials'][0].get('alphaMode', 'OPAQUE')
        require(alpha in ('OPAQUE', 'MASK', 'BLEND'), 'Unknown glTF alpha mode')
        if alpha != 'OPAQUE':
            require(color[3] == 1 and image.convert('RGBA').getchannel('A').getextrema()[0] == 255,
                    'Bake transparent cards into solid geometry before fitting')
        if np.any(color[:3] != 1):
            image = tint(image, color[:3])
            mat.pop('baseColorFactor', None)
            changes.append('baked linear tint')
        if image.width != image.height or image.width not in (1024, 2048, 4096):
            size = 1024 if max(image.size) <= 1024 else 2048
            image = image.convert('RGB').resize((size, size), Image.Resampling.LANCZOS)
            changes.append('resampled base color atlas')
        if changes:
            mat['baseColorTexture'] = texture(image)
    rough = float(factor('roughnessFactor', 1, 1.))
    metal = float(factor('metallicFactor', 1, 1.))
    if 'metallicRoughnessTexture' not in mat:
        mat.pop('roughnessFactor', None)
        mat.pop('metallicFactor', None)
        mat['metallicRoughnessTexture'] = texture(Image.new('RGB', (8, 8), (
            255, round(rough*255), round(metal*255))))
        changes.append('constant roughness and metal')
    elif rough != 1 or metal != 1:
        index = at(doc['textures'], mat['metallicRoughnessTexture']['index'])['source']
        with Image.open(io.BytesIO(glb.image(index))) as src:
            red, green, blue = src.convert('RGB').split()
            packed = Image.merge('RGB', [red, green.point(lambda x:x*rough), blue.point(lambda x:x*metal)])
        mat.pop('roughnessFactor', None)
        mat.pop('metallicFactor', None)
        mat['metallicRoughnessTexture'] = texture(packed)
        changes.append('baked material factors')
    if not changes:
        dest.write_bytes(glb.raw)
    else:
        doc['buffers'][0]['byteLength'] = len(blob)
        blob.extend(b'\0' * (-len(blob) % 4))
        desc = json.dumps(doc, separators=(',', ':'), allow_nan=False).encode()
        desc += b' ' * (-len(desc) % 4)
        header = struct.pack('<4sIIII', b'glTF', 2, 28+len(desc)+len(blob), len(desc), 0x4E4F534A)
        dest.write_bytes(header + desc + struct.pack('<II', len(blob), 0x004E4942) + blob)
        GLB(dest).surface(static=True)
    return dict(vertices=len(v), triangles=len(f), changes=changes,
                sha256=hashlib.sha256(glb.raw).hexdigest())


def peaks(row):
    return {k: round(max(float(x[k]) for x in row.get('tests', [])), 6)
            for k in ('p99', 'p999', 'crack_cm', 'max') if row.get('tests')}


def build_surface(model, spec, target, attempt, out, *, capture_initial=False, concept=None):
    import anatomy
    import fitcheck
    import pose
    import stitch
    from fit_receipt import problems

    kind, key = spec['rig'], spec['id']
    anatomy.prepare(spec, model, target, concept=concept)
    if kind == 'ray' and spec.get('winged'):
        alignment = load(target/'rig.json').get('conversion', {}).get('wing_frame')
        if alignment:
            attempt['wing_frame'] = alignment
    if kind in ('quadruped', 'crawler'):
        import undercoat
        undercoat.prepare(target, SimpleNamespace(auto=True, div=265, depth=9, level=.885, sigma=1.51))
    if kind == 'biped':
        import tufts
        tufts.apply(pose.Actor(target), target)
    if not (target/'felt.npy').is_file():
        stitch.stitch(pose.Actor(target), target)
    if kind == 'ray' and spec.get('winged'):
        import membrane
        membrane.apply(target)
    if kind == 'radial':
        import sucker
        sucker.edition(target, target, 1.)
    folder = out/attempt['step']
    folder.mkdir()
    for file in ('landmarks.jpg', 'coverage.json', 'undercoat.json', 'stitch.json'):
        if (target/file).is_file():
            shutil.copyfile(target/file, folder/file)
    report = target/'fitcheck.json'
    # Preserve a before record even if the production solver succeeds on retry.
    def capture():
        original = load(report)
        dump(folder/'before.json', original)
        attempt.update(before=peaks(original), failed=problems(original['checks']))
        if capture_initial:
            # Keep the initial panda export inside the short-lived work directory.
            import pack
            baseline = pose.Actor(target)
            pack.editable(baseline, model, Path('first.glb'), {'mobility': motion_test(baseline)})

    passed = fitcheck.initial(key, target, capture=capture)
    tested = load(report)
    dump(folder/'after.json', tested)
    repair = tested.get('recovery', {})
    if 'offset_before' in repair:
        # The normal poses passed but the original feet failed between them.
        shifted = dict(checks=repair['original'], tests=repair['offset_before'], phase=.109)
        dump(folder/'offset-before.json', shifted)
        attempt.update(failed=problems(shifted['checks']), offset_before=peaks(shifted))
    if passed and {'sleeves', 'case_sleeves', 'footprints'}.intersection(repair.get('methods', [])):
        # The accepted pass changed both the joints and their weights.
        original_view = folder/'landmarks.jpg'
        if original_view.exists():
            original_view.replace(folder/'landmarks-before.jpg')
        shutil.copyfile(target/'landmarks.jpg', original_view)
    attempt.update(after=peaks(tested), methods=repair.get('methods', []),
                   failed_after=problems(tested['checks']))
    require(passed and tested['accepted'], 'Surface failed ' + ', '.join(attempt['failed_after']))
    # Never train against a fit which works only at the sampled timestamps.
    with_holdout = fitcheck.probe(key, target, phase=.109)
    held = load(report)
    dump(folder/'holdout.json', held)
    dump(report, tested)
    attempt['holdout'] = peaks(held)
    require(with_holdout, 'Surface failed offset poses ' + ', '.join(problems(held['checks'])))
    return pose.Actor(target)


def directions(key, actor):
    """Export camera prompts without starting a film worker or reading its environment."""
    import direct
    return {action: direct.cue(key, actor, action, 0, local_steps=4)['prompt']
            for action in MOVEMENTS}


def bind(model, spec, out, receipt, *, capture_initial=False, concept=None):
    import camera
    import pose
    key, kind = spec['id'], spec['rig']
    retry = {'radial': 'graft_rear', 'crawler': 'mirror_legs'}.get(kind)
    steps = ['standard'] + ([retry] if retry else [])
    for step in steps:
        attempt = dict(step=step, passed=False)
        receipt['attempts'].append(attempt)
        folder = Path('attempts')/step/'Local'/key
        options = spec.copy()
        if step != 'standard':
            options[step] = True
        try:
            actor = build_surface(model, options, folder, attempt, out, capture_initial=capture_initial, concept=concept)
        except (ValueError, AssertionError, np.linalg.LinAlgError) as e:
            attempt['error'] = str(e) or 'Anatomy assertion failed'
            if step == steps[-1]:
                raise ValueError(attempt['error']) from e
            continue
        attempt.update(passed=True, joints=len(actor.names))
        dump(out/'directions.json', directions(key, actor.meta))
        cfg = camera.design(actor)
        dump(out/'camera.json', cfg)
        p = pose.sample(actor, .03, g=-1, aim=.73)
        Image.fromarray(camera.studio_ref(actor, p, cfg)).save(out/'reference.png')
        cfg['bind'] = str(folder)
        dump(Path('assets')/key/'creature.json', cfg)
        dump(out/'skeleton.json', {k: actor.meta[k] for k in ('names', 'parent', 'rest', 'size')})
        return actor, cfg


def motion_test(actor):
    import pose
    samples = [pose.sample(actor, i/24., speed=1.15) for i in range(37)]
    return dict(poses=samples, length=1.5, loop=False, origin=dict(type='procedural mobility probe'))


def tracks(path, cfg, video=None):
    """Bound and validate the per-view observations before running the solver."""
    path = Path(path)
    required = {'names', 'fps', 'front_uv', 'side_uv', 'front_conf', 'side_conf', 'film', 'reader'}
    allowed = required | {'calib', 'framing'}
    require(path.is_file() and path.stat().st_size <= 12 << 20, 'Use a small per-take NPZ')
    with zipfile.ZipFile(path) as stream:
        rows = stream.infolist()
        require(1 <= len(rows) <= len(allowed) and len(set(stream.namelist())) == len(rows)
                and sum(row.file_size for row in rows) <= 16 << 20,
                'Oversized or duplicate observations')
        for row in rows:
            require(row.filename in {k+'.npy' for k in allowed} and not row.flag_bits & 1,
                    'Use numeric observations and Unicode identifiers only')
            # Check declared shape and actual size together. A small file can
            # otherwise request an arbitrarily large array in its NPY header.
            with stream.open(row) as f:
                fmt = np.lib.format
                version = fmt.read_magic(f)
                require(version in ((1, 0), (2, 0)), 'Unsupported array encoding')
                header = fmt.read_array_header_1_0 if version[0] == 1 else fmt.read_array_header_2_0
                shape, _, dtype = header(f)
                require(dtype.kind in 'fUiu' and 1 <= dtype.itemsize <= 512 and len(shape) <= 3
                        and all(0 < v <= 4096 for v in shape) and
                        f.tell()+int(np.prod(shape, dtype=np.int64))*dtype.itemsize == row.file_size,
                        'Invalid data shape or unsafe dtype')
    with np.load(path, allow_pickle=False) as raw:
        require(required.issubset(raw.files), 'Missing camera observations')
        data = {k: raw[k] for k in raw.files}
    expected = [k['name'] for k in cfg['keypoints']]
    require(data['names'].tolist() == expected, 'Landmarks do not match camera.json in name and order')
    uv = data['front_uv']
    require(uv.ndim == 3 and 12 <= len(uv) <= 360, 'Use 12–360 frames for one movement')
    n = len(uv)
    require(data['fps'].shape == () and data['fps'].dtype.kind in 'fiu' and
            float(data['fps']) == 24, 'Provide detections at 24 frames per second')
    for name in ('reader', 'film'):
        require(data[name].shape == () and re.fullmatch('[0-9a-f]{64}', str(data[name])),
                'Expected a SHA-256 for '+name)
    if video:
        require(digest(video) == str(data['film']), 'The observations belong to a different movie')
    for key, value in data.items():
        if key not in ('names', 'reader', 'film'):
            require(value.dtype.kind in 'fiu' and np.isfinite(value).all(), 'Bad camera data in '+key)
    for view in ('front', 'side'):
        pos, conf = data[view+'_uv'], data[view+'_conf']
        require(pos.shape == (n, len(expected), 2) and conf.shape == pos.shape[:2]
                and pos.dtype.kind == 'f' and conf.dtype.kind == 'f'
                and np.max(np.abs(pos)) <= 2048 and 0 <= conf.min() <= conf.max() <= 1.25,
                'Invalid points or confidence in '+view)
        require(float(conf.mean()) > .08 and (conf > .05).any(axis=1).mean() >= .85,
                'Too little evidence in '+view+' view. Retake the film or retrack.')
    if 'calib' in data:
        require(data['calib'].shape == (2, 3), 'Invalid calibration matrix')
    if 'framing' in data:
        cam = data['framing']
        require(cam.shape == (n, 2) and cam[:, 0].min() >= .999 and cam[:, 0].max() <= 2.89
                and np.abs(cam[:, 1]).max() <= 75, 'Invalid camera framing')
    return data


def solve(actor, cfg, points, video, out, receipt, action='run'):
    import fit
    import pose
    observations = tracks(points, cfg, video)
    key = cfg['name']
    folder = Path('runs') / key
    clip = folder/'clips'/action
    clip.mkdir(parents=True)
    dump(folder/'cues'/(action+'.json'), dict(action=action, ref='ref.png'))
    np.savez_compressed(clip/'det.npz', **observations)
    fit.run((key, action, False, 470, 1., False))
    meta = load(clip/'fit.json')
    dump(out/'solve.json', meta)
    error = meta['error']
    visual = max(error[k]['weighted'] for k in ('front_x', 'front_y', 'side_x', 'side_y'))
    receipt['solve'] = dict(take=action, frames=meta['frames'], unit='layout px', film=str(observations['film']),
                            paired_movie=bool(video), points=digest(points), worst_weighted_axis=visual,
                            mean_height_gap=meta['raw_height_gap'], swaps=meta['swaps'])
    # Screening thresholds for this workshop's unedited locomotion clips.
    # The game checks its action-specific edits separately.
    require(visual < 15 and meta['raw_height_gap'] < 45,
            'The views disagree. Check the split, limb labels and sync before paying for another take.')
    with np.load(clip/'fit.npz', allow_pickle=False) as solved:
        positions, rotations = solved['positions'], solved['rotations']
        require(np.isfinite(positions).all() and np.isfinite(rotations).all() and
                len(positions) == len(rotations) == meta['frames'], 'Incomplete motion solution')
        poses = []
        for p, r in zip(positions, rotations):
            q = pose.Pose(actor)
            q.p, q.r = p, r
            poses.append(q)
    return dict(poses=poses, length=(len(poses)-1)/meta['hz'], loop=False, origin=dict(take=action))
