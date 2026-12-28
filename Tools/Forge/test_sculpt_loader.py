"""Check bounded substitution and strict CPU initialization with tiny modules."""
from hashlib import sha256
from pathlib import Path
import sys
from types import SimpleNamespace
import tempfile
import unittest
from unittest.mock import Mock, patch

import torch

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sculpt_loader as loader


class SparseStructureFlowModel(torch.nn.Module):
    def __init__(self):
        super().__init__()
        self.layer = torch.nn.Linear(3, 6)
        self.register_buffer('rope_phases', torch.tensor([1+2j]))


class SculptLoad(unittest.TestCase):
    def test_rotary_grid_and_strict_parameters(self):
        ordinary = SparseStructureFlowModel()
        state = ordinary.state_dict()
        del state['rope_phases']
        restored = loader.restore(SparseStructureFlowModel, {}, state)
        for k,v in ordinary.state_dict().items():
            self.assertTrue(torch.equal(v, restored.state_dict()[k]))
        self.assertNotIn('rope_phases',state)
        state.pop('layer.weight')
        with self.assertRaises(RuntimeError):
            loader.restore(SparseStructureFlowModel, {}, state)

    def test_no_other_unloaded_values(self):
        data = SparseStructureFlowModel().state_dict()
        with self.assertRaises(RuntimeError):
            loader.restore(SparseStructureFlowModel, {}, {**data,'unexpected':torch.empty(1)})

    def setUp(self):
        self.default = Mock(return_value='installed')
        self.models = SimpleNamespace(from_pretrained=self.default)
        self.path = loader.REPO+'/ckpts/'+next(iter(loader.CONFIGS))
        self.known = self.enterContext(patch.object(loader, 'supported', return_value=True))
        self.flow = self.enterContext(patch.object(loader, 'flow', return_value='fast'))

    def run_model(self,path=None,**kw):
        model = SimpleNamespace(from_pretrained=lambda _: self.models.from_pretrained(path or self.path, **kw))
        value = loader.assemble(model, self.models)
        self.assertIs(self.models.from_pretrained, self.default)
        return value

    def test_only_allowlisted_flows(self):
        self.assertEqual(self.run_model(),'fast')
        self.assertEqual(self.run_model(dtype='float32'),'installed')
        self.assertEqual(self.run_model('custom/weights'),'installed')
        self.assertEqual(self.run_model(loader.REPO+'/ckpts/decoder'),'installed')
        self.known.return_value=False
        self.assertEqual(self.run_model(),'installed')
        self.flow.assert_called_once()

    def test_failed_optimization_delegates(self):
        self.flow.side_effect=RuntimeError('checkpoint changed')
        self.assertEqual(self.run_model(),'installed')
        self.default.assert_called_once_with(self.path)

    def test_failed_loader_restores_original(self):
        self.flow.side_effect=RuntimeError('version')
        self.default.side_effect=OSError('missing installed data')
        with self.assertRaises(OSError):
            self.run_model()
        self.assertIs(self.models.from_pretrained,self.default)

    def test_stages_only_the_isolated_script(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder=Path(tmp)
            base='pipe = Trellis2ImageTo3DPipeline.from_pretrained("'+loader.REPO+'")\n'
            source=folder/'sculpt.py'
            source.write_text(base)
            worker=folder/'worker.py'
            for ext in [False,True]:
                active='keep_material.py' if ext else 'sculpt.py'
                worker.write_text('SCULPT="'+active+'"')
                if ext:
                    (folder/active).write_text(base+'capture()\n')
                additions=loader.stage(folder,source,{active:'fixture'} if ext else {})
                self.assertEqual(set(additions),{'direct_sculpt.py','sculpt_loader.py'})
                self.assertEqual(source.read_text(),base)
                self.assertEqual(worker.read_text(),'SCULPT="direct_sculpt.py"')
                self.assertEqual('capture()' in (folder/'direct_sculpt.py').read_text(),ext)
                for k,v in additions.items():
                    self.assertEqual(v, sha256((folder/k).read_bytes()).hexdigest())
            self.assertEqual(loader.stage(folder,source,{}),{})


if __name__ == '__main__':
    unittest.main()
