"""Small CPU checks in the studio's Ideogram environment."""
from pathlib import Path
import sys
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import torch
from torch import nn

sys.path.insert(0, str(Path(__file__).resolve().parent))
import artist_loader


class Pencil(nn.Module):
    def __init__(self, config=None):
        super().__init__()
        self.line = nn.Linear(3, 4, bias=False)
        self.rotary_emb = nn.Module()
        # Choose values whose third decimal would be lost if cast to BF16.
        self.rotary_emb.register_buffer("inv_freq", torch.tensor([0.321145, 0.14991]), persistent=False)


class SketchLoadTest(unittest.TestCase):
    def setUp(self):
        self.state = {"line.weight": torch.arange(12, dtype=torch.bfloat16).reshape(4, 3)}
        self.api = SimpleNamespace(_load_indexed_or_single_state_dict=lambda *a: self.state,
                                   _fuse_diffusers_attention_keys=lambda state: state,
                                   Ideogram4_6Transformer=Pencil, Ideogram4_6Config=dict)
        self.config = SimpleNamespace(weights_repo="", conditional_index_filename="")

    def bind(self):
        return artist_loader.transformer(self.api, self.config, torch.device("cpu"), torch.bfloat16)

    def test_reference_sizes_against_the_installed_encoder(self):
        import artist
        from PIL import Image
        from ideogram4.pipeline_ideogram4_6 import check_sizes
        # No model, personal data or GPU. Reproduce the failure on a blank
        # thumbnail, then ask the real local encoder about both orientations.
        sample=Image.new('RGB',(159,181))
        with self.assertRaises(ValueError):
            check_sizes(reference_images=[[sample]],height=1024,width=1024)
        for size in ((159,181),(181,159),(32,32),(4,1024),(1024,4),(100,601),
                     (255,256),(256,255),(1023,1023),(1024,1024)):
            prepared=artist.prepare_reference(Image.new('RGB',size))
            self.assertEqual(check_sizes(reference_images=[[prepared]],height=1024,width=1024),
                             (1024,1024))

    def test_exact_frequencies_and_weights(self):
        reference = Pencil()
        reference.load_state_dict(self.state)
        actual = self.bind()
        self.assertFalse(actual.training)
        self.assertEqual(actual.line.weight.data_ptr(), self.state["line.weight"].data_ptr())
        self.assertTrue(torch.equal(actual.line.weight.float(), reference.line.weight))
        self.assertTrue(torch.equal(actual.rotary_emb.inv_freq, reference.rotary_emb.inv_freq))

    def test_no_extra_keys(self):
        self.state["extra"] = self.state["line.weight"]
        with self.assertRaises(RuntimeError):
            self.bind()

    def test_incompatible_shape(self):
        self.state["line.weight"] = self.state["line.weight"][:3]
        with self.assertRaises(RuntimeError):
            self.bind()

    def test_other_dtype(self):
        self.state["line.weight"] = self.state["line.weight"].float()
        with self.assertRaises(ValueError):
            self.bind()

    def test_impl_change_uses_standard_loader(self):
        import ideogram4
        with (patch.object(artist_loader, "supported", return_value=False),
              patch.object(ideogram4.Ideogram4_6Pipeline, "from_pretrained", return_value=24) as standard):
            self.assertEqual(artist_loader.load(self.config), 24)
            standard.assert_called_once()
            with self.assertRaises(ValueError):
                artist_loader.load(self.config, required=True)


if __name__ == "__main__":
    unittest.main()
