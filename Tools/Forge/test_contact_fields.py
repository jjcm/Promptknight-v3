"""Guard contact-field identity, integrity and uncached fallback."""
from pathlib import Path
import tempfile
import os
import unittest
from unittest.mock import patch

import numpy as np

import contact_fields as fields
import palmfit


class Cache(unittest.TestCase):
    def setUp(self):
        tmp=tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root=Path(tmp.name)
        self.key=fields.Key(3,'a1'*32)
        self.data=np.linspace(-1.,2.,24,dtype='<f4').reshape(2,3,4)

    def test_same_field_exact_read_only_even_after_replacing_the_file(self):
        fields.write(self.root,self.key,self.data)
        a=fields.lookup(self.root,self.key,self.data.shape)
        self.assertFalse(a.flags.writeable)
        self.assertEqual(a.tobytes(),self.data.tobytes())
        fields.write(self.root,self.key,self.data+1)
        np.testing.assert_array_equal(a,self.data)
        np.testing.assert_array_equal(fields.lookup(self.root,self.key,a.shape),self.data+1)

    def test_missing_wrong_identity_truncated_bad_checksum_and_symlink(self):
        lookup=lambda:fields.lookup(self.root,self.key,self.data.shape)
        self.assertIsNone(lookup())
        fields.write(self.root,self.key,self.data)
        path=self.key.path(self.root)
        self.assertIsNone(fields.lookup(self.root,fields.Key(3,'ff'*32),self.data.shape))
        self.assertIsNone(fields.lookup(self.root,self.key,(3,2,3)))
        raw=path.read_bytes()
        for broken in (raw[:-1],raw+b'x',b'0'*64+raw[64:],raw[:-1]+bytes([raw[-1]^1])):
            path.write_bytes(broken)
            self.assertIsNone(lookup())
        other=self.root/'other'
        path.rename(other)
        other.write_bytes(raw)
        path.symlink_to(other)
        self.assertIsNone(lookup())

    def test_input_geometry_scale_and_code_invalidate(self):
        src=self.root/'example.py'
        src.write_text('first')
        points=np.arange(24).reshape(-1,3).astype(float)
        def signature(step=.217,g=2,part=0,full=False,hull=points):
            return fields.signature(src,g,step,part,full,(0,1,2),(4,5,6),[hull])
        first=signature()
        for key in (signature(.275),signature(g=3),signature(part=None),signature(full=True),
                    signature(hull=points+.001),signature(hull=points[::-1])):
            self.assertNotEqual(key,first)
        src.write_text('second')
        self.assertNotEqual(first,signature())

    def test_shared_slot_cannot_grow_or_replace_unrecognized_files(self):
        for token in ['0c','4d','7f']:
            fields.write(self.root,fields.Key(5,token*32),self.data)
        self.assertEqual(len(list(self.root.iterdir())),1)
        path=self.key.path(self.root)
        path.write_bytes(b'other data')
        with self.assertRaises(ValueError):fields.write(self.root,self.key,self.data)
        self.assertEqual(path.read_bytes(),b'other data')
        with self.assertRaises(ValueError):fields.Key(25,'ff'*32).path(self.root)
        with self.assertRaises(OSError):fields.warm(self.root,reserve=1<<60)
        self.assertEqual(len(list(fields.specifications())),25)

    def test_interrupted_warm_cannot_accumulate_or_change_a_valid_map(self):
        fields.write(self.root,self.key,self.data)
        with patch.object(fields.os,'fsync',side_effect=OSError('full')):
            with self.assertRaises(OSError):fields.write(self.root,self.key,self.data+1.)
        partial=self.root/'.warming.pkgrid'
        self.assertFalse(partial.exists())
        partial.write_bytes(b'other writer')
        for _ in range(2):
            with self.assertRaises(FileExistsError):fields.write(self.root,self.key,self.data+2.)
        self.assertEqual(partial.read_bytes(),b'other writer')
        self.assertEqual(len(list(self.root.iterdir())),2)
        np.testing.assert_array_equal(fields.lookup(self.root,self.key,self.data.shape),self.data)

    def test_opt_in_directory(self):
        with patch.dict(os.environ,NIGHT_GRIP_FIELDS='relative-folder'):
            self.assertIsNone(fields.directory())
        with patch.dict(os.environ,NIGHT_GRIP_FIELDS=str(self.root)):
            self.assertEqual(fields.directory(),self.root)
            self.root.chmod(0o720)
            self.assertIsNone(fields.directory())
            self.root.chmod(0o700)

    def test_real_carrier_contacts_and_local_fallback(self):
        params=dict(g=0,step=.217,part=1,cache=self.root)
        fresh=palmfit.Shell(**params)
        self.assertFalse(fresh.cached)
        self.assertFalse(any(self.root.iterdir()))
        fields.write(self.root,fresh.signature,fresh.field)
        stored=palmfit.Shell(**params)
        self.assertTrue(stored.cached)
        points=np.random.default_rng(17).uniform(-45,45,(8,150,3))
        np.testing.assert_array_equal(stored(points),fresh(points))
        fresh.signature.path(self.root).write_bytes(b'incomplete')
        rebuilt=palmfit.Shell(**params)
        self.assertFalse(rebuilt.cached)
        np.testing.assert_array_equal(rebuilt.field,fresh.field)


if __name__=='__main__':unittest.main()
