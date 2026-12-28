"""Check CPU initialization in a bounded, one-framework-at-a-time process.

Compare parameters and buffers (including non-persistent ones) against the
installed distribution. Report timings, totals and boolean matches only.
"""
import sys
import os
from pathlib import Path
from hashlib import sha256
import argparse
import gc
import json
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'Forge'))
import sculpt_loader


def fingerprint(model):
    import torch
    digest = sha256()
    size = count = 0
    for kind, tensors in (('weights', model.named_parameters()), ('buffers', model.named_buffers())):
        for name, value in tensors:
            if value.is_meta or value.device.type != 'cpu':
                raise RuntimeError('Invalid CPU checkpoint')
            layout = (kind, name, str(value.dtype), tuple(value.shape), value.stride(), value.requires_grad)
            digest.update(repr(layout).encode())
            raw = value.detach().contiguous().view(-1).view(torch.uint8).numpy()
            digest.update(memoryview(raw))
            size += raw.size
            count += 1
    return digest.digest(), size, count


def bench(full, fast_first):
    os.environ.update(HF_HUB_OFFLINE='1', TRANSFORMERS_OFFLINE='1', CUDA_VISIBLE_DEVICES='-1',
                      ATTN_BACKEND='xformers')
    sys.path.insert(0, str(Path.home()/'code/TRELLIS.2'))
    import torch
    from trellis2 import models
    if torch.cuda.is_available() or not sculpt_loader.supported(models):
        raise RuntimeError('Expected an offline CPU test in the verified TRELLIS.2 environment')
    samples = []
    for i, name in enumerate(sculpt_loader.CONFIGS):
        if not full and i > 1:
            break
        row = dict(kind=name, first='direct' if fast_first else 'standard')
        states = []
        for accelerated in [fast_first, not fast_first]:
            available = next(int(t.split()[1]) for t in Path('/proc/meminfo').read_text().splitlines()
                             if t.startswith('MemAvailable:'))
            if available < 24 << 20:
                raise OSError("Insufficient studio RAM")
            gc.collect()
            torch.manual_seed(15472)
            t = time.monotonic()
            if accelerated:
                model = sculpt_loader.flow(models, name)
            else:
                model = models.from_pretrained(sculpt_loader.REPO+'/ckpts/'+name)
            method = 'direct' if accelerated else 'standard'
            row[method+'_s'] = round(time.monotonic()-t, 4)
            print(name, method, row[method+'_s'], flush=True)
            states.append(fingerprint(model))
            del model
        row.update(bytes=states[0][1], tensors=states[0][2], identical=states[0]==states[1])
        if not row['identical']:
            raise ValueError('Mismatched initialized parameters or buffers')
        samples.append(row)
    return samples


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--full', action='store_true')
    ap.add_argument('--fast-first', action='store_true')
    args = ap.parse_args()
    print(json.dumps(bench(args.full, args.fast_first)))
