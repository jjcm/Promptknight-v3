"""Make a model-neutral art brief and select a single, connected character cutout."""
import argparse
import json
import os
from pathlib import Path
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import engine


def plan(description):
    import brief
    import concept
    import workshop
    spec = workshop.route(description)
    kind = spec['rig']
    w, h, pose = concept.VIEWS[kind]
    if kind in ('quadruped', 'hover', 'serpent'):
        pose = brief.CASTING[kind] + pose
    if kind == 'quadruped':
        pose = brief.animal_view(spec['prompt'], pose)
    elif kind == 'crawler':
        import crawler_brief
        pose = crawler_brief.pose(spec, pose)
    elif kind == 'ray' and spec.get('winged'):
        pose = ('Front view from 34 degrees above the airborne figure. Two wings spread level, '
                'feet tucked close, entire tail visible behind it. Leave room at both wingtips.')
    prompt = brief.drawing(spec, pose, 2 if kind == 'biped' else 0)
    return spec, dict(width=w, height=h, prompt=prompt)


def plate(path, *, guide=False):
    from PIL import Image, ImageOps
    if path.stat().st_size > 32 << 20:
        raise ValueError('Use a single still of at most 32 MiB')
    with Image.open(path, formats=['PNG', 'JPEG', 'WEBP']) as image:
        if max(image.size) > 4096 or getattr(image, 'n_frames', 1) != 1:
            raise ValueError('Use one image up to 4096 pixels per edge')
        if not guide and min(image.size) < 256:
            raise ValueError('Use a cutout with at least 256 pixels per edge')
        view = ImageOps.exif_transpose(image)
        clean = Image.new('RGBA', view.size)
        clean.paste(view.convert('RGBA'))
        return clean


def reference(path):
    import artist
    image = white(plate(path, guide=True))
    image.thumbnail((1024, 1024))
    return artist.prepare_reference(image)


def generate(options, art):
    # Optional local adapter. The user provides their own installed model,
    # weights and hardware. No network, model downloads or saved references.
    os.environ.update(HF_HUB_OFFLINE='1', TRANSFORMERS_OFFLINE='1', HF_HUB_DISABLE_TELEMETRY='1')
    import torch
    from ideogram4 import (PRESETS_4_6, Ideogram4_6Pipeline, Ideogram4_6PipelineConfig,
                           Qwen3VlLoraMagicPrompt, aspect_ratio_from_size, resolve_lora_dir)
    refs = [reference(options.reference)] if options.reference else []
    weights = str(options.weights.resolve(strict=True))
    config = Ideogram4_6PipelineConfig()
    config.weights_repo = weights
    pipe = Ideogram4_6Pipeline.from_pretrained(config=config, device='cuda', dtype=torch.bfloat16)
    agent = Qwen3VlLoraMagicPrompt.from_pipeline(pipe, resolve_lora_dir(weights), seed=0)
    preset = PRESETS_4_6['V4_6_TURBO_12']
    w, h = art['width'], art['height']
    caption = agent.expand(art['prompt'], aspect_ratio=aspect_ratio_from_size(w,h), reference_images=refs or None)
    for index in range(options.attempts):
        with torch.inference_mode():
            image = pipe(caption, reference_images=[refs], height=h, width=w,
                         num_steps=preset.num_steps, mu=preset.mu, std=preset.std, alpha=preset.alpha,
                         seed=options.seed+index, raise_on_caption_issues=False, snapback=True)[0]
        yield image.convert('RGBA')


def white(image):
    from PIL import Image
    result = Image.new('RGB', image.size, 'white')
    result.paste(image, mask=image.getchannel('A'))
    return result


def prepare(image, spec, folder):
    from PIL import Image
    import artist
    import cv2
    import detached
    import numpy as np
    import silhouette
    # Supplied alpha is authoritative. Tone-based removal would eat
    # white fur, highlights and eye detail on an already finished cutout.
    has_alpha = image.getchannel('A').getextrema()[0] == 0
    raw = folder/'plate.png'
    raw.with_suffix('.json').write_text(json.dumps({'prompt': spec['prompt']}))
    if has_alpha:
        image.save(raw)
    else:
        white(image).save(raw)
    for threshold in ([None] if has_alpha else [23, 39, 61, 81]):
        try:
            candidate = folder/'candidate.png'
            if has_alpha:
                rgba = np.asarray(image)
                mask = (rgba[..., 3] > 140).astype('u1')
                n, labels, stats, _ = cv2.connectedComponentsWithStats(mask, connectivity=8)
                if n < 2 or not .045 < mask.mean() < .9:
                    continue
                main = int(stats[1:, 4].argmax()) + 1
                if detached.from_components(stats, main, mask.size):
                    continue
            else:
                rec = silhouette.cut(raw, candidate, threshold, spec=spec)
                if rec.get('detached'):
                    continue
                with Image.open(candidate) as im:
                    rgba = np.array(im)
            if rgba[:, :, 3].max() < 248:
                continue
            q = artist.score(spec['rig'], rgba)
            if q >= 0 and np.isfinite(q):
                info = dict(quality=round(float(q), 4), source_alpha=has_alpha,
                            background_threshold=threshold)
                if not has_alpha and rec.get('pale_repair'):
                    info['pale_repair'] = rec['pale_repair']
                return Image.fromarray(rgba), info
        except (ValueError, IndexError):
            continue
    raise ValueError('No clear connected subject. Check clipping, background, detached limbs and leg spacing.')


def sketch(opts):
    import workshop
    if opts.reference and not opts.weights:
        raise ValueError('Use --input for an existing cutout. --reference conditions a local generation.')
    spec, art = plan(opts.description)
    out = opts.out.resolve()
    out.mkdir(mode=0o700, parents=True, exist_ok=False)
    log = dict(body=spec['rig'], generated=bool(opts.weights), candidates=[], selected=None)
    if opts.weights:
        images = generate(opts, art)
    else:
        images = (plate(path) for path in opts.input)
    best = -1.
    for i, image in enumerate(images):
        row = {'index': i}
        if opts.weights:
            row['seed'] = opts.seed+i
        log['candidates'].append(row)
        with tempfile.TemporaryDirectory(dir=out) as folder:
            try:
                result, checks = prepare(image, spec, Path(folder))
                row.update(checks)
            except ValueError as e:
                row['rejected'] = str(e)
                workshop.dump(out/'sketch.json', log)
                continue
        if row['quality'] > best:
            result.save(out/'concept.png')
            best, log['selected'] = row['quality'], i
        workshop.dump(out/'sketch.json', log)
    if log['selected'] is None:
        raise ValueError('No usable silhouette. See sketch.json and revise one drawing.')
    print('Selected', log['selected'], 'for', spec['rig'], out/'concept.png')


def main():
    os.umask(0o077)
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--description', required=True)
    p.add_argument('--out', type=Path, required=True)
    mode = p.add_mutually_exclusive_group(required=True)
    mode.add_argument('--input', nargs='+', type=Path, help='One or more local stills on transparent or white backgrounds')
    mode.add_argument('--weights', type=Path, help='Preinstalled local Ideogram 4.6 weights')
    p.add_argument('--reference', type=Path, help='Local reference for the image model')
    p.add_argument('--seed', type=int, default=8191)
    p.add_argument('--attempts', type=int, choices=[1, 2, 3], default=2)
    opts = p.parse_args()
    with engine.private_imports():
        sketch(opts)


if __name__ == '__main__':
    main()
