"""Bound the dense TRELLIS input independently of the exported game mesh."""
import numpy as np

# A 1536 source can exceed 20 M triangles even for a single humanoid.
# Leave headroom for contouring while bounding both arrays independently.
MAX_VERTICES = 14_000_000
MAX_FACES = 26_000_000


def budget(vertices, faces):
    if not (0 < vertices <= MAX_VERTICES and 0 < faces <= MAX_FACES):
        raise ValueError("Sculpt outside the dense reconstruction budget")
    return 31_000 if faces > 18_000_000 or vertices > 9_500_000 else 0


def validate(v, f):
    if (v.ndim != 2 or f.ndim != 2 or v.shape[1] != 3 or f.shape[1] != 3 or
            v.dtype.kind != 'f' or f.dtype.kind not in 'iu'):
        raise ValueError("Unexpected master geometry")
    reserve = budget(len(v), len(f))
    if f.min() < 0 or f.max() >= len(v):
        raise ValueError("Missing master vertex")
    for i in range(0, len(v), 500_000):
        if not np.isfinite(v[i:i+500_000]).all():
            raise ValueError("Invalid master coordinates")
    return reserve


def load(master, *, cuda=False):
    import torch
    raw = torch.load(master, map_location="cpu", weights_only=True)
    v, f = raw['vertices'], raw['faces']
    reserve = validate(v.numpy(), f.numpy())
    if cuda and reserve and torch.cuda.mem_get_info()[0] < reserve * (1 << 20):
        raise ValueError("Insufficient free VRAM for high-density reconstruction")
    return v.float().contiguous(), f.int().contiguous()
