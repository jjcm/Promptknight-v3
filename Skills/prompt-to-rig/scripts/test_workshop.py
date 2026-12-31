"""Fast checks for the installed workshop. See SKILL.md for full playback tests."""
import io
import json
from pathlib import Path
import shutil
import struct
import sys
import tempfile
import unittest
import zipfile

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import compare_pair
import design
import engine
from glb_io import GLB
import read_pair
import rig
import sculpt
import workshop


def setUpModule():
    # Both direct execution and test discovery need the isolated rig engine.
    unittest.enterModuleContext(engine.private_imports())


def save_glb(file, doc, blob):
    payload = json.dumps(doc).encode()
    payload += b' ' * (-len(payload) % 4)
    blob = bytes(blob) + b'\0' * (-len(blob) % 4)
    file.write_bytes(struct.pack('<4sIIII', b'glTF', 2, 28+len(payload)+len(blob), len(payload), 0x4E4F534A)
                     + payload + struct.pack('<II', len(blob), 0x004E4942) + blob)


class WorkshopChecks(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.mesh, self.points, self.video = rig.example()

    def test_repeatable_sprint_without_a_worker(self):
        import direct
        for pairs in (3, 4):
            actor = dict(spec=dict(prompt='Spotted shell', rig='crawler'),
                         aux=dict(pairs=pairs, feet=list(range(2*pairs))))
            prompts = workshop.directions('shell', actor)
            self.assertEqual(tuple(prompts), workshop.MOVEMENTS)
            self.assertIn('Sprint in place', prompts['sprint'])
            self.assertIn(f'{pairs*2} distinct color-marked feet', prompts['sprint'])
            self.assertIn('original mark', prompts['sprint'])
            for action in ('idle', 'walk', 'run'):
                self.assertEqual(prompts[action], direct.cue('shell', actor, action, 0)['prompt'])
            actor['aux']['claws'] = dict(sockets=['left', 'right'])
            self.assertEqual(workshop.directions('shell', actor)['sprint'],
                             direct.cue('shell', actor, 'sprint', 0)['prompt'])
        human = dict(spec=dict(prompt='Insect costume', rig='biped'))
        self.assertEqual(workshop.directions('hero', human)['sprint'],
                         direct.cue('hero', human, 'sprint', 0)['prompt'])

    def test_vertical_insect_recovers_without_a_different_mesh(self):
        import anatomy, wing_frame
        spec = workshop.route('An amber moth with white dots')
        self.assertTrue(spec['winged'])
        # A thin pair of spread wings with a rounder centre, facing the viewer.
        y = np.linspace(-.49, .49, 132)[:, None]
        t = np.linspace(0., np.pi*2, 38)[None, :]
        x = (.012 + .05*np.exp(-(y/.06)**2))*np.cos(t)
        z = .18*np.sqrt(1.-(2*y)**2)*np.sin(t)
        v = np.stack([x, y+0.*t, z], axis=2).reshape(-1, 3)
        self.assertIsNone(wing_frame.upright(v, dict(spec, original='A bat')))
        normals = np.tile([1., 0., 0.], (len(v), 1))
        mesh = dict(v=v, n=normals)
        info = anatomy.orient(mesh, spec)
        self.assertAlmostEqual(info['wing_frame']['pitch_deg'], 45., places=1)
        self.assertGreater(np.ptp(mesh['v'][:, 0]), .16*spec['span'])
        before = np.linalg.norm(np.diff(v, axis=0), axis=1)
        after = np.linalg.norm(np.diff(mesh['v'], axis=0), axis=1)
        np.testing.assert_allclose(before*info['scale'], after, atol=1e-7)

    def test_stationmaster_surface(self):
        model, = rig.example(rig.REPAIR_MODEL)
        self.assertEqual(workshop.route(rig.REPAIR_PROMPT)['rig'], 'biped')
        verts, faces, *_ = GLB(model).surface(static=True)
        self.assertEqual((len(verts), len(faces)), (74028, 69232))

    def test_stretch_overlay_marks_both_ends_and_repeated_vertices(self):
        import recovery_demo as demo
        xyz = np.array([[0., 0., 0.], [1., 0., 0.], [5., 0., 0.], [6., 0., 0.]])
        edges = np.arange(3), np.arange(1, 4), np.ones(3)
        p99, colors = demo.strain(xyz, edges)
        self.assertAlmostEqual(p99, 3.94)
        np.testing.assert_array_equal(colors[:, 3], [0., 1., 1., 0.])
        np.testing.assert_array_equal(colors[1], [255., 47., 83., 1.])

    def test_reject_a_different_performance(self):
        import recovery_demo as demo
        from types import SimpleNamespace
        def player(extra):
            n = 2 + int(extra)
            return SimpleNamespace(v=[], f=[], texture=b'paint', normal=[], uv=[],
                n=n, names=['root', 'hip']+['brush']*extra, rest=np.zeros((n, 3)),
                parent=np.arange(n)-1, clips={'mobility': (np.arange(37), np.zeros((37, n, 4, 4)))})
        a, b = player(False), player(True)
        demo.correspondence(a, b)
        b.clips['mobility'][1][-1, 1, 0, 0] = .01
        with self.assertRaisesRegex(ValueError, 'identically'):
            demo.correspondence(a, b)
        with self.assertRaisesRegex(ValueError, 'surface'):
            demo.correspondence(a, SimpleNamespace(v=[1.]))

    def test_small_guides_fit_encoder_without_loosening_cutouts(self):
        from PIL import Image
        file = self.root/'guide.png'
        for dims, target in [((159,181), (256,320)), ((1024,1), (1024,256)),
                             ((4,1700), (256,1024)), ((768,512), (768,512))]:
            with self.subTest(size=dims):
                image = Image.new('RGBA', dims, (0,44,255,255))
                image.save(file)
                before = file.read_bytes()
                guide = design.reference(file)
                self.assertEqual(guide.size, target)
                self.assertEqual(guide.mode, 'RGB')
                self.assertEqual(guide.getpixel(tuple((n-1)//2 for n in target)), (0,44,255))
                self.assertEqual(before, file.read_bytes())
                if min(dims) < 256:
                    with self.assertRaisesRegex(ValueError, 'cutout'):
                        design.plate(file)
        Image.new('RGBA', (512,512), (0,0,0,0)).save(file)
        self.assertEqual(design.reference(file).getpixel((0,0)), (255,255,255))

    def test_examples(self):
        for desc, expected in [
            ('A knight in gleaming armour', 'biped'), ('A corgi in a knight costume', 'quadruped'),
            ('A crab with six walking legs and two raised claws', 'crawler'), ('An octopus', 'radial'),
            ('An amber paper lantern', 'hover'), ('A long sea serpent', 'serpent'),
            ('A grey moth with lettering on its wings', 'ray'), ('A school kid', 'biped'),
            ('A dog carrying a paper lantern', 'quadruped'), ('A man in a hot dog suit', 'biped'),
            ('A red panda standing upright on two feet', 'biped'), ('A crab with ten legs', 'crawler'),
        ]:
            with self.subTest(desc=desc):
                spec, art = design.plan(desc)
                self.assertEqual(expected, spec['rig'])
                self.assertIn(desc, art['prompt'])
                self.assertGreater(art['height'], 256)
        self.assertEqual(5, workshop.route('A crab with ten legs')['pairs'])
        self.assertEqual(4, workshop.route('A blue spider')['pairs'])
        self.assertEqual(3, workshop.route('A green cricket')['pairs'])
        for desc in ['something interesting', 'three-legged dog', 'a centipede', 'an octopus with two tentacles']:
            with self.assertRaises(ValueError):
                workshop.route(desc)

    def test_missing_limbs_are_visible_in_description(self):
        spec, art = design.plan('An octopus')
        self.assertIn('eight', art['prompt'].lower())

    def test_input_keeps_the_original(self):
        out = self.root/'normalized.glb'
        receipt = workshop.canonical(self.mesh, out)
        self.assertGreater(receipt['vertices'], 10000)
        self.assertFalse(receipt['changes'])
        self.assertEqual(workshop.digest(out), rig.DEMO[self.mesh.name])

    def test_material_and_geometry(self):
        original = GLB(self.mesh)
        doc = original.doc
        source = self.root/'model.glb'
        dest = self.root/'normalized.glb'
        mat = doc['materials'][0]['pbrMetallicRoughness']
        mat['baseColorFactor'] = [.3, .9, .8, 1]
        mat['metallicFactor'] = .35
        save_glb(source,doc,original.binary)
        self.assertEqual(2, len(workshop.canonical(source,dest)['changes']))
        result = GLB(dest)
        a, b = original.surface(static=True), result.surface(static=True)
        for before, after in zip(a[:3], b[:3]):
            self.assertTrue(np.array_equal(before, after))
        self.assertNotEqual(bytes(a[3]), bytes(b[3]))
        del mat['metallicRoughnessTexture']
        save_glb(source,doc,original.binary)
        self.assertIn('constant roughness and metal', workshop.canonical(source,dest)['changes'])

    def test_sculpt_preflight(self):
        with engine.private_imports():
            import sculpt_budget
            self.assertFalse(hasattr(sculpt_budget, 'stage'))
            self.assertEqual(sculpt_budget.MAX_FACES, 24_000_000)
            v = np.array([[0,0,0],[0,.0001,0],[1,0,0],[0,1,0]], np.float32)
            f = np.array([[0,2,3],[1,2,3],[0,1,2],[2,3,1]], np.int32)
            reduced, kept = sculpt_budget.prepare(v, f, aim=2)
            self.assertEqual((len(reduced), len(kept)), (3, 1))
            p, q, r = reduced[kept[0]]
            self.assertGreater(np.cross(q-p,r-q)[2], 0)
            self.assertTrue(np.allclose(np.ptp(reduced,axis=0), [1,1,0], atol=.001))
            self.assertEqual(f.max(), 3)

    def test_reject_unrepresentable_mesh(self):
        for target, change in [
            (lambda d:d['materials'][0], {'extensions':{}}),
            (lambda d:d['images'][0], {'uri':'outside.png'}),
            (lambda d:d['nodes'][0], {'scale':[1, 1, -1]}),
            (lambda d:d['meshes'][0]['primitives'][0]['attributes'], {'COLOR_0':1}),
            (lambda d:d['accessors'][0], {'count':1000000000}),
            (lambda d:d['bufferViews'][0], {'byteOffset':99000000}),
            (lambda d:d['materials'][0]['pbrMetallicRoughness'], {'metallicFactor':-1}),
        ]:
            with self.subTest(change=change):
                g = GLB(self.mesh)
                target(g.doc).update(change)
                path = self.root/'invalid.glb'
                save_glb(path,g.doc,g.binary)
                with self.assertRaises(ValueError):
                    workshop.canonical(path,self.root/'normalized.glb')

    def test_cutout_must_fit(self):
        src = self.root/'cut.png'
        im = Image.new('RGBA', (512,512))
        im.paste('skyblue', (0,100,300,430))
        im.save(src)
        with self.assertRaises(ValueError):
            sculpt.cutout(src)
        im.paste((0,0,0,0), (0,0,15,512))
        im.save(src)
        self.assertEqual('RGBA', sculpt.cutout(src).mode)

    def test_bad_take(self):
        with np.load(self.points,allow_pickle=False) as z:
            data = dict(z)
        cfg = dict(keypoints=[{'name': n} for n in data['names']])
        self.assertEqual(len(workshop.tracks(self.points,cfg,self.video)['side_uv']),124)
        with self.assertRaisesRegex(ValueError, 'different movie'):
            workshop.tracks(self.points, cfg, self.mesh)
        for key, bad in [
            ('side_conf', np.zeros_like(data['side_conf'])), ('fps', 29.97),
            ('front_uv', data['front_uv'][:117]), ('side_uv', np.full_like(data['side_uv'],np.nan)),
            ('names', data['names'][::-1]), ('calib', np.zeros((2,2))),
            ('reader', np.array(['unsafe'],dtype=object)), ('film', np.array('not a digest'))
        ]:
            with self.subTest(field=key):
                np.savez(self.root/'bad.npz',**{**data, key:bad})
                with self.assertRaises(ValueError):
                    workshop.tracks(self.root/'bad.npz', cfg)

    def test_bounded_arrays(self):
        with zipfile.ZipFile(self.root/'bad.npz','w') as zipout:
            f = io.BytesIO()
            np.lib.format.write_array_header_1_0(f, dict(shape=(900000000,), descr='<f4', fortran_order=False))
            zipout.writestr('side_uv.npy', f.getvalue())
        with self.assertRaisesRegex(ValueError,'shape'):
            workshop.tracks(self.root/'bad.npz', {})

    @unittest.skipUnless(shutil.which('ffmpeg') and shutil.which('ffprobe'), 'requires ffmpeg')
    def test_divider_and_panel_axis(self):
        frames, size = read_pair.decode(self.video)
        self.assertEqual(size, [1024,576])
        layout = {'layout': {'W_FRONT':704,'W_SIDE':576}}
        first = frames[:3]
        ref = np.repeat(np.repeat(first[0], 2, axis=0), 2, axis=1)
        matrix,_ = read_pair.calibrate(first,ref,704)
        panels = read_pair.views(first,layout,matrix)
        self.assertEqual((3,144,140,4), panels['front'].shape)
        self.assertEqual((3,144,115,4), panels['side'].shape)
        bad = first.copy()
        bad[-1,:,325:380] = 150
        with self.assertRaisesRegex(ValueError, 'divider'):
            read_pair.calibrate(bad,ref,704)

    def test_better_average_cannot_hide_camera_loss_or_jitter(self):
        good = dict(iou_median=.72, iou_p10=.63)
        ref = dict(front=good, side=good, p99_step_change_cm=1.)
        clear = dict(iou_median=.86,iou_p10=.75)
        win = dict(ref,front=clear)
        self.assertTrue(compare_pair.improves(win,ref,ref))
        self.assertFalse(compare_pair.improves(dict(win,p99_step_change_cm=2.),ref,ref))
        self.assertFalse(compare_pair.improves(dict(win,side=dict(good,iou_p10=.57)),ref,ref))

    def test_refinement_respects_both_silhouettes_and_stops(self):
        def stats(front, side):
            return dict(front=dict(iou_median=front, iou_p10=front-.1),
                        side=dict(iou_median=side, iou_p10=side-.1), p99_step_change_cm=2.)
        ref = stats(.53, .72)
        broken = stats(.52, .85)
        self.assertFalse(compare_pair.improves(broken, ref, ref))
        self.assertTrue(compare_pair.improves(ref, stats(.52, .73), ref))
        self.assertFalse(compare_pair.another(0, 0, stats(.92, .97), ref))
        self.assertTrue(compare_pair.another(3, 2, ref, ref))
        self.assertFalse(compare_pair.another(3, 1, ref, ref))
        self.assertFalse(compare_pair.another(4, 4, ref, stats(.55, .62)))
        self.assertFalse(compare_pair.another(5, 5, ref, ref))

    def test_frames_are_returned_in_order_or_propagate_failure(self):
        import rehearsal
        self.assertEqual(list(rehearsal.ordered(lambda x: x*x, range(25))), [x*x for x in range(25)])
        with self.assertRaises(ZeroDivisionError):
            list(rehearsal.ordered(lambda x: 1/x, (2, 1, 0, 3)))

    def test_existing_output_is_never_overwritten(self):
        file = self.root/'old'
        file.write_text('keep')
        with self.assertRaisesRegex(ValueError,'new output'):
            rig.run(type('Opts',(),dict(action='demo',out=self.root,movie=False))())
        self.assertEqual('keep',file.read_text())


if __name__ == '__main__':
    unittest.main()
