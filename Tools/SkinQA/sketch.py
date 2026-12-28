"""Reproduce saved synthetic plates with the local studio, yielding to players.

Run with the TRELLIS environment. The child uses the isolated Ideogram Python.
No request is enqueued or posted. Only aggregate timings and pixel checksums
are emitted. The studio's ordinary loader provides a comparison on demand.
"""
from hashlib import sha256
import argparse
import io
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile
import time


HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "Forge"))
sys.path.insert(0, str(HERE))
import study

SLOTS = {"bulldog": "bulldog", "mantisraised": "mantis", "wizard": "wizard"}


def tests(root):
    for folder, name in SLOTS.items():
        case = root / "cases" / folder
        expected = study.request(study.cases()[name])
        request = json.loads((case / "request.json").read_bytes())
        if (case / "reference.jpg").exists() or any(request.get(k) != v for k, v in expected.items()):
            raise ValueError("Requires the synthetic study input without a reference")
        plate = case / "Plates" / "1.json"
        spec = json.loads(plate.read_bytes())
        if any(spec["request"].get(k) != v for k, v in expected.items()):
            raise ValueError("Unexpected drawing receipt")
        yield name, plate.with_suffix(".png"), spec


def synthetic_reference(image):
    """Exercise the same RGB JPEG input as an upload, using only our own plate."""
    copy=image.convert('RGB')
    copy.thumbnail((1024,1024))
    data=io.BytesIO()
    copy.save(data,format='JPEG',quality=93)
    data.seek(0)
    from PIL import Image
    with Image.open(data,formats=['JPEG']) as ref:
        return ref.convert('RGB')


def bench(root, standard, reference):
    import torch
    from PIL import Image
    from ideogram4 import Ideogram4_6Pipeline, Ideogram4_6PipelineConfig, PRESETS_4_6, Qwen3VlLoraMagicPrompt
    import artist_loader

    config = Ideogram4_6PipelineConfig()
    config.weights_repo = str(Path.home() / "models/ideogram4.6/weights")
    start = time.monotonic()
    if standard:
        pipe = Ideogram4_6Pipeline.from_pretrained(config=config, device="cuda", dtype=torch.bfloat16)
    else:
        pipe = artist_loader.load(config, required=True)
    agent = Qwen3VlLoraMagicPrompt.from_pipeline(pipe, config.weights_repo, seed=0)
    torch.cuda.synchronize()
    method = "standard" if standard else "direct"
    print(method, "load_s", round(time.monotonic() - start, 3), flush=True)
    pre = PRESETS_4_6["V4_6_TURBO_12"]
    ok = True
    for name, file, spec in tests(root):
        with Image.open(file) as original:
            w, h = original.size
            expected = original.convert("RGB").tobytes()
            refs = [synthetic_reference(original)] if reference else []
        start = time.monotonic()
        with torch.inference_mode():
            rgb = pipe(spec["caption"], reference_images=[refs], height=h, width=w, num_steps=pre.num_steps,
                       mu=pre.mu, std=pre.std, alpha=pre.alpha, seed=spec["seed"],
                       raise_on_caption_issues=False, snapback=True)[0]
        torch.cuda.synchronize()
        pixels = rgb.convert("RGB").tobytes()
        if reference:
            if rgb.size != (w,h) or pixels == expected:
                raise ValueError("Reference had no observable effect or changed the canvas")
            # Compare the two runs by output digest, retaining no generated files.
            print(method, name, w, h, sha256(pixels).hexdigest(),
                  "reference", sha256(refs[0].tobytes()).hexdigest(), "render_s",
                  round(time.monotonic() - start, 3), flush=True)
        else:
            same = pixels == expected and (w, h) == rgb.size
            print(method, name, w, h, sha256(pixels).hexdigest(), "identical", same, "render_s",
                  round(time.monotonic() - start, 3), flush=True)
            ok &= same
    if not ok:
        raise ValueError("At least one published motion-study plate has different pixels")
    del agent


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("root", type=Path)
    p.add_argument("--standard", action="store_true")
    p.add_argument("--reference", action="store_true",
                   help="Condition on a JPEG of the synthetic plate and compare digests across runs")
    args = p.parse_args()
    root = args.root.resolve(strict=True)
    if os.environ.get("NIGHT_PRIVATE_SKETCH_CHILD") == "1":
        return bench(root, args.standard, args.reference)
    import replay, priority, process

    os.umask(0o077)
    work = Path.home() / "demoBuild/prompts-night/jobs"
    executable = Path.home() / "models/ideogram4.6/venv/bin/python"
    if not executable.exists() or not (work / "production.lock").is_file():
        raise ValueError("Requires the local studio and its shared player guard")
    list(tests(root))
    env = dict(os.environ, HF_HUB_OFFLINE="1", TRANSFORMERS_OFFLINE="1", OPENBLAS_NUM_THREADS="1",
               OMP_NUM_THREADS="1", PYTHONDONTWRITEBYTECODE="1", TOKENIZERS_PARALLELISM="false",
               NIGHT_PRIVATE_SKETCH_CHILD="1")
    flags = ["--standard"] if args.standard else []
    if args.reference:
        flags.append("--reference")
    cmd = [executable, "-I", "-B", "-u", Path(__file__).resolve(), root, *flags]
    print("Waiting for an idle studio", flush=True)
    while True:
        with replay.reserve_gpu(work, process, 76000):
            if min(shutil.disk_usage(p).free for p in (work, Path.cwd())) < (25 << 30):
                raise OSError("Study disk reserve")
            if study.reserve(work):
                continue
            available = next(int(row.split()[1]) << 10 for row in Path("/proc/meminfo").read_text().splitlines()
                             if row.startswith("MemAvailable:"))
            if available < (44 if args.standard else 24) << 30:
                raise OSError("Study host memory reserve")
            with tempfile.TemporaryDirectory(dir=Path.cwd()) as d:
                if priority.attempt(cmd, lambda: study.reserve(work), env=env, cwd=d):
                    return
        print("Returned studio to player", flush=True)
        time.sleep(5)


if __name__ == "__main__":
    main()
