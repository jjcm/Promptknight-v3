"""Keep frozen H3 weights on the destination GPU during a private camera start.

The installed loader streams one weight at a time to the GPU, then puts its
FP8 result back in host memory. The camera immediately moves it to the same
GPU. Stage each selected layer just before conversion instead. The original
LakonLab function still chooses layers, runs the same kernel, handles ties
and exclusions, and restores model dtype metadata.

This is specific to a reviewed local stage and quantizer. New versions use
the normal path. No host-specific model files are included in the game.
"""
from contextlib import contextmanager
from hashlib import sha256
from pathlib import Path
import runpy
import sys
from types import FunctionType

STAGE_SHA = '55fac9f83f59600f61587dfe2ab0b4350a9db02a1222d1b5686d2637e276b149'
QUANT_SHA = 'ae97e6d3f90a5c3efaefd53eb7a6e8118337eab58eab83999e67a7a487578117'
VISUAL = ('lora', 'norm_out', 'proj_out', 'dwd_linear_head')
LANGUAGE = ('lm_head',)


def eligible(program, steps):
    return steps in (2, 4) and sha256(Path(program).read_bytes()).hexdigest() == STAGE_SHA


def supported(operator):
    if not isinstance(operator, FunctionType) or operator.__name__ != 'quantize_frozen_linears':
        return False
    mod = sys.modules.get(operator.__module__)
    path = getattr(mod, '__file__', None)
    return bool(mod and mod.__name__ == 'lakonlab.ops.quant.quant' and path and
                callable(operator.__globals__.get('rgetattr')) and Path(path).is_file() and
                sha256(Path(path).read_bytes()).hexdigest() == QUANT_SHA)


def stream(operator, root, device, exclude_keys, stats):
    """Bind just this invocation's layer access, never change library globals."""
    lookup = operator.__globals__['rgetattr']

    def stage(module, name):
        linear = lookup(module, name)
        if module is root and linear.weight.device.type == 'cpu':
            weight = linear.weight.data
            linear.weight.data = weight.to(device)
            stats['layers'] += 1
            stats['bytes'] += weight.numel() * weight.element_size()
        return linear

    # A private function environment leaves the original getter in place
    # for all other library users, including other component loaders.
    bound = FunctionType(operator.__code__, dict(operator.__globals__, rgetattr=stage),
                         operator.__name__, operator.__defaults__, operator.__closure__)
    bound.__kwdefaults__ = operator.__kwdefaults__
    return bound(root, exclude_keys=exclude_keys)


def camera_quantizer(operator, cuda):
    def convert(module, *args, **kw):
        keys = kw.get('exclude_keys')
        if (args or len(kw) != 1 or not isinstance(keys, (tuple, list)) or
                tuple(keys) not in (VISUAL, LANGUAGE) or not cuda.is_available()):
            return operator(module, *args, **kw)
        # Budget enough space for the rest of the stage and the largest
        # conversion. If another workload is present, use the stock path.
        free, _ = cuda.mem_get_info()
        if free < ((60 if tuple(keys) == VISUAL else 36) << 30):
            return operator(module, *args, **kw)
        device = operator.__globals__['torch'].device('cuda', cuda.current_device())
        stats = dict(layers=0, bytes=0)
        value = stream(operator, module, device, keys, stats)
        print('Camera placed', stats['layers'], 'linears directly,', stats['bytes'], 'bytes', flush=True)
        return value
    return convert


@contextmanager
def direct(stage, steps):
    """For one camera process only. The installed script stays unchanged."""
    if not eligible(stage, steps):
        yield False
        return
    import torch
    from lakonlab import ops
    original = getattr(ops, 'quantize_frozen_linears', None)
    if not supported(original):
        yield False
        return
    try:
        ops.quantize_frozen_linears = camera_quantizer(original, torch.cuda)
        yield True
    finally:
        ops.quantize_frozen_linears = original


def run_stage(stage, steps, *, placement=True):
    """Execute the same script for both camera entry points and the stock timing control."""
    if not placement:
        return runpy.run_path(str(stage), run_name='__main__')
    with direct(stage, steps):
        return runpy.run_path(str(stage), run_name='__main__')
