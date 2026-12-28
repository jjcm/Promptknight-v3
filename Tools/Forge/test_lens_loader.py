"""Exercise H3 staging without importing Torch or reserving any GPU."""
import sys
from pathlib import Path
from types import SimpleNamespace, ModuleType
import unittest
from unittest.mock import patch

import lens_loader as loader

# Fixtures deliberately mimic the public call shape, with no model weights.
torch = SimpleNamespace(device=lambda kind, index: SimpleNamespace(type=kind, index=index))


def rgetattr(module, name):
    return getattr(module, name)


def routine(root, exclude_keys=None):
    ready = []
    for name in ('left', 'right', 'skip'):
        if exclude_keys and name in exclude_keys:
            continue
        target = rgetattr(root, name)
        ready.append(target.weight.device.type)
    return ready


class Weight:
    def __init__(self, device='cpu'):
        self.device = torch.device(device, 0)
        self.stages = 0

    @property
    def data(self):
        return self

    @data.setter
    def data(self, value):
        self.device = value.device
        self.stages += 1

    def to(self, device):
        return Weight(device.type)

    def numel(self):
        return 1024

    def element_size(self):
        return 2


def fixture():
    return SimpleNamespace(left=SimpleNamespace(weight=Weight()),
                           right=SimpleNamespace(weight=Weight('cuda')),
                           skip=SimpleNamespace(weight=Weight()))


class CameraLoading(unittest.TestCase):
    def test_only_selected_cpu_layers_are_moved(self):
        root = fixture()
        stats = dict(layers=0, bytes=0)
        ready = loader.stream(routine, root, torch.device('cuda', 0), ['skip'], stats)
        self.assertEqual(ready, ['cuda', 'cuda'])
        self.assertEqual(stats, dict(layers=1, bytes=2048))
        self.assertEqual(root.left.weight.stages, 1)
        self.assertEqual(root.right.weight.stages, 0)
        self.assertEqual(root.skip.weight.stages, 0)
        self.assertIs(routine.__globals__['rgetattr'], rgetattr)
        self.assertEqual(routine(fixture(), ['skip']), ['cpu', 'cuda'])

    def test_low_headroom_and_unknown_exclusions_are_unchanged(self):
        cuda = SimpleNamespace(is_available=lambda:True, mem_get_info=lambda:(50 << 30, 96 << 30),
                               current_device=lambda:0)
        load = loader.camera_quantizer(routine, cuda)
        self.assertEqual(load(fixture(), exclude_keys=loader.VISUAL), ['cpu','cuda','cpu'])
        self.assertEqual(load(fixture(), exclude_keys=['skip']), ['cpu','cuda'])
        self.assertEqual(load(fixture()), ['cpu','cuda','cpu'])
        self.assertEqual(load(fixture(), exclude_keys=loader.LANGUAGE), ['cuda','cuda','cuda'])
        cuda.is_available=lambda:False
        self.assertEqual(load(fixture(), exclude_keys=loader.LANGUAGE), ['cpu','cuda','cpu'])

    def test_other_versions_call_the_original(self):
        self.assertFalse(loader.supported(routine))
        self.assertFalse(loader.supported(None))
        with loader.direct(Path(__file__), 2) as enabled:
            self.assertFalse(enabled)
        with loader.direct(Path(__file__), 4) as enabled:
            self.assertFalse(enabled)
        with loader.direct(None, 6) as enabled:
            self.assertFalse(enabled)

    def test_stage_entry_points_and_timing_control(self):
        module = ModuleType('lakonlab')
        module.ops = SimpleNamespace(quantize_frozen_linears=routine)
        calls = []
        def execute(path, *, run_name):
            self.assertEqual((path, run_name), ('film.py', '__main__'))
            calls.append(module.ops.quantize_frozen_linears is not routine)
            return {'render': 'original'}
        with (patch.dict(sys.modules, lakonlab=module, torch=SimpleNamespace(cuda=None)),
              patch.object(loader, 'eligible', return_value=True),
              patch.object(loader, 'supported', return_value=True),
              patch.object(loader.runpy, 'run_path', side_effect=execute)):
            for steps in (2, 4):
                for enabled in (False, True):
                    result = loader.run_stage(Path('film.py'), steps, placement=enabled)
                    self.assertEqual(result['render'], 'original')
                    self.assertIs(module.ops.quantize_frozen_linears, routine)
        self.assertEqual(calls, [False, True, False, True])

    def test_no_quantizer_uses_original_stage(self):
        module = ModuleType('lakonlab')
        module.ops = SimpleNamespace()
        with (patch.dict(sys.modules, lakonlab=module, torch=SimpleNamespace(cuda=None)),
              patch.object(loader, 'eligible', return_value=True),
              patch.object(loader.runpy, 'run_path', return_value={'ok': True})):
            self.assertTrue(loader.run_stage(Path('film.py'), 4)['ok'])
            self.assertFalse(hasattr(module.ops, 'quantize_frozen_linears'))

    def test_private_import_is_restored_on_failure(self):
        module = ModuleType('lakonlab')
        module.ops = SimpleNamespace(quantize_frozen_linears=routine)
        with (patch.dict(sys.modules, lakonlab=module, torch=SimpleNamespace(cuda=None)),
              patch.object(loader, 'eligible', return_value=True),
              patch.object(loader, 'supported', return_value=True)):
            with self.assertRaises(InterruptedError):
                with loader.direct(None, 2) as enabled:
                    self.assertTrue(enabled)
                    self.assertIsNot(module.ops.quantize_frozen_linears, routine)
                    raise InterruptedError
            self.assertIs(module.ops.quantize_frozen_linears, routine)


if __name__ == '__main__':
    unittest.main()
