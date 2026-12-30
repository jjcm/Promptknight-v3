#!/usr/bin/env python3
"""One local TRELLIS.2 reconstruction from a transparent, single-subject PNG."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import sys
import time

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import engine


def cutout(path):
    if not path.is_file() or path.stat().st_size > 32 << 20:
        raise ValueError('Select one local PNG up to 32 MiB')
    with Image.open(path, formats=['PNG']) as im:
        if im.mode != 'RGBA' or min(im.size) < 256 or max(im.size) > 4096 or im.n_frames != 1:
            raise ValueError('Use a single 256–4096 pixel RGBA cutout')
        channel = im.getchannel('A')
        low, high = channel.getextrema()
        box = channel.point(lambda v: 255 if v > 204 else 0).getbbox()
        if low != 0 or high < 248 or not box or min(box[0], box[1], im.width-box[2], im.height-box[3]) < 2:
            raise ValueError('Cut the background, center the complete subject and leave a clear margin')
        return im.copy()


def sha(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def generate(image, opts):
    # Keep Hub clients local. Install the trusted upstream code, binaries and
    # weights in the sculpt environment before using this command.
    os.environ.update(HF_HUB_OFFLINE='1', TRANSFORMERS_OFFLINE='1', HF_HUB_DISABLE_TELEMETRY='1')
    os.environ.setdefault('ATTN_BACKEND', 'xformers')
    os.environ.setdefault('PYTORCH_CUDA_ALLOC_CONF', 'expandable_segments:True')
    with engine.private_imports():
        import sculpt_budget
    if opts.trellis_root:
        root = opts.trellis_root.resolve(strict=True)
        if not (root/'trellis2/pipelines/trellis2_image_to_3d.py').is_file():
            raise ValueError('Expected a local TRELLIS.2 source checkout')
        sys.path.insert(0, str(root))
    import torch
    import o_voxel
    from trellis2.pipelines import Trellis2ImageTo3DPipeline, rembg
    if not torch.cuda.is_available():
        raise ValueError('Run the sculpt step in a TRELLIS.2 CUDA environment')
    torch.cuda.reset_peak_memory_stats()
    name = 'microsoft/TRELLIS.2-4B'
    # The alpha in the supplied image has been checked. Do not load or run
    # a background remover that could remove eyes, fur or transparent gaps.
    original = rembg.BiRefNet
    try:
        rembg.BiRefNet = lambda **kwargs: None
        pipe = Trellis2ImageTo3DPipeline.from_pretrained(name)
    finally:
        rembg.BiRefNet = original
    with torch.no_grad():
        pipe.cuda()
        mesh = sculpt_budget.reconstruct(
            pipe, image, seed=opts.seed, pipeline_type='1536_cascade', max_num_tokens=104000,
            sparse_structure_sampler_params={'steps':16}, shape_slat_sampler_params={'steps':17},
            tex_slat_sampler_params={'steps':18})[0]
        dense = len(mesh.faces)
        sculpt_budget.simplify(mesh, 16777216)
        bake_faces = len(mesh.faces)
        torch.cuda.empty_cache()
        body = o_voxel.postprocess.to_glb(
            vertices=mesh.vertices, faces=mesh.faces, attr_volume=mesh.attrs, coords=mesh.coords,
            attr_layout=mesh.layout, voxel_size=mesh.voxel_size, aabb=[[-.5]*3,[.5]*3],
            decimation_target=72000, texture_size=2048, remesh=False, remesh_band=1.,
            remesh_project=.7, verbose=True)
        return body, dict(model=name, seed=opts.seed, mode='1536_cascade', dense_triangles=dense,
                          bake_triangles=bake_faces, clustered=dense > sculpt_budget.MAX_FACES,
                          triangles=len(body.faces), dimensions=body.extents.tolist(),
                          peak_vram_gib=round(torch.cuda.max_memory_allocated()/2**30, 2))


def run(opts):
    t = time.monotonic()
    image = cutout(opts.image)
    before = sha(opts.image)
    out = opts.out.resolve()
    out.mkdir(parents=True, mode=0o700, exist_ok=False)
    mesh, stats = generate(image, opts)
    if sha(opts.image) != before:
        raise ValueError('The source cutout changed during reconstruction')
    tmp = out/'sculpt.partial.glb'
    mesh.export(str(tmp), extension_webp=False)
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from glb_io import GLB
    GLB(tmp).surface(static=True)
    stats.update(image_sha256=before, mesh_sha256=sha(tmp), elapsed_seconds=round(time.monotonic()-t, 2))
    (out/'sculpt.json').write_text(json.dumps(stats, indent=2, allow_nan=False)+'\n')
    tmp.rename(out/'subject.glb')
    print('Checked', out/'subject.glb', stats['triangles'], 'triangles')


if __name__ == '__main__':
    os.umask(0o077)
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--image', type=Path, required=True)
    p.add_argument('--out', type=Path, required=True)
    p.add_argument('--trellis-root', type=Path, help='Trusted TRELLIS.2 checkout if the package is not already installed')
    p.add_argument('--seed', type=int, default=48680)
    run(p.parse_args())
